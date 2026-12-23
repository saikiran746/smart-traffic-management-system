#include "catch.hpp"

#include <filesystem>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "stms/api/errors.hpp"
#include "stms/api/server.hpp"
#include "stms/persistence/database.hpp"
#include "stms/persistence/repositories.hpp"
#include "stms/services/ad_service.hpp"
#include "stms/services/simulation_service.hpp"
#include "stms/services/source_service.hpp"
#include "stms/util/ids.hpp"

using namespace stms;
using nlohmann::json;

namespace {

struct TempDatabaseFile {
    std::filesystem::path path;
    TempDatabaseFile()
        : path(std::filesystem::temp_directory_path() /
               ("stms_api_" + util::generate_id("t-") + ".sqlite")) {
        // SimulationService's constructor interrupts stale runs, so the
        // schema must exist before any service is constructed.
        persistence::Database bootstrap(path.string());
        persistence::apply_migrations(bootstrap, STMS_TEST_SCHEMA_PATH);
        persistence::apply_seed(bootstrap, STMS_TEST_SEED_PATH);
    }
    ~TempDatabaseFile() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        for (const char* suffix : {"-wal", "-shm", "-journal"}) {
            std::filesystem::remove(path.string() + suffix, ec);
        }
    }
};

struct ApiFixture {
    TempDatabaseFile file;
    persistence::Database db;
    persistence::SqliteScenarioRepository scenarios;
    persistence::SqliteRunRepository runs;
    persistence::SqliteAdsRepository ads_repo;
    services::SimulationService sim;
    services::AdService ads;
    services::SourceService sources;

    ApiFixture()
        : db(file.path.string()),
          scenarios(db),
          runs(db),
          ads_repo(db),
          sim(db, scenarios, runs),
          ads(db, ads_repo) {
        persistence::apply_migrations(db, STMS_TEST_SCHEMA_PATH);
        persistence::apply_seed(db, STMS_TEST_SEED_PATH);
    }

    json run_request(const std::string& name = "API test run",
                     const std::string& strategy = "ADAPTIVE") const {
        return json{{"scenario_id", 1},
                    {"name", name},
                    {"strategy", strategy},
                    {"random_seed", 12345},
                    {"tick_ms", 500},
                    {"duration_limit_ms", 60000},
                    {"arrival_rate_per_minute", 60},
                    {"vehicle_mix",
                     {{"CAR", 0.80},
                      {"BUS", 0.05},
                      {"AMBULANCE", 0.05},
                      {"FIRE_ENGINE", 0.02},
                      {"POLICE", 0.04},
                      {"MOTORCYCLE", 0.04}}}};
    }
};

// Runs a real ApiServer on an ephemeral loopback port in a worker thread.
struct RunningServer {
    ApiFixture& fixture;
    api::ApiServer server;
    std::thread worker;

    explicit RunningServer(ApiFixture& f)
        : fixture(f),
          server(f.sim, f.ads, f.sources,
                 api::ServerConfig{"127.0.0.1", 0, "http://localhost:5173", false}) {
        REQUIRE(server.bind_to_any_port("127.0.0.1") > 0);
        worker = std::thread([this]() { server.listen_after_bind(); });
        server.wait_until_ready();
        REQUIRE(server.is_running());
    }
    ~RunningServer() {
        server.stop();
        if (worker.joinable()) worker.join();
    }
    int port() const { return server.bound_port(); }
};

json body(const httplib::Result& result) {
    REQUIRE(result);
    return json::parse(result->body);
}

}  // namespace

// ===========================================================================
// Service-level API behaviour
// ===========================================================================

TEST_CASE("api: simulation service lifecycle, polling and validation", "[api]") {
    ApiFixture fixture;

    const json created = fixture.sim.create_run(fixture.run_request());
    const std::string id = created.at("id").get<std::string>();
    REQUIRE(id.rfind("run-", 0) == 0);
    REQUIRE(created.at("status") == "CREATED");
    REQUIRE(created.at("state").at("intersections").size() == 4);

    // Stepping from CREATED advances the clock without auto-starting a run.
    json stepped = fixture.sim.step(id);
    CHECK(stepped.at("status") == "CREATED");
    CHECK(stepped.at("sim_time_ms") == 500);
    CHECK(fixture.sim.start(id).at("status") == "RUNNING");
    for (int tick = 0; tick < 11; ++tick) stepped = fixture.sim.step(id);
    CHECK(stepped.at("sim_time_ms") == 6000);
    CHECK(stepped.at("new_events").is_array());
    CHECK(stepped.at("metrics").at("total_vehicles").get<int>() >= 1);

    const json first_page = fixture.sim.events(id, 0, 3);
    REQUIRE(first_page.at("items").size() == 3);
    const long long cursor = first_page.at("next_after_id").get<long long>();
    CHECK(cursor == 3);
    const json second_page = fixture.sim.events(id, cursor, 100);
    CHECK(second_page.at("returned") == second_page.at("items").size());
    CHECK(second_page.at("total") >= first_page.at("total"));

    const json metrics = fixture.sim.metrics(id);
    CHECK(metrics.at("run_id") == id);
    CHECK(metrics.at("series").size() >= 5);
    CHECK(metrics.at("definitions").contains("congestion_score"));
    CHECK(metrics.at("intersections").size() == 4);
    CHECK(fixture.sim.transitions(id).contains("items"));
    CHECK(fixture.sim.trace(id, 0, 10).at("items").size() == 10);

    CHECK(fixture.sim.pause(id).at("status") == "PAUSED");
    const json paused_step = fixture.sim.step(id);
    CHECK(paused_step.at("status") == "PAUSED");
    CHECK(paused_step.at("sim_time_ms") == 6500);
    CHECK(fixture.sim.resume(id).at("status") == "RUNNING");
    CHECK(fixture.sim.stop(id).at("status") == "STOPPED");

    try {
        fixture.sim.step(id);
        FAIL("stepping a stopped run must conflict");
    } catch (const api::ApiError& error) {
        CHECK(error.status == 409);
        CHECK(error.code == "INVALID_STATE");
    }
    try {
        fixture.sim.state("run-not-found");
        FAIL("unknown run must be a 404");
    } catch (const api::ApiError& error) {
        CHECK(error.status == 404);
        CHECK(error.code == "RUN_NOT_FOUND");
    }

    // Comparison of two runs with the same configuration.
    const json second = fixture.sim.create_run(fixture.run_request("Second", "FIXED_TIME"));
    const std::string second_id = second.at("id").get<std::string>();
    const json comparison = fixture.sim.compare({id, second_id});
    CHECK(comparison.at("comparable") == true);
    CHECK(comparison.at("runs").size() == 2);
    CHECK(comparison.at("notes").is_array());
    CHECK_THROWS_AS(fixture.sim.compare({id}), api::ApiError);
    CHECK_THROWS_AS(fixture.sim.compare({id, second_id, id}), api::ApiError);

    // Validation failures are transport errors with field details.
    json bad = fixture.run_request();
    bad["tick_ms"] = 10;
    try {
        fixture.sim.create_run(bad);
        FAIL("tick_ms below 100 must be rejected");
    } catch (const api::ApiError& error) {
        CHECK(error.status == 400);
        CHECK(error.code == "VALIDATION_ERROR");
        CHECK(error.details.at("field") == "tick_ms");
    }
    bad = fixture.run_request();
    bad["scenario_id"] = 999;
    CHECK_THROWS_AS(fixture.sim.create_run(bad), api::ApiError);
    bad = fixture.run_request();
    bad["vehicle_mix"] = {{"CAR", 0.5}};
    CHECK_THROWS_AS(fixture.sim.create_run(bad), api::ApiError);

    CHECK(fixture.sim.list_scenarios().at("items").size() == 1);
    CHECK(fixture.sim.list_runs(10).at("items").size() == 2);
    CHECK(fixture.sim.health().at("status") == "ok");
}

// ===========================================================================
// HTTP transport: JSON envelopes, CORS, routing and ADS Lab
// ===========================================================================

TEST_CASE("api: HTTP routes answer JSON with request ids and CORS", "[api]") {
    ApiFixture fixture;
    RunningServer server(fixture);
    httplib::Client client("127.0.0.1", server.port());
    client.set_read_timeout(10, 0);

    const httplib::Result health = client.Get("/api/v1/health");
    REQUIRE(health);
    CHECK(health->status == 200);
    CHECK(body(health).at("api_version") == "v1");
    CHECK(health->get_header_value("X-Request-Id").rfind("req-", 0) == 0);
    CHECK(health->get_header_value("Access-Control-Allow-Origin") == "http://localhost:5173");
    CHECK(health->get_header_value("Content-Type").find("json") != std::string::npos);

    // Lightweight root health endpoint for Render/container health checks.
    const httplib::Result root_health = client.Get("/health");
    REQUIRE(root_health);
    CHECK(root_health->status == 200);
    CHECK(body(root_health).at("status") == "ok");
    CHECK(body(root_health).at("api_version") == "v1");
    CHECK(root_health->get_header_value("X-Request-Id").rfind("req-", 0) == 0);
    CHECK(root_health->get_header_value("Content-Type").find("json") != std::string::npos);
    CHECK(body(root_health).dump().find("path") == std::string::npos);

    const httplib::Result scenarios = client.Get("/api/v1/scenarios");
    REQUIRE(scenarios);
    CHECK(scenarios->status == 200);
    CHECK(body(scenarios).at("items").size() == 1);
    const httplib::Result network = client.Get("/api/v1/scenarios/1/network");
    REQUIRE(network);
    CHECK(body(network).at("roads").size() == 8);
    CHECK(body(network).at("signal_phases").size() == 8);

    const httplib::Result not_found = client.Get("/api/v1/scenarios/404");
    REQUIRE(not_found);
    CHECK(not_found->status == 404);
    CHECK(body(not_found).at("error").at("code") == "SCENARIO_NOT_FOUND");
    CHECK(body(not_found).at("error").contains("message"));
    CHECK(body(not_found).at("error").contains("details"));

    const httplib::Result bad_id = client.Get("/api/v1/scenarios/not-an-id");
    REQUIRE(bad_id);
    CHECK(bad_id->status == 400);
    CHECK(body(bad_id).at("error").at("code") == "VALIDATION_ERROR");

    const httplib::Result unknown_route = client.Get("/api/v1/does-not-exist");
    REQUIRE(unknown_route);
    CHECK(unknown_route->status == 404);
    CHECK(body(unknown_route).at("error").at("code") == "NOT_FOUND");

    const httplib::Result options = client.Options(
        "/api/v1/simulations",
        httplib::Headers{{"Origin", "http://localhost:5173"},
                         {"Access-Control-Request-Method", "POST"}});
    REQUIRE(options);
    CHECK(options->status == 204);
    CHECK(options->get_header_value("Access-Control-Allow-Methods").find("POST") !=
          std::string::npos);

    const httplib::Result foreign = client.Get(
        "/api/v1/health", httplib::Headers{{"Origin", "http://evil.example"}});
    REQUIRE(foreign);
    CHECK(foreign->get_header_value("Access-Control-Allow-Origin").empty());

    const std::string create_body = fixture.run_request().dump();
    const httplib::Result created = client.Post(
        "/api/v1/simulations", httplib::Headers{{"Content-Type", "application/json"}},
        create_body, "application/json");
    REQUIRE(created);
    CHECK(created->status == 200);
    const std::string run_id = body(created).at("id").get<std::string>();

    const httplib::Result stepped = client.Post("/api/v1/simulations/" + run_id + "/step");
    REQUIRE(stepped);
    CHECK(stepped->status == 200);
    CHECK(body(stepped).at("sim_time_ms") == 500);
    const httplib::Result state = client.Get("/api/v1/simulations/" + run_id + "/state");
    REQUIRE(state);
    CHECK(body(state).at("intersections").size() == 4);
    const httplib::Result events = client.Get(
        "/api/v1/simulations/" + run_id + "/events?after_id=0&limit=5");
    REQUIRE(events);
    CHECK(body(events).at("items").size() <= 5);
    const httplib::Result bad_events = client.Get(
        "/api/v1/simulations/" + run_id + "/events?after_id=-2");
    REQUIRE(bad_events);
    CHECK(bad_events->status == 400);
    CHECK(body(bad_events).at("error").at("details").at("field") == "after_id");

    const std::string ads_body = json{{"module_number", 5},
                                      {"algorithm", "NEXT_GREATER_ELEMENT"},
                                      {"input", {{"values", {4, 5, 2, 10, 8}}}}}
                                     .dump();
    const httplib::Result executed = client.Post(
        "/api/v1/ads/execute", httplib::Headers{{"Content-Type", "application/json"}},
        ads_body, "application/json");
    REQUIRE(executed);
    CHECK(executed->status == 200);
    CHECK(body(executed).at("output").at("values") == json::array({5, 10, 10, -1, -1}));

    const std::string malicious = json{{"module_number", 5},
                                       {"algorithm", "NEXT_GREATER_ELEMENT"},
                                       {"input", {{"values", {1}}}},
                                       {"source", "system(\"rm -rf /\")"}}
                                          .dump();
    const httplib::Result rejected = client.Post(
        "/api/v1/ads/execute", httplib::Headers{{"Content-Type", "application/json"}},
        malicious, "application/json");
    REQUIRE(rejected);
    CHECK(rejected->status == 400);
    CHECK(body(rejected).at("error").at("code") == "VALIDATION_ERROR");
    CHECK(body(rejected).at("error").at("details").at("fields").contains("source"));

    const httplib::Result empty_body = client.Post(
        "/api/v1/ads/execute", httplib::Headers{{"Content-Type", "application/json"}}, "",
        "application/json");
    REQUIRE(empty_body);
    CHECK(empty_body->status == 400);
    CHECK(body(empty_body).at("error").at("code") == "INVALID_JSON");

    const httplib::Result catalog = client.Get("/api/v1/ads/catalog");
    REQUIRE(catalog);
    CHECK(body(catalog).size() == 10);
    const httplib::Result executions = client.Get("/api/v1/ads/executions?limit=5");
    REQUIRE(executions);
    CHECK(body(executions).at("count") == 1);
    const httplib::Result source = client.Get("/api/v1/ads/source/NEXT_GREATER_ELEMENT");
    REQUIRE(source);
    CHECK(source->status == 200);
    CHECK(body(source).at("highlight_line").get<int>() >= 1);

    const httplib::Result sources = client.Get("/api/v1/sources");
    REQUIRE(sources);
    CHECK(body(sources).at("count") == 11);
    const httplib::Result source_file =
        client.Get("/api/v1/sources/include/stms/ads/window.hpp");
    REQUIRE(source_file);
    CHECK(source_file->status == 200);
    CHECK(body(source_file).at("code").get<std::string>().find("next_greater_element") !=
          std::string::npos);
    const httplib::Result traversal =
        client.Get("/api/v1/sources/..%2f..%2fetc%2fpasswd");
    REQUIRE(traversal);
    CHECK(traversal->status == 404);

    // Compare route is registered before /simulations/:id.
    const httplib::Result compare = client.Get("/api/v1/simulations/compare?ids=" + run_id);
    REQUIRE(compare);
    CHECK(compare->status == 400);
    CHECK(body(compare).at("error").at("details").at("field") == "ids");
}

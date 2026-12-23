#include "catch.hpp"

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "stms/api/errors.hpp"
#include "stms/domain/model.hpp"
#include "stms/persistence/database.hpp"
#include "stms/persistence/repositories.hpp"
#include "stms/services/ad_service.hpp"
#include "stms/services/simulation_service.hpp"
#include "stms/util/ids.hpp"

using namespace stms;
using namespace stms::domain;
using namespace stms::persistence;
using nlohmann::json;

namespace {

struct TempDatabaseFile {
    std::filesystem::path path;
    TempDatabaseFile()
        : path(std::filesystem::temp_directory_path() /
               ("stms_persist_" + util::generate_id("t-") + ".sqlite")) {}
    ~TempDatabaseFile() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        for (const char* suffix : {"-wal", "-shm", "-journal"}) {
            std::filesystem::remove(path.string() + suffix, ec);
        }
    }
    std::string text() const { return path.string(); }
};

// Opens a fresh database file with schema + seed applied.
struct SeededDatabase {
    TempDatabaseFile file;
    Database db;
    SeededDatabase() : db(file.text()) {
        apply_migrations(db, STMS_TEST_SCHEMA_PATH);
        apply_seed(db, STMS_TEST_SEED_PATH);
    }
};

int scalar_int(Database& db, const std::string& sql) {
    Statement statement(db, sql);
    REQUIRE(statement.step());
    return statement.column_int(0);
}

StoredRun sample_run(const std::string& id) {
    StoredRun run;
    run.id = id;
    run.scenario_id = 1;
    run.name = "Persistence sample";
    run.strategy = SignalStrategy::Adaptive;
    run.status = SimulationStatus::Created;
    run.random_seed = 123;
    run.tick_ms = 500;
    run.duration_limit_ms = 60000;
    run.config_json = R"({"tick_ms":500,"random_seed":123})";
    run.created_at_utc = "2026-01-02T03:04:05Z";
    return run;
}

json sample_run_request() {
    return json{{"scenario_id", 1},
                {"name", "Persist round trip"},
                {"strategy", "ADAPTIVE"},
                {"random_seed", 7},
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

}  // namespace

// ===========================================================================
// Schema, seed and database guard rails
// ===========================================================================

TEST_CASE("persistence: schema and seed apply idempotently", "[persistence]") {
    TempDatabaseFile file;
    Database db(file.text());

    apply_migrations(db, STMS_TEST_SCHEMA_PATH);
    apply_migrations(db, STMS_TEST_SCHEMA_PATH);
    apply_seed(db, STMS_TEST_SEED_PATH);
    apply_seed(db, STMS_TEST_SEED_PATH);

    REQUIRE(scalar_int(db, "SELECT COUNT(*) FROM schema_migrations") == 1);
    REQUIRE(scalar_int(db, "SELECT COUNT(*) FROM network_scenarios") == 1);
    REQUIRE(scalar_int(db, "SELECT COUNT(*) FROM intersections") == 4);
    REQUIRE(scalar_int(db, "SELECT COUNT(*) FROM roads") == 8);
    REQUIRE(scalar_int(db, "SELECT COUNT(*) FROM signal_phases") == 8);

    // Every connection must enforce foreign keys.
    REQUIRE(scalar_int(db, "PRAGMA foreign_keys") == 1);

    // A road referencing a missing scenario / intersection is rejected by the
    // database itself, not just by service-level validation.
    Statement bad_road(
        db,
        "INSERT INTO roads (scenario_id, code, name, from_intersection_id, to_intersection_id, "
        "lane_count, length_m, speed_limit_kmh, capacity_per_lane, is_bidirectional, "
        "created_at_utc) VALUES (999, 'RX', 'Orphan', 1, 2, 1, 100, 30, 10, 0, '2026-01-01T00:00:00Z')");
    REQUIRE_THROWS_AS(bad_road.execute(), SqliteError);

    Statement bad_phase(
        db,
        "INSERT INTO signal_phases (intersection_id, phase_order, name, movement_group_json, "
        "min_green_s, default_green_s, max_green_s, yellow_s, all_red_s, is_enabled) "
        "VALUES (999, 0, 'Ghost', '{\"movements\":[]}', 5, 10, 30, 3, 1, 1)");
    REQUIRE_THROWS_AS(bad_phase.execute(), SqliteError);

    // Nothing was left behind by the failed inserts.
    REQUIRE(scalar_int(db, "SELECT COUNT(*) FROM roads") == 8);
    REQUIRE(scalar_int(db, "SELECT COUNT(*) FROM signal_phases") == 8);
}

// ===========================================================================
// Scenario repository
// ===========================================================================

TEST_CASE("persistence: scenario repository reads the seeded network", "[persistence]") {
    SeededDatabase fixture;
    SqliteScenarioRepository repo(fixture.db);

    const std::vector<ScenarioSummary> scenarios = repo.list_scenarios();
    REQUIRE(scenarios.size() == 1);
    REQUIRE(scenarios[0].id == 1);
    REQUIRE(scenarios[0].name == "Four-Way Demo Network");
    REQUIRE(scenarios[0].is_default);
    REQUIRE(scenarios[0].intersection_count == 4);
    REQUIRE(scenarios[0].road_count == 8);
    REQUIRE(scenarios[0].phase_count == 8);

    const auto found = repo.get_scenario(1);
    REQUIRE(found.has_value());
    REQUIRE(found->road_count == 8);
    REQUIRE_FALSE(repo.get_scenario(404).has_value());

    const auto network = repo.load_network(1);
    REQUIRE(network.has_value());
    REQUIRE(network->scenario_id == 1);
    REQUIRE(network->intersections.size() == 4);
    REQUIRE(network->roads.size() == 8);
    REQUIRE(network->intersections[0].code == "J1");
    REQUIRE(network->intersections[0].phases.size() == 2);
    REQUIRE(network->intersections[0].phases[0].movements ==
            std::vector<std::string>{"N_TO_S", "S_TO_N"});
    REQUIRE(network->intersections[0].phases[0].default_green_s == 15);
    REQUIRE(network->intersections[1].phases[0].default_green_s == 12);
    REQUIRE_FALSE(repo.load_network(404).has_value());
}

// ===========================================================================
// Run repository
// ===========================================================================

TEST_CASE("persistence: run repository stores runs, vehicles, events and snapshots",
          "[persistence]") {
    SeededDatabase fixture;
    SqliteRunRepository repo(fixture.db);

    StoredRun run = sample_run("run-persist-1");
    repo.create_run(run);

    auto loaded = repo.get_run(run.id);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->scenario_id == 1);
    REQUIRE(loaded->name == "Persistence sample");
    REQUIRE(loaded->strategy == SignalStrategy::Adaptive);
    REQUIRE(loaded->status == SimulationStatus::Created);
    REQUIRE(loaded->tick_ms == 500);
    REQUIRE(loaded->config_json == run.config_json);
    REQUIRE(loaded->scenario_name == "Four-Way Demo Network");
    REQUIRE_FALSE(repo.get_run("run-missing").has_value());

    // Duplicate primary key is rejected.
    REQUIRE_THROWS_AS(repo.create_run(run), SqliteError);

    run.status = SimulationStatus::Running;
    run.total_vehicles = 3;
    run.started_at_utc = "2026-01-02T03:04:06Z";
    repo.update_run(run);
    loaded = repo.get_run(run.id);
    REQUIRE(loaded->status == SimulationStatus::Running);
    REQUIRE(loaded->total_vehicles == 3);
    REQUIRE(loaded->started_at_utc == "2026-01-02T03:04:06Z");

    const std::vector<StoredRun> listed = repo.list_runs(10);
    REQUIRE(listed.size() == 1);
    REQUIRE(listed[0].id == run.id);
    REQUIRE(repo.list_runs(0).empty());

    // Vehicles are upserted by (run_id, vehicle_code).
    Vehicle car;
    car.code = "CAR-0001";
    car.type = VehicleType::Car;
    car.priority_score = 10;
    car.route_road_ids = {1, 2};
    car.route_index = 0;
    car.current_road_id = 1;
    car.current_intersection_id = 0;
    car.status = VehicleStatus::Approaching;
    car.spawned_at_ms = 500;
    car.position_pct = 25.0;
    repo.upsert_vehicle(run.id, car, 1, 3, R"({"roads":[1,2,3]})");

    car.current_road_id = 0;
    car.current_intersection_id = 2;
    car.status = VehicleStatus::Waiting;
    car.position_pct = 50.0;
    car.cumulative_wait_ms = 1500;
    repo.upsert_vehicle(run.id, car, 1, 3, R"({"roads":[1,2,3]})");

    Vehicle ambulance = car;
    ambulance.code = "AMB-0001";
    ambulance.type = VehicleType::Ambulance;
    ambulance.priority_score = 100;
    ambulance.status = VehicleStatus::Completed;
    ambulance.spawned_at_ms = 0;
    ambulance.completed_at_ms = 9000;
    ambulance.current_road_id = 0;
    ambulance.current_intersection_id = 0;
    repo.upsert_vehicle(run.id, ambulance, 1, 3, R"({"roads":[1,2]})");

    REQUIRE(scalar_int(fixture.db,
                       "SELECT COUNT(*) FROM simulated_vehicles WHERE run_id = 'run-persist-1'") == 2);
    {
        Statement statement(
            fixture.db,
            "SELECT current_road_id, current_intersection_id, status, position_pct, "
            "cumulative_wait_ms FROM simulated_vehicles WHERE run_id = ? AND vehicle_code = ?");
        statement.bind(1, run.id).bind(2, std::string("CAR-0001"));
        REQUIRE(statement.step());
        REQUIRE(statement.is_null(0));
        REQUIRE(statement.column_int(1) == 2);
        REQUIRE(statement.column_text(2) == "WAITING");
        REQUIRE(statement.column_double(3) == Approx(50.0));
        REQUIRE(statement.column_int64(4) == 1500);
    }

    // Events: summary is preserved through the reserved `_summary` key and
    // stripped again on read; signal decisions are mirrored to signal_events.
    SimulationEvent arrival;
    arrival.event_id = 1;
    arrival.sim_time_ms = 500;
    arrival.type = EventType::VehicleSpawned;
    arrival.summary = "CAR-0001 entered at J1";
    arrival.details_json = R"({"vehicle_code":"CAR-0001","intersection_id":1,"route_code":"R1"})";

    SimulationEvent signal;
    signal.event_id = 2;
    signal.sim_time_ms = 5000;
    signal.type = EventType::SignalStateChanged;
    signal.summary = "J1 North-South GREEN -> YELLOW";
    signal.details_json =
        R"({"intersection_id":1,"active_phase_id":1,"previous_state":"GREEN","current_state":"YELLOW","reason_code":"GREEN_EXPIRED","green_elapsed_ms":15000})";

    SimulationEvent selected;
    selected.event_id = 3;
    selected.sim_time_ms = 6500;
    selected.type = EventType::SignalPhaseSelected;
    selected.summary = "J1 selected East-West";
    selected.details_json =
        R"({"intersection_id":1,"selected_phase_id":2,"green_ms":12000,"reason_code":"ADAPTIVE_SELECTED"})";

    repo.insert_events(run.id, {arrival, signal, selected});

    REQUIRE(scalar_int(fixture.db, "SELECT COUNT(*) FROM vehicle_events") == 3);
    REQUIRE(scalar_int(fixture.db, "SELECT COUNT(*) FROM signal_events") == 2);
    {
        Statement statement(
            fixture.db,
            "SELECT intersection_id, current_phase_id, current_state, reason_code, duration_ms, "
            "details_json FROM signal_events ORDER BY rowid");
        REQUIRE(statement.step());
        REQUIRE(statement.column_int(0) == 1);
        REQUIRE(statement.column_int(1) == 1);
        REQUIRE(statement.column_text(2) == "YELLOW");
        REQUIRE(statement.column_text(3) == "GREEN_EXPIRED");
        REQUIRE(statement.column_int64(4) == 15000);
        const json stored_signal_details = json::parse(statement.column_text(5));
        REQUIRE(stored_signal_details.contains("_summary"));
        REQUIRE(statement.step());
        REQUIRE(statement.column_int(1) == 2);
        REQUIRE(statement.column_text(2) == "GREEN");
        REQUIRE(statement.column_text(3) == "ADAPTIVE_SELECTED");
        REQUIRE(statement.column_int64(4) == 12000);
        REQUIRE_FALSE(statement.step());
    }

    const std::vector<StoredEvent> page1 = repo.list_events_after(run.id, 0, 2);
    REQUIRE(page1.size() == 2);
    REQUIRE(page1[0].event_id == 1);
    REQUIRE(page1[0].event_type == "VEHICLE_SPAWNED");
    REQUIRE(page1[0].summary == "CAR-0001 entered at J1");
    REQUIRE(json::parse(page1[0].details_json) == json::parse(arrival.details_json));
    REQUIRE_FALSE(json::parse(page1[0].details_json).contains("_summary"));
    REQUIRE(page1[1].event_id == 2);
    REQUIRE(page1[1].summary == "J1 North-South GREEN -> YELLOW");

    const std::vector<StoredEvent> page2 = repo.list_events_after(run.id, 2, 10);
    REQUIRE(page2.size() == 1);
    REQUIRE(page2[0].event_id == 3);
    REQUIRE(page2[0].summary == "J1 selected East-West");
    REQUIRE(json::parse(page2[0].details_json).value("reason_code", "") == "ADAPTIVE_SELECTED");

    // Events for a different run never leak in.
    REQUIRE(repo.list_events_after("run-other", 0, 10).empty());

    // Snapshots: upsert per (run, intersection, time) and read back ordered.
    IntersectionSample sample;
    sample.intersection_id = 1;
    sample.sim_time_ms = 1000;
    sample.vehicle_count = 3;
    sample.queued_count = 2;
    sample.average_wait_ms = 400.0;
    sample.max_wait_ms = 900;
    sample.max_queue_length = 2;
    sample.throughput_count = 1;
    sample.average_speed_kmh = 22.5;
    sample.congestion_score = 12.5;
    IntersectionSample second = sample;
    second.intersection_id = 2;
    second.queued_count = 4;
    second.max_queue_length = 5;
    second.congestion_score = 30.0;
    repo.insert_snapshots(run.id, {sample, second});

    sample.queued_count = 9;  // same key -> replaced, not duplicated
    repo.insert_snapshots(run.id, {sample});
    REQUIRE(scalar_int(fixture.db, "SELECT COUNT(*) FROM traffic_snapshots") == 2);

    const std::vector<StoredSnapshotPoint> points = repo.list_snapshot_points(run.id);
    REQUIRE(points.size() == 1);
    REQUIRE(points[0].sim_time_ms == 1000);
    REQUIRE(points[0].queued_count == 13);
    REQUIRE(points[0].max_queue_length == 5);
    REQUIRE(points[0].average_wait_ms == Approx(400.0));
    REQUIRE(points[0].congestion_score == Approx(21.25));

    const std::vector<StoredIntersectionMetric> latest =
        repo.list_latest_intersection_metrics(run.id);
    REQUIRE(latest.size() == 2);
    REQUIRE(latest[0].intersection_id == 1);
    REQUIRE(latest[0].queued_count == 9);
    REQUIRE(latest[1].intersection_id == 2);
    REQUIRE(latest[1].throughput_count == 1);

    IntersectionSample later = sample;
    later.sim_time_ms = 2000;
    later.queued_count = 1;
    later.congestion_score = 5.0;
    repo.insert_snapshots(run.id, {later});
    const std::vector<StoredIntersectionMetric> latest2 =
        repo.list_latest_intersection_metrics(run.id);
    REQUIRE(latest2.size() == 1);
    REQUIRE(latest2[0].intersection_id == 1);
    REQUIRE(latest2[0].queued_count == 1);
    REQUIRE(repo.list_intersection_series(run.id).size() == 3);
}

// ===========================================================================
// ADS execution repository
// ===========================================================================

TEST_CASE("persistence: ADS executions are stored and listed newest first", "[persistence]") {
    SeededDatabase fixture;
    SqliteAdsRepository repo(fixture.db);

    StoredAlgorithmExecution first;
    first.id = "ads-first";
    first.module_number = 1;
    first.algorithm_name = "MAX_SUM_FIXED_WINDOW";
    first.operation_name = "RUN";
    first.input_json = R"({"values":[1,2,3],"window_size":2})";
    first.output_json = R"({"max_sum":5})";
    first.trace_json = R"([{"sequence":1,"action":"INITIALIZE"}])";
    first.time_complexity = "O(n)";
    first.space_complexity = "O(1)";
    first.elapsed_us = 42;
    first.created_at_utc = "2026-01-01T00:00:00Z";

    StoredAlgorithmExecution second = first;
    second.id = "ads-second";
    second.module_number = 5;
    second.algorithm_name = "NEXT_GREATER_ELEMENT";
    second.created_at_utc = "2026-01-02T00:00:00Z";
    second.elapsed_us = 17;

    repo.insert_execution(first);
    repo.insert_execution(second);
    // Duplicate ids are rejected by the primary key.
    REQUIRE_THROWS_AS(repo.insert_execution(first), SqliteError);

    const std::vector<StoredAlgorithmExecution> rows = repo.list_executions(10);
    REQUIRE(rows.size() == 2);
    REQUIRE(rows[0].id == "ads-second");
    REQUIRE(rows[0].algorithm_name == "NEXT_GREATER_ELEMENT");
    REQUIRE(rows[1].id == "ads-first");
    REQUIRE(rows[1].elapsed_us == 42);
    REQUIRE(rows[1].output_json == first.output_json);
    REQUIRE(rows[1].trace_json == first.trace_json);
    REQUIRE(rows[1].time_complexity == "O(n)");

    const std::vector<StoredAlgorithmExecution> limited = repo.list_executions(1);
    REQUIRE(limited.size() == 1);
    REQUIRE(limited[0].id == "ads-second");
}

// ===========================================================================
// Service-level persistence across a simulated server restart
// ===========================================================================

TEST_CASE("persistence: simulation steps survive a service restart", "[persistence]") {
    SeededDatabase fixture;
    SqliteScenarioRepository scenarios(fixture.db);
    SqliteRunRepository runs(fixture.db);
    SqliteAdsRepository ads_repo(fixture.db);

    std::string run_id;
    {
        services::SimulationService simulations(fixture.db, scenarios, runs);
        services::AdService ads(fixture.db, ads_repo);

        const json created = simulations.create_run(sample_run_request());
        run_id = created.at("id").get<std::string>();
        REQUIRE(created.at("status") == "CREATED");

        const json started = simulations.start(run_id);
        REQUIRE(started.at("status") == "RUNNING");

        for (int tick = 0; tick < 24; ++tick) {
            const json stepped = simulations.step(run_id);
            REQUIRE(stepped.at("status") == "RUNNING");
        }
        const json paused = simulations.pause(run_id);
        REQUIRE(paused.at("status") == "PAUSED");

        // An ADS execution in the same database must not disturb the run.
        const json execution = ads.execute(json{{"module_number", 1},
                                                {"algorithm", "MAX_SUM_FIXED_WINDOW"},
                                                {"input", {{"values", {1, 2, 3, 4}}, {"k", 2}}}});
        REQUIRE(execution.at("output").at("max_sum") == 7);
    }

    // The run row, its persisted time, vehicles, events and snapshots exist.
    REQUIRE(scalar_int(fixture.db, "SELECT COUNT(*) FROM simulation_runs") == 1);
    REQUIRE(scalar_int(fixture.db, "SELECT COUNT(*) FROM algorithm_executions") == 1);
    REQUIRE(scalar_int(fixture.db,
                       "SELECT COUNT(*) FROM traffic_snapshots WHERE run_id = '" + run_id + "'") >
            0);
    REQUIRE(scalar_int(fixture.db,
                       "SELECT COUNT(*) FROM simulated_vehicles WHERE run_id = '" + run_id + "'") >
            0);
    const int event_rows =
        scalar_int(fixture.db, "SELECT COUNT(*) FROM vehicle_events WHERE run_id = '" + run_id + "'");
    REQUIRE(event_rows > 0);

    // A brand-new service instance (as after a server restart) reads the run
    // back from SQLite.
    {
        services::SimulationService restarted(fixture.db, scenarios, runs);
        services::AdService ads_restarted(fixture.db, ads_repo);

        const json listed = restarted.list_runs(10);
        REQUIRE(listed.at("items").size() == 1);
        const json& item = listed.at("items").at(0);
        REQUIRE(item.at("id") == run_id);
        // On startup the service marks runs that were still RUNNING/PAUSED
        // when the previous process exited as INTERRUPTED.
        REQUIRE(item.at("status") == "INTERRUPTED");
        REQUIRE(item.at("strategy") == "ADAPTIVE");
        REQUIRE(item.at("scenario_id") == 1);

        const json run = restarted.get_run(run_id);
        REQUIRE(run.at("id") == run_id);
        REQUIRE(run.at("status") == "INTERRUPTED");
        REQUIRE(run.at("sim_time_ms") == 24 * 500);

        // A PAUSED run has no live engine after a restart: its snapshot cannot
        // be resumed, and the API answers 409 RUN_NOT_ACTIVE instead of
        // pretending to have live state. Analytics remain available from SQLite.
        REQUIRE_THROWS_AS(restarted.state(run_id), api::ApiError);
        try {
            restarted.state(run_id);
            FAIL("expected RUN_NOT_ACTIVE");
        } catch (const api::ApiError& error) {
            REQUIRE(error.status == 409);
            REQUIRE(error.code == "RUN_NOT_ACTIVE");
        }

        // Events are served from the database with stable run-local ids.
        const json events = restarted.events(run_id, 0, 500);
        REQUIRE(events.at("items").size() == static_cast<std::size_t>(event_rows));
        REQUIRE(events.at("total") == static_cast<std::size_t>(event_rows));
        long long previous_id = 0;
        for (const json& event : events.at("items")) {
            const long long id = event.at("event_id").get<long long>();
            REQUIRE(id == previous_id + 1);
            previous_id = id;
            REQUIRE_FALSE(event.at("summary").get<std::string>().empty());
            REQUIRE(event.at("details").is_object());
            REQUIRE_FALSE(event.at("details").contains("_summary"));
        }
        const json next_page = restarted.events(run_id, previous_id, 500);
        REQUIRE(next_page.at("items").empty());
        REQUIRE(next_page.at("has_more") == false);

        // Metrics and transitions are rebuilt from snapshots / events.
        const json metrics = restarted.metrics(run_id);
        REQUIRE(metrics.at("run_id") == run_id);
        REQUIRE(metrics.at("series").size() >= 12);
        REQUIRE(metrics.at("current").at("total_vehicles").get<int>() >= 1);
        const json transitions = restarted.transitions(run_id);
        REQUIRE(transitions.is_object());

        // The persisted ADS execution is listed too.
        const json executions = ads_restarted.list_executions(5);
        REQUIRE(executions.at("items").size() == 1);
        REQUIRE(executions.at("items").at(0).at("algorithm") == "MAX_SUM_FIXED_WINDOW");
        REQUIRE(executions.at("items").at(0).at("output").at("max_sum") == 7);
    }
}

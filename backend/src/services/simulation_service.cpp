#include "stms/services/simulation_service.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "stms/api/errors.hpp"
#include "stms/domain/json.hpp"
#include "stms/persistence/repositories.hpp"
#include "stms/simulation/engine.hpp"
#include "stms/simulation/network.hpp"
#include "stms/util/ids.hpp"

namespace stms::services {

using namespace stms::domain;
using nlohmann::json;

namespace {

constexpr int kMaxListLimit = 200;
constexpr long long kMaxSeed = 4294967295LL;

double round1(double value) { return std::round(value * 10.0) / 10.0; }
double round2(double value) { return std::round(value * 100.0) / 100.0; }

std::string trim(std::string text) {
    const auto is_space = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!text.empty() && is_space(static_cast<unsigned char>(text.front()))) text.erase(text.begin());
    while (!text.empty() && is_space(static_cast<unsigned char>(text.back()))) text.pop_back();
    return text;
}

std::string default_run_name(SignalStrategy strategy) {
    switch (strategy) {
        case SignalStrategy::FixedTime: return "Fixed-Time run";
        case SignalStrategy::Adaptive: return "Adaptive run";
        case SignalStrategy::EmergencyPriority: return "Emergency-Priority run";
    }
    return "Simulation run";
}

struct FieldErrors {
    std::vector<std::string> fields;
    std::vector<std::string> messages;

    void add(const std::string& field, const std::string& message) {
        fields.push_back(field);
        messages.push_back(message);
    }
    bool any() const { return !messages.empty(); }

    [[noreturn]] void raise() const {
        json details = {{"field", fields.front()}, {"fields", fields}, {"messages", messages}};
        throw api::ApiError(400, "VALIDATION_ERROR", messages.front(), std::move(details));
    }
};

bool json_integer(const json& value, long long& out) {
    if (!value.is_number_integer()) return false;
    if (value.is_number_unsigned()) {
        const auto unsigned_value = value.get<unsigned long long>();
        if (unsigned_value > static_cast<unsigned long long>(std::numeric_limits<long long>::max())) {
            return false;
        }
        out = static_cast<long long>(unsigned_value);
        return true;
    }
    out = value.get<long long>();
    return true;
}

bool json_finite_number(const json& value, double& out) {
    if (!value.is_number()) return false;
    out = value.get<double>();
    return std::isfinite(out);
}

json parse_json_object(const std::string& text) {
    try {
        json parsed = json::parse(text);
        return parsed.is_object() ? parsed : json::object();
    } catch (...) {
        return json::object();
    }
}

SimulationConfig config_from_stored(const persistence::StoredRun& row) {
    const json stored = parse_json_object(row.config_json);
    SimulationConfig config;
    config.scenario_id = stored.value("scenario_id", row.scenario_id);
    config.name = row.name;
    config.strategy = row.strategy;
    config.random_seed = stored.value("random_seed", static_cast<std::uint64_t>(42));
    config.tick_ms = row.tick_ms;
    config.duration_limit_ms = row.duration_limit_ms;
    config.arrival_rate_per_minute = stored.value("arrival_rate_per_minute", 20.0);
    if (stored.contains("vehicle_mix") && stored["vehicle_mix"].is_object()) {
        const json& mix = stored["vehicle_mix"];
        for (std::size_t i = 0; i < kAllVehicleTypes.size(); ++i) {
            const std::string key(to_string(kAllVehicleTypes[i]));
            if (mix.contains(key) && mix[key].is_number()) {
                config.vehicle_mix[i] = mix[key].get<double>();
            }
        }
    }
    return config;
}

json lifecycle_events_json(const std::vector<SimulationEvent>& events) {
    json out = json::array();
    for (const SimulationEvent& event : events) out.push_back(to_json(event));
    return out;
}

}  // namespace

// ---------------------------------------------------------------------------
// Implementation
// ---------------------------------------------------------------------------
struct SimulationService::Impl {
    struct Session {
        std::string id;
        SimulationConfig config;
        NetworkDefinition network;
        persistence::ScenarioSummary scenario;
        std::unique_ptr<simulation::TrafficSimulationEngine> engine;
        std::string created_at_utc;
        std::string started_at_utc;
        std::string ended_at_utc;
        SimulationStatus db_status = SimulationStatus::Created;
        std::optional<persistence::StoredRun> stored;
        std::size_t persisted_events = 0;
        std::size_t persisted_vehicles = 0;
        std::size_t persisted_samples = 0;
        std::vector<TraceStep> trace_log;
    };

    persistence::Database& db;
    persistence::ScenarioRepository& scenarios;
    persistence::RunRepository& runs;
    std::mutex mutex;
    std::vector<std::unique_ptr<Session>> sessions;
    std::vector<ExplicitArrival> pending_explicit_arrivals;

    Impl(persistence::Database& database, persistence::ScenarioRepository& scenario_repo,
         persistence::RunRepository& run_repo)
        : db(database), scenarios(scenario_repo), runs(run_repo) {
        // Runs that were still RUNNING/PAUSED when the previous server process
        // stopped can no longer advance (engine state is in memory only). Mark
        // them INTERRUPTED so clients see an honest terminal status.
        persistence::Statement interrupt(
            db,
            "UPDATE simulation_runs SET status = 'INTERRUPTED', ended_at_utc = ? "
            "WHERE status IN ('RUNNING', 'PAUSED')");
        interrupt.bind(1, persistence::utc_now());
        interrupt.execute();
    }

    // ------------------------------------------------------------- helpers
    std::string run_status_name(const Session& session) const {
        return session.engine ? std::string(to_string(session.engine->status()))
                              : std::string(to_string(session.db_status));
    }

    std::int64_t sim_time_of(const Session& session) const {
        if (session.engine) return session.engine->sim_time_ms();
        if (!session.stored.has_value()) return 0;
        persistence::Statement statement(
            db, "SELECT COALESCE(MAX(sim_time_ms), 0) FROM traffic_snapshots WHERE run_id = ?");
        statement.bind(1, session.id);
        if (statement.step()) return statement.column_int64(0);
        return 0;
    }

    persistence::StoredRun to_stored(const Session& session, SimulationStatus status) const {
        persistence::StoredRun row;
        row.id = session.id;
        row.scenario_id = session.config.scenario_id;
        row.scenario_name = session.scenario.name;
        row.name = session.config.name;
        row.strategy = session.config.strategy;
        row.status = status;
        row.random_seed = static_cast<long long>(session.config.random_seed);
        row.tick_ms = session.config.tick_ms;
        row.duration_limit_ms = session.config.duration_limit_ms;
        row.config_json = to_json(session.config).dump();
        row.created_at_utc = session.created_at_utc;
        row.started_at_utc = session.started_at_utc;
        row.ended_at_utc = session.ended_at_utc;
        if (session.engine) {
            const SimulationMetrics metrics = session.engine->metrics();
            row.total_vehicles = metrics.total_vehicles;
            row.completed_vehicles = metrics.completed_vehicles;
        } else if (session.stored.has_value()) {
            row.total_vehicles = session.stored->total_vehicles;
            row.completed_vehicles = session.stored->completed_vehicles;
        }
        return row;
    }

    void persist_run(const Session& session) {
        if (!session.engine) return;
        runs.update_run(to_stored(session, session.engine->status()));
    }

    NetworkDefinition load_network_for(int scenario_id) {
        auto network = scenarios.load_network(scenario_id);
        if (!network) {
            throw api::not_found("SCENARIO_NOT_FOUND",
                                 "Scenario " + std::to_string(scenario_id) + " was not found",
                                 {{"scenario_id", scenario_id}});
        }
        simulation::derive_phase_approaches(*network);
        simulation::build_default_routes(*network);
        const std::vector<std::string> errors = simulation::validate_network(*network);
        if (!errors.empty()) {
            throw api::conflict("SCENARIO_NOT_SIMULATABLE",
                                "Scenario network failed validation: " + errors.front(),
                                {{"scenario_id", scenario_id}, {"errors", errors}});
        }
        return *network;
    }

    // Metrics for a run that is not loaded in memory, derived from persisted
    // snapshots and run totals.
    SimulationMetrics metrics_from_db(const persistence::StoredRun& run) const {
        SimulationMetrics metrics;
        metrics.total_vehicles = run.total_vehicles;
        metrics.completed_vehicles = run.completed_vehicles;

        std::int64_t latest_ms = 0;
        {
            persistence::Statement statement(
                db, "SELECT COALESCE(MAX(sim_time_ms), 0) FROM traffic_snapshots WHERE run_id = ?");
            statement.bind(1, run.id);
            if (statement.step()) latest_ms = statement.column_int64(0);
        }
        if (latest_ms > 0) {
            persistence::Statement statement(
                db,
                "SELECT COALESCE(SUM(vehicle_count), 0), COALESCE(SUM(queued_count), 0), "
                "COALESCE(AVG(average_wait_ms), 0), COALESCE(MAX(max_queue_length), 0), "
                "COALESCE(AVG(congestion_score), 0) FROM traffic_snapshots "
                "WHERE run_id = ? AND sim_time_ms = ?");
            statement.bind(1, run.id).bind(2, latest_ms);
            if (statement.step()) {
                metrics.active_vehicles = statement.column_int(0);
                metrics.queued_vehicles = statement.column_int(1);
                metrics.average_wait_ms = statement.column_double(2);
                metrics.max_queue_length = statement.column_int(3);
                metrics.congestion_score = statement.column_double(4);
            }
            metrics.throughput_per_minute =
                static_cast<double>(metrics.completed_vehicles) /
                (static_cast<double>(latest_ms) / 60000.0);
        }
        {
            persistence::Statement statement(
                db,
                "SELECT COALESCE(AVG(total_travel_ms), 0) FROM simulated_vehicles "
                "WHERE run_id = ? AND status = 'COMPLETED'");
            statement.bind(1, run.id);
            if (statement.step()) metrics.average_travel_time_ms = statement.column_double(0);
        }
        return metrics;
    }

    json run_metadata_from_stored(const persistence::StoredRun& row, std::int64_t sim_time_ms,
                                  const SimulationMetrics& metrics) const {
        const SimulationConfig config = config_from_stored(row);
        return json{
            {"id", row.id},
            {"scenario_id", row.scenario_id},
            {"scenario_name", row.scenario_name},
            {"name", row.name},
            {"strategy", std::string(to_string(row.strategy))},
            {"status", std::string(to_string(row.status))},
            {"random_seed", row.random_seed},
            {"tick_ms", row.tick_ms},
            {"duration_limit_ms", row.duration_limit_ms},
            {"arrival_rate_per_minute", config.arrival_rate_per_minute},
            {"vehicle_mix", to_json(config)["vehicle_mix"]},
            {"created_at_utc", row.created_at_utc},
            {"started_at_utc", row.started_at_utc},
            {"ended_at_utc", row.ended_at_utc},
            {"sim_time_ms", sim_time_ms},
            {"metrics", to_json(metrics)},
        };
    }

    json run_metadata(const Session& session) {
        SimulationStatus status = session.db_status;
        std::int64_t sim_time = 0;
        SimulationMetrics metrics;
        if (session.engine) {
            status = session.engine->status();
            sim_time = session.engine->sim_time_ms();
            metrics = session.engine->metrics();
        } else if (session.stored.has_value()) {
            status = session.stored->status;
            sim_time = sim_time_of(session);
            metrics = metrics_from_db(*session.stored);
        }
        persistence::StoredRun row = to_stored(session, status);
        row.scenario_name = session.scenario.name;
        row.created_at_utc = session.created_at_utc;
        return run_metadata_from_stored(row, sim_time, metrics);
    }

    json lifecycle_payload(Session& session, const std::vector<SimulationEvent>& new_events) {
        json out = run_metadata(session);
        if (session.engine) out["state"] = to_json(session.engine->snapshot());
        out["new_events"] = lifecycle_events_json(new_events);
        return out;
    }

    Session* find_session(const std::string& run_id) {
        for (const auto& session : sessions) {
            if (session->id == run_id) return session.get();
        }
        return nullptr;
    }

    Session& ensure_session(const std::string& run_id) {
        if (Session* existing = find_session(run_id)) return *existing;
        auto stored = runs.get_run(run_id);
        if (!stored) {
            throw api::not_found("RUN_NOT_FOUND",
                                 "Simulation run '" + run_id + "' was not found",
                                 {{"run_id", run_id}});
        }
        auto session = std::make_unique<Session>();
        session->id = stored->id;
        session->config = config_from_stored(*stored);
        session->created_at_utc = stored->created_at_utc;
        session->started_at_utc = stored->started_at_utc;
        session->ended_at_utc = stored->ended_at_utc;
        session->db_status = stored->status;
        session->stored = *stored;
        if (auto summary = scenarios.get_scenario(stored->scenario_id)) {
            session->scenario = *summary;
        }
        // A CREATED run has never stepped, so its engine can be rebuilt from
        // the persisted configuration without replaying any events.
        if (stored->status == SimulationStatus::Created) {
            session->network = load_network_for(stored->scenario_id);
            auto engine =
                std::make_unique<simulation::TrafficSimulationEngine>(session->config, session->network);
            engine->set_run_id(session->id);
            session->engine = std::move(engine);
        }
        sessions.push_back(std::move(session));
        return *sessions.back();
    }

    // --------------------------------------------------------------- writes
    void persist_step(Session& session, const simulation::TrafficSimulationEngine& engine) {
        const std::vector<Vehicle> all_vehicles = engine.vehicles();
        {
            persistence::Transaction transaction(db);
            for (std::size_t i = session.persisted_vehicles; i < all_vehicles.size(); ++i) {
                const Vehicle& vehicle = all_vehicles[i];
                if (vehicle.route_road_ids.empty()) continue;
                const Road* first = simulation::find_road(session.network, vehicle.route_road_ids.front());
                const Road* last = simulation::find_road(session.network, vehicle.route_road_ids.back());
                json route = {{"road_ids", vehicle.route_road_ids}, {"roads", json::array()}};
                for (int road_id : vehicle.route_road_ids) {
                    if (const Road* road = simulation::find_road(session.network, road_id)) {
                        route["roads"].push_back(road->code);
                    }
                }
                runs.upsert_vehicle(session.id, vehicle,
                                    first != nullptr ? first->from_intersection_id : 0,
                                    last != nullptr ? last->to_intersection_id : 0, route.dump());
            }
            session.persisted_vehicles = all_vehicles.size();

            const std::vector<SimulationEvent>& all_events = engine.events();
            if (all_events.size() > session.persisted_events) {
                std::vector<SimulationEvent> fresh(
                    all_events.begin() + static_cast<std::ptrdiff_t>(session.persisted_events),
                    all_events.end());
                runs.insert_events(session.id, fresh);
                session.persisted_events = all_events.size();
            }

            const std::vector<IntersectionSample> all_samples = engine.intersection_samples();
            if (all_samples.size() > session.persisted_samples) {
                std::vector<IntersectionSample> fresh(
                    all_samples.begin() + static_cast<std::ptrdiff_t>(session.persisted_samples),
                    all_samples.end());
                runs.insert_snapshots(session.id, fresh);
                session.persisted_samples = all_samples.size();
            }
            transaction.commit();
        }
    }

    void require_engine(Session& session) const {
        if (session.engine) return;
        throw api::conflict("RUN_NOT_ACTIVE",
                            "Run '" + session.id + "' is " + std::string(to_string(session.db_status)) +
                                " and its live engine state is no longer in memory; analytics, events "
                                "and metrics remain available",
                            {{"run_id", session.id},
                             {"status", std::string(to_string(session.db_status))}});
    }

    // -------------------------------------------------------------- create
    json create_run(const json& request) {
        if (!request.is_object()) {
            throw api::bad_request("VALIDATION_ERROR", "Request body must be a JSON object",
                                   {{"field", "body"}});
        }
        FieldErrors errors;
        static const std::array<const char*, 8> kAllowedFields = {
            "scenario_id", "name",           "strategy",     "random_seed",
            "tick_ms",     "duration_limit_ms", "arrival_rate_per_minute", "vehicle_mix"};
        for (auto it = request.begin(); it != request.end(); ++it) {
            const bool allowed =
                std::any_of(kAllowedFields.begin(), kAllowedFields.end(),
                            [&it](const char* field) { return it.key() == field; });
            if (!allowed) errors.add(it.key(), "Unknown field '" + it.key() + "'");
        }

        int scenario_id = 0;
        if (!request.contains("scenario_id")) {
            errors.add("scenario_id", "scenario_id is required");
        } else {
            long long value = 0;
            if (!json_integer(request["scenario_id"], value) || value <= 0 || value > 1000000) {
                errors.add("scenario_id", "scenario_id must be a positive integer");
            } else {
                scenario_id = static_cast<int>(value);
            }
        }

        std::string name;
        if (request.contains("name")) {
            if (!request["name"].is_string()) {
                errors.add("name", "name must be a string");
            } else {
                name = trim(request["name"].get<std::string>());
                if (name.empty() || name.size() > 120) {
                    errors.add("name", "name must be between 1 and 120 characters");
                }
            }
        }

        SignalStrategy strategy = SignalStrategy::FixedTime;
        if (request.contains("strategy")) {
            if (!request["strategy"].is_string()) {
                errors.add("strategy", "strategy must be a string");
            } else {
                const auto parsed = signal_strategy_from(request["strategy"].get<std::string>());
                if (!parsed.has_value()) {
                    errors.add("strategy",
                               "strategy must be one of FIXED_TIME, ADAPTIVE, EMERGENCY_PRIORITY");
                } else {
                    strategy = *parsed;
                }
            }
        }

        long long random_seed = 42;
        if (request.contains("random_seed")) {
            if (!json_integer(request["random_seed"], random_seed) || random_seed < 0 ||
                random_seed > kMaxSeed) {
                errors.add("random_seed",
                           "random_seed must be an integer between 0 and 4294967295");
            }
        }

        long long tick_ms = 500;
        if (request.contains("tick_ms")) {
            if (!json_integer(request["tick_ms"], tick_ms) || tick_ms < 100 || tick_ms > 2000 ||
                tick_ms % 50 != 0) {
                errors.add("tick_ms", "tick_ms must be a multiple of 50 between 100 and 2000");
            }
        }

        long long duration_limit_ms = 180000;
        if (request.contains("duration_limit_ms")) {
            if (!json_integer(request["duration_limit_ms"], duration_limit_ms) ||
                duration_limit_ms < 1000 || duration_limit_ms > 1800000) {
                errors.add("duration_limit_ms",
                           "duration_limit_ms must be an integer between 1000 and 1800000");
            }
        }

        double arrival_rate = 20.0;
        if (request.contains("arrival_rate_per_minute")) {
            if (!json_finite_number(request["arrival_rate_per_minute"], arrival_rate) ||
                arrival_rate < 0.0 || arrival_rate > 600.0) {
                errors.add("arrival_rate_per_minute",
                           "arrival_rate_per_minute must be a number between 0 and 600");
            }
        }

        std::array<double, 6> vehicle_mix = SimulationConfig{}.vehicle_mix;
        if (request.contains("vehicle_mix")) {
            const json& mix = request["vehicle_mix"];
            if (!mix.is_object()) {
                errors.add("vehicle_mix",
                           "vehicle_mix must be an object mapping vehicle types to probabilities");
            } else {
                vehicle_mix.fill(0.0);
                double sum = 0.0;
                bool mix_valid = true;
                const std::size_t before = errors.messages.size();
                for (auto it = mix.begin(); it != mix.end(); ++it) {
                    const auto type = vehicle_type_from(it.key());
                    if (!type.has_value()) {
                        errors.add("vehicle_mix." + it.key(),
                                   "Unknown vehicle type '" + it.key() + "'");
                        mix_valid = false;
                        continue;
                    }
                    double probability = 0.0;
                    if (!json_finite_number(it.value(), probability) || probability < 0.0 ||
                        probability > 1.0) {
                        errors.add("vehicle_mix." + it.key(),
                                   "Probability for " + it.key() + " must be between 0 and 1");
                        mix_valid = false;
                        continue;
                    }
                    vehicle_mix[static_cast<std::size_t>(*type)] = probability;
                    sum += probability;
                }
                if (mix_valid && errors.messages.size() == before && std::abs(sum - 1.0) > 0.01) {
                    char buffer[64];
                    std::snprintf(buffer, sizeof(buffer), "%.3f", sum);
                    errors.add("vehicle_mix",
                               "Vehicle mix probabilities must sum to 1.0 (got " + std::string(buffer) +
                                   ")");
                }
            }
        }

        // Resolve the scenario before raising field errors so an unknown
        // scenario id consistently returns 404.
        if (scenario_id > 0) {
            if (!scenarios.get_scenario(scenario_id).has_value()) {
                throw api::not_found("SCENARIO_NOT_FOUND",
                                     "Scenario " + std::to_string(scenario_id) + " was not found",
                                     {{"scenario_id", scenario_id}});
            }
        }
        if (errors.any()) errors.raise();

        const persistence::ScenarioSummary scenario = *scenarios.get_scenario(scenario_id);
        const NetworkDefinition network = load_network_for(scenario_id);

        SimulationConfig config;
        config.scenario_id = scenario_id;
        config.strategy = strategy;
        config.random_seed = static_cast<std::uint64_t>(random_seed);
        config.tick_ms = static_cast<int>(tick_ms);
        config.duration_limit_ms = duration_limit_ms;
        config.arrival_rate_per_minute = arrival_rate;
        config.vehicle_mix = vehicle_mix;
        config.name = name.empty() ? default_run_name(strategy) : name;
        config.explicit_arrivals = std::move(pending_explicit_arrivals);
        pending_explicit_arrivals.clear();

        auto engine = std::make_unique<simulation::TrafficSimulationEngine>(config, network);
        auto session = std::make_unique<Session>();
        session->id = util::generate_id("run-");
        engine->set_run_id(session->id);
        session->config = config;
        session->network = network;
        session->scenario = scenario;
        session->engine = std::move(engine);
        session->created_at_utc = persistence::utc_now();

        const persistence::StoredRun row = to_stored(*session, SimulationStatus::Created);
        runs.create_run(row);
        session->stored = row;

        Session& stored_session = *session;
        sessions.push_back(std::move(session));
        return lifecycle_payload(stored_session, {});
    }
};

// ---------------------------------------------------------------------------
// Public facade
// ---------------------------------------------------------------------------
SimulationService::SimulationService(persistence::Database& db,
                                     persistence::ScenarioRepository& scenarios,
                                     persistence::RunRepository& runs)
    : impl_(std::make_unique<Impl>(db, scenarios, runs)) {}

SimulationService::~SimulationService() = default;

void SimulationService::set_next_explicit_arrivals(std::vector<ExplicitArrival> arrivals) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->pending_explicit_arrivals = std::move(arrivals);
}

json SimulationService::list_scenarios() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    json items = json::array();
    for (const persistence::ScenarioSummary& summary : impl_->scenarios.list_scenarios()) {
        items.push_back({
            {"id", summary.id},
            {"name", summary.name},
            {"description", summary.description},
            {"is_default", summary.is_default},
            {"intersection_count", summary.intersection_count},
            {"road_count", summary.road_count},
            {"phase_count", summary.phase_count},
        });
    }
    return json{{"items", std::move(items)}};
}

json SimulationService::get_scenario(int scenario_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const auto summary = impl_->scenarios.get_scenario(scenario_id);
    if (!summary.has_value()) {
        throw api::not_found("SCENARIO_NOT_FOUND",
                             "Scenario " + std::to_string(scenario_id) + " was not found",
                             {{"scenario_id", scenario_id}});
    }
    const NetworkDefinition network = impl_->load_network_for(scenario_id);
    return json{
        {"id", summary->id},
        {"name", summary->name},
        {"description", summary->description},
        {"is_default", summary->is_default},
        {"intersection_count", summary->intersection_count},
        {"road_count", summary->road_count},
        {"phase_count", summary->phase_count},
        {"network", to_json(network)},
    };
}

json SimulationService::get_scenario_network(int scenario_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return to_json(impl_->load_network_for(scenario_id));
}

json SimulationService::create_run(const json& request) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->create_run(request);
}

json SimulationService::list_runs(int limit) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (limit <= 0) {
        throw api::validation_error("limit must be a positive integer", "limit");
    }
    limit = std::min(limit, kMaxListLimit);
    json items = json::array();
    for (const persistence::StoredRun& row : impl_->runs.list_runs(limit)) {
        if (auto* session = impl_->find_session(row.id)) {
            items.push_back(impl_->run_metadata(*session));
            continue;
        }
        std::int64_t sim_time_ms = 0;
        {
            persistence::Statement statement(
                impl_->db, "SELECT COALESCE(MAX(sim_time_ms), 0) FROM traffic_snapshots WHERE run_id = ?");
            statement.bind(1, row.id);
            if (statement.step()) sim_time_ms = statement.column_int64(0);
        }
        items.push_back(impl_->run_metadata_from_stored(row, sim_time_ms,
                                                        impl_->metrics_from_db(row)));
    }
    return json{{"items", std::move(items)}, {"limit", limit}};
}

json SimulationService::get_run(const std::string& run_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& session = impl_->ensure_session(run_id);
    json out = impl_->lifecycle_payload(session, {});
    if (!session.engine) out.erase("state");
    return out;
}

json SimulationService::start(const std::string& run_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& session = impl_->ensure_session(run_id);
    impl_->require_engine(session);
    const SimulationStatus before = session.engine->status();
    if (!session.engine->start()) {
        throw api::conflict("INVALID_STATE",
                            "Cannot start a run in status " + std::string(to_string(before)) +
                                "; only CREATED runs can be started",
                            {{"run_id", run_id}, {"status", std::string(to_string(before))}});
    }
    if (session.started_at_utc.empty()) session.started_at_utc = persistence::utc_now();
    impl_->persist_run(session);
    return impl_->lifecycle_payload(session, {});
}

json SimulationService::pause(const std::string& run_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& session = impl_->ensure_session(run_id);
    impl_->require_engine(session);
    const SimulationStatus before = session.engine->status();
    if (!session.engine->pause()) {
        throw api::conflict("INVALID_STATE",
                            "Cannot pause a run in status " + std::string(to_string(before)) +
                                "; only RUNNING runs can be paused",
                            {{"run_id", run_id}, {"status", std::string(to_string(before))}});
    }
    impl_->persist_run(session);
    return impl_->lifecycle_payload(session, {});
}

json SimulationService::resume(const std::string& run_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& session = impl_->ensure_session(run_id);
    impl_->require_engine(session);
    const SimulationStatus before = session.engine->status();
    if (!session.engine->resume()) {
        throw api::conflict("INVALID_STATE",
                            "Cannot resume a run in status " + std::string(to_string(before)) +
                                "; only PAUSED runs can be resumed",
                            {{"run_id", run_id}, {"status", std::string(to_string(before))}});
    }
    impl_->persist_run(session);
    return impl_->lifecycle_payload(session, {});
}

json SimulationService::step(const std::string& run_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& session = impl_->ensure_session(run_id);
    impl_->require_engine(session);
    const SimulationStatus before = session.engine->status();
    if (before != SimulationStatus::Created && before != SimulationStatus::Running &&
        before != SimulationStatus::Paused) {
        throw api::conflict("INVALID_STATE",
                            "Cannot step a run in status " + std::string(to_string(before)) +
                                "; stepping is only allowed while CREATED, RUNNING or PAUSED",
                            {{"run_id", run_id}, {"status", std::string(to_string(before))}});
    }
    if (before == SimulationStatus::Created && session.started_at_utc.empty()) {
        session.started_at_utc = persistence::utc_now();
    }

    domain::StepResult result = session.engine->step();
    session.trace_log.insert(session.trace_log.end(), result.trace.begin(), result.trace.end());

    if (session.engine->status() == SimulationStatus::Completed && session.ended_at_utc.empty()) {
        session.ended_at_utc = persistence::utc_now();
    }
    impl_->persist_step(session, *session.engine);
    impl_->persist_run(session);

    json out = impl_->run_metadata(session);
    out["state"] = to_json(result.state);
    out["new_events"] = lifecycle_events_json(result.new_events);
    json trace = json::array();
    for (const TraceStep& step : result.trace) trace.push_back(to_json(step));
    out["trace"] = std::move(trace);
    return out;
}

json SimulationService::stop(const std::string& run_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& session = impl_->ensure_session(run_id);
    impl_->require_engine(session);
    const SimulationStatus before = session.engine->status();
    if (!session.engine->stop()) {
        throw api::conflict("INVALID_STATE",
                            "Cannot stop a run in status " + std::string(to_string(before)) +
                                "; the run has already ended",
                            {{"run_id", run_id}, {"status", std::string(to_string(before))}});
    }
    if (session.ended_at_utc.empty()) session.ended_at_utc = persistence::utc_now();
    impl_->persist_run(session);
    return impl_->lifecycle_payload(session, {});
}

json SimulationService::state(const std::string& run_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& session = impl_->ensure_session(run_id);
    impl_->require_engine(session);
    return to_json(session.engine->snapshot());
}

json SimulationService::events(const std::string& run_id, long long after_id, int limit) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (after_id < 0) throw api::validation_error("after_id must be zero or greater", "after_id");
    if (limit <= 0 || limit > 500) {
        throw api::validation_error("limit must be an integer between 1 and 500", "limit");
    }
    auto& session = impl_->ensure_session(run_id);
    json items = json::array();
    long long next_after_id = after_id;
    std::size_t total = 0;

    if (session.engine) {
        long long cursor = after_id;
        const std::vector<SimulationEvent> page =
            session.engine->events_after(after_id, static_cast<std::size_t>(limit), &cursor);
        for (const SimulationEvent& event : page) items.push_back(to_json(event));
        next_after_id = cursor;
        total = session.engine->events().size();
    } else {
        const std::vector<persistence::StoredEvent> page =
            impl_->runs.list_events_after(run_id, after_id, limit);
        long long cursor = after_id;
        for (const persistence::StoredEvent& event : page) {
            ++cursor;
            const auto type = event_type_from(event.event_type);
            if (!type.has_value()) continue;
            SimulationEvent converted;
            converted.event_id = cursor;
            converted.sim_time_ms = event.sim_time_ms;
            converted.type = *type;
            converted.summary = event.summary;
            converted.details_json = event.details_json;
            items.push_back(to_json(converted));
        }
        next_after_id = cursor;
        persistence::Statement count(impl_->db,
                                     "SELECT COUNT(*) FROM vehicle_events WHERE run_id = ?");
        count.bind(1, run_id);
        if (count.step()) total = static_cast<std::size_t>(count.column_int64(0));
    }

    const std::size_t returned = items.size();
    return json{
        {"items", std::move(items)},
        {"next_after_id", next_after_id},
        {"returned", returned},
        {"total", total},
        {"has_more", static_cast<std::size_t>(next_after_id) < total},
    };
}

json SimulationService::trace(const std::string& run_id, long long after_sequence, int limit) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (after_sequence < 0) {
        throw api::validation_error("after_sequence must be zero or greater", "after_sequence");
    }
    if (limit <= 0 || limit > 1000) {
        throw api::validation_error("limit must be an integer between 1 and 1000", "limit");
    }
    auto& session = impl_->ensure_session(run_id);
    json items = json::array();
    long long next_sequence = after_sequence;
    const std::size_t total = session.trace_log.size();
    if (session.engine) {
        // Trace sequences are contiguous starting at 1, so after_sequence maps
        // directly onto an index.
        std::size_t index = after_sequence <= 0 ? 0 : static_cast<std::size_t>(after_sequence);
        for (; index < session.trace_log.size() && items.size() < static_cast<std::size_t>(limit);
             ++index) {
            items.push_back(to_json(session.trace_log[index]));
            next_sequence = session.trace_log[index].sequence;
        }
    }
    return json{
        {"items", std::move(items)},
        {"next_sequence", next_sequence},
        {"total", total},
        {"has_more", static_cast<std::size_t>(next_sequence) < total},
    };
}

json SimulationService::metrics(const std::string& run_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& session = impl_->ensure_session(run_id);
    const json base = impl_->run_metadata(session);

    json out = base;
    out["run_id"] = session.id;
    out["definitions"] = metrics_definitions();

    if (session.engine) {
        out["current"] = to_json(session.engine->metrics());
        json series = json::array();
        for (const MetricsSample& sample : session.engine->samples()) {
            series.push_back(to_json(sample));
        }
        out["series"] = std::move(series);

        const std::vector<IntersectionSample> all_samples = session.engine->intersection_samples();
        json intersection_series = json::array();
        json latest_by_intersection = json::object();
        for (const IntersectionSample& sample : all_samples) {
            intersection_series.push_back(to_json(sample));
            latest_by_intersection[std::to_string(sample.intersection_id)] = to_json(sample);
        }
        out["intersection_series"] = std::move(intersection_series);

        json intersections = json::array();
        for (const Intersection& intersection : session.network.intersections) {
            json entry = {
                {"intersection_id", intersection.id},
                {"code", intersection.code},
                {"name", intersection.name},
                {"vehicle_count", 0},
                {"queued_count", 0},
                {"average_wait_ms", 0.0},
                {"max_wait_ms", 0},
                {"max_queue_length", 0},
                {"throughput_count", 0},
                {"average_speed_kmh", 0.0},
                {"congestion_score", 0.0},
            };
            const std::string key = std::to_string(intersection.id);
            if (latest_by_intersection.contains(key)) {
                const json& sample = latest_by_intersection[key];
                for (auto it = sample.begin(); it != sample.end(); ++it) {
                    if (it.key() != "intersection_id" && it.key() != "sim_time_ms") {
                        entry[it.key()] = it.value();
                    }
                }
            }
            intersections.push_back(std::move(entry));
        }
        out["intersections"] = std::move(intersections);
        return out;
    }

    // Persisted run: rebuild analytics from SQLite.
    const SimulationMetrics db_metrics = impl_->metrics_from_db(*session.stored);
    out["current"] = to_json(db_metrics);
    json series = json::array();
    for (const persistence::StoredSnapshotPoint& point :
         impl_->runs.list_snapshot_points(session.id)) {
        series.push_back({
            {"sim_time_ms", point.sim_time_ms},
            {"queued_vehicles", point.queued_count},
            {"max_queue_length", point.max_queue_length},
            {"average_wait_ms", round1(point.average_wait_ms)},
            {"congestion_score", round1(point.congestion_score)},
        });
    }
    out["series"] = std::move(series);
    json intersection_series = json::array();
    for (const IntersectionSample& sample : impl_->runs.list_intersection_series(session.id)) {
        intersection_series.push_back(to_json(sample));
    }
    out["intersection_series"] = std::move(intersection_series);

    NetworkDefinition network;
    if (auto loaded = impl_->scenarios.load_network(session.config.scenario_id)) {
        network = *loaded;
    }
    json intersections = json::array();
    for (const persistence::StoredIntersectionMetric& metric :
         impl_->runs.list_latest_intersection_metrics(session.id)) {
        std::string code;
        std::string name;
        for (const Intersection& intersection : network.intersections) {
            if (intersection.id == metric.intersection_id) {
                code = intersection.code;
                name = intersection.name;
            }
        }
        intersections.push_back({
            {"intersection_id", metric.intersection_id},
            {"code", code},
            {"name", name},
            {"vehicle_count", metric.vehicle_count},
            {"queued_count", metric.queued_count},
            {"average_wait_ms", round1(metric.average_wait_ms)},
            {"max_wait_ms", metric.max_wait_ms},
            {"max_queue_length", metric.max_queue_length},
            {"throughput_count", metric.throughput_count},
            {"average_speed_kmh", round1(metric.average_speed_kmh)},
            {"congestion_score", round1(metric.congestion_score)},
        });
    }
    out["intersections"] = std::move(intersections);
    return out;
}

json SimulationService::transitions(const std::string& run_id) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& session = impl_->ensure_session(run_id);

    std::vector<SimulationEvent> events;
    if (session.engine) {
        for (const SimulationEvent& event : session.engine->events()) {
            if (event.type == EventType::SignalStateChanged) events.push_back(event);
        }
    } else {
        long long cursor = 0;
        while (true) {
            const std::vector<persistence::StoredEvent> page =
                impl_->runs.list_events_after(run_id, cursor, 1000);
            if (page.empty()) break;
            for (const persistence::StoredEvent& stored : page) {
                auto type = event_type_from(stored.event_type);
                if (!type.has_value() || *type != EventType::SignalStateChanged) continue;
                SimulationEvent event;
                event.event_id = ++cursor;
                event.sim_time_ms = stored.sim_time_ms;
                event.type = *type;
                event.summary = stored.summary;
                event.details_json = stored.details_json;
                events.push_back(std::move(event));
            }
            if (page.size() < 1000) break;
        }
    }

    const auto legal_transition = [](const std::string& from, const std::string& to) {
        return (from == "GREEN" && to == "YELLOW") || (from == "YELLOW" && to == "ALL_RED") ||
               (from == "RED" && to == "GREEN") || (from == "ALL_RED" && to == "GREEN");
    };

    json items = json::array();
    int legal_count = 0;
    int illegal_count = 0;
    for (const SimulationEvent& event : events) {
        const json details = parse_json_object(event.details_json);
        const std::string from = details.value("previous_state", std::string("RED"));
        const std::string to = details.value("current_state", std::string("RED"));
        const bool legal = legal_transition(from, to);
        if (legal) {
            ++legal_count;
        } else {
            ++illegal_count;
        }
        items.push_back({
            {"event_id", event.event_id},
            {"sim_time_ms", event.sim_time_ms},
            {"intersection_id", details.value("intersection_id", 0)},
            {"intersection_code", details.value("intersection_code", std::string(""))},
            {"from_state", from},
            {"to_state", to},
            {"phase_name", details.value("active_phase_name", std::string(""))},
            {"reason_code", details.value("reason_code", std::string(""))},
            {"legal", legal},
        });
    }
    return json{
        {"items", std::move(items)},
        {"summary", {{"total", legal_count + illegal_count}, {"legal", legal_count}, {"illegal", illegal_count}}},
    };
}

json SimulationService::compare(const std::vector<std::string>& run_ids) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (run_ids.size() < 2) {
        throw api::validation_error("Select between 2 and 4 runs to compare (ids=a,b)", "ids");
    }
    if (run_ids.size() > 4) {
        throw api::validation_error("At most 4 runs can be compared at once", "ids");
    }
    for (std::size_t i = 0; i < run_ids.size(); ++i) {
        for (std::size_t j = i + 1; j < run_ids.size(); ++j) {
            if (run_ids[i] == run_ids[j]) {
                throw api::validation_error("Each run id may appear only once in ids", "ids");
            }
        }
    }

    json runs_json = json::array();
    for (const std::string& id : run_ids) {
        auto& session = impl_->ensure_session(id);
        runs_json.push_back(impl_->run_metadata(session));
    }

    const std::array<const char*, 7> config_fields = {
        "scenario_id", "strategy",     "random_seed",           "tick_ms",
        "duration_limit_ms", "arrival_rate_per_minute", "vehicle_mix"};
    json differences = json::array();
    for (const char* field : config_fields) {
        const json& first = runs_json.front().at(field);
        for (std::size_t i = 1; i < runs_json.size(); ++i) {
            if (runs_json[i].at(field) != first) {
                differences.push_back(field);
                break;
            }
        }
    }

    bool comparable = true;
    std::vector<std::string> blocking;
    for (const char* field : config_fields) {
        if (std::string(field) == "strategy") continue;  // the point of comparing strategies
        if (std::find(differences.begin(), differences.end(), field) != differences.end()) {
            comparable = false;
            blocking.push_back(field);
        }
    }

    json notes = json::array();
    if (!comparable) {
        std::string joined;
        for (std::size_t i = 0; i < blocking.size(); ++i) {
            if (i > 0) joined += ", ";
            joined += blocking[i];
        }
        notes.push_back("Runs differ in " + joined +
                        "; treat the comparison as indicative rather than a controlled experiment.");
    } else {
        notes.push_back("Same scenario, seed, time step, duration, arrival rate and vehicle mix; only "
                        "the strategy (or run metadata) differs, so metrics are directly comparable.");
    }
    bool any_incomplete = false;
    for (const json& run : runs_json) {
        const std::string status = run.value("status", "");
        if (status != "COMPLETED" && status != "STOPPED") any_incomplete = true;
    }
    if (any_incomplete) {
        notes.push_back("At least one run has not completed or been stopped; metrics cover different "
                        "amounts of simulated time.");
    }

    return json{
        {"runs", std::move(runs_json)},
        {"comparable", comparable},
        {"differences", std::move(differences)},
        {"notes", std::move(notes)},
    };
}

json SimulationService::health() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    try {
        persistence::Statement statement(impl_->db, "SELECT 1");
        if (!statement.step()) throw std::runtime_error("empty health probe result");
    } catch (const std::exception&) {
        throw api::ApiError(503, "DATABASE_UNAVAILABLE", "Database health check failed");
    }
    return json{
        {"status", "ok"},
        {"database", "ok"},
        {"api_version", "v1"},
        {"runs_in_memory", impl_->sessions.size()},
    };
}

}  // namespace stms::services

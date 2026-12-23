#include "stms/persistence/repositories.hpp"

#include <chrono>
#include <ctime>
#include <nlohmann/json.hpp>
#include <utility>

namespace stms::persistence {

using namespace stms::domain;
using nlohmann::json;

std::string utc_now() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &time);
#else
    gmtime_r(&time, &utc);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return buffer;
}

namespace {

void bind_optional_text(Statement& statement, int index, const std::string& value) {
    if (value.empty()) {
        statement.bind_null(index);
    } else {
        statement.bind(index, value);
    }
}

StoredRun read_run_row(Statement& statement, bool has_scenario_name) {
    StoredRun run;
    run.id = statement.column_text(0);
    run.scenario_id = statement.column_int(1);
    run.name = statement.column_text(2);
    run.strategy = *signal_strategy_from(statement.column_text(3));
    run.status = *simulation_status_from(statement.column_text(4));
    run.random_seed = statement.column_int64(5);
    run.tick_ms = statement.column_int(6);
    run.duration_limit_ms = statement.column_int64(7);
    run.config_json = statement.column_text(8);
    run.total_vehicles = statement.column_int(9);
    run.completed_vehicles = statement.column_int(10);
    run.created_at_utc = statement.column_text(11);
    run.started_at_utc = statement.is_null(12) ? "" : statement.column_text(12);
    run.ended_at_utc = statement.is_null(13) ? "" : statement.column_text(13);
    if (has_scenario_name) run.scenario_name = statement.column_text(14);
    return run;
}

const std::string kRunColumns =
    "r.id, r.scenario_id, r.name, r.strategy, r.status, r.random_seed, r.tick_ms, "
    "r.duration_limit_ms, r.config_json, r.total_vehicles, r.completed_vehicles, "
    "r.created_at_utc, r.started_at_utc, r.ended_at_utc";

}  // namespace

// ---------------------------------------------------------------------------
// Scenario repository
// ---------------------------------------------------------------------------
std::vector<ScenarioSummary> SqliteScenarioRepository::list_scenarios() {
    std::vector<ScenarioSummary> scenarios;
    Statement statement(
        db_,
        "SELECT s.id, s.name, s.description, s.is_default, "
        " (SELECT COUNT(*) FROM intersections i WHERE i.scenario_id = s.id), "
        " (SELECT COUNT(*) FROM roads rd WHERE rd.scenario_id = s.id), "
        " (SELECT COUNT(*) FROM signal_phases p JOIN intersections i ON i.id = p.intersection_id "
        "   WHERE i.scenario_id = s.id) "
        "FROM network_scenarios s ORDER BY s.is_default DESC, s.id");
    while (statement.step()) {
        ScenarioSummary summary;
        summary.id = statement.column_int(0);
        summary.name = statement.column_text(1);
        summary.description = statement.column_text(2);
        summary.is_default = statement.column_int(3) != 0;
        summary.intersection_count = statement.column_int(4);
        summary.road_count = statement.column_int(5);
        summary.phase_count = statement.column_int(6);
        scenarios.push_back(std::move(summary));
    }
    return scenarios;
}

std::optional<ScenarioSummary> SqliteScenarioRepository::get_scenario(int scenario_id) {
    Statement statement(
        db_,
        "SELECT s.id, s.name, s.description, s.is_default, "
        " (SELECT COUNT(*) FROM intersections i WHERE i.scenario_id = s.id), "
        " (SELECT COUNT(*) FROM roads rd WHERE rd.scenario_id = s.id), "
        " (SELECT COUNT(*) FROM signal_phases p JOIN intersections i ON i.id = p.intersection_id "
        "   WHERE i.scenario_id = s.id) "
        "FROM network_scenarios s WHERE s.id = ?");
    statement.bind(1, scenario_id);
    if (!statement.step()) return std::nullopt;
    ScenarioSummary summary;
    summary.id = statement.column_int(0);
    summary.name = statement.column_text(1);
    summary.description = statement.column_text(2);
    summary.is_default = statement.column_int(3) != 0;
    summary.intersection_count = statement.column_int(4);
    summary.road_count = statement.column_int(5);
    summary.phase_count = statement.column_int(6);
    return summary;
}

std::optional<NetworkDefinition> SqliteScenarioRepository::load_network(int scenario_id) {
    NetworkDefinition network;
    {
        Statement statement(db_, "SELECT id, name, description FROM network_scenarios WHERE id = ?");
        statement.bind(1, scenario_id);
        if (!statement.step()) return std::nullopt;
        network.scenario_id = statement.column_int(0);
        network.name = statement.column_text(1);
        network.description = statement.column_text(2);
    }
    {
        Statement statement(
            db_,
            "SELECT id, code, name, zone_name, x_coord, y_coord, max_queue_length, is_active "
            "FROM intersections WHERE scenario_id = ? ORDER BY id");
        statement.bind(1, scenario_id);
        while (statement.step()) {
            Intersection intersection;
            intersection.id = statement.column_int(0);
            intersection.code = statement.column_text(1);
            intersection.name = statement.column_text(2);
            intersection.zone_name = statement.column_text(3);
            intersection.x = statement.column_double(4);
            intersection.y = statement.column_double(5);
            intersection.max_queue_length = statement.column_int(6);
            intersection.is_active = statement.column_int(7) != 0;
            network.intersections.push_back(std::move(intersection));
        }
    }
    {
        Statement statement(
            db_,
            "SELECT p.id, p.intersection_id, p.phase_order, p.name, p.movement_group_json, "
            "p.min_green_s, p.default_green_s, p.max_green_s, p.yellow_s, p.all_red_s, p.is_enabled "
            "FROM signal_phases p JOIN intersections i ON i.id = p.intersection_id "
            "WHERE i.scenario_id = ? ORDER BY p.intersection_id, p.phase_order");
        statement.bind(1, scenario_id);
        while (statement.step()) {
            SignalPhase phase;
            phase.id = statement.column_int(0);
            phase.intersection_id = statement.column_int(1);
            phase.phase_order = statement.column_int(2);
            phase.name = statement.column_text(3);
            try {
                const json parsed = json::parse(statement.column_text(4));
                if (parsed.contains("movements") && parsed["movements"].is_array()) {
                    for (const auto& movement : parsed["movements"]) {
                        if (movement.is_string()) phase.movements.push_back(movement.get<std::string>());
                    }
                }
            } catch (...) {
                // A malformed movement group leaves `movements` empty; the
                // network helper then treats the phase as serving all approaches.
            }
            phase.min_green_s = statement.column_int(5);
            phase.default_green_s = statement.column_int(6);
            phase.max_green_s = statement.column_int(7);
            phase.yellow_s = statement.column_int(8);
            phase.all_red_s = statement.column_int(9);
            phase.enabled = statement.column_int(10) != 0;
            for (Intersection& intersection : network.intersections) {
                if (intersection.id == phase.intersection_id) {
                    intersection.phases.push_back(std::move(phase));
                    break;
                }
            }
        }
    }
    {
        Statement statement(
            db_,
            "SELECT id, code, name, from_intersection_id, to_intersection_id, lane_count, "
            "length_m, speed_limit_kmh, capacity_per_lane, is_bidirectional "
            "FROM roads WHERE scenario_id = ? ORDER BY id");
        statement.bind(1, scenario_id);
        while (statement.step()) {
            Road road;
            road.id = statement.column_int(0);
            road.code = statement.column_text(1);
            road.name = statement.column_text(2);
            road.from_intersection_id = statement.column_int(3);
            road.to_intersection_id = statement.column_int(4);
            road.lane_count = statement.column_int(5);
            road.length_m = statement.column_double(6);
            road.speed_limit_kmh = statement.column_double(7);
            road.capacity_per_lane = statement.column_int(8);
            road.is_bidirectional = statement.column_int(9) != 0;
            network.roads.push_back(std::move(road));
        }
    }
    return network;
}

// ---------------------------------------------------------------------------
// Run repository
// ---------------------------------------------------------------------------
void SqliteRunRepository::create_run(const StoredRun& run) {
    Statement statement(
        db_,
        "INSERT INTO simulation_runs (id, scenario_id, name, strategy, status, random_seed, "
        "tick_ms, duration_limit_ms, config_json, total_vehicles, completed_vehicles, "
        "created_at_utc, started_at_utc, ended_at_utc) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    statement.bind(1, run.id)
        .bind(2, run.scenario_id)
        .bind(3, run.name)
        .bind(4, std::string(to_string(run.strategy)))
        .bind(5, std::string(to_string(run.status)))
        .bind(6, static_cast<long long>(run.random_seed))
        .bind(7, run.tick_ms)
        .bind(8, run.duration_limit_ms)
        .bind(9, run.config_json)
        .bind(10, run.total_vehicles)
        .bind(11, run.completed_vehicles);
    bind_optional_text(statement, 12, run.created_at_utc);
    bind_optional_text(statement, 13, run.started_at_utc);
    bind_optional_text(statement, 14, run.ended_at_utc);
    statement.execute();
}

void SqliteRunRepository::update_run(const StoredRun& run) {
    Statement statement(
        db_,
        "UPDATE simulation_runs SET status = ?, total_vehicles = ?, completed_vehicles = ?, "
        "started_at_utc = ?, ended_at_utc = ? WHERE id = ?");
    statement.bind(1, std::string(to_string(run.status)))
        .bind(2, run.total_vehicles)
        .bind(3, run.completed_vehicles);
    bind_optional_text(statement, 4, run.started_at_utc);
    bind_optional_text(statement, 5, run.ended_at_utc);
    statement.bind(6, run.id);
    statement.execute();
}

std::optional<StoredRun> SqliteRunRepository::get_run(const std::string& run_id) {
    Statement statement(
        db_, "SELECT " + kRunColumns +
                 ", s.name FROM simulation_runs r JOIN network_scenarios s ON s.id = r.scenario_id "
                 "WHERE r.id = ?");
    statement.bind(1, run_id);
    if (!statement.step()) return std::nullopt;
    return read_run_row(statement, true);
}

std::vector<StoredRun> SqliteRunRepository::list_runs(int limit) {
    std::vector<StoredRun> runs;
    Statement statement(
        db_, "SELECT " + kRunColumns +
                 ", s.name FROM simulation_runs r JOIN network_scenarios s ON s.id = r.scenario_id "
                 "ORDER BY r.created_at_utc DESC, r.rowid DESC LIMIT ?");
    statement.bind(1, limit);
    while (statement.step()) runs.push_back(read_run_row(statement, true));
    return runs;
}

void SqliteRunRepository::upsert_vehicle(const std::string& run_id, const Vehicle& vehicle,
                                         int origin_intersection_id, int destination_intersection_id,
                                         const std::string& route_json) {
    Statement statement(
        db_,
        "INSERT INTO simulated_vehicles (run_id, vehicle_code, vehicle_type, priority_score, "
        "origin_intersection_id, destination_intersection_id, current_road_id, "
        "current_intersection_id, route_json, route_index, status, spawned_at_ms, completed_at_ms, "
        "cumulative_wait_ms, total_travel_ms, position_pct) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(run_id, vehicle_code) DO UPDATE SET vehicle_type = excluded.vehicle_type, "
        "priority_score = excluded.priority_score, current_road_id = excluded.current_road_id, "
        "current_intersection_id = excluded.current_intersection_id, route_index = excluded.route_index, "
        "status = excluded.status, completed_at_ms = excluded.completed_at_ms, "
        "cumulative_wait_ms = excluded.cumulative_wait_ms, total_travel_ms = excluded.total_travel_ms, "
        "position_pct = excluded.position_pct");
    statement.bind(1, run_id)
        .bind(2, vehicle.code)
        .bind(3, std::string(to_string(vehicle.type)))
        .bind(4, vehicle.priority_score)
        .bind(5, origin_intersection_id)
        .bind(6, destination_intersection_id);
    if (vehicle.current_road_id > 0) {
        statement.bind(7, vehicle.current_road_id);
    } else {
        statement.bind_null(7);
    }
    if (vehicle.current_intersection_id > 0) {
        statement.bind(8, vehicle.current_intersection_id);
    } else {
        statement.bind_null(8);
    }
    statement.bind(9, route_json)
        .bind(10, static_cast<int>(vehicle.route_index))
        .bind(11, std::string(to_string(vehicle.status)))
        .bind(12, vehicle.spawned_at_ms);
    if (vehicle.completed_at_ms >= 0) {
        statement.bind(13, vehicle.completed_at_ms);
    } else {
        statement.bind_null(13);
    }
    statement.bind(14, vehicle.cumulative_wait_ms);
    const long long travel_ms =
        vehicle.completed_at_ms >= 0 ? vehicle.completed_at_ms - vehicle.spawned_at_ms : 0;
    statement.bind(15, travel_ms);
    statement.bind(16, vehicle.position_pct);
    statement.execute();
}

void SqliteRunRepository::insert_events(const std::string& run_id,
                                        const std::vector<SimulationEvent>& events) {
    if (events.empty()) return;
    Statement lookup_vehicle(
        db_, "SELECT id FROM simulated_vehicles WHERE run_id = ? AND vehicle_code = ?");
    Statement insert_event(
        db_,
        "INSERT INTO vehicle_events (run_id, simulated_vehicle_id, intersection_id, event_type, "
        "sim_time_ms, wait_ms, details_json) VALUES (?, ?, ?, ?, ?, ?, ?)");
    Statement insert_signal(
        db_,
        "INSERT INTO signal_events (run_id, intersection_id, previous_phase_id, current_phase_id, "
        "previous_state, current_state, reason_code, sim_time_ms, duration_ms, details_json) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    for (const SimulationEvent& event : events) {
        json details = json::object();
        try {
            details = json::parse(event.details_json.empty() ? "{}" : event.details_json);
        } catch (...) {
            details = json::object();
        }
        // vehicle_events has no dedicated summary column, so the human summary
        // travels with the details payload under a reserved key and is stripped
        // by list_events_after when the event is read back.
        details["_summary"] = event.summary;
        const std::string persisted_details = details.dump();
        insert_event.bind(1, run_id)
            .bind(4, std::string(to_string(event.type)))
            .bind(5, event.sim_time_ms)
            .bind(7, persisted_details);

        if (details.contains("vehicle_code") && details["vehicle_code"].is_string()) {
            lookup_vehicle.bind(1, run_id).bind(2, details["vehicle_code"].get<std::string>());
            if (lookup_vehicle.step()) {
                insert_event.bind(2, lookup_vehicle.column_int(0));
            } else {
                insert_event.bind_null(2);
            }
            lookup_vehicle.reset();
        } else {
            insert_event.bind_null(2);
        }
        if (details.contains("intersection_id") && details["intersection_id"].is_number_integer()) {
            insert_event.bind(3, details["intersection_id"].get<int>());
        } else {
            insert_event.bind_null(3);
        }
        if (details.contains("wait_ms") && details["wait_ms"].is_number()) {
            insert_event.bind(6, details["wait_ms"].get<long long>());
        } else {
            insert_event.bind_null(6);
        }
        insert_event.execute();

        // Mirror signal decisions into the dedicated signal_events table so
        // analytics can query signal history without scanning all events.
        const bool state_change = event.type == EventType::SignalStateChanged;
        const bool phase_selected = event.type == EventType::SignalPhaseSelected;
        if ((state_change || phase_selected) && details.contains("intersection_id") &&
            details["intersection_id"].is_number_integer()) {
            insert_signal.bind(1, run_id)
                .bind(2, details["intersection_id"].get<int>())
                .bind(8, event.sim_time_ms)
                .bind(10, persisted_details);
            auto bind_opt_int = [&details, &insert_signal](int index, const char* key) {
                if (details.contains(key) && details[key].is_number_integer()) {
                    insert_signal.bind(index, details[key].get<int>());
                } else {
                    insert_signal.bind_null(index);
                }
            };
            if (state_change) {
                bind_opt_int(3, "active_phase_id");
                bind_opt_int(4, "active_phase_id");
                insert_signal.bind(5, details.value("previous_state", std::string("RED")))
                    .bind(6, details.value("current_state", std::string("RED")))
                    .bind(7, details.value("reason_code", std::string("STATE_CHANGED")));
                if (details.contains("green_elapsed_ms") && details["green_elapsed_ms"].is_number()) {
                    insert_signal.bind(9, details["green_elapsed_ms"].get<long long>());
                } else {
                    insert_signal.bind_null(9);
                }
            } else {
                insert_signal.bind_null(3);
                bind_opt_int(4, "selected_phase_id");
                insert_signal.bind(5, std::string("ALL_RED"))
                    .bind(6, std::string("GREEN"))
                    .bind(7, details.value("reason_code", std::string("PHASE_SELECTED")));
                if (details.contains("green_ms") && details["green_ms"].is_number()) {
                    insert_signal.bind(9, details["green_ms"].get<long long>());
                } else {
                    insert_signal.bind_null(9);
                }
            }
            insert_signal.execute();
        }
    }
}

void SqliteRunRepository::insert_snapshots(const std::string& run_id,
                                           const std::vector<IntersectionSample>& samples) {
    if (samples.empty()) return;
    Statement statement(
        db_,
        "INSERT OR REPLACE INTO traffic_snapshots (run_id, intersection_id, sim_time_ms, "
        "vehicle_count, queued_count, average_wait_ms, max_wait_ms, max_queue_length, "
        "throughput_count, average_speed_kmh, congestion_score) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    for (const IntersectionSample& sample : samples) {
        statement.bind(1, run_id)
            .bind(2, sample.intersection_id)
            .bind(3, sample.sim_time_ms)
            .bind(4, sample.vehicle_count)
            .bind(5, sample.queued_count)
            .bind(6, sample.average_wait_ms)
            .bind(7, sample.max_wait_ms)
            .bind(8, sample.max_queue_length)
            .bind(9, sample.throughput_count)
            .bind(10, sample.average_speed_kmh)
            .bind(11, sample.congestion_score);
        statement.execute();
    }
}

std::vector<StoredEvent> SqliteRunRepository::list_events_after(const std::string& run_id,
                                                                long long after_id, int limit) {
    std::vector<StoredEvent> events;
    if (after_id < 0) after_id = 0;
    Statement statement(
        db_,
        "SELECT event_type, sim_time_ms, details_json FROM vehicle_events "
        "WHERE run_id = ? ORDER BY event_id LIMIT ? OFFSET ?");
    statement.bind(1, run_id).bind(2, limit).bind(3, after_id);
    long long local_id = after_id;
    while (statement.step()) {
        StoredEvent event;
        event.event_id = ++local_id;
        event.event_type = statement.column_text(0);
        event.sim_time_ms = statement.column_int64(1);
        std::string details_text = statement.column_text(2);
        event.summary = event.event_type;
        try {
            json details = json::parse(details_text);
            if (details.is_object()) {
                event.summary = details.value("_summary", event.event_type);
                details.erase("_summary");
                details_text = details.dump();
            }
        } catch (...) {
            // Keep the raw details text when it is not valid JSON.
        }
        event.details_json = std::move(details_text);
        events.push_back(std::move(event));
    }
    return events;
}

std::vector<StoredSnapshotPoint> SqliteRunRepository::list_snapshot_points(const std::string& run_id) {
    std::vector<StoredSnapshotPoint> points;
    Statement statement(
        db_,
        "SELECT sim_time_ms, SUM(queued_count), MAX(max_queue_length), AVG(average_wait_ms), "
        "AVG(congestion_score) FROM traffic_snapshots WHERE run_id = ? "
        "GROUP BY sim_time_ms ORDER BY sim_time_ms");
    statement.bind(1, run_id);
    while (statement.step()) {
        StoredSnapshotPoint point;
        point.sim_time_ms = statement.column_int64(0);
        point.queued_count = statement.column_int(1);
        point.max_queue_length = statement.column_int(2);
        point.average_wait_ms = statement.column_double(3);
        point.congestion_score = statement.column_double(4);
        points.push_back(point);
    }
    return points;
}

std::vector<StoredIntersectionMetric> SqliteRunRepository::list_latest_intersection_metrics(
    const std::string& run_id) {
    std::vector<StoredIntersectionMetric> metrics;
    Statement statement(
        db_,
        "SELECT intersection_id, vehicle_count, queued_count, average_wait_ms, max_wait_ms, "
        "max_queue_length, throughput_count, average_speed_kmh, congestion_score "
        "FROM traffic_snapshots WHERE run_id = ? AND sim_time_ms = "
        "(SELECT MAX(sim_time_ms) FROM traffic_snapshots WHERE run_id = ?) ORDER BY intersection_id");
    statement.bind(1, run_id).bind(2, run_id);
    while (statement.step()) {
        StoredIntersectionMetric metric;
        metric.intersection_id = statement.column_int(0);
        metric.vehicle_count = statement.column_int(1);
        metric.queued_count = statement.column_int(2);
        metric.average_wait_ms = statement.column_double(3);
        metric.max_wait_ms = statement.column_int(4);
        metric.max_queue_length = statement.column_int(5);
        metric.throughput_count = statement.column_int(6);
        metric.average_speed_kmh = statement.column_double(7);
        metric.congestion_score = statement.column_double(8);
        metrics.push_back(std::move(metric));
    }
    return metrics;
}

std::vector<IntersectionSample> SqliteRunRepository::list_intersection_series(
    const std::string& run_id) {
    std::vector<IntersectionSample> samples;
    Statement statement(
        db_,
        "SELECT intersection_id, sim_time_ms, vehicle_count, queued_count, average_wait_ms, "
        "max_wait_ms, max_queue_length, throughput_count, average_speed_kmh, congestion_score "
        "FROM traffic_snapshots WHERE run_id = ? ORDER BY sim_time_ms, intersection_id");
    statement.bind(1, run_id);
    while (statement.step()) {
        IntersectionSample sample;
        sample.intersection_id = statement.column_int(0);
        sample.sim_time_ms = statement.column_int64(1);
        sample.vehicle_count = statement.column_int(2);
        sample.queued_count = statement.column_int(3);
        sample.average_wait_ms = statement.column_double(4);
        sample.max_wait_ms = statement.column_int(5);
        sample.max_queue_length = statement.column_int(6);
        sample.throughput_count = statement.column_int(7);
        sample.average_speed_kmh = statement.column_double(8);
        sample.congestion_score = statement.column_double(9);
        samples.push_back(sample);
    }
    return samples;
}

// ---------------------------------------------------------------------------
// ADS execution repository
// ---------------------------------------------------------------------------
void SqliteAdsRepository::insert_execution(const StoredAlgorithmExecution& execution) {
    Statement statement(
        db_,
        "INSERT INTO algorithm_executions (id, module_number, algorithm_name, operation_name, "
        "input_json, output_json, trace_json, time_complexity, space_complexity, elapsed_us, "
        "created_at_utc) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    statement.bind(1, execution.id)
        .bind(2, execution.module_number)
        .bind(3, execution.algorithm_name)
        .bind(4, execution.operation_name)
        .bind(5, execution.input_json)
        .bind(6, execution.output_json)
        .bind(7, execution.trace_json)
        .bind(8, execution.time_complexity)
        .bind(9, execution.space_complexity)
        .bind(10, execution.elapsed_us)
        .bind(11, execution.created_at_utc);
    statement.execute();
}

std::vector<StoredAlgorithmExecution> SqliteAdsRepository::list_executions(int limit) {
    std::vector<StoredAlgorithmExecution> executions;
    Statement statement(
        db_,
        "SELECT id, module_number, algorithm_name, operation_name, input_json, output_json, "
        "trace_json, time_complexity, space_complexity, elapsed_us, created_at_utc "
        "FROM algorithm_executions ORDER BY created_at_utc DESC, rowid DESC LIMIT ?");
    statement.bind(1, limit);
    while (statement.step()) {
        StoredAlgorithmExecution execution;
        execution.id = statement.column_text(0);
        execution.module_number = statement.column_int(1);
        execution.algorithm_name = statement.column_text(2);
        execution.operation_name = statement.column_text(3);
        execution.input_json = statement.column_text(4);
        execution.output_json = statement.column_text(5);
        execution.trace_json = statement.column_text(6);
        execution.time_complexity = statement.column_text(7);
        execution.space_complexity = statement.column_text(8);
        execution.elapsed_us = statement.column_int64(9);
        execution.created_at_utc = statement.column_text(10);
        executions.push_back(std::move(execution));
    }
    return executions;
}

}  // namespace stms::persistence

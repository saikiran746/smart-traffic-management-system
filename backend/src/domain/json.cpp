#include "stms/domain/json.hpp"

#include <array>
#include <cstdio>
#include <utility>

namespace stms::domain {

using nlohmann::json;

namespace {

json parse_details(const std::string& text) {
    if (text.empty()) return json::object();
    try {
        json parsed = json::parse(text);
        if (parsed.is_object()) return parsed;
        return json{{"value", std::move(parsed)}};
    } catch (...) {
        return json::object();
    }
}

// Round a fractional value to one decimal place for stable, readable JSON.
double round1(double value) {
    return std::round(value * 10.0) / 10.0;
}

double round2(double value) { return std::round(value * 100.0) / 100.0; }

}  // namespace

json to_json(const SimulationMetrics& m) {
    return json{
        {"total_vehicles", m.total_vehicles},
        {"completed_vehicles", m.completed_vehicles},
        {"active_vehicles", m.active_vehicles},
        {"queued_vehicles", m.queued_vehicles},
        {"average_wait_ms", round1(m.average_wait_ms)},
        {"max_queue_length", m.max_queue_length},
        {"throughput_per_minute", round2(m.throughput_per_minute)},
        {"average_travel_time_ms", round1(m.average_travel_time_ms)},
        {"congestion_score", round1(m.congestion_score)},
    };
}

json to_json(const SimulationEvent& event) {
    return json{
        {"event_id", event.event_id},
        {"sim_time_ms", event.sim_time_ms},
        {"event_type", std::string(to_string(event.type))},
        {"summary", event.summary},
        {"details", parse_details(event.details_json)},
    };
}

json to_json(const TraceStep& step) {
    return json{
        {"sequence", step.sequence},
        {"sim_time_ms", step.sim_time_ms},
        {"component", step.component},
        {"action", step.action},
        {"summary", step.summary},
        {"details", parse_details(step.details_json)},
    };
}

json to_json(const MetricsSample& sample) {
    return json{
        {"sim_time_ms", sample.sim_time_ms},
        {"active_vehicles", sample.active_vehicles},
        {"queued_vehicles", sample.queued_vehicles},
        {"completed_vehicles", sample.completed_vehicles},
        {"average_wait_ms", round1(sample.average_wait_ms)},
        {"congestion_score", round1(sample.congestion_score)},
    };
}

json to_json(const IntersectionSample& sample) {
    return json{
        {"intersection_id", sample.intersection_id},
        {"sim_time_ms", sample.sim_time_ms},
        {"vehicle_count", sample.vehicle_count},
        {"queued_count", sample.queued_count},
        {"average_wait_ms", round1(sample.average_wait_ms)},
        {"max_wait_ms", sample.max_wait_ms},
        {"max_queue_length", sample.max_queue_length},
        {"throughput_count", sample.throughput_count},
        {"average_speed_kmh", round1(sample.average_speed_kmh)},
        {"congestion_score", round1(sample.congestion_score)},
    };
}

json to_json(const SimulationSnapshot& snap) {
    json intersections_json = json::array();
    for (const IntersectionView& view : snap.intersections) {
        json queues = json::object();
        for (const QueueView& queue : view.approach_queues) queues[queue.approach] = queue.count;
        json phases = json::array();
        for (const PhaseView& phase : view.phases) {
            phases.push_back(json{
                {"id", phase.id},
                {"phase_order", phase.phase_order},
                {"name", phase.name},
                {"state", std::string(to_string(phase.state))},
                {"queued_vehicle_count", phase.queued_vehicle_count},
            });
        }
        intersections_json.push_back(json{
            {"id", view.id},
            {"code", view.code},
            {"name", view.name},
            {"zone_name", view.zone_name},
            {"x", view.x},
            {"y", view.y},
            {"signal_state", std::string(to_string(view.signal_state))},
            {"active_phase_id", view.active_phase_id},
            {"active_phase_name", view.active_phase_name},
            {"phase_elapsed_ms", view.phase_elapsed_ms},
            {"queued_vehicle_count", view.queued_vehicle_count},
            {"emergency_request_count", view.emergency_request_count},
            {"approach_queues", std::move(queues)},
            {"phases", std::move(phases)},
        });
    }

    json roads_json = json::array();
    for (const RoadView& road : snap.roads) {
        roads_json.push_back(json{
            {"id", road.id},
            {"code", road.code},
            {"from_intersection_id", road.from_intersection_id},
            {"to_intersection_id", road.to_intersection_id},
            {"vehicle_count", road.vehicle_count},
            {"capacity", road.capacity},
        });
    }

    json vehicles_json = json::array();
    for (const VehicleView& vehicle : snap.vehicles) {
        vehicles_json.push_back(json{
            {"code", vehicle.code},
            {"type", std::string(to_string(vehicle.type))},
            {"priority_score", vehicle.priority_score},
            {"status", std::string(to_string(vehicle.status))},
            {"current_road_id", vehicle.current_road_id},
            {"current_intersection_id", vehicle.current_intersection_id},
            {"position_pct", round1(vehicle.position_pct)},
            {"cumulative_wait_ms", vehicle.cumulative_wait_ms},
            {"emergency", vehicle.emergency},
        });
    }

    return json{
        {"run_id", snap.run_id},
        {"status", std::string(to_string(snap.status))},
        {"sim_time_ms", snap.sim_time_ms},
        {"intersections", std::move(intersections_json)},
        {"roads", std::move(roads_json)},
        {"vehicles", std::move(vehicles_json)},
        {"metrics", to_json(snap.metrics)},
    };
}

json to_json(const NetworkDefinition& network) {
    json intersections_json = json::array();
    for (const Intersection& intersection : network.intersections) {
        intersections_json.push_back(json{
            {"id", intersection.id},
            {"code", intersection.code},
            {"name", intersection.name},
            {"zone_name", intersection.zone_name},
            {"x", intersection.x},
            {"y", intersection.y},
            {"max_queue_length", intersection.max_queue_length},
            {"is_active", intersection.is_active},
        });
    }

    json roads_json = json::array();
    for (const Road& road : network.roads) {
        roads_json.push_back(json{
            {"id", road.id},
            {"code", road.code},
            {"name", road.name},
            {"from_intersection_id", road.from_intersection_id},
            {"to_intersection_id", road.to_intersection_id},
            {"lane_count", road.lane_count},
            {"length_m", road.length_m},
            {"speed_limit_kmh", road.speed_limit_kmh},
            {"capacity_per_lane", road.capacity_per_lane},
            {"capacity", road.capacity()},
            {"is_bidirectional", road.is_bidirectional},
        });
    }

    json phases_json = json::array();
    for (const Intersection& intersection : network.intersections) {
        for (const SignalPhase& phase : intersection.phases) {
            phases_json.push_back(json{
                {"id", phase.id},
                {"intersection_id", intersection.id},
                {"phase_order", phase.phase_order},
                {"name", phase.name},
                {"movement_group", phase.movements},
                {"served_approaches", phase.served_approaches},
                {"min_green_s", phase.min_green_s},
                {"default_green_s", phase.default_green_s},
                {"max_green_s", phase.max_green_s},
                {"yellow_s", phase.yellow_s},
                {"all_red_s", phase.all_red_s},
                {"is_enabled", phase.enabled},
            });
        }
    }

    return json{
        {"scenario_id", network.scenario_id},
        {"name", network.name},
        {"description", network.description},
        {"intersections", std::move(intersections_json)},
        {"roads", std::move(roads_json)},
        {"signal_phases", std::move(phases_json)},
    };
}

json to_json(const SimulationConfig& config) {
    json mix = json::object();
    for (std::size_t i = 0; i < kAllVehicleTypes.size(); ++i) {
        mix[std::string(to_string(kAllVehicleTypes[i]))] = config.vehicle_mix[i];
    }
    return json{
        {"scenario_id", config.scenario_id},
        {"name", config.name},
        {"strategy", std::string(to_string(config.strategy))},
        {"random_seed", config.random_seed},
        {"tick_ms", config.tick_ms},
        {"duration_limit_ms", config.duration_limit_ms},
        {"arrival_rate_per_minute", config.arrival_rate_per_minute},
        {"vehicle_mix", std::move(mix)},
    };
}

json metrics_definitions() {
    return json{
        {"average_wait_ms",
         "Mean cumulative time (ms) spent WAITING in approach queues across all vehicles that "
         "completed the run or waited at least one tick."},
        {"average_travel_time_ms",
         "Mean simulated time (ms) from vehicle arrival to route completion, for completed "
         "vehicles only."},
        {"completed_vehicles", "Number of vehicles that finished their full route."},
        {"congestion_score",
         "0-100 index: 100 * (0.6 * min(1, max_queue_length / 30) + 0.4 * min(1, "
         "average_wait_ms / 60000)). Not a real-world measurement."},
        {"max_queue_length", "Largest queue length observed on any single approach."},
        {"queued_vehicles", "Vehicles currently waiting in approach queues."},
        {"throughput_per_minute",
         "Completed vehicles divided by simulated minutes elapsed (0 when no time elapsed)."},
        {"total_vehicles", "Vehicles scheduled (arrived) so far."},
    };
}

}  // namespace stms::domain

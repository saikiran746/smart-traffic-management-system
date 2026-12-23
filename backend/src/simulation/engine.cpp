#include "stms/simulation/engine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>

#include "stms/ads/hash_table.hpp"
#include "stms/ads/heap.hpp"
#include "stms/ads/queue.hpp"
#include "stms/simulation/network.hpp"
#include "stms/strategies/strategies.hpp"

namespace stms::simulation {

using namespace stms::domain;
using nlohmann::json;

namespace {

constexpr std::int64_t kReleaseIntervalMs = 2000;  // one vehicle per approach per interval
constexpr std::int64_t kCrossingDurationMs = 1500; // time spent crossing an intersection
constexpr std::size_t kMaxVehicleViews = 1000;
constexpr int kMaxQueueReference = 30;             // congestion reference saturation
constexpr double kWaitReferenceMs = 60000.0;       // congestion reference wait (60 s)

std::string vehicle_prefix(VehicleType type) {
    switch (type) {
        case VehicleType::Car: return "CAR";
        case VehicleType::Bus: return "BUS";
        case VehicleType::Ambulance: return "AMB";
        case VehicleType::FireEngine: return "FIRE";
        case VehicleType::Police: return "POL";
        case VehicleType::Motorcycle: return "MOTO";
    }
    return "VEH";
}

// SplitMix64: tiny, fully specified PRNG so arrival sequences do not depend on
// the standard library implementation.
struct DeterministicRng {
    std::uint64_t state = 0;
    explicit DeterministicRng(std::uint64_t seed) : state(seed) {}
    std::uint64_t next_u64() {
        state += 0x9e3779b97f4a7c15ULL;
        std::uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    double next_unit() {
        return static_cast<double>(next_u64() >> 11) * (1.0 / 9007199254740992.0);
    }
};

double clamp01(double value) { return std::max(0.0, std::min(1.0, value)); }

}  // namespace

// ---------------------------------------------------------------------------
// Implementation state
// ---------------------------------------------------------------------------
struct TrafficSimulationEngine::Impl {
    SimulationConfig config;
    NetworkDefinition network;
    std::string run_id;
    SimulationStatus status = SimulationStatus::Created;
    std::int64_t sim_time_ms = 0;
    std::int64_t tick_count = 0;

    struct IntersectionRuntime {
        int intersection_id = 0;
        std::size_t active_phase = 0;
        SignalState state = SignalState::Green;
        std::int64_t state_elapsed_ms = 0;
        std::int64_t green_ms = 15000;
        std::int64_t last_release_ms = -1000000;
        std::array<ads::LinkedQueue<long long>, kApproachCount> queues;
        std::array<int, kApproachCount> emergency_count{};
        std::array<int, kApproachCount> emergency_priority{};
        int max_queue_observed = 0;
        int completed_through = 0;
    };

    struct RoadRuntime {
        int road_id = 0;
        int capacity = 0;
        int vehicle_count = 0;
    };

    struct EmergencyRequest {
        int intersection_id = 0;
        int intersection_index = 0;
        int phase_index = 0;
        int approach = 0;
        long long vehicle_id = 0;
        int priority = 0;
        std::int64_t requested_at_ms = 0;
    };

    // Higher priority first; for equal priority the earlier request wins and
    // the priority queue breaks remaining ties by insertion order.
    struct EmergencyCompare {
        bool operator()(const EmergencyRequest& a, const EmergencyRequest& b) const {
            if (a.priority != b.priority) return a.priority > b.priority;
            return a.requested_at_ms < b.requested_at_ms;
        }
    };

    std::vector<Intersection> intersections;
    std::vector<IntersectionRuntime> intersection_runtime;
    ads::ChainingHashTable<int, int> intersection_lookup;  // intersection id -> index
    std::vector<RoadRuntime> road_runtime;
    ads::ChainingHashTable<int, int> road_lookup;  // road id -> index

    std::vector<Vehicle> vehicles;
    ads::ChainingHashTable<long long, std::size_t> vehicle_lookup;  // vehicle id -> index
    std::vector<ExplicitArrival> explicit_schedule;

    ads::PriorityQueue<EmergencyRequest, EmergencyCompare> emergency_requests{EmergencyCompare{}};

    std::vector<SimulationEvent> events;
    long long next_event_id = 1;
    std::vector<TraceStep> trace;
    long long next_trace_sequence = 1;
    std::vector<TraceStep> last_trace;

    std::vector<MetricsSample> samples;
    std::vector<IntersectionSample> intersection_samples;
    std::int64_t last_sample_second = -1;

    SimulationMetrics current_metrics;
    int max_queue_observed_global = 0;

    DeterministicRng rng;
    bool use_explicit_arrivals = false;
    std::size_t explicit_cursor = 0;
    double next_random_arrival_ms = -1.0;
    long long vehicle_sequence = 0;
    std::string active_strategy_name;

    std::unique_ptr<strategies::ISignalStrategy> strategy;

    Impl(SimulationConfig cfg, NetworkDefinition net)
        : config(std::move(cfg)), network(std::move(net)), rng(config.random_seed) {}

    // ----------------------------------------------------------------- utils
    void emit(EventType type, const std::string& summary, const json& details = json::object()) {
        SimulationEvent event;
        event.event_id = next_event_id++;
        event.sim_time_ms = sim_time_ms;
        event.type = type;
        event.summary = summary;
        event.details_json = details.dump();
        events.push_back(std::move(event));
    }

    void add_trace(const std::string& component, const std::string& action,
                   const std::string& summary, const json& details = json::object()) {
        TraceStep step;
        step.sequence = next_trace_sequence++;
        step.sim_time_ms = sim_time_ms;
        step.component = component;
        step.action = action;
        step.summary = summary;
        step.details_json = details.dump();
        trace.push_back(std::move(step));
    }

    Vehicle* find_vehicle(long long id) {
        const std::size_t* index = vehicle_lookup.find(id);
        if (index == nullptr || *index >= vehicles.size()) return nullptr;
        return &vehicles[*index];
    }

    IntersectionRuntime& intersection_by_id(int intersection_id) {
        const int* index = intersection_lookup.find(intersection_id);
        return intersection_runtime[static_cast<std::size_t>(*index)];
    }

    int phase_serving_approach(const Intersection& intersection, int approach) const {
        const std::string wanted = approach_name(approach);
        for (std::size_t i = 0; i < intersection.phases.size(); ++i) {
            const SignalPhase& phase = intersection.phases[i];
            if (!phase.enabled) continue;
            if (std::find(phase.served_approaches.begin(), phase.served_approaches.end(), wanted) !=
                phase.served_approaches.end()) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    bool phase_serves(const SignalPhase& phase, int approach) const {
        const std::string wanted = approach_name(approach);
        return std::find(phase.served_approaches.begin(), phase.served_approaches.end(), wanted) !=
               phase.served_approaches.end();
    }

    void initialise() {
        derive_phase_approaches(network);
        if (network.routes.empty()) build_default_routes(network);

        for (std::size_t i = 0; i < network.intersections.size(); ++i) {
            intersections.push_back(network.intersections[i]);
            intersection_lookup.insert(intersections.back().id, static_cast<int>(i));
            IntersectionRuntime rt;
            rt.intersection_id = intersections.back().id;
            rt.active_phase = 0;
            rt.state = SignalState::Green;
            rt.state_elapsed_ms = 0;
            if (!intersections.back().phases.empty()) {
                rt.green_ms = static_cast<std::int64_t>(intersections.back().phases.front().default_green_s) * 1000LL;
            }
            intersection_runtime.push_back(std::move(rt));
        }

        for (std::size_t i = 0; i < network.roads.size(); ++i) {
            RoadRuntime rr;
            rr.road_id = network.roads[i].id;
            rr.capacity = network.roads[i].capacity();
            road_lookup.insert(rr.road_id, static_cast<int>(i));
            road_runtime.push_back(rr);
        }

        explicit_schedule = config.explicit_arrivals;
        std::stable_sort(explicit_schedule.begin(), explicit_schedule.end(),
                         [](const ExplicitArrival& a, const ExplicitArrival& b) {
                             return a.time_ms < b.time_ms;
                         });
        use_explicit_arrivals = !explicit_schedule.empty();
        if (!use_explicit_arrivals && config.arrival_rate_per_minute > 0.0) {
            schedule_next_random_arrival();
        }

        switch (config.strategy) {
            case SignalStrategy::FixedTime:
                strategy = std::make_unique<strategies::FixedTimeStrategy>();
                break;
            case SignalStrategy::Adaptive:
                strategy = std::make_unique<strategies::AdaptiveStrategy>();
                break;
            case SignalStrategy::EmergencyPriority:
                strategy = std::make_unique<strategies::EmergencyPriorityStrategy>();
                break;
        }
        active_strategy_name = strategy->name();
        vehicles.reserve(64);
    }

    void schedule_next_random_arrival() {
        const double mean_ms = 60000.0 / config.arrival_rate_per_minute;
        double u = rng.next_unit();
        u = std::max(1e-12, std::min(1.0 - 1e-12, u));
        const double interval = -std::log(1.0 - u) * mean_ms;
        if (next_random_arrival_ms < 0.0) {
            next_random_arrival_ms = interval;
        } else {
            next_random_arrival_ms += interval;
        }
    }

    // -------------------------------------------------------------- lifecycle
    VehicleType pick_vehicle_type(double u) const {
        const auto& mix = config.vehicle_mix;
        double cumulative = 0.0;
        for (std::size_t i = 0; i < mix.size(); ++i) {
            cumulative += mix[i];
            if (u < cumulative) return static_cast<VehicleType>(i);
        }
        // Fall back to the last type with positive probability.
        for (std::size_t i = mix.size(); i-- > 0;) {
            if (mix[i] > 0.0) return static_cast<VehicleType>(i);
        }
        return VehicleType::Car;
    }

    void spawn_vehicle(VehicleType type, std::size_t route_index) {
        if (network.routes.empty()) return;
        const RouteDefinition& route = network.routes[route_index % network.routes.size()];
        if (route.road_ids.empty()) return;

        Vehicle vehicle;
        vehicle.id = ++vehicle_sequence;
        vehicle.type = type;
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%s-%04lld", vehicle_prefix(type).c_str(),
                      vehicle.id);
        vehicle.code = buffer;
        vehicle.priority_score = config.priority_scores[static_cast<std::size_t>(type)];
        vehicle.route_road_ids = route.road_ids;
        vehicle.route_index = 0;
        vehicle.current_road_id = 0;
        vehicle.current_intersection_id = 0;
        vehicle.status = VehicleStatus::Scheduled;
        vehicle.spawned_at_ms = sim_time_ms;
        vehicle.position_pct = 0.0;
        const Road* first_road = find_road(network, route.road_ids.front());
        vehicle.speed_kmh = first_road != nullptr ? first_road->speed_limit_kmh : 40.0;

        vehicles.push_back(vehicle);
        vehicle_lookup.insert(vehicle.id, vehicles.size() - 1);

        emit(EventType::VehicleSpawned, vehicle.code + " (" + std::string(to_string(type)) +
                                            ") scheduled on route " + route.code,
             {{"vehicle_code", vehicle.code},
              {"vehicle_type", to_string(type)},
              {"route_code", route.code},
              {"priority_score", vehicle.priority_score}});
        add_trace("ARRIVAL", "VEHICLE_SPAWNED",
                  vehicle.code + " scheduled on route " + route.code,
                  {{"vehicle_code", vehicle.code}, {"route", route.code}});
    }

    void spawn_due_arrivals() {
        if (use_explicit_arrivals) {
            while (explicit_cursor < explicit_schedule.size() &&
                   explicit_schedule[explicit_cursor].time_ms <= sim_time_ms) {
                const ExplicitArrival& arrival = explicit_schedule[explicit_cursor++];
                spawn_vehicle(arrival.type, arrival.route_index);
            }
            return;
        }
        while (next_random_arrival_ms >= 0.0 && next_random_arrival_ms <= static_cast<double>(sim_time_ms)) {
            const VehicleType type = pick_vehicle_type(rng.next_unit());
            const std::size_t route_index =
                static_cast<std::size_t>(rng.next_u64() % network.routes.size());
            spawn_vehicle(type, route_index);
            schedule_next_random_arrival();
        }
    }

    void admit_scheduled_vehicles() {
        for (std::size_t i = 0; i < vehicles.size(); ++i) {
            Vehicle& vehicle = vehicles[i];
            if (vehicle.status != VehicleStatus::Scheduled) continue;
            if (vehicle.route_road_ids.empty()) continue;
            const Road* road = find_road(network, vehicle.route_road_ids.front());
            if (road == nullptr) continue;
            const int* road_idx = road_lookup.find(road->id);
            if (road_idx == nullptr) continue;
            RoadRuntime& rr = road_runtime[static_cast<std::size_t>(*road_idx)];
            if (rr.vehicle_count < rr.capacity) {
                rr.vehicle_count++;
                vehicle.status = VehicleStatus::Approaching;
                vehicle.current_road_id = road->id;
                vehicle.current_intersection_id = 0;
                vehicle.position_pct = 0.0;
                vehicle.speed_kmh = road->speed_limit_kmh;
                emit(EventType::VehicleAdmitted, vehicle.code + " admitted to " + road->code,
                     {{"vehicle_code", vehicle.code}, {"road_id", road->id}});
                add_trace("ARRIVAL", "VEHICLE_ADMITTED", vehicle.code + " admitted to " + road->code,
                          {{"vehicle_code", vehicle.code}, {"road_id", road->id}});
            } else if (!vehicle.blocked_reported) {
                vehicle.blocked_reported = true;
                emit(EventType::VehicleBlocked, vehicle.code + " held: " + road->code + " is at capacity",
                     {{"vehicle_code", vehicle.code},
                      {"road_id", road->id},
                      {"reason", "ROAD_CAPACITY"}});
                add_trace("ARRIVAL", "VEHICLE_BLOCKED",
                          vehicle.code + " held because " + road->code + " is at capacity",
                          {{"vehicle_code", vehicle.code}, {"road_id", road->id}});
            }
        }
    }

    void complete_vehicle(Vehicle& vehicle, RoadRuntime* road_runtime_ptr) {
        if (road_runtime_ptr != nullptr && road_runtime_ptr->vehicle_count > 0) {
            road_runtime_ptr->vehicle_count--;
        }
        vehicle.status = VehicleStatus::Completed;
        vehicle.completed_at_ms = sim_time_ms;
        vehicle.current_road_id = 0;
        vehicle.current_intersection_id = 0;
        const std::int64_t travel_ms = sim_time_ms - vehicle.spawned_at_ms;
        emit(EventType::VehicleCompleted,
             vehicle.code + " completed its route in " + std::to_string(travel_ms) + " ms",
             {{"vehicle_code", vehicle.code},
              {"travel_time_ms", travel_ms},
              {"wait_ms", vehicle.cumulative_wait_ms}});
        add_trace("MOVEMENT", "VEHICLE_COMPLETED",
                  vehicle.code + " completed its route in " + std::to_string(travel_ms) + " ms",
                  {{"vehicle_code", vehicle.code}, {"travel_time_ms", travel_ms}});
        // Credit throughput to the final road's destination intersection.
        if (!vehicle.route_road_ids.empty()) {
            const Road* last_road = find_road(network, vehicle.route_road_ids.back());
            if (last_road != nullptr) {
                const int* ix = intersection_lookup.find(last_road->to_intersection_id);
                if (ix != nullptr) intersection_runtime[static_cast<std::size_t>(*ix)].completed_through++;
            }
        }
    }

    void advance_vehicles() {
        // 1. Vehicles crossing an intersection finish crossing, then start the
        //    next road.
        for (Vehicle& vehicle : vehicles) {
            if (vehicle.status != VehicleStatus::Crossing) continue;
            if (sim_time_ms - vehicle.crossing_started_at_ms >= kCrossingDurationMs) {
                vehicle.status = VehicleStatus::Approaching;
                vehicle.position_pct = 0.0;
                vehicle.current_intersection_id = 0;
                add_trace("MOVEMENT", "CROSSING_COMPLETED",
                          vehicle.code + " finished crossing and is approaching road " +
                              std::to_string(vehicle.current_road_id),
                          {{"vehicle_code", vehicle.code}, {"road_id", vehicle.current_road_id}});
            }
        }

        // 2. Vehicles approaching the end of their current road.
        for (std::size_t i = 0; i < vehicles.size(); ++i) {
            Vehicle& vehicle = vehicles[i];
            if (vehicle.status != VehicleStatus::Approaching) continue;
            const Road* road = find_road(network, vehicle.current_road_id);
            if (road == nullptr) continue;
            const int* road_idx = road_lookup.find(road->id);
            if (road_idx == nullptr) continue;
            RoadRuntime& rr = road_runtime[static_cast<std::size_t>(*road_idx)];

            const double speed_mps = road->speed_limit_kmh * 1000.0 / 3600.0;
            const double travel_ms = road->length_m / std::max(0.1, speed_mps) * 1000.0;
            vehicle.position_pct += (static_cast<double>(config.tick_ms) / travel_ms) * 100.0;
            if (vehicle.position_pct < 100.0) continue;
            vehicle.position_pct = 100.0;

            // Reached the destination (last road of the route).
            if (vehicle.route_index + 1 >= vehicle.route_road_ids.size()) {
                complete_vehicle(vehicle, &rr);
                continue;
            }

            // Otherwise the vehicle must queue at the next intersection.
            const int intersection_id = road->to_intersection_id;
            const int* ix = intersection_lookup.find(intersection_id);
            if (ix == nullptr) continue;
            const Intersection& intersection = intersections[static_cast<std::size_t>(*ix)];
            IntersectionRuntime& rt = intersection_runtime[static_cast<std::size_t>(*ix)];
            const std::string approach_text = approach_for_arrival(network, intersection_id, road->id);
            const int approach = approach_index(approach_text);
            if (approach < 0) continue;

            auto& queue = rt.queues[static_cast<std::size_t>(approach)];
            if (queue.size() >= static_cast<std::size_t>(intersection.max_queue_length)) {
                if (!vehicle.blocked_reported) {
                    vehicle.blocked_reported = true;
                    emit(EventType::VehicleBlocked,
                         vehicle.code + " held at " + intersection.code + ": approach " +
                             approach_text + " queue is full",
                         {{"vehicle_code", vehicle.code},
                          {"intersection_id", intersection_id},
                          {"approach", approach_text},
                          {"reason", "QUEUE_FULL"}});
                    add_trace("QUEUE", "VEHICLE_BLOCKED",
                              vehicle.code + " held because approach " + approach_text + " at " +
                                  intersection.code + " is full",
                              {{"vehicle_code", vehicle.code}, {"intersection_id", intersection_id}});
                }
                continue;
            }

            // Leave the road and join the approach queue.
            if (rr.vehicle_count > 0) rr.vehicle_count--;
            vehicle.current_road_id = 0;
            vehicle.current_intersection_id = intersection_id;
            vehicle.approach_index = approach;
            vehicle.status = VehicleStatus::Waiting;
            vehicle.blocked_reported = false;
            vehicle.position_pct = 100.0;
            queue.push(vehicle.id);

            const int queue_length = static_cast<int>(queue.size());
            rt.max_queue_observed = std::max(rt.max_queue_observed, queue_length);
            max_queue_observed_global = std::max(max_queue_observed_global, queue_length);
            if (is_emergency_vehicle(vehicle.type)) {
                rt.emergency_count[static_cast<std::size_t>(approach)]++;
                rt.emergency_priority[static_cast<std::size_t>(approach)] =
                    std::max(rt.emergency_priority[static_cast<std::size_t>(approach)],
                             vehicle.priority_score);
            }
            emit(EventType::VehicleQueued,
                 vehicle.code + " joined " + approach_text + " approach at " + intersection.code +
                     " (queue=" + std::to_string(queue_length) + ")",
                 {{"vehicle_code", vehicle.code},
                  {"intersection_id", intersection_id},
                  {"approach", approach_text},
                  {"queue_length", queue_length}});
            add_trace("QUEUE", "VEHICLE_QUEUED",
                      vehicle.code + " queued on " + approach_text + " approach at " +
                          intersection.code,
                      {{"vehicle_code", vehicle.code},
                       {"intersection_id", intersection_id},
                       {"approach", approach_text},
                       {"queue_length", queue_length}});
        }
    }

    void register_emergency_requests() {
        for (Vehicle& vehicle : vehicles) {
            if (vehicle.status != VehicleStatus::Waiting) continue;
            if (!is_emergency_vehicle(vehicle.type) || vehicle.emergency_request_open) continue;
            const int* ix = intersection_lookup.find(vehicle.current_intersection_id);
            if (ix == nullptr) continue;
            const Intersection& intersection = intersections[static_cast<std::size_t>(*ix)];
            const int phase_index = phase_serving_approach(intersection, vehicle.approach_index);
            if (phase_index < 0) continue;
            const SignalPhase& phase = intersection.phases[static_cast<std::size_t>(phase_index)];

            EmergencyRequest request;
            request.intersection_id = intersection.id;
            request.intersection_index = *ix;
            request.phase_index = phase_index;
            request.approach = vehicle.approach_index;
            request.vehicle_id = vehicle.id;
            request.priority = vehicle.priority_score;
            request.requested_at_ms = sim_time_ms;
            emergency_requests.push(request);
            vehicle.emergency_request_open = true;

            emit(EventType::EmergencyPriorityRequested,
                 vehicle.code + " requested phase '" + phase.name + "' at " + intersection.code,
                 {{"vehicle_code", vehicle.code},
                  {"intersection_id", intersection.id},
                  {"requested_phase_id", phase.id},
                  {"requested_phase_name", phase.name},
                  {"approach", approach_name(vehicle.approach_index)},
                  {"priority", vehicle.priority_score}});
            add_trace("PRIORITY", "EMERGENCY_PRIORITY_REQUESTED",
                      vehicle.code + " requested phase '" + phase.name + "' at " + intersection.code,
                      {{"vehicle_code", vehicle.code},
                       {"intersection_id", intersection.id},
                       {"requested_phase_id", phase.id},
                       {"priority", vehicle.priority_score}});
        }
    }

    void clean_stale_requests() {
        while (!emergency_requests.empty()) {
            const EmergencyRequest* top = emergency_requests.top();
            if (top == nullptr) break;
            const Vehicle* vehicle = find_vehicle_by_id(top->vehicle_id);
            if (vehicle == nullptr || vehicle->status != VehicleStatus::Waiting ||
                !vehicle->emergency_request_open) {
                emergency_requests.pop();
                continue;
            }
            break;
        }
    }

    const Vehicle* find_vehicle_by_id(long long id) const {
        const std::size_t* index = vehicle_lookup.find(id);
        if (index == nullptr || *index >= vehicles.size()) return nullptr;
        return &vehicles[*index];
    }

    IntersectionDecisionView build_decision_view(std::size_t ix) {
        const Intersection& intersection = intersections[ix];
        const IntersectionRuntime& rt = intersection_runtime[ix];
        IntersectionDecisionView view;
        view.intersection_id = intersection.id;
        view.current_phase_index = static_cast<int>(rt.active_phase);
        for (std::int64_t a = 0; a < kApproachCount; ++a) {
            const auto& queue = rt.queues[static_cast<std::size_t>(a)];
            view.queue_lengths[static_cast<std::size_t>(a)] = static_cast<int>(queue.size());
            view.emergency_priorities[static_cast<std::size_t>(a)] =
                rt.emergency_count[static_cast<std::size_t>(a)] > 0
                    ? rt.emergency_priority[static_cast<std::size_t>(a)]
                    : 0;
        }
        // Consume the custom priority queue: drop stale requests, then expose
        // the top pending request for this intersection to the strategy.
        clean_stale_requests();
        if (const EmergencyRequest* top = emergency_requests.top()) {
            if (top->intersection_id == intersection.id) {
                view.preferred_approach = top->approach;
                view.preferred_priority = top->priority;
            }
        }
        // Waiting time totals per approach, computed from the vehicles.
        for (const Vehicle& vehicle : vehicles) {
            if (vehicle.status == VehicleStatus::Waiting &&
                vehicle.current_intersection_id == intersection.id && vehicle.approach_index >= 0 &&
                vehicle.approach_index < kApproachCount) {
                view.wait_totals_ms[static_cast<std::size_t>(vehicle.approach_index)] +=
                    vehicle.cumulative_wait_ms;
            }
        }
        for (std::size_t p = 0; p < intersection.phases.size(); ++p) {
            const SignalPhase& phase = intersection.phases[p];
            IntersectionDecisionView::PhaseInfo info;
            info.phase_index = static_cast<int>(p);
            info.phase_id = phase.id;
            info.name = phase.name;
            info.min_green_s = phase.min_green_s;
            info.default_green_s = phase.default_green_s;
            info.max_green_s = phase.max_green_s;
            info.yellow_s = phase.yellow_s;
            info.all_red_s = phase.all_red_s;
            for (const std::string& served : phase.served_approaches) {
                const int idx = approach_index(served);
                if (idx >= 0) info.served_approach_indices.push_back(idx);
            }
            view.phases.push_back(std::move(info));
        }
        return view;
    }

    void transition_state(IntersectionRuntime& rt, const Intersection& intersection,
                          SignalState next_state, const std::string& reason_code,
                          const std::string& reason, const json& extra = json::object()) {
        const SignalState previous = rt.state;
        const SignalPhase& phase = intersection.phases[rt.active_phase];
        json details = extra;
        details["intersection_id"] = intersection.id;
        details["intersection_code"] = intersection.code;
        details["previous_state"] = to_string(previous);
        details["current_state"] = to_string(next_state);
        details["active_phase_id"] = phase.id;
        details["active_phase_name"] = phase.name;
        details["reason_code"] = reason_code;
        emit(EventType::SignalStateChanged,
             intersection.code + ": " + std::string(to_string(previous)) + " -> " +
                 std::string(to_string(next_state)) + " (phase '" + phase.name + "')",
             details);
        add_trace("SIGNAL", "SIGNAL_STATE_CHANGED",
                  intersection.code + ": " + std::string(to_string(previous)) + " -> " +
                      std::string(to_string(next_state)) + " (" + reason + ")",
                  details);
        rt.state = next_state;
        rt.state_elapsed_ms = 0;
    }

    void update_signals() {
        for (std::size_t ix = 0; ix < intersections.size(); ++ix) {
            const Intersection& intersection = intersections[ix];
            IntersectionRuntime& rt = intersection_runtime[ix];
            if (intersection.phases.empty()) continue;
            rt.state_elapsed_ms += config.tick_ms;
            const SignalPhase& active = intersection.phases[rt.active_phase];

            if (rt.state == SignalState::Green) {
                const std::int64_t min_green_ms = static_cast<std::int64_t>(active.min_green_s) * 1000LL;
                bool emergency_preempt = false;
                if (config.strategy == SignalStrategy::EmergencyPriority &&
                    rt.state_elapsed_ms >= min_green_ms) {
                    for (int a = 0; a < kApproachCount; ++a) {
                        if (rt.emergency_count[static_cast<std::size_t>(a)] > 0 &&
                            !phase_serves(active, a)) {
                            emergency_preempt = true;
                            break;
                        }
                    }
                }
                if (rt.state_elapsed_ms >= rt.green_ms || emergency_preempt) {
                    const std::string code =
                        emergency_preempt ? "EMERGENCY_GREEN_TRUNCATED" : "FIXED_GREEN_EXPIRED";
                    const std::string reason =
                        emergency_preempt
                            ? "emergency vehicle waiting on another approach after minimum green"
                            : "configured green duration elapsed";
                    transition_state(rt, intersection, SignalState::Yellow, code, reason,
                                     {{"green_elapsed_ms", rt.state_elapsed_ms},
                                      {"configured_green_ms", rt.green_ms}});
                }
            } else if (rt.state == SignalState::Yellow) {
                if (rt.state_elapsed_ms >= static_cast<std::int64_t>(active.yellow_s) * 1000LL) {
                    transition_state(rt, intersection, SignalState::AllRed, "YELLOW_EXPIRED",
                                     "yellow interval elapsed",
                                     {{"yellow_ms", static_cast<std::int64_t>(active.yellow_s) * 1000LL}});
                }
            } else if (rt.state == SignalState::AllRed) {
                if (rt.state_elapsed_ms >= static_cast<std::int64_t>(active.all_red_s) * 1000LL) {
                    const IntersectionDecisionView view = build_decision_view(ix);
                    SignalDecision decision = strategy->decide(view, config);

                    // Defensive validation: the engine owns transition safety.
                    int selected = decision.desired_phase_index;
                    if (selected < 0 || selected >= static_cast<int>(intersection.phases.size())) {
                        selected = static_cast<int>((rt.active_phase + 1) % intersection.phases.size());
                        decision.reason_code = "INVALID_DECISION_FALLBACK";
                        decision.reason = "Strategy returned an out-of-range phase; fixed cycle used";
                    }
                    const SignalPhase& next_phase = intersection.phases[static_cast<std::size_t>(selected)];
                    const std::int64_t min_ms = static_cast<std::int64_t>(next_phase.min_green_s) * 1000LL;
                    const std::int64_t max_ms = static_cast<std::int64_t>(next_phase.max_green_s) * 1000LL;
                    const std::int64_t green_ms = std::max(min_ms, std::min(max_ms, decision.green_ms));

                    const int previous_phase = static_cast<int>(rt.active_phase);
                    json details;
                    try {
                        details = json::parse(decision.details_json.empty() ? "{}" : decision.details_json);
                    } catch (...) {
                        details = json::object();
                    }
                    details["strategy"] = active_strategy_name;
                    details["intersection_id"] = intersection.id;
                    details["previous_phase_index"] = previous_phase;
                    details["previous_phase_name"] = intersection.phases[rt.active_phase].name;
                    details["selected_phase_index"] = selected;
                    details["selected_phase_id"] = next_phase.id;
                    details["selected_phase_name"] = next_phase.name;
                    details["requested_green_ms"] = decision.green_ms;
                    details["green_ms"] = green_ms;
                    details["green_s"] = green_ms / 1000;
                    details["reason_code"] = decision.reason_code;
                    details["reason"] = decision.reason;

                    emit(EventType::SignalPhaseSelected,
                         intersection.code + ": " + decision.reason, details);
                    add_trace("SIGNAL", "SIGNAL_PHASE_SELECTED",
                              intersection.code + ": " + decision.reason, details);

                    rt.active_phase = static_cast<std::size_t>(selected);
                    rt.green_ms = green_ms;
                    rt.state = SignalState::Green;
                    rt.state_elapsed_ms = 0;
                    // Allow the first release immediately on the new green.
                    rt.last_release_ms = sim_time_ms - kReleaseIntervalMs;

                    json state_details = details;
                    state_details["previous_state"] = to_string(SignalState::AllRed);
                    state_details["current_state"] = to_string(SignalState::Green);
                    state_details["active_phase_id"] = next_phase.id;
                    state_details["active_phase_name"] = next_phase.name;
                    emit(EventType::SignalStateChanged,
                         intersection.code + ": ALL_RED -> GREEN (phase '" + next_phase.name + "')",
                         state_details);
                    add_trace("SIGNAL", "SIGNAL_STATE_CHANGED",
                              intersection.code + ": ALL_RED -> GREEN (phase '" + next_phase.name +
                                  "', " + std::to_string(green_ms / 1000) + "s)",
                              state_details);
                }
            }
        }
    }

    void recompute_emergency_priority(IntersectionRuntime& rt, int intersection_id, int approach) {
        int max_priority = 0;
        int count = 0;
        for (const Vehicle& vehicle : vehicles) {
            if (vehicle.status == VehicleStatus::Waiting &&
                vehicle.current_intersection_id == intersection_id &&
                vehicle.approach_index == approach && is_emergency_vehicle(vehicle.type)) {
                ++count;
                max_priority = std::max(max_priority, vehicle.priority_score);
            }
        }
        rt.emergency_count[static_cast<std::size_t>(approach)] = count;
        rt.emergency_priority[static_cast<std::size_t>(approach)] = max_priority;
    }

    void release_from_queue(IntersectionRuntime& rt, const Intersection& intersection, int approach) {
        auto& queue = rt.queues[static_cast<std::size_t>(approach)];
        const auto vehicle_id = queue.pop();
        if (!vehicle_id.has_value()) return;
        Vehicle* vehicle = find_vehicle(*vehicle_id);
        if (vehicle == nullptr) return;

        const SignalPhase& active = intersection.phases[rt.active_phase];
        if (is_emergency_vehicle(vehicle->type)) {
            recompute_emergency_priority(rt, intersection.id, approach);
        }
        if (vehicle->emergency_request_open) {
            vehicle->emergency_request_open = false;
            emit(EventType::EmergencyPriorityServed,
                 vehicle->code + " cleared " + intersection.code + " on phase '" + active.name + "'",
                 {{"vehicle_code", vehicle->code},
                  {"intersection_id", intersection.id},
                  {"phase_id", active.id},
                  {"phase_name", active.name},
                  {"wait_ms", vehicle->cumulative_wait_ms}});
            add_trace("PRIORITY", "EMERGENCY_PRIORITY_SERVED",
                      vehicle->code + " cleared " + intersection.code + " on phase '" + active.name + "'",
                      {{"vehicle_code", vehicle->code},
                       {"intersection_id", intersection.id},
                       {"phase_id", active.id}});
        }

        const std::int64_t wait_ms = vehicle->cumulative_wait_ms;
        vehicle->approach_index = -1;
        vehicle->route_index++;
        vehicle->current_road_id = vehicle->route_road_ids[vehicle->route_index];
        vehicle->status = VehicleStatus::Crossing;
        vehicle->crossing_started_at_ms = sim_time_ms;
        vehicle->position_pct = 0.0;
        if (const Road* next_road = find_road(network, vehicle->current_road_id)) {
            vehicle->speed_kmh = next_road->speed_limit_kmh;
            const int* road_idx = road_lookup.find(next_road->id);
            if (road_idx != nullptr) {
                road_runtime[static_cast<std::size_t>(*road_idx)].vehicle_count++;
            }
        }

        emit(EventType::VehicleReleased,
             vehicle->code + " released at " + intersection.code + " on phase '" + active.name + "'",
             {{"vehicle_code", vehicle->code},
              {"intersection_id", intersection.id},
              {"phase_id", active.id},
              {"phase_name", active.name},
              {"wait_ms", wait_ms},
              {"next_road_id", vehicle->current_road_id}});
        add_trace("MOVEMENT", "VEHICLE_RELEASED",
                  vehicle->code + " released at " + intersection.code + " on GREEN phase '" +
                      active.name + "'",
                  {{"vehicle_code", vehicle->code},
                   {"intersection_id", intersection.id},
                   {"phase_id", active.id},
                   {"wait_ms", wait_ms}});
    }

    void release_vehicles() {
        for (std::size_t ix = 0; ix < intersections.size(); ++ix) {
            IntersectionRuntime& rt = intersection_runtime[ix];
            if (rt.state != SignalState::Green) continue;
            if (sim_time_ms - rt.last_release_ms < kReleaseIntervalMs) continue;
            const Intersection& intersection = intersections[ix];
            if (intersection.phases.empty()) continue;
            const SignalPhase& active = intersection.phases[rt.active_phase];
            bool released_any = false;
            for (int a = 0; a < kApproachCount; ++a) {
                if (!phase_serves(active, a)) continue;
                const std::size_t before = rt.queues[static_cast<std::size_t>(a)].size();
                release_from_queue(rt, intersection, a);
                if (rt.queues[static_cast<std::size_t>(a)].size() < before) released_any = true;
            }
            if (released_any) rt.last_release_ms = sim_time_ms;
        }
    }

    void update_waiting_times() {
        for (Vehicle& vehicle : vehicles) {
            if (vehicle.status == VehicleStatus::Waiting) {
                vehicle.cumulative_wait_ms += config.tick_ms;
            }
        }
    }

    SimulationMetrics compute_metrics() const {
        SimulationMetrics metrics;
        metrics.total_vehicles = static_cast<int>(vehicles.size());
        double wait_sum = 0.0;
        int wait_count = 0;
        double travel_sum = 0.0;
        int cancelled = 0;
        for (const Vehicle& vehicle : vehicles) {
            switch (vehicle.status) {
                case VehicleStatus::Completed:
                    metrics.completed_vehicles++;
                    travel_sum += static_cast<double>(vehicle.completed_at_ms - vehicle.spawned_at_ms);
                    break;
                case VehicleStatus::Cancelled:
                    cancelled++;
                    break;
                default:
                    break;
            }
            // Average wait covers every vehicle that waited at least one tick
            // plus every completed vehicle (a completed vehicle with no stop
            // contributes 0 ms). Incomplete, never-queued vehicles are excluded.
            if (vehicle.status == VehicleStatus::Completed || vehicle.cumulative_wait_ms > 0) {
                wait_sum += static_cast<double>(vehicle.cumulative_wait_ms);
                ++wait_count;
            }
            if (vehicle.status == VehicleStatus::Waiting) metrics.queued_vehicles++;
            if (vehicle.status == VehicleStatus::Approaching || vehicle.status == VehicleStatus::Crossing)
                metrics.active_vehicles++;
        }
        metrics.active_vehicles += metrics.queued_vehicles;
        metrics.average_wait_ms = wait_count > 0 ? wait_sum / wait_count : 0.0;
        metrics.max_queue_length = max_queue_observed_global;
        if (sim_time_ms > 0) {
            const double minutes = static_cast<double>(sim_time_ms) / 60000.0;
            metrics.throughput_per_minute =
                minutes > 0.0 ? static_cast<double>(metrics.completed_vehicles) / minutes : 0.0;
        }
        metrics.average_travel_time_ms =
            metrics.completed_vehicles > 0
                ? travel_sum / static_cast<double>(metrics.completed_vehicles)
                : 0.0;
        // Transparency formula (also documented in API docs and the UI):
        // congestion_score = 100 * (0.6 * min(1, max_queue/30) + 0.4 * min(1, avg_wait_ms/60000))
        const double q = clamp01(static_cast<double>(max_queue_observed_global) / kMaxQueueReference);
        const double w = clamp01(metrics.average_wait_ms / kWaitReferenceMs);
        metrics.congestion_score = std::round(100.0 * (0.6 * q + 0.4 * w) * 10.0) / 10.0;
        (void)cancelled;
        return metrics;
    }

    void record_samples() {
        const std::int64_t current_second = sim_time_ms / 1000;
        if (sim_time_ms < 1000 || current_second <= last_sample_second) return;
        last_sample_second = current_second;

        MetricsSample sample;
        sample.sim_time_ms = sim_time_ms;
        sample.active_vehicles = current_metrics.active_vehicles;
        sample.queued_vehicles = current_metrics.queued_vehicles;
        sample.completed_vehicles = current_metrics.completed_vehicles;
        sample.average_wait_ms = current_metrics.average_wait_ms;
        sample.congestion_score = current_metrics.congestion_score;
        samples.push_back(sample);

        for (std::size_t ix = 0; ix < intersections.size(); ++ix) {
            const Intersection& intersection = intersections[ix];
            const IntersectionRuntime& rt = intersection_runtime[ix];
            IntersectionSample is;
            is.intersection_id = intersection.id;
            is.sim_time_ms = sim_time_ms;
            int queued = 0;
            for (int a = 0; a < kApproachCount; ++a) {
                queued += static_cast<int>(rt.queues[static_cast<std::size_t>(a)].size());
            }
            is.queued_count = queued;
            is.max_queue_length = rt.max_queue_observed;
            is.throughput_count = rt.completed_through;

            double wait_sum = 0.0;
            int wait_count = 0;
            int max_wait = 0;
            double speed_sum = 0.0;
            int speed_count = 0;
            int vehicle_count = queued;
            for (const Vehicle& vehicle : vehicles) {
                if (vehicle.status == VehicleStatus::Waiting &&
                    vehicle.current_intersection_id == intersection.id) {
                    wait_sum += static_cast<double>(vehicle.cumulative_wait_ms);
                    max_wait = std::max(max_wait, static_cast<int>(vehicle.cumulative_wait_ms));
                    ++wait_count;
                }
                if (vehicle.status == VehicleStatus::Crossing &&
                    vehicle.current_intersection_id == intersection.id) {
                    ++vehicle_count;
                }
                if (vehicle.status == VehicleStatus::Approaching) {
                    const Road* road = find_road(network, vehicle.current_road_id);
                    if (road != nullptr && road->to_intersection_id == intersection.id) {
                        speed_sum += vehicle.speed_kmh;
                        ++speed_count;
                    }
                }
            }
            is.vehicle_count = vehicle_count;
            is.average_wait_ms = wait_count > 0 ? wait_sum / wait_count : 0.0;
            is.max_wait_ms = max_wait;
            is.average_speed_kmh = speed_count > 0 ? speed_sum / speed_count : 0.0;
            const double q = clamp01(static_cast<double>(queued) /
                                     static_cast<double>(std::max(1, intersection.max_queue_length)));
            const double w = clamp01(is.average_wait_ms / kWaitReferenceMs);
            is.congestion_score = std::round(100.0 * (0.6 * q + 0.4 * w) * 10.0) / 10.0;
            intersection_samples.push_back(is);
        }
    }

    void finalise_tick() {
        current_metrics = compute_metrics();
        const bool new_sample = (sim_time_ms / 1000) > last_sample_second;
        record_samples();
        if (new_sample) {
            emit(EventType::MetricsSnapshotCreated,
                 "Metrics snapshot at t=" + std::to_string(sim_time_ms) + " ms: completed=" +
                     std::to_string(current_metrics.completed_vehicles) + ", queued=" +
                     std::to_string(current_metrics.queued_vehicles) + ", congestion=" +
                     std::to_string(current_metrics.congestion_score),
                 {{"completed_vehicles", current_metrics.completed_vehicles},
                  {"queued_vehicles", current_metrics.queued_vehicles},
                  {"congestion_score", current_metrics.congestion_score}});
        }
        if (sim_time_ms >= config.duration_limit_ms && status != SimulationStatus::Stopped) {
            status = SimulationStatus::Completed;
            add_trace("METRICS", "RUN_COMPLETED",
                      "Run reached its duration limit at " + std::to_string(sim_time_ms) + " ms",
                      {{"sim_time_ms", sim_time_ms},
                       {"completed_vehicles", current_metrics.completed_vehicles}});
        }
    }

    // ------------------------------------------------------------- snapshot
    SimulationSnapshot make_snapshot() const {
        SimulationSnapshot snap;
        snap.run_id = run_id;
        snap.status = status;
        snap.sim_time_ms = sim_time_ms;
        snap.metrics = current_metrics;

        for (std::size_t ix = 0; ix < intersections.size(); ++ix) {
            const Intersection& intersection = intersections[ix];
            const IntersectionRuntime& rt = intersection_runtime[ix];
            IntersectionView view;
            view.id = intersection.id;
            view.code = intersection.code;
            view.name = intersection.name;
            view.zone_name = intersection.zone_name;
            view.x = intersection.x;
            view.y = intersection.y;
            view.signal_state = rt.state;
            view.phase_elapsed_ms = rt.state_elapsed_ms;
            if (!intersection.phases.empty()) {
                const SignalPhase& active = intersection.phases[rt.active_phase];
                view.active_phase_id = active.id;
                view.active_phase_name = active.name;
            }
            for (int a = 0; a < kApproachCount; ++a) {
                const int count = static_cast<int>(rt.queues[static_cast<std::size_t>(a)].size());
                view.approach_queues.push_back({approach_name(a), count});
                view.queued_vehicle_count += count;
                view.emergency_request_count += rt.emergency_count[static_cast<std::size_t>(a)];
            }
            for (std::size_t p = 0; p < intersection.phases.size(); ++p) {
                const SignalPhase& phase = intersection.phases[p];
                PhaseView phase_view;
                phase_view.id = phase.id;
                phase_view.phase_order = phase.phase_order;
                phase_view.name = phase.name;
                phase_view.state = (p == rt.active_phase) ? rt.state : SignalState::Red;
                int queued = 0;
                for (int a = 0; a < kApproachCount; ++a) {
                    if (phase_serves(phase, a)) {
                        queued += static_cast<int>(rt.queues[static_cast<std::size_t>(a)].size());
                    }
                }
                phase_view.queued_vehicle_count = queued;
                view.phases.push_back(std::move(phase_view));
            }
            snap.intersections.push_back(std::move(view));
        }

        for (std::size_t i = 0; i < network.roads.size(); ++i) {
            const Road& road = network.roads[i];
            const RoadRuntime& rr = road_runtime[i];
            RoadView view;
            view.id = road.id;
            view.code = road.code;
            view.from_intersection_id = road.from_intersection_id;
            view.to_intersection_id = road.to_intersection_id;
            view.vehicle_count = rr.vehicle_count;
            view.capacity = rr.capacity;
            snap.roads.push_back(std::move(view));
        }

        const std::size_t limit = std::min(vehicles.size(), kMaxVehicleViews);
        snap.vehicles.reserve(limit);
        for (std::size_t i = 0; i < limit; ++i) {
            const Vehicle& vehicle = vehicles[i];
            VehicleView view;
            view.code = vehicle.code;
            view.type = vehicle.type;
            view.priority_score = vehicle.priority_score;
            view.status = vehicle.status;
            view.current_road_id = vehicle.current_road_id;
            view.current_intersection_id = vehicle.current_intersection_id;
            view.position_pct = vehicle.position_pct;
            view.cumulative_wait_ms = vehicle.cumulative_wait_ms;
            view.emergency = is_emergency_vehicle(vehicle.type);
            snap.vehicles.push_back(std::move(view));
        }
        return snap;
    }

    // ------------------------------------------------------------------ step
    StepResult do_step() {
        StepResult result;
        if (status == SimulationStatus::Completed || status == SimulationStatus::Stopped ||
            status == SimulationStatus::Interrupted) {
            result.state = make_snapshot();
            return result;
        }
        trace.clear();
        const std::size_t first_event_count = events.size();

        sim_time_ms += config.tick_ms;
        tick_count++;

        // 1. Deterministic arrivals.
        spawn_due_arrivals();
        // 2. Road admission (deferred vehicles retry each tick).
        admit_scheduled_vehicles();
        // 3. Vehicle movement along roads and queue admission.
        advance_vehicles();
        // 4. Emergency priority requests.
        register_emergency_requests();
        // 5. Signal state transitions and strategy decisions.
        update_signals();
        // 6. Release queued vehicles on green.
        release_vehicles();
        // 7. Accumulate waiting time for vehicles still queued.
        update_waiting_times();
        // 8. Metrics, samples, duration limit.
        finalise_tick();

        last_trace = trace;
        result.state = make_snapshot();
        result.new_events.assign(events.begin() + static_cast<std::ptrdiff_t>(first_event_count),
                                 events.end());
        result.trace = trace;
        return result;
    }
};

// ---------------------------------------------------------------------------
// Public engine facade
// ---------------------------------------------------------------------------
TrafficSimulationEngine::TrafficSimulationEngine(SimulationConfig config,
                                                 NetworkDefinition network)
    : impl_(std::make_unique<Impl>(std::move(config), std::move(network))) {
    impl_->initialise();
}

TrafficSimulationEngine::~TrafficSimulationEngine() = default;
TrafficSimulationEngine::TrafficSimulationEngine(TrafficSimulationEngine&&) noexcept = default;
TrafficSimulationEngine& TrafficSimulationEngine::operator=(TrafficSimulationEngine&&) noexcept = default;

void TrafficSimulationEngine::set_run_id(std::string run_id) { impl_->run_id = std::move(run_id); }
const std::string& TrafficSimulationEngine::run_id() const { return impl_->run_id; }
const SimulationConfig& TrafficSimulationEngine::config() const { return impl_->config; }

bool TrafficSimulationEngine::start() {
    if (impl_->status != SimulationStatus::Created) return false;
    impl_->status = SimulationStatus::Running;
    impl_->add_trace("METRICS", "RUN_STARTED", "Run started in RUNNING state",
                     {{"strategy", impl_->active_strategy_name}});
    return true;
}

bool TrafficSimulationEngine::pause() {
    if (impl_->status != SimulationStatus::Running) return false;
    impl_->status = SimulationStatus::Paused;
    impl_->add_trace("METRICS", "RUN_PAUSED", "Run paused", json::object());
    return true;
}

bool TrafficSimulationEngine::resume() {
    if (impl_->status != SimulationStatus::Paused) return false;
    impl_->status = SimulationStatus::Running;
    impl_->add_trace("METRICS", "RUN_RESUMED", "Run resumed", json::object());
    return true;
}

bool TrafficSimulationEngine::stop() {
    if (impl_->status == SimulationStatus::Completed || impl_->status == SimulationStatus::Stopped ||
        impl_->status == SimulationStatus::Interrupted) {
        return false;
    }
    impl_->status = SimulationStatus::Stopped;
    impl_->add_trace("METRICS", "RUN_STOPPED",
                     "Run stopped at " + std::to_string(impl_->sim_time_ms) + " ms",
                     {{"sim_time_ms", impl_->sim_time_ms}});
    return true;
}

StepResult TrafficSimulationEngine::step() { return impl_->do_step(); }

SimulationSnapshot TrafficSimulationEngine::snapshot() const { return impl_->make_snapshot(); }
SimulationMetrics TrafficSimulationEngine::metrics() const { return impl_->current_metrics; }
SimulationStatus TrafficSimulationEngine::status() const { return impl_->status; }
std::int64_t TrafficSimulationEngine::sim_time_ms() const { return impl_->sim_time_ms; }
std::int64_t TrafficSimulationEngine::tick_count() const { return impl_->tick_count; }

const std::vector<SimulationEvent>& TrafficSimulationEngine::events() const {
    return impl_->events;
}

std::vector<SimulationEvent> TrafficSimulationEngine::events_after(long long after_id,
                                                                  std::size_t limit,
                                                                  long long* next_after_id) const {
    std::vector<SimulationEvent> out;
    const auto& all = impl_->events;
    // Event ids start at 1 and are contiguous, so after_id maps to an index.
    std::size_t start = after_id <= 0 ? 0 : static_cast<std::size_t>(after_id);
    if (start > all.size()) start = all.size();
    long long last_id = after_id;
    for (std::size_t i = start; i < all.size() && out.size() < limit; ++i) {
        out.push_back(all[i]);
        last_id = all[i].event_id;
    }
    if (next_after_id != nullptr) *next_after_id = last_id;
    return out;
}

const std::vector<TraceStep>& TrafficSimulationEngine::last_trace() const { return impl_->last_trace; }
std::vector<MetricsSample> TrafficSimulationEngine::samples() const { return impl_->samples; }
std::vector<IntersectionSample> TrafficSimulationEngine::intersection_samples() const {
    return impl_->intersection_samples;
}
std::vector<Vehicle> TrafficSimulationEngine::vehicles() const { return impl_->vehicles; }

bool TrafficSimulationEngine::is_legal_transition(SignalState from_state,
                                                  const SignalPhase& next_phase,
                                                  std::int64_t requested_green_ms) {
    // A phase may only become GREEN after passing YELLOW and ALL_RED; the
    // requested green must be inside the configured bounds.
    if (from_state != SignalState::AllRed) return false;
    const std::int64_t min_ms = static_cast<std::int64_t>(next_phase.min_green_s) * 1000LL;
    const std::int64_t max_ms = static_cast<std::int64_t>(next_phase.max_green_s) * 1000LL;
    return requested_green_ms >= min_ms && requested_green_ms <= max_ms;
}

}  // namespace stms::simulation

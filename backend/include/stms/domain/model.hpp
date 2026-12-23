#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "stms/domain/enums.hpp"

namespace stms::domain {

// ---------------------------------------------------------------------------
// Static network model (loaded from SQLite, never mutated by the engine).
// ---------------------------------------------------------------------------

struct SignalPhase {
    int id = 0;
    int intersection_id = 0;
    int phase_order = 0;
    std::string name;
    std::vector<std::string> movements;          // e.g. {"N_TO_S", "S_TO_N"}
    std::vector<std::string> served_approaches;  // derived, e.g. {"N", "S"}
    int min_green_s = 5;
    int default_green_s = 15;
    int max_green_s = 40;
    int yellow_s = 3;
    int all_red_s = 1;
    bool enabled = true;
};

struct Intersection {
    int id = 0;
    std::string code;
    std::string name;
    std::string zone_name;
    double x = 0.0;
    double y = 0.0;
    int max_queue_length = 30;
    bool is_active = true;
    std::vector<SignalPhase> phases;
};

struct Road {
    int id = 0;
    std::string code;
    std::string name;
    int from_intersection_id = 0;
    int to_intersection_id = 0;
    int lane_count = 1;
    double length_m = 100.0;
    double speed_limit_kmh = 40.0;
    int capacity_per_lane = 20;
    bool is_bidirectional = false;

    int capacity() const { return lane_count * capacity_per_lane; }
};

// A route is a validated sequence of connected directed roads.
struct RouteDefinition {
    std::string code;
    std::vector<int> road_ids;
};

struct NetworkDefinition {
    int scenario_id = 0;
    std::string name;
    std::string description;
    std::vector<Intersection> intersections;
    std::vector<Road> roads;
    std::vector<RouteDefinition> routes;

    const Intersection* find_intersection(int id) const;
    const Road* find_road(int id) const;
    const RouteDefinition* find_route(const std::string& code) const;
};

// ---------------------------------------------------------------------------
// Runtime configuration.
// ---------------------------------------------------------------------------

struct ExplicitArrival {
    std::int64_t time_ms = 0;
    VehicleType type = VehicleType::Car;
    std::size_t route_index = 0;
};

struct SimulationConfig {
    int scenario_id = 0;
    std::string name = "Untitled run";
    SignalStrategy strategy = SignalStrategy::FixedTime;
    std::uint64_t random_seed = 42;
    int tick_ms = 500;
    std::int64_t duration_limit_ms = 180000;
    double arrival_rate_per_minute = 20.0;
    // Indexed by VehicleType order. Probabilities must sum to 1.
    std::array<double, 6> vehicle_mix = {0.78, 0.10, 0.02, 0.01, 0.01, 0.08};
    std::array<int, 6> priority_scores = {10, 30, 100, 100, 100, 10};
    // Optional deterministic arrival schedule used by tests and demos. When
    // present it replaces the seeded random arrival process entirely.
    std::vector<ExplicitArrival> explicit_arrivals;
};

// ---------------------------------------------------------------------------
// Runtime entities.
// ---------------------------------------------------------------------------

struct Vehicle {
    long long id = 0;
    std::string code;
    VehicleType type = VehicleType::Car;
    int priority_score = 10;
    std::vector<int> route_road_ids;
    std::size_t route_index = 0;
    int current_road_id = 0;
    int current_intersection_id = 0;  // intersection currently being crossed/queued at
    VehicleStatus status = VehicleStatus::Scheduled;
    std::int64_t spawned_at_ms = 0;
    std::int64_t completed_at_ms = -1;
    std::int64_t cumulative_wait_ms = 0;
    double position_pct = 0.0;
    double speed_kmh = 40.0;
    std::int64_t crossing_started_at_ms = 0;
    int approach_index = -1;  // approach queue the vehicle currently waits in, or -1
    bool blocked_reported = false;
    bool emergency_request_open = false;
};

// ---------------------------------------------------------------------------
// Metrics / events / trace.
// ---------------------------------------------------------------------------

struct SimulationMetrics {
    int total_vehicles = 0;
    int completed_vehicles = 0;
    int active_vehicles = 0;
    int queued_vehicles = 0;
    double average_wait_ms = 0.0;
    int max_queue_length = 0;
    double throughput_per_minute = 0.0;
    double average_travel_time_ms = 0.0;
    double congestion_score = 0.0;
};

struct SimulationEvent {
    long long event_id = 0;
    std::int64_t sim_time_ms = 0;
    EventType type = EventType::VehicleSpawned;
    std::string summary;
    std::string details_json = "{}";
};

struct TraceStep {
    long long sequence = 0;
    std::int64_t sim_time_ms = 0;
    std::string component;  // ARRIVAL, QUEUE, SIGNAL, PRIORITY, MOVEMENT, METRICS, ADS
    std::string action;
    std::string summary;
    std::string details_json = "{}";
};

// ---------------------------------------------------------------------------
// Read-only views returned to the UI (serialized by the API layer).
// ---------------------------------------------------------------------------

struct QueueView {
    std::string approach;
    int count = 0;
};

struct PhaseView {
    int id = 0;
    int phase_order = 0;
    std::string name;
    SignalState state = SignalState::Red;
    int queued_vehicle_count = 0;
};

struct IntersectionView {
    int id = 0;
    std::string code;
    std::string name;
    std::string zone_name;
    double x = 0.0;
    double y = 0.0;
    SignalState signal_state = SignalState::Red;
    int active_phase_id = 0;
    std::string active_phase_name;
    std::int64_t phase_elapsed_ms = 0;
    int queued_vehicle_count = 0;
    int emergency_request_count = 0;
    std::vector<QueueView> approach_queues;
    std::vector<PhaseView> phases;
};

struct RoadView {
    int id = 0;
    std::string code;
    int from_intersection_id = 0;
    int to_intersection_id = 0;
    int vehicle_count = 0;
    int capacity = 0;
};

struct VehicleView {
    std::string code;
    VehicleType type = VehicleType::Car;
    int priority_score = 10;
    VehicleStatus status = VehicleStatus::Scheduled;
    int current_road_id = 0;
    int current_intersection_id = 0;
    double position_pct = 0.0;
    std::int64_t cumulative_wait_ms = 0;
    bool emergency = false;
};

struct SimulationSnapshot {
    std::string run_id;
    SimulationStatus status = SimulationStatus::Created;
    std::int64_t sim_time_ms = 0;
    std::vector<IntersectionView> intersections;
    std::vector<RoadView> roads;
    std::vector<VehicleView> vehicles;
    SimulationMetrics metrics;
};

struct StepResult {
    SimulationSnapshot state;
    std::vector<SimulationEvent> new_events;
    std::vector<TraceStep> trace;
};

// Time-series sample recorded when the simulated clock crosses a whole second.
struct MetricsSample {
    std::int64_t sim_time_ms = 0;
    int active_vehicles = 0;
    int queued_vehicles = 0;
    int completed_vehicles = 0;
    double average_wait_ms = 0.0;
    double congestion_score = 0.0;
};

// Per-intersection periodic sample persisted to traffic_snapshots.
struct IntersectionSample {
    int intersection_id = 0;
    std::int64_t sim_time_ms = 0;
    int vehicle_count = 0;
    int queued_count = 0;
    double average_wait_ms = 0.0;
    int max_wait_ms = 0;
    int max_queue_length = 0;
    int throughput_count = 0;
    double average_speed_kmh = 0.0;
    double congestion_score = 0.0;
};

// Read-only demand view handed to a signal strategy at a phase decision point.
struct IntersectionDecisionView {
    int intersection_id = 0;
    int current_phase_index = 0;
    // Indexed 0=N, 1=S, 2=E, 3=W.
    std::array<int, 4> queue_lengths = {0, 0, 0, 0};
    std::array<std::int64_t, 4> wait_totals_ms = {0, 0, 0, 0};
    // Priority of the highest-priority emergency vehicle waiting per approach (0 = none).
    std::array<int, 4> emergency_priorities = {0, 0, 0, 0};
    // Populated from the engine's custom priority queue: the highest-priority
    // pending emergency request at this intersection, if any.
    int preferred_approach = -1;
    int preferred_priority = 0;
    // Phase summaries (order, served approaches, bounds).
    struct PhaseInfo {
        int phase_index = 0;
        int phase_id = 0;
        std::string name;
        std::vector<int> served_approach_indices;
        int min_green_s = 5;
        int default_green_s = 15;
        int max_green_s = 40;
        int yellow_s = 3;
        int all_red_s = 1;
    };
    std::vector<PhaseInfo> phases;
};

struct SignalDecision {
    int desired_phase_index = 0;
    std::int64_t green_ms = 15000;
    std::string reason_code;
    std::string reason;
    std::string details_json = "{}";
};

}  // namespace stms::domain

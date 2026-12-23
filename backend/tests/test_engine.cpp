#include "catch.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "stms/domain/model.hpp"
#include "stms/simulation/engine.hpp"
#include "stms/simulation/network.hpp"

using namespace stms::domain;
using namespace stms::simulation;

namespace {

SignalPhase make_phase(int id, int intersection_id, int order, const std::string& name,
                        const std::vector<std::string>& movements, int min_green, int default_green,
                        int max_green, int yellow, int all_red) {
    SignalPhase phase;
    phase.id = id;
    phase.intersection_id = intersection_id;
    phase.phase_order = order;
    phase.name = name;
    phase.movements = movements;
    phase.min_green_s = min_green;
    phase.default_green_s = default_green;
    phase.max_green_s = max_green;
    phase.yellow_s = yellow;
    phase.all_red_s = all_red;
    return phase;
}

Intersection make_intersection(int id, const std::string& code, double x, double y, int max_queue) {
    Intersection intersection;
    intersection.id = id;
    intersection.code = code;
    intersection.name = code + " Junction";
    intersection.x = x;
    intersection.y = y;
    intersection.max_queue_length = max_queue;
    return intersection;
}

Road make_road(int id, const std::string& code, int from, int to, double length_m, int lanes = 2) {
    Road road;
    road.id = id;
    road.code = code;
    road.name = code;
    road.from_intersection_id = from;
    road.to_intersection_id = to;
    road.lane_count = lanes;
    road.length_m = length_m;
    road.speed_limit_kmh = 36.0;  // 10 m/s so travel math is easy to reason about
    road.capacity_per_lane = 20;
    return road;
}

// Mirrors database/seed.sql: J1 centre, J2 north, J3 east, J4 south with
// bidirectional arterial roads plus North-East and East-North links.
NetworkDefinition make_seed_network() {
    NetworkDefinition network;
    network.scenario_id = 1;
    network.name = "Four-Way Demo Network";

    Intersection j1 = make_intersection(1, "J1", 50, 50, 30);
    j1.phases.push_back(make_phase(1, 1, 0, "North-South", {"N_TO_S", "S_TO_N"}, 5, 15, 40, 3, 1));
    j1.phases.push_back(make_phase(2, 1, 1, "East-West", {"E_TO_W", "W_TO_E"}, 5, 15, 40, 3, 1));
    Intersection j2 = make_intersection(2, "J2", 50, 15, 25);
    j2.phases.push_back(make_phase(3, 2, 0, "North-South", {"N_TO_S", "S_TO_N"}, 5, 12, 35, 3, 1));
    j2.phases.push_back(make_phase(4, 2, 1, "East-West", {"E_TO_W", "W_TO_E"}, 5, 12, 35, 3, 1));
    Intersection j3 = make_intersection(3, "J3", 85, 50, 25);
    j3.phases.push_back(make_phase(5, 3, 0, "North-South", {"N_TO_S", "S_TO_N"}, 5, 12, 35, 3, 1));
    j3.phases.push_back(make_phase(6, 3, 1, "East-West", {"E_TO_W", "W_TO_E"}, 5, 12, 35, 3, 1));
    Intersection j4 = make_intersection(4, "J4", 50, 85, 25);
    j4.phases.push_back(make_phase(7, 4, 0, "North-South", {"N_TO_S", "S_TO_N"}, 5, 12, 35, 3, 1));
    j4.phases.push_back(make_phase(8, 4, 1, "East-West", {"E_TO_W", "W_TO_E"}, 5, 12, 35, 3, 1));
    network.intersections = {j1, j2, j3, j4};

    network.roads = {
        make_road(1, "R1", 1, 2, 500), make_road(2, "R2", 2, 1, 500),
        make_road(3, "R3", 1, 3, 450), make_road(4, "R4", 3, 1, 450),
        make_road(5, "R5", 1, 4, 500), make_road(6, "R6", 4, 1, 500),
        make_road(7, "R7", 2, 3, 420, 1), make_road(8, "R8", 3, 2, 420, 1),
    };
    return network;
}

SimulationConfig base_config(SignalStrategy strategy, std::uint64_t seed = 42) {
    SimulationConfig config;
    config.scenario_id = 1;
    config.name = "test run";
    config.strategy = strategy;
    config.random_seed = seed;
    config.tick_ms = 500;
    config.duration_limit_ms = 180000;
    config.arrival_rate_per_minute = 0.0;  // tests drive arrivals explicitly
    return config;
}

std::size_t route_index_for(const TrafficSimulationEngine&, const std::vector<int>& roads) {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    for (std::size_t i = 0; i < network.routes.size(); ++i) {
        if (network.routes[i].road_ids == roads) return i;
    }
    return 0;
}

}  // namespace

TEST_CASE("Seed network validates and derives approach mappings") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    derive_phase_approaches(network);
    REQUIRE(validate_network(network).empty());
    REQUIRE(network.routes.size() >= 8);
    REQUIRE(approach_for_arrival(network, 1, 2) == "N");
    REQUIRE(approach_for_arrival(network, 1, 6) == "S");
    REQUIRE(approach_for_arrival(network, 1, 4) == "E");
    REQUIRE(approach_for_arrival(network, 3, 3) == "W");  // R3 arrives at J3 from J1 (west)
    REQUIRE(approach_for_arrival(network, 3, 7) == "N");  // R7 arrives at J3 from J2
    REQUIRE(approach_for_arrival(network, 2, 8) == "S");  // R8 arrives at J2 from J3 (south-east tie-break)
    auto& phases = network.intersections[0].phases;
    REQUIRE(phases[0].served_approaches == std::vector<std::string>{"N", "S"});
    REQUIRE(phases[1].served_approaches == std::vector<std::string>{"E", "W"});
}

TEST_CASE("Invalid routes and phase bounds are rejected") {
    NetworkDefinition network = make_seed_network();
    RouteDefinition bad;
    bad.code = "BAD";
    bad.road_ids = {1, 6};  // R1 ends at J2, R6 starts at J4
    network.routes.push_back(bad);
    auto errors = validate_network(network);
    REQUIRE_FALSE(errors.empty());

    NetworkDefinition bad_phase = make_seed_network();
    bad_phase.intersections[0].phases[0].min_green_s = 50;
    bad_phase.intersections[0].phases[0].default_green_s = 10;
    REQUIRE_FALSE(validate_network(bad_phase).empty());
}

TEST_CASE("Signals progress GREEN -> YELLOW -> ALL_RED -> GREEN(next)") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    SimulationConfig config = base_config(SignalStrategy::FixedTime);
    TrafficSimulationEngine engine(config, network);
    REQUIRE(engine.start());
    REQUIRE(engine.snapshot().intersections[0].signal_state == SignalState::Green);
    REQUIRE(engine.snapshot().intersections[0].active_phase_name == "North-South");

    std::vector<SignalState> sequence{SignalState::Green};
    std::string first_phase = engine.snapshot().intersections[0].active_phase_name;
    std::string second_phase;
    for (int tick = 0; tick < 120; ++tick) {
        auto result = engine.step();
        const auto& view = result.state.intersections[0];
        if (view.signal_state != sequence.back()) sequence.push_back(view.signal_state);
        if (view.active_phase_name != first_phase && second_phase.empty() &&
            view.signal_state == SignalState::Green) {
            second_phase = view.active_phase_name;
        }
    }
    // First five observed states must follow the legal sequence.
    REQUIRE(sequence.size() >= 5);
    REQUIRE(sequence[0] == SignalState::Green);
    REQUIRE(sequence[1] == SignalState::Yellow);
    REQUIRE(sequence[2] == SignalState::AllRed);
    REQUIRE(sequence[3] == SignalState::Green);
    REQUIRE(sequence[4] == SignalState::Yellow);
    REQUIRE(second_phase == "East-West");

    // No event ever shows GREEN -> GREEN directly.
    SignalState previous = SignalState::Green;
    for (const SimulationEvent& event : engine.events()) {
        if (event.type != EventType::SignalStateChanged) continue;
        const auto details = nlohmann::json::parse(event.details_json);
        if (details.value("intersection_id", 0) != 1) continue;
        const auto from = *signal_state_from(details.value("previous_state", std::string("RED")));
        const auto to = *signal_state_from(details.value("current_state", std::string("RED")));
        const bool legal = (from == SignalState::Green && to == SignalState::Yellow) ||
                           (from == SignalState::Yellow && to == SignalState::AllRed) ||
                           (from == SignalState::AllRed && to == SignalState::Green) ||
                           (from == SignalState::Red && to == SignalState::Green);
        REQUIRE(legal);
        previous = to;
    }
    (void)previous;
}

TEST_CASE("Same seed and configuration produce identical results") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    SimulationConfig config = base_config(SignalStrategy::Adaptive, 12345);
    config.arrival_rate_per_minute = 45.0;

    TrafficSimulationEngine first(config, network);
    TrafficSimulationEngine second(config, network);
    first.start();
    second.start();
    for (int tick = 0; tick < 240; ++tick) {
        first.step();
        second.step();
    }
    const auto& a = first.events();
    const auto& b = second.events();
    REQUIRE(a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        REQUIRE(a[i].sim_time_ms == b[i].sim_time_ms);
        REQUIRE(a[i].type == b[i].type);
        REQUIRE(a[i].summary == b[i].summary);
    }
    const auto ma = first.metrics();
    const auto mb = second.metrics();
    REQUIRE(ma.total_vehicles == mb.total_vehicles);
    REQUIRE(ma.completed_vehicles == mb.completed_vehicles);
    REQUIRE(ma.average_wait_ms == Approx(mb.average_wait_ms));
    REQUIRE(ma.congestion_score == Approx(mb.congestion_score));
    REQUIRE(ma.total_vehicles > 0);
}

TEST_CASE("Vehicles are released FIFO within an approach and only on GREEN") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    SimulationConfig config = base_config(SignalStrategy::FixedTime);
    const std::size_t route_index = route_index_for(TrafficSimulationEngine(config, network), {2, 3});
    // Arrivals queue on the north approach while phase 0 (NS) is green at t=0;
    // schedule them after green start so they wait behind each other.
    for (int i = 0; i < 3; ++i) {
        config.explicit_arrivals.push_back({0, VehicleType::Car, route_index});
    }
    TrafficSimulationEngine engine(config, network);
    engine.start();

    // Travel R2 (500 m at 10 m/s) takes 50 s. Run until every vehicle was
    // released from the approach and record release order.
    auto released_order = [&engine]() {
        std::vector<std::string> released;
        for (const SimulationEvent& event : engine.events()) {
            if (event.type == EventType::VehicleReleased) {
                released.push_back(nlohmann::json::parse(event.details_json).value("vehicle_code", ""));
            }
        }
        return released;
    };
    std::vector<std::string> released;
    for (int tick = 0; tick < 400 && released.size() < 3; ++tick) {
        engine.step();
        released = released_order();
    }
    REQUIRE(released.size() == 3);
    REQUIRE(released[0] == "CAR-0001");
    REQUIRE(released[1] == "CAR-0002");
    REQUIRE(released[2] == "CAR-0003");

    // Every release of these north-approach vehicles happened on the
    // North-South phase, which is the only phase serving approach N.
    for (const SimulationEvent& event : engine.events()) {
        if (event.type == EventType::VehicleReleased) {
            const auto details = nlohmann::json::parse(event.details_json);
            REQUIRE(details.value("phase_name", "") == "North-South");
        }
    }
}

TEST_CASE("East-approach vehicle waits through the North-South green") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    SimulationConfig config = base_config(SignalStrategy::FixedTime);
    const std::size_t route_index = route_index_for(TrafficSimulationEngine(config, network), {4, 5});
    config.explicit_arrivals.push_back({0, VehicleType::Car, route_index});
    TrafficSimulationEngine engine(config, network);
    engine.start();

    bool saw_waiting_during_ns_green = false;
    for (int tick = 0; tick < 140; ++tick) {
        auto result = engine.step();
        const auto& view = result.state.intersections[0];
        for (const auto& vehicle : result.state.vehicles) {
            if (vehicle.status == VehicleStatus::Waiting && view.active_phase_name == "North-South" &&
                view.signal_state == SignalState::Green) {
                saw_waiting_during_ns_green = true;
            }
            // A vehicle waiting on the East approach must never be released
            // while East-West is not green.
            if (vehicle.status == VehicleStatus::Crossing && vehicle.current_intersection_id == 1) {
                REQUIRE(view.signal_state == SignalState::Green);
                REQUIRE(view.active_phase_name == "East-West");
            }
        }
        // First tick at which the vehicle queues is after 450 m / 10 m/s = 45 s.
        if (result.state.sim_time_ms >= 50000 &&
            result.state.vehicles.front().status == VehicleStatus::Waiting) {
            REQUIRE(view.active_phase_name == "North-South");
        }
    }
    REQUIRE(saw_waiting_during_ns_green);
    // Eventually released: check an East-West phase selection happened.
    bool ew_selected = false;
    for (const SimulationEvent& event : engine.events()) {
        if (event.type == EventType::SignalPhaseSelected &&
            nlohmann::json::parse(event.details_json).value("selected_phase_name", "") == "East-West") {
            ew_selected = true;
        }
    }
    REQUIRE(ew_selected);
}

TEST_CASE("Zero arrivals produce zero metrics without crashing") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    SimulationConfig config = base_config(SignalStrategy::FixedTime);
    TrafficSimulationEngine engine(config, network);
    engine.start();
    for (int tick = 0; tick < 20; ++tick) engine.step();
    const auto metrics = engine.metrics();
    REQUIRE(metrics.total_vehicles == 0);
    REQUIRE(metrics.completed_vehicles == 0);
    REQUIRE(metrics.throughput_per_minute == 0.0);
    REQUIRE(metrics.max_queue_length == 0);
    REQUIRE(metrics.average_wait_ms == 0.0);
    REQUIRE(engine.snapshot().vehicles.empty());
}

TEST_CASE("Duration limit completes the run and stops further advancement") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    SimulationConfig config = base_config(SignalStrategy::FixedTime);
    config.duration_limit_ms = 3000;
    TrafficSimulationEngine engine(config, network);
    engine.start();
    for (int tick = 0; tick < 6; ++tick) engine.step();
    REQUIRE(engine.status() == SimulationStatus::Completed);
    REQUIRE(engine.sim_time_ms() == 3000);
    auto result = engine.step();
    REQUIRE(result.new_events.empty());
    REQUIRE(engine.sim_time_ms() == 3000);
}

TEST_CASE("Adaptive keeps the phase with higher demand while Fixed advances") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    const std::size_t ns_route = route_index_for(TrafficSimulationEngine(base_config(SignalStrategy::FixedTime), network), {2, 3});

    // A bus arrives during the yellow/all-red window at 18.5 s and waits on
    // the north approach (served by North-South) at the 19 s decision point.
    SimulationConfig adaptive_config = base_config(SignalStrategy::Adaptive);
    adaptive_config.explicit_arrivals.push_back({18500, VehicleType::Bus, ns_route});
    TrafficSimulationEngine adaptive(adaptive_config, network);
    adaptive.start();
    for (int tick = 0; tick < 40; ++tick) adaptive.step();  // 20 s

    SimulationConfig fixed_config = base_config(SignalStrategy::FixedTime);
    fixed_config.explicit_arrivals.push_back({18500, VehicleType::Bus, ns_route});
    TrafficSimulationEngine fixed(fixed_config, network);
    fixed.start();
    for (int tick = 0; tick < 40; ++tick) fixed.step();

    auto selected_phase = [](const TrafficSimulationEngine& engine) {
        std::string name;
        for (const SimulationEvent& event : engine.events()) {
            if (event.type == EventType::SignalPhaseSelected) {
                name = nlohmann::json::parse(event.details_json).value("selected_phase_name", "");
            }
        }
        return name;
    };
    REQUIRE(selected_phase(fixed) == "East-West");
    REQUIRE(selected_phase(adaptive) == "North-South");

    // Adaptive trace explains demand values.
    bool has_demand_details = false;
    for (const SimulationEvent& event : adaptive.events()) {
        if (event.type == EventType::SignalPhaseSelected) {
            const auto details = nlohmann::json::parse(event.details_json);
            if (details.contains("demands")) has_demand_details = true;
        }
    }
    REQUIRE(has_demand_details);
}

TEST_CASE("Emergency priority serves the emergency approach sooner without skipping transitions") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    const std::size_t ew_route = route_index_for(TrafficSimulationEngine(base_config(SignalStrategy::FixedTime), network), {4, 5});

    // Ambulance reaches the east approach of J1 at ~45 s when NS is green.
    SimulationConfig config = base_config(SignalStrategy::EmergencyPriority);
    config.explicit_arrivals.push_back({0, VehicleType::Ambulance, ew_route});
    TrafficSimulationEngine engine(config, network);
    engine.start();

    std::vector<SignalState> sequence;
    bool requested = false;
    bool served = false;
    bool emergency_selected = false;
    for (int tick = 0; tick < 400; ++tick) {
        auto result = engine.step();
        const auto state = result.state.intersections[0].signal_state;
        if (sequence.empty() || sequence.back() != state) sequence.push_back(state);
        for (const auto& event : result.new_events) {
            if (event.type == EventType::EmergencyPriorityRequested) requested = true;
            if (event.type == EventType::EmergencyPriorityServed) served = true;
            if (event.type == EventType::SignalPhaseSelected) {
                const auto details = nlohmann::json::parse(event.details_json);
                if (details.value("reason_code", "") == "EMERGENCY_PHASE_SELECTED" &&
                    details.value("selected_phase_name", "") == "East-West") {
                    emergency_selected = true;
                }
            }
        }
        if (served) break;
    }
    REQUIRE(requested);
    REQUIRE(emergency_selected);
    REQUIRE(served);

    // The legal transition sequence is still observed around the decision.
    REQUIRE(sequence.size() >= 2);
    for (std::size_t i = 1; i < sequence.size(); ++i) {
        const bool legal = (sequence[i - 1] == SignalState::Green && sequence[i] == SignalState::Yellow) ||
                           (sequence[i - 1] == SignalState::Yellow && sequence[i] == SignalState::AllRed) ||
                           (sequence[i - 1] == SignalState::AllRed && sequence[i] == SignalState::Green);
        REQUIRE(legal);
    }
}

TEST_CASE("Strategy transition legality helper") {
    NetworkDefinition network = make_seed_network();
    derive_phase_approaches(network);
    const SignalPhase& phase = network.intersections[0].phases[0];
    REQUIRE(TrafficSimulationEngine::is_legal_transition(SignalState::AllRed, phase, 15000));
    REQUIRE_FALSE(TrafficSimulationEngine::is_legal_transition(SignalState::Yellow, phase, 15000));
    REQUIRE_FALSE(TrafficSimulationEngine::is_legal_transition(SignalState::Green, phase, 15000));
    REQUIRE_FALSE(TrafficSimulationEngine::is_legal_transition(SignalState::AllRed, phase, 1000));
    REQUIRE_FALSE(TrafficSimulationEngine::is_legal_transition(SignalState::AllRed, phase, 99000));
}

TEST_CASE("Metrics definition is consistent on completion") {
    NetworkDefinition network = make_seed_network();
    build_default_routes(network);
    SimulationConfig config = base_config(SignalStrategy::FixedTime, 7);
    config.arrival_rate_per_minute = 36.0;
    config.duration_limit_ms = 120000;
    TrafficSimulationEngine engine(config, network);
    engine.start();
    while (engine.status() != SimulationStatus::Completed) engine.step();
    const auto metrics = engine.metrics();
    REQUIRE(metrics.total_vehicles > 0);
    REQUIRE(metrics.completed_vehicles <= metrics.total_vehicles);
    REQUIRE(metrics.average_wait_ms >= 0.0);
    REQUIRE(metrics.congestion_score >= 0.0);
    REQUIRE(metrics.congestion_score <= 100.0);
    const double expected_throughput = static_cast<double>(metrics.completed_vehicles) / 2.0;
    REQUIRE(metrics.throughput_per_minute == Approx(expected_throughput));
    REQUIRE(metrics.max_queue_length >= 0);
    // Samples were recorded at whole-second boundaries.
    REQUIRE_FALSE(engine.samples().empty());
    REQUIRE(engine.samples().front().sim_time_ms == 1000);
    REQUIRE_FALSE(engine.intersection_samples().empty());
}

#include "stms/simulation/network.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace stms::simulation {

int approach_index(const std::string& name) {
    if (name == "N") return 0;
    if (name == "S") return 1;
    if (name == "E") return 2;
    if (name == "W") return 3;
    return -1;
}

std::string approach_name(int index) {
    switch (index) {
        case 0: return "N";
        case 1: return "S";
        case 2: return "E";
        case 3: return "W";
        default: return "?";
    }
}

void derive_phase_approaches(NetworkDefinition& network) {
    for (Intersection& intersection : network.intersections) {
        for (SignalPhase& phase : intersection.phases) {
            phase.served_approaches.clear();
            for (const std::string& movement : phase.movements) {
                // Movement tokens look like "N_TO_S": the first letter is the
                // approach the vehicle arrives from.
                std::string approach = movement.substr(0, movement.find("_TO_"));
                if (approach_index(approach) < 0 && !approach.empty()) {
                    approach = approach.substr(0, 1);
                }
                if (approach_index(approach) >= 0 &&
                    std::find(phase.served_approaches.begin(), phase.served_approaches.end(),
                              approach) == phase.served_approaches.end()) {
                    phase.served_approaches.push_back(approach);
                }
            }
            if (phase.served_approaches.empty()) {
                // No parsable movement group: the phase is treated as serving
                // every approach so the model stays usable.
                phase.served_approaches = {"N", "S", "E", "W"};
            }
            std::sort(phase.served_approaches.begin(), phase.served_approaches.end());
        }
    }
}

std::string approach_for_arrival(const NetworkDefinition& network, int intersection_id,
                                 int road_id) {
    const Road* road = find_road(network, road_id);
    const Intersection* target = find_intersection(network, intersection_id);
    if (road == nullptr || target == nullptr) return "";
    const Intersection* source = find_intersection(network, road->from_intersection_id);
    if (source == nullptr) return "";
    const double dx = source->x - target->x;
    const double dy = source->y - target->y;
    // Screen coordinates: smaller y means further north.
    if (std::abs(dy) >= std::abs(dx)) {
        return dy < 0 ? "N" : "S";
    }
    return dx < 0 ? "W" : "E";
}

void build_default_routes(NetworkDefinition& network) {
    network.routes.clear();
    std::vector<Road> roads = network.roads;
    std::sort(roads.begin(), roads.end(), [](const Road& a, const Road& b) { return a.id < b.id; });
    for (const Road& first : roads) {
        network.routes.push_back({first.code, {first.id}});
        for (const Road& second : roads) {
            if (second.id == first.id) continue;
            if (second.from_intersection_id != first.to_intersection_id) continue;
            // Exclude immediate U-turns back to where the vehicle came from.
            if (second.to_intersection_id == first.from_intersection_id) continue;
            network.routes.push_back({first.code + "-" + second.code, {first.id, second.id}});
        }
    }
}

std::vector<std::string> validate_network(const NetworkDefinition& network) {
    std::vector<std::string> errors;
    if (network.intersections.empty()) errors.push_back("Scenario has no intersections");
    if (network.roads.empty()) errors.push_back("Scenario has no roads");
    if (network.scenario_id <= 0) errors.push_back("Scenario id must be positive");

    std::set<int> intersection_ids;
    for (const Intersection& intersection : network.intersections) {
        if (!intersection_ids.insert(intersection.id).second) {
            errors.push_back("Duplicate intersection id " + std::to_string(intersection.id));
        }
        if (intersection.phases.empty()) {
            errors.push_back("Intersection " + intersection.code + " has no signal phases");
        }
        for (const SignalPhase& phase : intersection.phases) {
            if (phase.min_green_s <= 0 || phase.max_green_s < phase.min_green_s ||
                phase.default_green_s < phase.min_green_s ||
                phase.default_green_s > phase.max_green_s) {
                errors.push_back("Phase " + phase.name + " at " + intersection.code +
                                 " violates min/default/max green bounds");
            }
            if (phase.yellow_s < 0 || phase.all_red_s < 0) {
                errors.push_back("Phase " + phase.name + " has negative transition duration");
            }
        }
    }

    std::set<int> road_ids;
    for (const Road& road : network.roads) {
        if (!road_ids.insert(road.id).second) {
            errors.push_back("Duplicate road id " + std::to_string(road.id));
        }
        if (road.from_intersection_id == road.to_intersection_id) {
            errors.push_back("Road " + road.code + " is a self-loop");
        }
        if (!intersection_ids.count(road.from_intersection_id) ||
            !intersection_ids.count(road.to_intersection_id)) {
            errors.push_back("Road " + road.code + " references an unknown intersection");
        }
        if (road.length_m <= 0 || road.speed_limit_kmh <= 0 || road.lane_count <= 0 ||
            road.capacity_per_lane <= 0) {
            errors.push_back("Road " + road.code + " has non-positive physical parameters");
        }
    }

    for (const RouteDefinition& route : network.routes) {
        if (route.road_ids.empty()) {
            errors.push_back("Route " + route.code + " has no roads");
            continue;
        }
        for (std::size_t i = 0; i < route.road_ids.size(); ++i) {
            const Road* road = find_road(network, route.road_ids[i]);
            if (road == nullptr) {
                errors.push_back("Route " + route.code + " references unknown road " +
                                 std::to_string(route.road_ids[i]));
                break;
            }
            if (i > 0) {
                const Road* previous = find_road(network, route.road_ids[i - 1]);
                if (previous != nullptr && previous->to_intersection_id != road->from_intersection_id) {
                    errors.push_back("Route " + route.code + " is discontinuous at road " +
                                     road->code);
                    break;
                }
            }
        }
    }
    return errors;
}

const Road* find_road(const NetworkDefinition& network, int road_id) {
    for (const Road& road : network.roads) {
        if (road.id == road_id) return &road;
    }
    return nullptr;
}

const Intersection* find_intersection(const NetworkDefinition& network, int intersection_id) {
    for (const Intersection& intersection : network.intersections) {
        if (intersection.id == intersection_id) return &intersection;
    }
    return nullptr;
}

}  // namespace stms::simulation

namespace stms::domain {

const Intersection* NetworkDefinition::find_intersection(int id) const {
    return simulation::find_intersection(*this, id);
}

const Road* NetworkDefinition::find_road(int id) const {
    return simulation::find_road(*this, id);
}

const RouteDefinition* NetworkDefinition::find_route(const std::string& code) const {
    for (const RouteDefinition& route : routes) {
        if (route.code == code) return &route;
    }
    return nullptr;
}

}  // namespace stms::domain

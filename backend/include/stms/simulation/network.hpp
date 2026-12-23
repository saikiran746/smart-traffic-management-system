#pragma once

#include <optional>
#include <string>
#include <vector>

#include "stms/domain/model.hpp"

namespace stms::simulation {

using domain::Intersection;
using domain::NetworkDefinition;
using domain::Road;
using domain::RouteDefinition;
using domain::SignalPhase;

// Approach indices used across the engine: 0=N, 1=S, 2=E, 3=W.
constexpr int kApproachCount = 4;

// "N" -> 0, "S" -> 1, "E" -> 2, "W" -> 3, anything else -> -1.
int approach_index(const std::string& name);
std::string approach_name(int index);

// Derives served approaches for each phase from its movement labels
// ("N_TO_S" serves approach N). Phases without parsable movements serve all.
void derive_phase_approaches(NetworkDefinition& network);

// Builds deterministic two-road routes (plus single-road routes) from the
// network topology. Immediate U-turns are excluded.
void build_default_routes(NetworkDefinition& network);

// Validates the network and routes. Returns human-readable errors; empty
// means valid.
std::vector<std::string> validate_network(const NetworkDefinition& network);

// Approach direction of `road_id` when it arrives at `intersection_id`.
std::string approach_for_arrival(const NetworkDefinition& network, int intersection_id,
                                 int road_id);

// Convenience lookups implemented in network.cpp.
const Road* find_road(const NetworkDefinition& network, int road_id);
const Intersection* find_intersection(const NetworkDefinition& network, int intersection_id);

}  // namespace stms::simulation

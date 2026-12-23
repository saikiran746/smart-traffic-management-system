#pragma once

#include <nlohmann/json.hpp>

#include "stms/domain/model.hpp"

namespace stms::domain {

// ---------------------------------------------------------------------------
// JSON serialization for API responses. Kept in one place so the engine and
// services never need to know about transport-level field names.
// ---------------------------------------------------------------------------
nlohmann::json to_json(const SimulationMetrics& metrics);
nlohmann::json to_json(const SimulationEvent& event);
nlohmann::json to_json(const TraceStep& step);
nlohmann::json to_json(const MetricsSample& sample);
nlohmann::json to_json(const IntersectionSample& sample);
nlohmann::json to_json(const SimulationSnapshot& snapshot);
nlohmann::json to_json(const NetworkDefinition& network);
nlohmann::json to_json(const SimulationConfig& config);

// Public, user-facing metric definitions (returned by GET /simulations/{id}/metrics).
nlohmann::json metrics_definitions();

}  // namespace stms::domain

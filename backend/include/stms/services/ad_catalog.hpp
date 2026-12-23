#pragma once

#include <string>

#include <nlohmann/json.hpp>

namespace stms::services {

// Catalogue metadata for the ADS Lab, parsed once from a compiled-in JSON
// literal. Each module lists its topics; each topic lists operations, where
// an operation's `algorithm` is the value accepted by POST /ads/execute.
const nlohmann::json& ad_catalog();

// Returns the operation entry for (module_number, algorithm), or nullptr.
const nlohmann::json* ad_find_operation(int module_number, const std::string& algorithm);

// Returns the topic entry with the given slug, or nullptr.
const nlohmann::json* ad_find_topic(const std::string& slug);

// Convenience accessor for topic-level metadata (for tests and the service).
std::string ad_operation_source_id(const nlohmann::json& operation);

}  // namespace stms::services

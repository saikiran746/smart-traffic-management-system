#pragma once

#include <memory>
#include <string>

#include <nlohmann/json.hpp>

#include "stms/persistence/database.hpp"
#include "stms/persistence/repositories.hpp"

namespace stms::services {

// ---------------------------------------------------------------------------
// ADS Lab service (FR-08).
//
// Executes the allow-listed, statically compiled C++ algorithms from
// stms::ads and returns the real output plus a structured execution trace.
// The service never compiles or evaluates user supplied C++: the request may
// only name a catalogued algorithm and provide validated JSON input. Every
// successful execution is persisted in algorithm_executions.
// ---------------------------------------------------------------------------
class AdService {
public:
    AdService(persistence::Database& db, persistence::AdsRepository& executions);
    ~AdService();

    AdService(const AdService&) = delete;
    AdService& operator=(const AdService&) = delete;

    // GET /ads/catalog
    nlohmann::json catalog() const;

    // POST /ads/execute
    nlohmann::json execute(const nlohmann::json& request);

    // GET /ads/executions?limit=
    nlohmann::json list_executions(int limit);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace stms::services

#pragma once

#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "stms/domain/model.hpp"
#include "stms/persistence/database.hpp"
#include "stms/persistence/repositories.hpp"

namespace stms::services {

// ---------------------------------------------------------------------------
// Application service for scenarios and simulation runs.
//
// While a run is loaded its TrafficSimulationEngine instance is the source of
// truth. Every step is persisted (vehicles, events, snapshots) inside one
// transaction so analytics survive a server restart. Stepping is client-driven:
// the server never advances a run on a background thread. Manual step calls are
// accepted in CREATED, RUNNING and PAUSED (documented deviation in
// API_CONTRACT.md).
// ---------------------------------------------------------------------------
class SimulationService {
public:
    SimulationService(persistence::Database& db, persistence::ScenarioRepository& scenarios,
                      persistence::RunRepository& runs);
    ~SimulationService();

    SimulationService(const SimulationService&) = delete;
    SimulationService& operator=(const SimulationService&) = delete;

    // --- scenarios -------------------------------------------------------
    nlohmann::json list_scenarios();
    nlohmann::json get_scenario(int scenario_id);
    nlohmann::json get_scenario_network(int scenario_id);

    // --- runs ------------------------------------------------------------
    nlohmann::json create_run(const nlohmann::json& request);
    nlohmann::json list_runs(int limit);
    nlohmann::json get_run(const std::string& run_id);
    nlohmann::json start(const std::string& run_id);
    nlohmann::json pause(const std::string& run_id);
    nlohmann::json resume(const std::string& run_id);
    nlohmann::json step(const std::string& run_id);
    nlohmann::json stop(const std::string& run_id);

    // --- read models -----------------------------------------------------
    nlohmann::json state(const std::string& run_id);
    nlohmann::json events(const std::string& run_id, long long after_id, int limit);
    nlohmann::json trace(const std::string& run_id, long long after_sequence, int limit);
    nlohmann::json metrics(const std::string& run_id);
    nlohmann::json transitions(const std::string& run_id);
    nlohmann::json compare(const std::vector<std::string>& run_ids);
    nlohmann::json health();

    // Test seam: explicit arrivals for the next created run. Not reachable
    // from HTTP; used by integration tests for deterministic scenarios.
    void set_next_explicit_arrivals(std::vector<domain::ExplicitArrival> arrivals);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace stms::services

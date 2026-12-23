#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "stms/domain/model.hpp"
#include "stms/persistence/database.hpp"

namespace stms::persistence {

// ---------------------------------------------------------------------------
// Read models returned by repositories
// ---------------------------------------------------------------------------

struct ScenarioSummary {
    int id = 0;
    std::string name;
    std::string description;
    bool is_default = false;
    int intersection_count = 0;
    int road_count = 0;
    int phase_count = 0;
};

struct StoredRun {
    std::string id;
    int scenario_id = 0;
    std::string scenario_name;
    std::string name;
    domain::SignalStrategy strategy = domain::SignalStrategy::FixedTime;
    domain::SimulationStatus status = domain::SimulationStatus::Created;
    long long random_seed = 0;
    int tick_ms = 500;
    long long duration_limit_ms = 180000;
    std::string config_json = "{}";
    int total_vehicles = 0;
    int completed_vehicles = 0;
    std::string created_at_utc;
    std::string started_at_utc;
    std::string ended_at_utc;
};

struct StoredEvent {
    long long event_id = 0;  // run-local monotonically increasing id
    long long sim_time_ms = 0;
    std::string event_type;
    std::string summary;
    std::string details_json = "{}";
};

struct StoredSnapshotPoint {
    long long sim_time_ms = 0;
    int queued_count = 0;
    int max_queue_length = 0;
    double average_wait_ms = 0.0;
    double congestion_score = 0.0;
};

struct StoredIntersectionMetric {
    int intersection_id = 0;
    int vehicle_count = 0;
    int queued_count = 0;
    double average_wait_ms = 0.0;
    int max_wait_ms = 0;
    int max_queue_length = 0;
    int throughput_count = 0;
    double average_speed_kmh = 0.0;
    double congestion_score = 0.0;
};

struct StoredAlgorithmExecution {
    std::string id;
    int module_number = 0;
    std::string algorithm_name;
    std::string operation_name;
    std::string input_json;
    std::string output_json;
    std::string trace_json;
    std::string time_complexity;
    std::string space_complexity;
    long long elapsed_us = 0;
    std::string created_at_utc;
};

// ---------------------------------------------------------------------------
// Repository interfaces (the service layer depends on these, not on SQLite)
// ---------------------------------------------------------------------------
class ScenarioRepository {
public:
    virtual ~ScenarioRepository() = default;
    virtual std::vector<ScenarioSummary> list_scenarios() = 0;
    virtual std::optional<ScenarioSummary> get_scenario(int scenario_id) = 0;
    virtual std::optional<domain::NetworkDefinition> load_network(int scenario_id) = 0;
};

class RunRepository {
public:
    virtual ~RunRepository() = default;
    virtual void create_run(const StoredRun& run) = 0;
    virtual void update_run(const StoredRun& run) = 0;
    virtual std::optional<StoredRun> get_run(const std::string& run_id) = 0;
    virtual std::vector<StoredRun> list_runs(int limit) = 0;
    virtual void upsert_vehicle(const std::string& run_id, const domain::Vehicle& vehicle,
                                int origin_intersection_id, int destination_intersection_id,
                                const std::string& route_json) = 0;
    virtual void insert_events(const std::string& run_id,
                               const std::vector<domain::SimulationEvent>& events) = 0;
    virtual void insert_snapshots(const std::string& run_id,
                                  const std::vector<domain::IntersectionSample>& samples) = 0;
    virtual std::vector<StoredEvent> list_events_after(const std::string& run_id,
                                                       long long after_id, int limit) = 0;
    virtual std::vector<StoredSnapshotPoint> list_snapshot_points(const std::string& run_id) = 0;
    virtual std::vector<StoredIntersectionMetric> list_latest_intersection_metrics(
        const std::string& run_id) = 0;
    virtual std::vector<domain::IntersectionSample> list_intersection_series(
        const std::string& run_id) = 0;
};

class AdsRepository {
public:
    virtual ~AdsRepository() = default;
    virtual void insert_execution(const StoredAlgorithmExecution& execution) = 0;
    virtual std::vector<StoredAlgorithmExecution> list_executions(int limit) = 0;
};

// ---------------------------------------------------------------------------
// SQLite implementations (prepared statements only)
// ---------------------------------------------------------------------------
class SqliteScenarioRepository final : public ScenarioRepository {
public:
    explicit SqliteScenarioRepository(Database& db) : db_(db) {}
    std::vector<ScenarioSummary> list_scenarios() override;
    std::optional<ScenarioSummary> get_scenario(int scenario_id) override;
    std::optional<domain::NetworkDefinition> load_network(int scenario_id) override;

private:
    Database& db_;
};

class SqliteRunRepository final : public RunRepository {
public:
    explicit SqliteRunRepository(Database& db) : db_(db) {}
    void create_run(const StoredRun& run) override;
    void update_run(const StoredRun& run) override;
    std::optional<StoredRun> get_run(const std::string& run_id) override;
    std::vector<StoredRun> list_runs(int limit) override;
    void upsert_vehicle(const std::string& run_id, const domain::Vehicle& vehicle,
                        int origin_intersection_id, int destination_intersection_id,
                        const std::string& route_json) override;
    void insert_events(const std::string& run_id,
                       const std::vector<domain::SimulationEvent>& events) override;
    void insert_snapshots(const std::string& run_id,
                          const std::vector<domain::IntersectionSample>& samples) override;
    std::vector<StoredEvent> list_events_after(const std::string& run_id, long long after_id,
                                               int limit) override;
    std::vector<StoredSnapshotPoint> list_snapshot_points(const std::string& run_id) override;
    std::vector<StoredIntersectionMetric> list_latest_intersection_metrics(
        const std::string& run_id) override;
    std::vector<domain::IntersectionSample> list_intersection_series(
        const std::string& run_id) override;

private:
    Database& db_;
};

class SqliteAdsRepository final : public AdsRepository {
public:
    explicit SqliteAdsRepository(Database& db) : db_(db) {}
    void insert_execution(const StoredAlgorithmExecution& execution) override;
    std::vector<StoredAlgorithmExecution> list_executions(int limit) override;

private:
    Database& db_;
};

// Current UTC timestamp, ISO-8601.
std::string utc_now();

}  // namespace stms::persistence

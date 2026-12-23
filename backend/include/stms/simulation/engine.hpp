#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "stms/domain/model.hpp"

namespace stms::simulation {

// ---------------------------------------------------------------------------
// Deterministic discrete-time traffic simulation engine.
//
// * One step() advances simulated time by config.tick_ms. No wall-clock time
//   is consulted, so the same seed + config + network always yields the same
//   event sequence and metrics.
// * Legal signal transitions GREEN -> YELLOW -> ALL_RED -> GREEN(next) are
//   enforced here; strategies only choose the next phase and green duration.
// * Engine-integrated ADS structures: custom hash tables (vehicle and network
//   lookups), custom linked FIFO queues (one per approach), a custom heap-based
//   priority queue (emergency requests), a fixed sliding window over queue
//   samples and a monotonic stack analysis exposed through snapshot helpers.
// ---------------------------------------------------------------------------
class TrafficSimulationEngine {
public:
    TrafficSimulationEngine(domain::SimulationConfig config, domain::NetworkDefinition network);
    ~TrafficSimulationEngine();

    TrafficSimulationEngine(TrafficSimulationEngine&&) noexcept;
    TrafficSimulationEngine& operator=(TrafficSimulationEngine&&) noexcept;
    TrafficSimulationEngine(const TrafficSimulationEngine&) = delete;
    TrafficSimulationEngine& operator=(const TrafficSimulationEngine&) = delete;

    void set_run_id(std::string run_id);
    const std::string& run_id() const;
    const domain::SimulationConfig& config() const;

    // Lifecycle guards return false when the transition is not legal.
    bool start();
    bool pause();
    bool resume();
    bool stop();

    // Advances exactly one tick. Only valid while the run is CREATED, RUNNING
    // or PAUSED; returns an empty-events result otherwise.
    domain::StepResult step();

    domain::SimulationSnapshot snapshot() const;
    domain::SimulationMetrics metrics() const;
    domain::SimulationStatus status() const;
    std::int64_t sim_time_ms() const;
    std::int64_t tick_count() const;

    const std::vector<domain::SimulationEvent>& events() const;
    std::vector<domain::SimulationEvent> events_after(long long after_id, std::size_t limit,
                                                      long long* next_after_id) const;
    const std::vector<domain::TraceStep>& last_trace() const;

    std::vector<domain::MetricsSample> samples() const;
    std::vector<domain::IntersectionSample> intersection_samples() const;
    std::vector<domain::Vehicle> vehicles() const;

    // Checks a strategy's requested phase against the legal transition rules.
    // Exposed for tests: returns true when `from_state` may move to GREEN of
    // `next_phase` and the requested green duration is inside configured bounds.
    static bool is_legal_transition(domain::SignalState from_state,
                                    const domain::SignalPhase& next_phase,
                                    std::int64_t requested_green_ms);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Rolling-window helper shared with the UI snapshot (last N queue samples).
struct RollingWindowSummary {
    std::size_t window_size = 0;
    double average_queued = 0.0;
    int peak_queued = 0;
};

}  // namespace stms::simulation

#include "stms/strategies/strategies.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <nlohmann/json.hpp>

namespace stms::strategies {

using domain::IntersectionDecisionView;
using domain::SignalDecision;
using domain::SimulationConfig;

namespace {

constexpr double kWaitWeightSeconds = 0.25;  // weight applied to waiting seconds in demand

long long clamp_green_ms(int seconds, const IntersectionDecisionView::PhaseInfo& phase) {
    const int clamped = std::max(phase.min_green_s, std::min(phase.max_green_s, seconds));
    return static_cast<long long>(clamped) * 1000LL;
}

double approach_demand(const IntersectionDecisionView& view, int approach) {
    const double queue = static_cast<double>(view.queue_lengths[static_cast<std::size_t>(approach)]);
    const double wait_seconds =
        static_cast<double>(view.wait_totals_ms[static_cast<std::size_t>(approach)]) / 1000.0;
    return queue + wait_seconds * kWaitWeightSeconds;
}

double phase_demand(const IntersectionDecisionView& view,
                    const IntersectionDecisionView::PhaseInfo& phase) {
    double demand = 0.0;
    for (int approach : phase.served_approach_indices) {
        if (approach >= 0 && approach < 4) demand += approach_demand(view, approach);
    }
    return demand;
}

int phase_queued_count(const IntersectionDecisionView& view,
                       const IntersectionDecisionView::PhaseInfo& phase) {
    int queued = 0;
    for (int approach : phase.served_approach_indices) {
        if (approach >= 0 && approach < 4) {
            queued += view.queue_lengths[static_cast<std::size_t>(approach)];
        }
    }
    return queued;
}

SignalDecision fixed_cycle_decision(const IntersectionDecisionView& view) {
    SignalDecision decision;
    const int count = static_cast<int>(view.phases.size());
    if (count == 0) {
        decision.reason_code = "NO_PHASES";
        decision.reason = "Intersection has no configured phases";
        return decision;
    }
    const int next = (view.current_phase_index + 1) % count;
    const auto& phase = view.phases[static_cast<std::size_t>(next)];
    decision.desired_phase_index = next;
    decision.green_ms = clamp_green_ms(phase.default_green_s, phase);
    decision.reason_code = "FIXED_CYCLE_ADVANCE";
    decision.reason = "Fixed cycle advanced to phase '" + phase.name + "' using default green " +
                      std::to_string(phase.default_green_s) + "s";
    nlohmann::json details;
    details["selected_phase_index"] = next;
    details["selected_phase_id"] = phase.phase_id;
    details["selected_phase_name"] = phase.name;
    details["green_s"] = decision.green_ms / 1000;
    decision.details_json = details.dump();
    return decision;
}

}  // namespace

// ---------------------------------------------------------------------------
// Fixed-Time strategy
// ---------------------------------------------------------------------------
SignalDecision FixedTimeStrategy::decide(const IntersectionDecisionView& view,
                                         const SimulationConfig&) const {
    return fixed_cycle_decision(view);
}

// ---------------------------------------------------------------------------
// Adaptive strategy
// ---------------------------------------------------------------------------
SignalDecision AdaptiveStrategy::decide(const IntersectionDecisionView& view,
                                        const SimulationConfig&) const {
    SignalDecision decision;
    const int count = static_cast<int>(view.phases.size());
    if (count == 0) {
        decision.reason_code = "NO_PHASES";
        decision.reason = "Intersection has no configured phases";
        return decision;
    }

    int best_index = 0;
    double best_demand = -1.0;
    nlohmann::json demands = nlohmann::json::array();
    for (int i = 0; i < count; ++i) {
        const auto& phase = view.phases[static_cast<std::size_t>(i)];
        const double demand = phase_demand(view, phase);
        demands.push_back({{"phase_index", i},
                           {"phase_id", phase.phase_id},
                           {"phase_name", phase.name},
                           {"demand", demand},
                           {"queued", phase_queued_count(view, phase)}});
        // Deterministic tie-break: keep the current phase on equal demand,
        // otherwise the lower phase order wins (earlier best stays).
        bool take = false;
        if (best_demand < 0.0 || demand > best_demand + 1e-9) {
            take = true;
        } else if (std::abs(demand - best_demand) <= 1e-9 &&
                   i == view.current_phase_index && best_index != view.current_phase_index) {
            take = true;
        }
        if (take) {
            best_demand = demand;
            best_index = i;
        }
    }

    const auto& selected = view.phases[static_cast<std::size_t>(best_index)];
    const int queued = phase_queued_count(view, selected);
    // Longer queue -> longer green, always clamped to configured bounds.
    const int green_seconds = selected.default_green_s + std::min(queued, selected.max_green_s - selected.min_green_s);
    decision.desired_phase_index = best_index;
    decision.green_ms = clamp_green_ms(green_seconds, selected);
    decision.reason_code = "ADAPTIVE_DEMAND_SELECTED";
    decision.reason = "Selected '" + selected.name + "' with demand score " +
                      std::to_string(best_demand) + " and queued=" + std::to_string(queued) +
                      "; green clamped to " + std::to_string(decision.green_ms / 1000) + "s";
    nlohmann::json details;
    details["demands"] = demands;
    details["selected_phase_index"] = best_index;
    details["selected_phase_id"] = selected.phase_id;
    details["selected_phase_name"] = selected.name;
    details["green_s"] = decision.green_ms / 1000;
    details["formula"] = "demand = queued + 0.25 * waiting_seconds (summed over served approaches)";
    decision.details_json = details.dump();
    return decision;
}

// ---------------------------------------------------------------------------
// Emergency-Priority strategy
// ---------------------------------------------------------------------------
SignalDecision EmergencyPriorityStrategy::decide(const IntersectionDecisionView& view,
                                                 const SimulationConfig&) const {
    const int count = static_cast<int>(view.phases.size());
    if (count == 0) {
        SignalDecision decision;
        decision.reason_code = "NO_PHASES";
        decision.reason = "Intersection has no configured phases";
        return decision;
    }

    int best_phase = -1;
    int best_priority = 0;
    int best_approach = -1;
    nlohmann::json emergency_approaches = nlohmann::json::array();
    for (int i = 0; i < count; ++i) {
        const auto& phase = view.phases[static_cast<std::size_t>(i)];
        for (int approach : phase.served_approach_indices) {
            if (approach < 0 || approach >= 4) continue;
            const int priority = view.emergency_priorities[static_cast<std::size_t>(approach)];
            if (priority <= 0) continue;
            emergency_approaches.push_back(
                {{"phase_index", i}, {"phase_id", phase.phase_id}, {"approach", approach},
                 {"priority", priority}});
        }
    }

    // Highest-priority pending emergency request first (custom heap-based
    // priority queue). The priority queue ranks requests by priority score and
    // waiting time; the strategy only receives the view derived from it.
    if (view.preferred_approach >= 0 && view.preferred_approach < 4) {
        const int approach = view.preferred_approach;
        for (int i = 0; i < count; ++i) {
            const auto& phase = view.phases[static_cast<std::size_t>(i)];
            if (std::find(phase.served_approach_indices.begin(),
                          phase.served_approach_indices.end(), approach) !=
                phase.served_approach_indices.end()) {
                best_phase = i;
                best_approach = approach;
                best_priority = view.preferred_priority;
                break;
            }
        }
    }
    if (best_phase < 0) {
        // Fallback scan of per-approach emergency priorities. Highest priority
        // wins; ties go to the lower phase order.
        for (int i = 0; i < count; ++i) {
            const auto& phase = view.phases[static_cast<std::size_t>(i)];
            for (int approach : phase.served_approach_indices) {
                if (approach < 0 || approach >= 4) continue;
                const int priority = view.emergency_priorities[static_cast<std::size_t>(approach)];
                if (priority > best_priority) {
                    best_priority = priority;
                    best_phase = i;
                    best_approach = approach;
                }
            }
        }
    }

    if (best_phase < 0) {
        SignalDecision fallback = fixed_cycle_decision(view);
        fallback.reason = "No emergency request pending; " + fallback.reason;
        return fallback;
    }

    const auto& phase = view.phases[static_cast<std::size_t>(best_phase)];
    SignalDecision decision;
    decision.desired_phase_index = best_phase;
    // Give the emergency approach enough green to clear, within configured bounds.
    decision.green_ms = clamp_green_ms(phase.default_green_s + 5, phase);
    decision.reason_code = "EMERGENCY_PHASE_SELECTED";
    decision.reason = "Emergency priority " + std::to_string(best_priority) +
                      " requested phase '" + phase.name + "' for approach " +
                      std::to_string(best_approach) + "; green " +
                      std::to_string(decision.green_ms / 1000) + "s";
    nlohmann::json details;
    details["emergency_approaches"] = emergency_approaches;
    details["selected_phase_index"] = best_phase;
    details["selected_phase_id"] = phase.phase_id;
    details["selected_phase_name"] = phase.name;
    details["selected_approach"] = best_approach;
    details["priority"] = best_priority;
    details["green_s"] = decision.green_ms / 1000;
    decision.details_json = details.dump();
    return decision;
}

}  // namespace stms::strategies

#pragma once

#include "stms/domain/model.hpp"

namespace stms::strategies {

// ---------------------------------------------------------------------------
// Signal strategy interface (FR-05). A strategy only *decides* the next phase
// and its green duration at a safe decision point (ALL_RED -> GREEN). The
// engine enforces the legal GREEN -> YELLOW -> ALL_RED transition sequence.
// ---------------------------------------------------------------------------
class ISignalStrategy {
public:
    virtual ~ISignalStrategy() = default;
    virtual domain::SignalDecision decide(const domain::IntersectionDecisionView& view,
                                          const domain::SimulationConfig& config) const = 0;
    virtual std::string name() const = 0;
};

// Cycles phases in configured order using each phase's default green.
class FixedTimeStrategy final : public ISignalStrategy {
public:
    domain::SignalDecision decide(const domain::IntersectionDecisionView& view,
                                  const domain::SimulationConfig& config) const override;
    std::string name() const override { return "FIXED_TIME"; }
};

// Chooses the compatible phase with the highest deterministic demand score
// (queued vehicles + 0.25 * waiting seconds) and scales green within bounds.
class AdaptiveStrategy final : public ISignalStrategy {
public:
    domain::SignalDecision decide(const domain::IntersectionDecisionView& view,
                                  const domain::SimulationConfig& config) const override;
    std::string name() const override { return "ADAPTIVE"; }
};

// Serves a waiting emergency vehicle's approach at the next safe transition.
// Falls back to fixed cycling when no emergency request is pending.
class EmergencyPriorityStrategy final : public ISignalStrategy {
public:
    domain::SignalDecision decide(const domain::IntersectionDecisionView& view,
                                  const domain::SimulationConfig& config) const override;
    std::string name() const override { return "EMERGENCY_PRIORITY"; }
};

}  // namespace stms::strategies

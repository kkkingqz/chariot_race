#pragma once

// Reference decision policies over the action catalogue (P4, ADR-0013).
//
// UtilityPolicy: utility of every driver action (GDD outline, situation.hpp),
// softmax with a temperature, one draw from the context's random key, so the
// choice is a pure function of the context. GreedyPolicy: the highest utility,
// no randomness, the alternative policy through the same port.
//
// Both read only DecisionContext: swapping one for the other (or for
// ScriptedPolicy) needs no change in the core.

#include "chariot/race/policy.hpp"

namespace chariot::race::policies {

struct UtilitySettings {
    double temperature{1.0};   // > 0; lower means more often the best action.
};

class UtilityPolicy final : public ICrewPolicy {
public:
    UtilityPolicy() = default;
    explicit UtilityPolicy(UtilitySettings settings) : settings_(settings) {}
    [[nodiscard]] CrewIntent decide(const DecisionContext& context) const override;
    [[nodiscard]] std::string policyId() const override;
    [[nodiscard]] const UtilitySettings& settings() const noexcept { return settings_; }

private:
    UtilitySettings settings_;
};

class GreedyPolicy final : public ICrewPolicy {
public:
    [[nodiscard]] CrewIntent decide(const DecisionContext& context) const override;
    [[nodiscard]] std::string policyId() const override { return "greedy/1"; }
};

} // namespace chariot::race::policies

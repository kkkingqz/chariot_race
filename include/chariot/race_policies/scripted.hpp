#pragma once

// Scripted reference policy (P1): a fixed target pace per crew, optionally per
// section. No psychology; used for reproducible scenarios and tests.

#include "chariot/race/policy.hpp"

#include <map>
#include <utility>

namespace chariot::race::policies {

struct CrewScript {
    double defaultSpeedMps{15.0};
    std::map<StableId, double> sectionSpeedMps;  // By sectionId.
};

struct ScriptedPlan {
    double defaultSpeedMps{15.0};               // For crews without a script.
    std::map<StableId, CrewScript> crews;       // By crewId.
};

class ScriptedPolicy final : public ICrewPolicy {
public:
    explicit ScriptedPolicy(ScriptedPlan plan) : plan_(std::move(plan)) {}
    [[nodiscard]] CrewIntent decide(const DecisionContext& context) const override;
    [[nodiscard]] const ScriptedPlan& plan() const noexcept { return plan_; }

private:
    ScriptedPlan plan_;
};

} // namespace chariot::race::policies

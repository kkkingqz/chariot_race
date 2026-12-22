#pragma once

// Scripted reference policy (P1): a fixed target pace per crew, optionally per
// section. No psychology; used for reproducible scenarios and tests.

#include "chariot/race/policy.hpp"
#include "chariot/race/validate.hpp"

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace chariot::race::policies {

struct CrewScript {
    double defaultSpeedMps{15.0};
    std::map<StableId, double> sectionSpeedMps;  // By sectionId.
    // Wanted lane in a section: the crew asks for one-lane steps toward it.
    std::map<StableId, std::uint32_t> sectionLane;
    LaneChangeMode laneChangeMode{LaneChangeMode::careful};
};

struct ScriptedPlan {
    double defaultSpeedMps{15.0};               // For crews without a script.
    std::map<StableId, CrewScript> crews;       // By crewId.
};

class ScriptedPolicy final : public ICrewPolicy {
public:
    explicit ScriptedPolicy(ScriptedPlan plan) : plan_(std::move(plan)) {}
    [[nodiscard]] CrewIntent decide(const DecisionContext& context) const override;
    // "scripted/1 " and a hash of the whole plan.
    [[nodiscard]] std::string policyId() const override;
    [[nodiscard]] const ScriptedPlan& plan() const noexcept { return plan_; }

private:
    ScriptedPlan plan_;
};

// The plan must name only crews and sections of this race, with finite
// nonnegative speeds. Issues use IssueCode::invalidPolicy.
[[nodiscard]] std::vector<ValidationIssue> validateScriptedPlan(const ScriptedPlan& plan, const RaceInput& input);

} // namespace chariot::race::policies

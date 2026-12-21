#include "chariot/race_policies/scripted.hpp"

#include <cmath>
#include <set>
#include <string>

namespace chariot::race::policies {

std::vector<ValidationIssue> validateScriptedPlan(const ScriptedPlan& plan, const RaceInput& input) {
    std::vector<ValidationIssue> issues;
    std::set<StableId> crews, sections;
    for (const auto& crew : input.crews) crews.insert(crew.crewId);
    for (const auto& section : input.track.sections) sections.insert(section.sectionId);
    auto speed = [&](double v, const std::string& field) {
        if (!std::isfinite(v) || v < 0.0)
            issues.push_back({IssueCode::invalidPolicy, field, "speed must be finite and nonnegative"});
    };
    speed(plan.defaultSpeedMps, "plan.defaultSpeedMps");
    for (const auto& [crewId, script] : plan.crews) {
        const auto field = "plan.crews[" + crewId + "]";
        if (crews.count(crewId) == 0)
            issues.push_back({IssueCode::invalidPolicy, field, "crew is not in this race"});
        speed(script.defaultSpeedMps, field + ".defaultSpeedMps");
        for (const auto& [sectionId, v] : script.sectionSpeedMps) {
            if (sections.count(sectionId) == 0)
                issues.push_back({IssueCode::invalidPolicy, field + ".sectionSpeedMps[" + sectionId + "]",
                                  "section is not on this track"});
            speed(v, field + ".sectionSpeedMps[" + sectionId + "]");
        }
    }
    return issues;
}

CrewIntent ScriptedPolicy::decide(const DecisionContext& context) const {
    const auto crew = plan_.crews.find(context.crewId);
    if (crew == plan_.crews.end()) return {plan_.defaultSpeedMps};
    const auto section = crew->second.sectionSpeedMps.find(context.sectionId);
    if (section != crew->second.sectionSpeedMps.end()) return {section->second};
    return {crew->second.defaultSpeedMps};
}

} // namespace chariot::race::policies

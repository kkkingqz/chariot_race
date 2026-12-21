#include "chariot/race_policies/scripted.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>

namespace chariot::race::policies {

std::vector<ValidationIssue> validateScriptedPlan(const ScriptedPlan& plan, const RaceInput& input) {
    std::vector<ValidationIssue> issues;
    std::set<StableId> crews, sections;
    std::uint32_t lanes = input.track.laneCount;
    for (const auto& section : input.track.sections) lanes = std::max(lanes, section.laneCount);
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
        for (const auto& [sectionId, lane] : script.sectionLane) {
            const auto path = field + ".sectionLane[" + sectionId + "]";
            if (sections.count(sectionId) == 0)
                issues.push_back({IssueCode::invalidPolicy, path, "section is not on this track"});
            if (lane >= lanes) issues.push_back({IssueCode::invalidPolicy, path, "lane is not on this track"});
        }
    }
    return issues;
}

CrewIntent ScriptedPolicy::decide(const DecisionContext& context) const {
    CrewIntent intent;
    const auto crew = plan_.crews.find(context.crewId);
    if (crew == plan_.crews.end()) {
        intent.targetSpeedMps = plan_.defaultSpeedMps;
        return intent;
    }
    const auto& script = crew->second;
    const auto section = script.sectionSpeedMps.find(context.sectionId);
    intent.targetSpeedMps = section != script.sectionSpeedMps.end() ? section->second : script.defaultSpeedMps;
    const auto lane = script.sectionLane.find(context.sectionId);
    if (lane != script.sectionLane.end() && lane->second != context.lane && !context.changingLane)
        intent.laneChange = LaneChangeRequest{lane->second > context.lane ? 1 : -1, script.laneChangeMode};
    return intent;
}

} // namespace chariot::race::policies

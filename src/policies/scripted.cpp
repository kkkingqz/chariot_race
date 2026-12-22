#include "chariot/race_policies/scripted.hpp"

#include "chariot/race/random.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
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

std::string ScriptedPolicy::policyId() const {
    // Numbers by their bits, strings and lists with their lengths, so two
    // different plans cannot write the same text.
    std::string text;
    auto num = [&](double v) { text += std::to_string(std::bit_cast<std::uint64_t>(v)) + ';'; };
    auto count = [&](std::size_t n) { text += '#' + std::to_string(n) + ';'; };
    auto str = [&](const std::string& v) { text += std::to_string(v.size()) + ':' + v + ';'; };
    num(plan_.defaultSpeedMps);
    count(plan_.crews.size());
    for (const auto& [crew, script] : plan_.crews) {
        str(crew);
        num(script.defaultSpeedMps);
        count(static_cast<std::size_t>(script.laneChangeMode));
        count(script.sectionSpeedMps.size());
        for (const auto& [section, v] : script.sectionSpeedMps) {
            str(section);
            num(v);
        }
        count(script.sectionLane.size());
        for (const auto& [section, lane] : script.sectionLane) {
            str(section);
            text += std::to_string(lane) + ';';
        }
    }
    const auto hash = stableHash(text);
    static const char* hex = "0123456789abcdef";
    std::string id = "scripted/1 ";
    for (int i = 15; i >= 0; --i) id += hex[(hash >> (4 * i)) & 0xfu];
    return id;
}

CrewIntent ScriptedPolicy::decide(const DecisionContext& context) const {
    CrewIntent intent;
    static const CrewScript none{};
    const auto crew = plan_.crews.find(context.crewId);
    const bool scripted = crew != plan_.crews.end();
    const auto& script = scripted ? crew->second : none;
    intent.targetSpeedMps = plan_.defaultSpeedMps;
    if (scripted) {
        const auto section = script.sectionSpeedMps.find(context.sectionId);
        intent.targetSpeedMps = section != script.sectionSpeedMps.end() ? section->second : script.defaultSpeedMps;
    }
    if (context.changingLane) return intent;
    // Reference reactions, before any script wish: get out of a lane that is
    // closed or blocked by debris or a noticed fixed obstacle ahead, toward the nearest free lane
    // (inward first). Forced when the narrowing is closer than two crew lengths
    // of travel at the current speed.
    const auto& blocked = context.lanesBlockedAhead;
    const bool laneBlocked = context.lane < blocked.size() && blocked[context.lane];
    if (laneBlocked) {
        for (std::uint32_t step = 1; step < context.laneCount; ++step) {
            for (const int dir : {-1, 1}) {
                const std::int64_t lane = static_cast<std::int64_t>(context.lane) + dir * static_cast<std::int64_t>(step);
                if (lane < 0 || lane >= static_cast<std::int64_t>(blocked.size()) || blocked[static_cast<std::size_t>(lane)]) continue;
                const bool urgent = context.nextSectionOpenLanes <= context.lane &&
                                    context.distanceToSectionEndMeters < 2.0 * context.speedMps + 10.0;
                intent.laneChange = LaneChangeRequest{dir, urgent ? LaneChangeMode::forced : script.laneChangeMode};
                return intent;
            }
        }
        return intent;
    }
    const auto lane = script.sectionLane.find(context.sectionId);
    if (lane != script.sectionLane.end() && lane->second != context.lane) {
        const int dir = lane->second > context.lane ? 1 : -1;
        const auto target = static_cast<std::size_t>(static_cast<std::int64_t>(context.lane) + dir);
        if (target >= blocked.size() || !blocked[target])
            intent.laneChange = LaneChangeRequest{dir, script.laneChangeMode};
    }
    return intent;
}

} // namespace chariot::race::policies

#include "chariot/race_policies/scripted.hpp"

namespace chariot::race::policies {

CrewIntent ScriptedPolicy::decide(const DecisionContext& context) const {
    const auto crew = plan_.crews.find(context.crewId);
    if (crew == plan_.crews.end()) return {plan_.defaultSpeedMps};
    const auto section = crew->second.sectionSpeedMps.find(context.sectionId);
    if (section != crew->second.sectionSpeedMps.end()) return {section->second};
    return {crew->second.defaultSpeedMps};
}

} // namespace chariot::race::policies

#include "chariot/race/validate.hpp"
#include "demo_input.hpp"
#include "lanes_input.hpp"

#include <algorithm>
#include <iostream>
#include <limits>
#include <string_view>

using namespace chariot::race;

namespace {
int failures = 0;
int checkCount = 0;

void check(bool condition, std::string_view scenario) {
    ++checkCount;
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << scenario << '\n';
    }
}
bool has(const ValidationResult& result, IssueCode code) {
    return std::any_of(result.issues.begin(), result.issues.end(),
                       [code](const auto& issue) { return issue.code == code; });
}

template<class Mutate>
void rejectedLanes(std::string_view scenario, IssueCode expected, Mutate mutate) {
    auto in = fixtures::laneDemoInput();
    mutate(in);
    check(has(validateInput(in), expected), scenario);
}

template<class Mutate>
void rejected(std::string_view scenario, IssueCode expected, Mutate mutate) {
    auto in = fixtures::demoInput();
    mutate(in);
    check(has(validateInput(in), expected), scenario);
}
}

int main() {
    check(validateInput(fixtures::demoInput(Category::one)).ok(), "one-horse category");
    check(validateInput(fixtures::demoInput(Category::two)).ok(), "two-horse category");
    check(validateInput(fixtures::demoInput(Category::four)).ok(), "four-horse category");

    auto reordered = fixtures::demoInput();
    std::reverse(reordered.crews.begin(), reordered.crews.end());
    std::reverse(reordered.characters.begin(), reordered.characters.end());
    check(validateInput(reordered).ok(), "order-independent valid input");
    // Schema 2 (lane model, ADR-0007).
    check(validateInput(fixtures::laneDemoInput()).ok(), "schema 2 lane fixture");
    check(validateInput(fixtures::laneDemoInput(Category::four, 8)).ok(), "schema 2 two full rows, four horses");
    rejectedLanes("zero track lanes", IssueCode::invalidTrack, [](auto& in){ in.track.laneCount = 0; });
    rejectedLanes("section lanes above track lanes", IssueCode::invalidTrack, [](auto& in){ in.track.sections[0].laneCount = 5; });
    rejectedLanes("turn without radius", IssueCode::invalidTurnGeometry, [](auto& in){ in.track.sections[1].innerRadiusMeters = 0.0; });
    rejectedLanes("turn without spacing", IssueCode::invalidTurnGeometry, [](auto& in){ in.track.sections[1].laneSpacingMeters = -1.0; });
    rejectedLanes("radius on a straight", IssueCode::invalidTurnGeometry, [](auto& in){ in.track.sections[0].innerRadiusMeters = 10.0; });
    rejectedLanes("same start slot", IssueCode::occupiedStartLane, [](auto& in){ in.crews[4].startLane = in.crews[5].startLane; });
    rejectedLanes("start row too deep", IssueCode::invalidStartRow, [](auto& in){ in.crews[5].startRow = 64; });
    rejected("start row in schema 1", IssueCode::invalidStartRow, [](auto& in){ in.crews[1].startRow = 1; });
    rejected("track lanes in schema 1", IssueCode::invalidTrack, [](auto& in){ in.track.laneCount = 2; });
    rejected("turn geometry in schema 1", IssueCode::invalidTurnGeometry, [](auto& in){
        in.track.sections[1].innerRadiusMeters = 30.0; in.track.sections[1].laneSpacingMeters = -200.0; });
    rejectedLanes("infinite outer lane", IssueCode::invalidTurnGeometry, [](auto& in){
        in.track.sections[1].laneSpacingMeters = 1e308; });
    rejected("unsupported schema", IssueCode::unsupportedSchema, [](auto& in){ in.schemaVersion = 6; });
    // Schema 3 (actors and equipment, ADR-0012).
    check(validateInput(fixtures::actorsDemoInput()).ok(), "schema 3 actors fixture");
    check(validateInput(fixtures::actorsDemoInput(Category::four, 8)).ok(), "schema 3 four horses");
    auto rejectedActors = [](const char* name, IssueCode code, auto change) {
        auto input = fixtures::actorsDemoInput();
        change(input);
        const auto result = validateInput(input);
        check(std::any_of(result.issues.begin(), result.issues.end(), [&](const ValidationIssue& i) { return i.code == code; }), name);
    };
    rejectedActors("attribute above 6", IssueCode::invalidAttribute, [](auto& in){ in.characters[0].attributes.will = 7; });
    rejectedActors("attribute zero", IssueCode::invalidAttribute, [](auto& in){ in.characters[1].attributes.strength = 0; });
    rejectedActors("skill above 6", IssueCode::invalidAttribute, [](auto& in){ in.characters[0].skills["driving"] = 9; });
    rejectedActors("duplicate trait", IssueCode::duplicateId, [](auto& in){ in.characters[1].traits = {"t", "t"}; });
    rejectedActors("unknown component type", IssueCode::unknownComponentType, [](auto& in){ in.crews[0].frameTypeId = "frame.none"; });
    rejectedActors("component of another kind", IssueCode::unknownComponentType, [](auto& in){ in.crews[0].frameTypeId = "gear.standard"; });
    rejectedActors("negative component parameter", IssueCode::invalidComponent, [](auto& in){ in.componentTypes[0].parameters["massKg"] = -1.0; });
    rejectedActors("unknown component parameter", IssueCode::invalidComponent, [](auto& in){ in.componentTypes[0].parameters["masskg"] = 400.0; });
    rejectedActors("parameter of another kind", IssueCode::invalidComponent, [](auto& in){ in.componentTypes[0].parameters["transfer"] = 1.0; });
    rejectedActors("transfer out of range", IssueCode::invalidComponent, [](auto& in){ in.componentTypes[3].parameters["transfer"] = 0.0; });
    rejectedActors("duplicate component type", IssueCode::duplicateId, [](auto& in){ in.componentTypes.push_back(in.componentTypes[0]); });
    rejectedLanes("attributes in schema 2", IssueCode::invalidAttribute, [](auto& in){ in.characters[0].attributes.strength = 5; });
    rejectedLanes("component types in schema 2", IssueCode::invalidComponent, [](auto& in){
        in.componentTypes.push_back({"frame.light", ComponentKind::frame, {}}); });
    // Schema 4 (decisions, ADR-0013).
    check(validateInput(fixtures::decisionsDemoInput()).ok(), "schema 4 decisions fixture");
    auto rejectedDecisions = [](const char* name, IssueCode code, auto change) {
        auto input = fixtures::decisionsDemoInput();
        change(input);
        const auto result = validateInput(input);
        check(std::any_of(result.issues.begin(), result.issues.end(), [&](const ValidationIssue& i) { return i.code == code; }), name);
    };
    rejectedDecisions("plan pace above 1", IssueCode::invalidPlan, [](auto& in){ in.crews[0].plan.pace = 1.2; });
    rejectedDecisions("plan pace nan", IssueCode::invalidPlan, [](auto& in){ in.crews[0].plan.pace = std::numeric_limits<double>::quiet_NaN(); });
    rejectedDecisions("plan risk 4", IssueCode::invalidPlan, [](auto& in){ in.crews[0].plan.risk = 4; });
    rejectedDecisions("relationship to self", IssueCode::invalidRelationship, [](auto& in){ in.relationships[0].toId = in.relationships[0].fromId; });
    rejectedDecisions("relationship unknown", IssueCode::invalidRelationship, [](auto& in){ in.relationships[0].toId = "nobody"; });
    rejectedDecisions("relationship twice", IssueCode::invalidRelationship, [](auto& in){ in.relationships.push_back(in.relationships[0]); });
    rejectedDecisions("relationship value", IssueCode::invalidRelationship, [](auto& in){ in.relationships[0].respect = -4; });
    rejectedActors("plan in schema 3", IssueCode::invalidPlan, [](auto& in){ in.crews[0].plan.risk = 1; });
    rejectedActors("relationships in schema 3", IssueCode::invalidRelationship, [](auto& in){
        in.relationships.push_back({in.crews[0].driverId, in.crews[1].driverId, 1, 1, 1}); });
    rejected("empty race ID", IssueCode::missingId, [](auto& in){ in.raceId.clear(); });
    rejected("empty ruleset ID", IssueCode::missingId, [](auto& in){ in.rulesetId.clear(); });
    rejected("invalid rules version", IssueCode::invalidRulesVersion, [](auto& in){ in.rulesetVersion = 0; });
    rejected("invalid category", IssueCode::invalidCategory, [](auto& in){ in.category = static_cast<Category>(3); });
    rejected("zero dt", IssueCode::invalidClock, [](auto& in){ in.tickDurationUs = 0; });
    rejected("large dt", IssueCode::invalidClock, [](auto& in){ in.tickDurationUs = 1'000'001; });
    rejected("zero maxTicks", IssueCode::invalidClock, [](auto& in){ in.maxTicks = 0; });
    rejected("empty track", IssueCode::invalidTrack, [](auto& in){ in.track.sections.clear(); });
    rejected("zero laps", IssueCode::invalidTrack, [](auto& in){ in.track.laps = 0; });
    rejected("negative distance", IssueCode::invalidTrack, [](auto& in){ in.track.sections[0].lengthMeters = -1; });
    rejected("nonfinite distance", IssueCode::invalidTrack, [](auto& in){ in.track.sections[0].lengthMeters = std::numeric_limits<double>::infinity(); });
    rejected("overflow total distance", IssueCode::invalidTrack, [](auto& in){ in.track.sections[0].lengthMeters = std::numeric_limits<double>::max(); });
    rejected("duplicate section", IssueCode::duplicateId, [](auto& in){ in.track.sections[1].sectionId = in.track.sections[0].sectionId; });
    rejected("unknown section kind", IssueCode::invalidSectionKind, [](auto& in){ in.track.sections[0].kind = static_cast<SectionKind>(99); });
    rejected("too many lanes", IssueCode::invalidTrack, [](auto& in){ in.track.sections[0].laneCount = 33; });
    rejected("duplicate character", IssueCode::duplicateId, [](auto& in){ in.characters.push_back(in.characters[0]); });
    rejected("invalid role", IssueCode::invalidActorRole, [](auto& in){ in.characters[0].role = static_cast<ActorRole>(99); });
    rejected("negative stamina", IssueCode::invalidStamina, [](auto& in){ in.characters[0].currentStamina = -1; });
    rejected("stamina exceeds max", IssueCode::invalidStamina, [](auto& in){ in.characters[0].currentStamina = 101; });
    rejected("nan stamina", IssueCode::invalidStamina, [](auto& in){ in.characters[0].currentStamina = std::numeric_limits<double>::quiet_NaN(); });
    rejected("zero max stamina", IssueCode::invalidStamina, [](auto& in){ in.characters[0].maxStamina = 0; });
    rejected("empty crew list", IssueCode::invalidCrewSize, [](auto& in){ in.crews.clear(); });
    rejected("invalid crew size", IssueCode::invalidCrewSize, [](auto& in){ in.crews[0].horseIds.clear(); });
    rejected("duplicate crew id", IssueCode::duplicateId, [](auto& in){ in.crews[1].crewId = in.crews[0].crewId; });
    rejected("unknown driver", IssueCode::unknownCharacter, [](auto& in){ in.crews[0].driverId = "not-found"; });
    rejected("wrong role", IssueCode::wrongRole, [](auto& in){ in.crews[0].driverId = in.crews[0].horseIds[0]; });
    rejected("reuse horse", IssueCode::characterReused, [](auto& in){ in.crews[1].horseIds[0] = in.crews[0].horseIds[0]; });
    rejected("unassigned actor", IssueCode::characterUnassigned, [](auto& in){ in.characters.push_back({"unassigned", ActorRole::horse, 2, 3, {}, {}, {}}); });
    rejected("out of bounds lane", IssueCode::invalidStartLane, [](auto& in){ in.crews[0].startLane = 99; });
    rejected("occupied lane", IssueCode::occupiedStartLane, [](auto& in){ in.crews[1].startLane = in.crews[0].startLane; });
    rejected("empty equipment type", IssueCode::missingId, [](auto& in){ in.crews[0].frameTypeId.clear(); });
    rejected("invalid control mode", IssueCode::invalidControlMode, [](auto& in){ in.crews[0].controlMode = static_cast<ControlMode>(99); });
    check(toString(IssueCode::invalidStamina) == "invalid_stamina", "stable issue name");

    std::cout << checkCount << " checks; " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}

#include "chariot/race/validate.hpp"
#include "demo_input.hpp"

#include <algorithm>
#include <iostream>
#include <limits>
#include <string_view>

using namespace chariot::race;

namespace {
int failures = 0;
int checks = 0;

void check(bool condition, std::string_view scenario) {
    ++checks;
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
    rejected("unsupported schema", IssueCode::unsupportedSchema, [](auto& in){ in.schemaVersion = 2; });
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
    rejected("unassigned actor", IssueCode::characterUnassigned, [](auto& in){ in.characters.push_back({"unassigned", ActorRole::horse, 2, 3}); });
    rejected("out of bounds lane", IssueCode::invalidStartLane, [](auto& in){ in.crews[0].startLane = 99; });
    rejected("occupied lane", IssueCode::occupiedStartLane, [](auto& in){ in.crews[1].startLane = in.crews[0].startLane; });
    rejected("empty equipment type", IssueCode::missingId, [](auto& in){ in.crews[0].frameTypeId.clear(); });
    rejected("invalid control mode", IssueCode::invalidControlMode, [](auto& in){ in.crews[0].controlMode = static_cast<ControlMode>(99); });
    check(toString(IssueCode::invalidStamina) == "invalid_stamina", "stable issue name");

    std::cout << checks << " checks; " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}

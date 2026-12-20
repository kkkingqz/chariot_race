#include "chariot/race/validate.hpp"

#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace chariot::race {
namespace {

bool valid(ActorRole role) {
    return role == ActorRole::driver || role == ActorRole::horse;
}
bool valid(ControlMode mode) {
    return mode == ControlMode::automatic || mode == ControlMode::player_driver ||
           mode == ControlMode::owner_observed;
}
bool valid(SectionKind kind) {
    switch (kind) {
        case SectionKind::straight: case SectionKind::turn: case SectionKind::rough:
        case SectionKind::obstacle: case SectionKind::narrow: return true;
    }
    return false;
}
std::size_t horseCount(Category category) {
    switch (category) {
        case Category::one: return 1;
        case Category::two: return 2;
        case Category::four: return 4;
    }
    return 0;
}
std::string indexed(std::string_view name, std::size_t i) {
    return std::string(name) + "[" + std::to_string(i) + "]";
}
} // namespace

std::string_view toString(IssueCode code) noexcept {
    switch (code) {
        case IssueCode::unsupportedSchema: return "unsupported_schema";
        case IssueCode::missingId: return "missing_id";
        case IssueCode::invalidRulesVersion: return "invalid_rules_version";
        case IssueCode::invalidCategory: return "invalid_category";
        case IssueCode::invalidClock: return "invalid_clock";
        case IssueCode::invalidTrack: return "invalid_track";
        case IssueCode::invalidSectionKind: return "invalid_section_kind";
        case IssueCode::invalidActorRole: return "invalid_actor_role";
        case IssueCode::invalidStamina: return "invalid_stamina";
        case IssueCode::duplicateId: return "duplicate_id";
        case IssueCode::invalidControlMode: return "invalid_control_mode";
        case IssueCode::invalidCrewSize: return "invalid_crew_size";
        case IssueCode::unknownCharacter: return "unknown_character";
        case IssueCode::wrongRole: return "wrong_role";
        case IssueCode::characterReused: return "character_reused";
        case IssueCode::characterUnassigned: return "character_unassigned";
        case IssueCode::invalidStartLane: return "invalid_start_lane";
        case IssueCode::occupiedStartLane: return "occupied_start_lane";
    }
    return "unknown_issue";
}

ValidationResult validateInput(const RaceInput& input) {
    ValidationResult result;
    auto add = [&](IssueCode code, std::string field, std::string message) {
        result.issues.push_back({code, std::move(field), std::move(message)});
    };
    auto requireId = [&](const StableId& id, std::string field) {
        if (id.empty()) {
            add(IssueCode::missingId, std::move(field), "stable ID must be nonempty");
        }
    };

    if (input.schemaVersion != input_schema_version)
        add(IssueCode::unsupportedSchema, "schemaVersion", "P0 supports input schema version 1 only");
    requireId(input.raceId, "raceId");
    requireId(input.rulesetId, "rulesetId");
    // We validate shape/positive version, not a loaded ruleset's compatibility.
    if (input.rulesetVersion == 0)
        add(IssueCode::invalidRulesVersion, "rulesetVersion", "ruleset version must be positive");
    const auto expectedHorses = horseCount(input.category);
    if (expectedHorses == 0)
        add(IssueCode::invalidCategory, "category", "category requires 1, 2 or 4 horses");
    if (input.tickDurationUs == 0 || input.tickDurationUs > 1'000'000)
        add(IssueCode::invalidClock, "tickDurationUs", "P0 requires 1 to 1000000 microseconds");
    if (input.maxTicks == 0)
        add(IssueCode::invalidClock, "maxTicks", "positive computational guard required");

    requireId(input.track.trackId, "track.trackId");
    if (input.track.laps == 0)
        add(IssueCode::invalidTrack, "track.laps", "laps must be positive");
    if (input.track.sections.empty())
        add(IssueCode::invalidTrack, "track.sections", "at least one section required");
    std::set<StableId> sectionIds;
    double lapLength = 0.0;
    for (std::size_t i = 0; i < input.track.sections.size(); ++i) {
        const auto& section = input.track.sections[i];
        const auto field = indexed("track.sections", i);
        requireId(section.sectionId, field + ".sectionId");
        if (!section.sectionId.empty() && !sectionIds.insert(section.sectionId).second)
            add(IssueCode::duplicateId, field + ".sectionId", "section ID is already used");
        if (!valid(section.kind))
            add(IssueCode::invalidSectionKind, field + ".kind", "unknown section kind");
        if (!std::isfinite(section.lengthMeters) || section.lengthMeters <= 0.0)
            add(IssueCode::invalidTrack, field + ".lengthMeters", "section length must be finite and positive");
        else
            lapLength += section.lengthMeters;
        if (section.laneCount == 0 || section.laneCount > 32)
            add(IssueCode::invalidTrack, field + ".laneCount", "P0 nominal lane count must be 1..32");
    }
    if (!std::isfinite(lapLength * static_cast<double>(input.track.laps)))
        add(IssueCode::invalidTrack, "track", "total nominal distance must be finite");

    std::map<StableId, ActorRole> actors;
    for (std::size_t i = 0; i < input.characters.size(); ++i) {
        const auto& actor = input.characters[i];
        const auto field = indexed("characters", i);
        requireId(actor.characterId, field + ".characterId");
        if (!actor.characterId.empty() && !actors.emplace(actor.characterId, actor.role).second)
            add(IssueCode::duplicateId, field + ".characterId", "character ID is already used");
        if (!valid(actor.role))
            add(IssueCode::invalidActorRole, field + ".role", "unknown actor role");
        if (!std::isfinite(actor.currentStamina) || !std::isfinite(actor.maxStamina) ||
            actor.maxStamina <= 0.0 || actor.currentStamina < 0.0 ||
            actor.currentStamina > actor.maxStamina)
            add(IssueCode::invalidStamina, field, "require finite 0 <= currentStamina <= maxStamina, max > 0");
    }

    if (input.crews.empty())
        add(IssueCode::invalidCrewSize, "crews", "at least one crew required");
    std::set<StableId> crewIds;
    std::set<StableId> assigned;
    std::set<std::uint32_t> startLanes;
    const auto firstLaneCount = input.track.sections.empty() ? 0u : input.track.sections.front().laneCount;

    auto assign = [&](const StableId& id, ActorRole role, const std::string& field) {
        requireId(id, field);
        if (id.empty()) return;
        const auto actor = actors.find(id);
        if (actor == actors.end()) {
            add(IssueCode::unknownCharacter, field, "character reference not found");
            return;
        }
        if (actor->second != role)
            add(IssueCode::wrongRole, field, "character role does not match crew role");
        if (!assigned.insert(id).second)
            add(IssueCode::characterReused, field, "character assigned more than once in this race");
    };

    for (std::size_t i = 0; i < input.crews.size(); ++i) {
        const auto& crew = input.crews[i];
        const auto field = indexed("crews", i);
        requireId(crew.crewId, field + ".crewId");
        if (!crew.crewId.empty() && !crewIds.insert(crew.crewId).second)
            add(IssueCode::duplicateId, field + ".crewId", "crew ID is already used");
        if (!valid(crew.controlMode))
            add(IssueCode::invalidControlMode, field + ".controlMode", "unknown control mode");
        if (expectedHorses != 0 && crew.horseIds.size() != expectedHorses)
            add(IssueCode::invalidCrewSize, field + ".horseIds", "horse count does not match category");
        assign(crew.driverId, ActorRole::driver, field + ".driverId");
        for (std::size_t j = 0; j < crew.horseIds.size(); ++j)
            assign(crew.horseIds[j], ActorRole::horse, indexed(field + ".horseIds", j));

        if (crew.startLane >= firstLaneCount)
            add(IssueCode::invalidStartLane, field + ".startLane", "start lane is outside first section");
        else if (!startLanes.insert(crew.startLane).second)
            add(IssueCode::occupiedStartLane, field + ".startLane", "P0 requires distinct starting lanes");
        requireId(crew.frameTypeId, field + ".frameTypeId");
        requireId(crew.runningGearTypeId, field + ".runningGearTypeId");
        requireId(crew.harnessTypeId, field + ".harnessTypeId");
    }
    for (const auto& actor : input.characters)
        if (!actor.characterId.empty() && assigned.count(actor.characterId) == 0)
            add(IssueCode::characterUnassigned, "characters", "unassigned P0 character: " + actor.characterId);
    return result;
}

} // namespace chariot::race

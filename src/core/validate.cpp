#include "chariot/race/validate.hpp"

#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <tuple>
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
        case IssueCode::invalidTurnGeometry: return "invalid_turn_geometry";
        case IssueCode::invalidStartRow: return "invalid_start_row";
        case IssueCode::invalidRuleset: return "invalid_ruleset";
        case IssueCode::invalidPolicy: return "invalid_policy";
        case IssueCode::rulesetMismatch: return "ruleset_mismatch";
        case IssueCode::invalidCatalog: return "invalid_catalog";
        case IssueCode::invalidCommand: return "invalid_command";
        case IssueCode::invalidPlan: return "invalid_plan";
        case IssueCode::invalidRelationship: return "invalid_relationship";
        case IssueCode::invalidInjury: return "invalid_injury";
        case IssueCode::checkpointMismatch: return "checkpoint_mismatch";
        case IssueCode::invalidBatch: return "invalid_batch";
        case IssueCode::invalidSurface: return "invalid_surface";
        case IssueCode::invalidAttribute: return "invalid_attribute";
        case IssueCode::invalidComponent: return "invalid_component";
        case IssueCode::unknownComponentType: return "unknown_component_type";
    }
    return "unknown_issue";
}

const ComponentParameterSpec* findComponentParameter(ComponentKind kind, std::string_view name) noexcept {
    for (const auto& spec : componentParameterCatalogue())
        if (spec.kind == kind && spec.name == name) return &spec;
    return nullptr;
}

const std::vector<ComponentParameterSpec>& componentParameterCatalogue() {
    // Names read by the baseline formulas (ADR-0012), with working ranges.
    static const std::vector<ComponentParameterSpec> catalogue = {
        {ComponentKind::frame, "massKg", 50.0, 400.0, 150.0},
        {ComponentKind::frame, "handling", 0.5, 1.5, 1.0},
        {ComponentKind::frame, "durability", 0.1, 5.0, 1.0},
        {ComponentKind::running_gear, "rollingDrag", 0.0, 0.3, 0.0},
        {ComponentKind::running_gear, "handling", 0.5, 1.5, 1.0},
        {ComponentKind::running_gear, "durability", 0.1, 5.0, 1.0},
        {ComponentKind::harness, "transfer", 0.5, 1.2, 1.0},
        {ComponentKind::harness, "control", 0.5, 1.5, 1.0},
        {ComponentKind::harness, "durability", 0.1, 5.0, 1.0},
    };
    return catalogue;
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

    if (input.schemaVersion < input_schema_version || input.schemaVersion > max_supported_input_schema)
        add(IssueCode::unsupportedSchema, "schemaVersion", "supported input schema versions are 1, 2, 3, 4 and 5");
    const bool lanes = input.schemaVersion >= input_schema_version_lanes;
    const bool actorsSchema = input.schemaVersion >= input_schema_version_actors;
    const bool decisionsSchema = input.schemaVersion >= input_schema_version_decisions;
    const bool surfaces = input.schemaVersion >= input_schema_version_sections;
    if (lanes && (input.track.laneCount == 0 || input.track.laneCount > 32))
        add(IssueCode::invalidTrack, "track.laneCount", "track lane count must be 1..32");
    if (!lanes && input.track.laneCount != 0)
        add(IssueCode::invalidTrack, "track.laneCount", "track lane count is a schema 2 field");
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
    std::set<StableId> obstacleIds;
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
        else if (lanes && input.track.laneCount != 0 && section.laneCount > input.track.laneCount)
            add(IssueCode::invalidTrack, field + ".laneCount", "open lanes exceed track lane count");
        if (lanes) {
            const bool radiusSet = section.innerRadiusMeters != 0.0 || section.laneSpacingMeters != 0.0;
            if (section.kind == SectionKind::turn) {
                if (!std::isfinite(section.innerRadiusMeters) || section.innerRadiusMeters <= 0.0)
                    add(IssueCode::invalidTurnGeometry, field + ".innerRadiusMeters", "turn needs a finite positive inner radius");
                if (!std::isfinite(section.laneSpacingMeters) || section.laneSpacingMeters <= 0.0)
                    add(IssueCode::invalidTurnGeometry, field + ".laneSpacingMeters", "turn needs a finite positive lane spacing");
            } else if (radiusSet) {
                add(IssueCode::invalidTurnGeometry, field, "only turn sections have a radius");
            }
            if (section.kind == SectionKind::turn && std::isfinite(section.lengthMeters) && section.lengthMeters > 0.0 &&
                std::isfinite(section.innerRadiusMeters) && section.innerRadiusMeters > 0.0 &&
                std::isfinite(section.laneSpacingMeters) && section.laneSpacingMeters > 0.0) {
                const double lanesOut = input.track.laneCount == 0 ? 0.0 : input.track.laneCount - 1.0;
                const double outer = section.lengthMeters *
                    (section.innerRadiusMeters + lanesOut * section.laneSpacingMeters) / section.innerRadiusMeters;
                if (!std::isfinite(outer) || !std::isfinite(outer * static_cast<double>(input.track.laps)))
                    add(IssueCode::invalidTurnGeometry, field, "outer lane length must be finite");
            }
        } else if (section.innerRadiusMeters != 0.0 || section.laneSpacingMeters != 0.0) {
            add(IssueCode::invalidTurnGeometry, field, "turn geometry is a schema 2 field");
        }
        // Schema 5 surfaces (ADR-0018).
        if (!surfaces) {
            if (section.roughness != 0.0 || !section.obstacles.empty())
                add(IssueCode::invalidSurface, field, "roughness and obstacles are schema 5 fields");
            continue;
        }
        if (section.roughness != 0.0) {
            if (section.kind != SectionKind::rough)
                add(IssueCode::invalidSurface, field + ".roughness", "only rough sections have a roughness");
            else if (!std::isfinite(section.roughness) || section.roughness < 0.0 || section.roughness > 1.0)
                add(IssueCode::invalidSurface, field + ".roughness", "roughness must be 0..1");
        }
        if (section.kind == SectionKind::obstacle && section.obstacles.empty())
            add(IssueCode::invalidSurface, field + ".obstacles", "an obstacle section needs at least one obstacle");
        if (section.kind != SectionKind::obstacle && !section.obstacles.empty())
            add(IssueCode::invalidSurface, field + ".obstacles", "only obstacle sections have obstacles");
        for (std::size_t k = 0; k < section.obstacles.size(); ++k) {
            const auto& obstacle = section.obstacles[k];
            const auto at = indexed(field + ".obstacles", k);
            requireId(obstacle.obstacleId, at + ".obstacleId");
            if (!obstacle.obstacleId.empty() && !obstacleIds.insert(obstacle.obstacleId).second)
                add(IssueCode::duplicateId, at + ".obstacleId", "obstacle ID is already used");
            if (!std::isfinite(obstacle.atFraction) || obstacle.atFraction < 0.0 || obstacle.atFraction > 1.0)
                add(IssueCode::invalidSurface, at + ".atFraction", "atFraction must be 0..1");
            if (obstacle.lanes.empty())
                add(IssueCode::invalidSurface, at + ".lanes", "an obstacle lies on at least one lane");
            std::set<std::uint32_t> seen;
            for (const auto lane : obstacle.lanes) {
                if (lane >= section.laneCount)
                    add(IssueCode::invalidSurface, at + ".lanes", "an obstacle lies on open lanes of its section");
                if (!seen.insert(lane).second)
                    add(IssueCode::invalidSurface, at + ".lanes", "a lane is listed twice");
            }
        }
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
        const CharacterAttributes average;
        const auto& a = actor.attributes;
        const bool attributesSet = a.strength != average.strength || a.agility != average.agility ||
                                   a.endurance != average.endurance || a.temperament != average.temperament ||
                                   a.intelligence != average.intelligence || a.pride != average.pride || a.will != average.will ||
                                   a.tenderness != average.tenderness || a.charisma != average.charisma ||
                                   a.beauty != average.beauty || !actor.worldview.isDefault();
        if (!actorsSchema && (attributesSet || !actor.skills.empty() || !actor.traits.empty())) {
            add(IssueCode::invalidAttribute, field, "attributes, skills and traits are schema 3 fields");
            continue;
        }
        const std::pair<const char*, std::uint32_t> values[] = {
            {"strength", a.strength}, {"agility", a.agility}, {"endurance", a.endurance},
            {"temperament", a.temperament}, {"intelligence", a.intelligence}, {"pride", a.pride}, {"will", a.will},
            {"tenderness", a.tenderness}, {"charisma", a.charisma}, {"beauty", a.beauty}};
        for (const auto& [name, value] : values)
            if (value < 1 || value > 6) add(IssueCode::invalidAttribute, field + ".attributes." + name, "must be 1..6");
        for (const auto& [skill, level] : actor.skills) {
            if (skill.empty()) add(IssueCode::missingId, field + ".skills", "skill ID must be nonempty");
            else if (level < 1 || level > 6) add(IssueCode::invalidAttribute, field + ".skills." + skill, "must be 1..6");
        }
        std::set<StableId> traits;
        for (std::size_t t = 0; t < actor.traits.size(); ++t) {
            requireId(actor.traits[t], indexed(field + ".traits", t));
            if (!actor.traits[t].empty() && !traits.insert(actor.traits[t]).second)
                add(IssueCode::duplicateId, indexed(field + ".traits", t), "trait listed twice");
        }
    }

    std::map<StableId, ComponentKind> componentTypes;
    if (!actorsSchema && !input.componentTypes.empty())
        add(IssueCode::invalidComponent, "componentTypes", "component types are a schema 3 field");
    for (std::size_t i = 0; actorsSchema && i < input.componentTypes.size(); ++i) {
        const auto& type = input.componentTypes[i];
        const auto field = indexed("componentTypes", i);
        requireId(type.typeId, field + ".typeId");
        if (type.kind != ComponentKind::frame && type.kind != ComponentKind::running_gear && type.kind != ComponentKind::harness)
            add(IssueCode::invalidComponent, field + ".kind", "unknown component kind");
        if (!type.typeId.empty() && !componentTypes.emplace(type.typeId, type.kind).second)
            add(IssueCode::duplicateId, field + ".typeId", "component type ID is already used");
        for (const auto& [name, value] : type.parameters) {
            const auto* known = findComponentParameter(type.kind, name);
            if (!known) {
                add(IssueCode::invalidComponent, field + ".parameters." + name, "unknown parameter for this kind of component");
            } else if (!std::isfinite(value) || value < known->min || value > known->max) {
                add(IssueCode::invalidComponent, field + ".parameters." + name,
                    "must be within " + std::to_string(known->min) + ".." + std::to_string(known->max));
            }
        }
    }

    if (input.crews.empty())
        add(IssueCode::invalidCrewSize, "crews", "at least one crew required");
    std::set<StableId> crewIds;
    std::set<StableId> assigned;
    std::set<std::pair<std::uint32_t, std::uint32_t>> startSlots;  // (row, lane)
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

        if (!lanes && crew.startRow != 0)
            add(IssueCode::invalidStartRow, field + ".startRow", "schema 1 has a single start row");
        if (lanes && crew.startRow > 63)
            add(IssueCode::invalidStartRow, field + ".startRow", "start row must be 0..63");
        if (crew.startLane >= firstLaneCount)
            add(IssueCode::invalidStartLane, field + ".startLane", "start lane is outside first section");
        else if (!startSlots.insert({crew.startRow, crew.startLane}).second)
            add(IssueCode::occupiedStartLane, field + ".startLane", "start slot (row, lane) is already taken");
        requireId(crew.frameTypeId, field + ".frameTypeId");
        requireId(crew.runningGearTypeId, field + ".runningGearTypeId");
        requireId(crew.harnessTypeId, field + ".harnessTypeId");
        const bool planSet = crew.plan.pace != RacePlan{}.pace || crew.plan.risk != RacePlan{}.risk;
        if (!decisionsSchema && planSet)
            add(IssueCode::invalidPlan, field + ".plan", "race plans need schema 4");
        if (decisionsSchema && (!std::isfinite(crew.plan.pace) || crew.plan.pace < 0.0 || crew.plan.pace > 1.0))
            add(IssueCode::invalidPlan, field + ".plan.pace", "pace must be 0..1");
        if (decisionsSchema && (crew.plan.risk < -3 || crew.plan.risk > 3))
            add(IssueCode::invalidPlan, field + ".plan.risk", "risk must be -3..+3");
        if (actorsSchema) {
            const std::tuple<const StableId&, ComponentKind, const char*> refs[] = {
                {crew.frameTypeId, ComponentKind::frame, ".frameTypeId"},
                {crew.runningGearTypeId, ComponentKind::running_gear, ".runningGearTypeId"},
                {crew.harnessTypeId, ComponentKind::harness, ".harnessTypeId"}};
            for (const auto& [id, kind, name] : refs) {
                if (id.empty()) continue;
                const auto it = componentTypes.find(id);
                if (it == componentTypes.end())
                    add(IssueCode::unknownComponentType, field + name, "component type not found");
                else if (it->second != kind)
                    add(IssueCode::unknownComponentType, field + name, "component type is of another kind");
            }
        }
    }
    for (const auto& actor : input.characters)
        if (!actor.characterId.empty() && assigned.count(actor.characterId) == 0)
            add(IssueCode::characterUnassigned, "characters", "unassigned P0 character: " + actor.characterId);
    if (!decisionsSchema && !input.relationships.empty())
        add(IssueCode::invalidRelationship, "relationships", "relationships need schema 4");
    std::set<std::pair<StableId, StableId>> pairs;
    for (std::size_t i = 0; decisionsSchema && i < input.relationships.size(); ++i) {
        const auto& r = input.relationships[i];
        const auto field = indexed("relationships", i);
        for (const auto* id : {&r.fromId, &r.toId})
            if (actors.count(*id) == 0)
                add(IssueCode::invalidRelationship, field + (id == &r.fromId ? ".fromId" : ".toId"), "character not found");
        if (r.fromId == r.toId) add(IssueCode::invalidRelationship, field, "a character has no relationship to itself");
        else if (!pairs.insert({r.fromId, r.toId}).second)
            add(IssueCode::invalidRelationship, field, "relationship (from, to) is already given");
        for (const auto& [value, name] : {std::pair{r.affection, ".affection"}, {r.trust, ".trust"}, {r.respect, ".respect"}})
            if (value < -3 || value > 3) add(IssueCode::invalidRelationship, field + name, "must be -3..+3");
    }
    return result;
}

} // namespace chariot::race

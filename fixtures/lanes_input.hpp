#pragma once

// Synthetic lane-model fixture (schema 2), the typed twin of
// fixtures/lanes/oval_v2.json. Not balanced game content.

#include "chariot/race/contracts.hpp"

#include <string>
#include <utility>

namespace chariot::race::fixtures {

inline RaceInput laneDemoInput(Category category = Category::one, unsigned crewCount = 6) {
    RaceInput input;
    input.schemaVersion = input_schema_version_lanes;
    input.raceId = "demo.oval";
    input.rulesetId = "baseline";
    input.rulesetVersion = 1;
    input.seed = 7;
    input.tickDurationUs = 100'000;
    input.maxTicks = 6000;
    input.category = category;
    input.track.trackId = "demo.oval";
    input.track.laps = 2;
    input.track.laneCount = 4;
    input.track.sections = {
        {"straight.home", SectionKind::straight, 120.0, 4, 0.0, 0.0},
        {"turn.north", SectionKind::turn, 94.25, 4, 30.0, 1.5},
        {"straight.back", SectionKind::straight, 120.0, 4, 0.0, 0.0},
        {"turn.south", SectionKind::turn, 94.25, 4, 30.0, 1.5},
    };
    const auto horses = static_cast<unsigned>(category);
    for (unsigned i = 0; i < crewCount; ++i) {
        const auto n = std::to_string(i + 1);
        CrewEntry crew;
        crew.crewId = "crew." + n;
        crew.driverId = "driver." + n;
        crew.startLane = i % 4;
        crew.startRow = i / 4;
        crew.frameTypeId = "frame.light";
        crew.runningGearTypeId = "gear.standard";
        crew.harnessTypeId = "harness.standard";
        input.characters.push_back({crew.driverId, ActorRole::driver, 90.0, 100.0, {}, {}, {}});
        for (unsigned j = 0; j < horses; ++j) {
            auto horse = "horse." + n + "." + std::to_string(j + 1);
            input.characters.push_back({horse, ActorRole::horse, 100.0, 110.0, {}, {}, {}});
            crew.horseIds.push_back(std::move(horse));
        }
        input.crews.push_back(std::move(crew));
    }
    return input;
}

// Schema 3 twin (fixtures/lanes/oval_v3.json): the same race with character
// attributes, a driving skill, traits and component types. Crew n gets
// attributes that rise with n so that results are not all equal.
inline RaceInput actorsDemoInput(Category category = Category::one, unsigned crewCount = 6) {
    RaceInput input = laneDemoInput(category, crewCount);
    input.schemaVersion = input_schema_version_actors;
    input.raceId = "demo.oval.actors";
    for (auto& character : input.characters) {
        const auto n = static_cast<std::uint32_t>(std::stoul(character.characterId.substr(character.characterId.find('.') + 1)));
        auto& a = character.attributes;
        a.strength = 2 + n % 4;
        a.agility = 2 + (n + 1) % 4;
        a.endurance = 2 + (n + 2) % 4;
        a.temperament = 3;
        a.intelligence = 3;
        a.pride = 3;
        a.will = 3;
        if (character.role == ActorRole::driver) {
            character.skills["driving"] = 2 + n % 5;
            if (n % 2 == 0) character.traits.push_back("trait.steady");
        }
    }
    input.componentTypes = {
        {"frame.light", ComponentKind::frame, {{"massKg", 130.0}, {"handling", 1.05}, {"durability", 0.8}}},
        {"frame.heavy", ComponentKind::frame, {{"massKg", 190.0}, {"handling", 0.95}, {"durability", 1.4}}},
        {"gear.standard", ComponentKind::running_gear, {{"rollingDrag", 0.02}, {"handling", 1.0}, {"durability", 1.0}}},
        {"harness.standard", ComponentKind::harness, {{"transfer", 1.0}, {"control", 1.0}, {"durability", 1.0}}},
    };
    for (std::size_t i = 0; i < input.crews.size(); ++i)
        if (i % 2 == 1) input.crews[i].frameTypeId = "frame.heavy";
    return input;
}

// Schema 4 (decisions, ADR-0013): actors plus race plans and a few
// relationships between drivers; varied temperaments and will.
inline RaceInput decisionsDemoInput(Category category = Category::one, unsigned crewCount = 6) {
    RaceInput input = actorsDemoInput(category, crewCount);
    input.schemaVersion = input_schema_version_decisions;
    input.raceId = "demo.oval.decisions";
    for (auto& character : input.characters) {
        const auto n = static_cast<std::uint32_t>(std::stoul(character.characterId.substr(character.characterId.find('.') + 1)));
        character.attributes.temperament = 2 + (n + 3) % 4;
        character.attributes.will = 2 + n % 3;
        character.attributes.pride = 2 + (n + 1) % 3;
    }
    for (std::size_t i = 0; i < input.crews.size(); ++i) {
        input.crews[i].plan.pace = 0.8 + 0.04 * static_cast<double>(i % 4);
        input.crews[i].plan.risk = static_cast<std::int32_t>(i % 5) - 2;
    }
    for (std::size_t i = 0; i + 1 < input.crews.size(); ++i) {
        const auto& a = input.crews[i].driverId;
        const auto& b = input.crews[i + 1].driverId;
        const auto v = static_cast<std::int32_t>(i % 7) - 3;
        input.relationships.push_back({a, b, v, -v, 1});
        input.relationships.push_back({b, a, -v, v, 0});
    }
    return input;
}

// Schema 5 (section surfaces, ADR-0018): the decisions race on an oval whose
// back straight is split into rough ground and a log lying across the two
// inner lanes (fixtures/lanes/oval_v5.json is its JSON twin).
inline RaceInput surfacesDemoInput(Category category = Category::one, unsigned crewCount = 6) {
    RaceInput input = decisionsDemoInput(category, crewCount);
    input.schemaVersion = input_schema_version_sections;
    input.raceId = "demo.oval.surfaces";
    input.track.trackId = "demo.oval.surfaces";
    TrackSection rough{"rough.back", SectionKind::rough, 60.0, 4, 0.0, 0.0};
    rough.roughness = 0.6;
    TrackSection log{"obstacle.back", SectionKind::obstacle, 60.0, 4, 0.0, 0.0};
    log.obstacles.push_back({"log.back", 0.5, {0, 1}});
    input.track.sections = {
        {"straight.home", SectionKind::straight, 120.0, 4, 0.0, 0.0},
        {"turn.north", SectionKind::turn, 94.25, 4, 30.0, 1.5},
        rough,
        log,
        {"turn.south", SectionKind::turn, 94.25, 4, 30.0, 1.5},
    };
    return input;
}

} // namespace chariot::race::fixtures

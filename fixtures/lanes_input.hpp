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
        input.characters.push_back({crew.driverId, ActorRole::driver, 90.0, 100.0});
        for (unsigned j = 0; j < horses; ++j) {
            auto horse = "horse." + n + "." + std::to_string(j + 1);
            input.characters.push_back({horse, ActorRole::horse, 100.0, 110.0});
            crew.horseIds.push_back(std::move(horse));
        }
        input.crews.push_back(std::move(crew));
    }
    return input;
}

} // namespace chariot::race::fixtures

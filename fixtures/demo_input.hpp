#pragma once

#include "chariot/race/contracts.hpp"
#include <utility>

namespace chariot::race::fixtures {

// Synthetic fixture (not balanced game content).
inline RaceInput demoInput(Category category = Category::one) {
    RaceInput input;
    input.raceId = "demo.race";
    input.rulesetId = "p0.contract-only";
    input.seed = 42;
    input.maxTicks = 12000;
    input.category = category;
    input.track = {"demo.track", 2, {
        {"straight.a", SectionKind::straight, 100.0, 2},
        {"turn.a", SectionKind::turn, 60.0, 2},
        {"straight.b", SectionKind::straight, 100.0, 2},
        {"turn.b", SectionKind::turn, 60.0, 2}
    }};
    const auto horseCount = static_cast<unsigned>(category);
    for (unsigned i = 0; i < 2; ++i) {
        const auto suffix = std::to_string(i + 1);
        CrewEntry crew;
        crew.crewId = "crew." + suffix;
        crew.driverId = "driver." + suffix;
        crew.startLane = i;
        crew.frameTypeId = "frame.demo";
        crew.runningGearTypeId = "gear.demo";
        crew.harnessTypeId = "harness.demo";
        input.characters.push_back({crew.driverId, ActorRole::driver, 85.0, 100.0, {}, {}, {}});
        for (unsigned j = 0; j < horseCount; ++j) {
            auto horseId = "horse." + suffix + "." + std::to_string(j + 1);
            input.characters.push_back({horseId, ActorRole::horse, 90.0, 110.0, {}, {}, {}});
            crew.horseIds.push_back(std::move(horseId));
        }
        input.crews.push_back(std::move(crew));
    }
    return input;
}

} // namespace chariot::race::fixtures

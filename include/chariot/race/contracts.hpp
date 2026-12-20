#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace chariot::race {

inline constexpr std::uint32_t input_schema_version = 1;
using StableId = std::string;

// Minimal P0 input, not the complete RaceInput projection.
enum class Category : std::uint8_t { one = 1, two = 2, four = 4 };
enum class ActorRole : std::uint8_t { driver, horse };
enum class ControlMode : std::uint8_t { automatic, player_driver, owner_observed };
enum class SectionKind : std::uint8_t { straight, turn, rough, obstacle, narrow };

struct TrackSection {
    StableId sectionId;
    SectionKind kind{SectionKind::straight};
    double lengthMeters{};
    std::uint32_t laneCount{};
};

struct TrackDefinition {
    StableId trackId;
    std::uint32_t laps{1};
    std::vector<TrackSection> sections;
};

struct CharacterSnapshot {
    StableId characterId;
    ActorRole role{ActorRole::driver};
    double currentStamina{};
    double maxStamina{};
};

struct CrewEntry {
    StableId crewId;
    StableId driverId;
    std::vector<StableId> horseIds;  // Ordered local roles in the crew.
    std::uint32_t startLane{};       // Zero-based; P0 nominal lane start.
    StableId frameTypeId;
    StableId runningGearTypeId;
    StableId harnessTypeId;
    ControlMode controlMode{ControlMode::automatic};
};

struct RaceInput {
    std::uint32_t schemaVersion{input_schema_version};
    StableId raceId;
    StableId rulesetId;
    std::uint32_t rulesetVersion{1};
    std::uint64_t seed{};
    std::uint32_t tickDurationUs{100'000};  // Initial experimental value.
    std::uint64_t maxTicks{};               // Computational guard, not DNF.
    Category category{Category::one};
    TrackDefinition track;
    std::vector<CharacterSnapshot> characters;
    std::vector<CrewEntry> crews;
};

} // namespace chariot::race

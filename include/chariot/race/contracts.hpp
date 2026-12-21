#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace chariot::race {

// Schema 1 = P0 profile. Schema 2 = lane model (ADR-0007): track lanes, turn
// geometry, start rows. Schema 2 is a draft until P4; additive fields only.
inline constexpr std::uint32_t input_schema_version = 1;
inline constexpr std::uint32_t input_schema_version_lanes = 2;
inline constexpr std::uint32_t max_supported_input_schema = 2;
using StableId = std::string;

// Minimal P0 input, not the complete RaceInput projection.
enum class Category : std::uint8_t { one = 1, two = 2, four = 4 };
enum class ActorRole : std::uint8_t { driver, horse };
enum class ControlMode : std::uint8_t { automatic, player_driver, owner_observed };
enum class SectionKind : std::uint8_t { straight, turn, rough, obstacle, narrow };

struct TrackSection {
    StableId sectionId;
    SectionKind kind{SectionKind::straight};
    double lengthMeters{};       // Along lane 0 (the innermost lane) in schema 2.
    std::uint32_t laneCount{};   // Schema 2: open lanes here, innermost first; <= track lanes.
    // Schema 2, turns only: radius of lane 0 and the distance between lane
    // centre lines. Used for lane lengths and corner speed, never as width.
    double innerRadiusMeters{};
    double laneSpacingMeters{};
};

struct TrackDefinition {
    StableId trackId;
    std::uint32_t laps{1};
    std::vector<TrackSection> sections;
    std::uint32_t laneCount{};   // Schema 2: lanes of the track (default content: 4).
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
    std::uint32_t startRow{};        // Schema 2: 0 = front row; rows stand behind the line.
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

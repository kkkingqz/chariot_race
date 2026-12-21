#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace chariot::race {

// Schema 1 = P0 profile. Schema 2 = lane model (ADR-0007): track lanes, turn
// geometry, start rows. Schema 3 = actors and equipment (ADR-0012): character
// attributes, skills, traits, component types. Drafts until P4; additive only.
inline constexpr std::uint32_t input_schema_version = 1;
inline constexpr std::uint32_t input_schema_version_lanes = 2;
inline constexpr std::uint32_t input_schema_version_actors = 3;
inline constexpr std::uint32_t max_supported_input_schema = 3;
using StableId = std::string;

// Minimal P0 input, not the complete RaceInput projection.
enum class Category : std::uint8_t { one = 1, two = 2, four = 4 };
enum class ActorRole : std::uint8_t { driver, horse };
enum class ControlMode : std::uint8_t { automatic, player_driver, owner_observed };
enum class SectionKind : std::uint8_t { straight, turn, rough, obstacle, narrow };
enum class ComponentKind : std::uint8_t { frame, running_gear, harness };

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

// Schema 3: working scale 1..6, 3 is average (GDD). Before schema 3 every
// character counts as average.
struct CharacterAttributes {
    std::uint32_t strength{3};
    std::uint32_t agility{3};
    std::uint32_t endurance{3};
    std::uint32_t temperament{3};
    std::uint32_t intelligence{3};
    std::uint32_t pride{3};
    std::uint32_t will{3};
};

struct CharacterSnapshot {
    StableId characterId;
    ActorRole role{ActorRole::driver};
    double currentStamina{};
    double maxStamina{};
    CharacterAttributes attributes;              // Schema 3.
    std::map<StableId, std::uint32_t, std::less<>> skills;  // Schema 3: skill ID -> 1..6; a missing skill counts as average (3).
    std::vector<StableId> traits;                // Schema 3: trait IDs from content.
};

// Schema 3: an equipment type. Parameters are named numbers read by the
// formulas, each with a baseline default when missing (ADR-0012).
struct ComponentType {
    StableId typeId;
    ComponentKind kind{ComponentKind::frame};
    std::map<std::string, double, std::less<>> parameters;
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
    std::vector<ComponentType> componentTypes;  // Schema 3.
};

} // namespace chariot::race

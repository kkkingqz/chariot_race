#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace chariot::race {

// Schema 1 = P0 profile. Schema 2 = lane model (ADR-0007): track lanes, turn
// geometry, start rows. Schema 3 = actors and equipment (ADR-0012): character
// attributes, skills, traits, component types. Schema 4 = decisions (ADR-0013):
// race plans and relationships. Schema 5 = section surfaces (ADR-0018): rough
// ground and fixed obstacles. Drafts until P6; additive only.
inline constexpr std::uint32_t input_schema_version = 1;
inline constexpr std::uint32_t input_schema_version_lanes = 2;
inline constexpr std::uint32_t input_schema_version_actors = 3;
inline constexpr std::uint32_t input_schema_version_decisions = 4;
inline constexpr std::uint32_t input_schema_version_sections = 5;
inline constexpr std::uint32_t max_supported_input_schema = 5;
using StableId = std::string;

// Minimal P0 input, not the complete RaceInput projection.
enum class Category : std::uint8_t { one = 1, two = 2, four = 4 };
enum class ActorRole : std::uint8_t { driver, horse };
enum class ControlMode : std::uint8_t { automatic, player_driver, owner_observed };
enum class SectionKind : std::uint8_t { straight, turn, rough, obstacle, narrow };
enum class ComponentKind : std::uint8_t { frame, running_gear, harness };

// Schema 5, obstacle sections only (ADR-0018): a fixed obstacle lying across
// some lanes at one point of its section. The point is a share of the section's
// length, the same on every lane (lanes differ in length on a turn).
struct TrackObstacle {
    StableId obstacleId;               // Unique on the track.
    double atFraction{0.5};            // 0..1 along the section.
    std::vector<std::uint32_t> lanes;  // Lanes it lies on: open lanes of its section, no repeats.
};

struct TrackSection {
    StableId sectionId;
    SectionKind kind{SectionKind::straight};
    double lengthMeters{};       // Along lane 0 (the innermost lane) in schema 2.
    std::uint32_t laneCount{};   // Schema 2: open lanes here, innermost first; <= track lanes.
    // Schema 2, turns only: radius of lane 0 and the distance between lane
    // centre lines. Used for lane lengths and corner speed, never as width.
    double innerRadiusMeters{};
    double laneSpacingMeters{};
    // Schema 5 (ADR-0018). Rough sections only: how rough the ground is, 0..1
    // (0 = no effect). Read by the RoughSpeed and RoughShock formulas.
    double roughness{};
    // Obstacle sections only: the obstacles lying on it (at least one).
    std::vector<TrackObstacle> obstacles{};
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
    // H3 (ADR-0025): the rest of the GDD's base characteristics (GDD §7):
    // mental tenderness and charisma, physical beauty. Not read by the race yet.
    std::uint32_t tenderness{3};
    std::uint32_t charisma{3};
    std::uint32_t beauty{3};
};

// H3 (ADR-0025): the GDD's worldview, three axes of three states each (GDD
// §7). The middle state is the default. Not read by the race yet.
enum class WorldviewOthers : std::uint8_t { kind, selfish, evil };          // Отношение к другим.
enum class WorldviewRules : std::uint8_t { principled, conformist, chaotic };  // Правила и нормы.
enum class WorldviewEmotions : std::uint8_t { passionate, balanced, quiet };  // Выражение эмоций.
struct Worldview {
    WorldviewOthers others{WorldviewOthers::selfish};
    WorldviewRules rules{WorldviewRules::conformist};
    WorldviewEmotions emotions{WorldviewEmotions::balanced};
    [[nodiscard]] bool isDefault() const noexcept {
        return others == WorldviewOthers::selfish && rules == WorldviewRules::conformist &&
               emotions == WorldviewEmotions::balanced;
    }
};

struct CharacterSnapshot {
    StableId characterId;
    ActorRole role{ActorRole::driver};
    double currentStamina{};
    double maxStamina{};
    CharacterAttributes attributes;              // Schema 3.
    std::map<StableId, std::uint32_t, std::less<>> skills;  // Schema 3: skill ID -> 1..6; a missing skill counts as average (3).
    std::vector<StableId> traits;                // Schema 3: trait IDs from content.
    Worldview worldview{};                       // H3 (schema 3+, optional).
};

// Schema 3: an equipment type. Parameters are named numbers read by the
// formulas, each with a baseline default when missing (ADR-0012).
struct ComponentType {
    StableId typeId;
    ComponentKind kind{ComponentKind::frame};
    std::map<std::string, double, std::less<>> parameters;
};

// Schema 4: the crew's race plan, read by its decisions as factors.
struct RacePlan {
    double pace{0.85};             // Wanted pace as a share of top speed, 0..1.
    std::int32_t risk{};           // Willingness to take risks, -3..+3.
};

// Schema 4: how one character regards another, -3..+3 each (GDD scale).
struct Relationship {
    StableId fromId;
    StableId toId;
    std::int32_t affection{};
    std::int32_t trust{};
    std::int32_t respect{};
};

// controlMode (P4): automatic = the policy decides; player_driver = the driver's
// decisions wait for the player's commands (waiting_for_input);
// owner_observed = the policy decides and the owner may send signals.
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
    RacePlan plan;                   // Schema 4.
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
    std::vector<Relationship> relationships;    // Schema 4: at most one per (from, to).
};

} // namespace chariot::race

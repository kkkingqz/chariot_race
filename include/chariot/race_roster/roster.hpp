#pragma once

// Roster and race setup (stage G2, ADR-0019).
//
// A roster is the pool a race is picked from: drivers and horses with their
// race-relevant data and display names, chariots (a frame, running gear and
// harness), component types, tracks and race types. A race setup is one
// choice from it: race type, track, laps, seed, and the crews (driver, horses,
// chariot, who controls them, start slot, plan). buildRaceInput turns a roster
// and a setup into an ordinary RaceInput (schema 5) that the race core runs.
//
// The roster is a stand-in for the world (WORLD_INTEGRATION.md) until the
// school's world exists: the race still only sees RaceInput. This library
// depends on the race core only; files are read by the JSON adapter.

#include "chariot/race/contracts.hpp"
#include "chariot/race/validate.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chariot::roster {

using race::StableId;

inline constexpr std::uint32_t roster_schema_version = 1;
inline constexpr std::uint32_t setup_schema_version = 1;

// A driver or a horse: what the race needs, plus a name to show.
struct RosterCharacter {
    race::CharacterSnapshot character;  // role is set by the list it is in.
    std::string name;
};

// H3 (ADR-0025): an entry of the roster's skill or trait list: its ID, the
// name to show and who may have it (drivers, horses or both).
struct CatalogEntry {
    StableId id;
    std::string name;
    std::vector<race::ActorRole> roles;
};

// H3: a character's values for one race, chosen in the pre-start window;
// each given part replaces the roster's whole part for that race only.
struct CharacterOverride {
    StableId characterId;
    std::optional<race::CharacterAttributes> attributes;
    std::optional<std::map<StableId, std::uint32_t, std::less<>>> skills;
    std::optional<std::vector<StableId>> traits;
    std::optional<race::Worldview> worldview;
};

// A chariot: one set of equipment, by component type IDs.
struct Chariot {
    StableId chariotId;
    std::string name;
    StableId frameTypeId;
    StableId runningGearTypeId;
    StableId harnessTypeId;
};

// A track of the roster; track.laps is its default number of laps.
struct RosterTrack {
    race::TrackDefinition track;
    std::string name;
};

// A kind of race: how many horses a crew has (GDD §19: 1, 2 or 4), and
// optionally its own number of laps and largest field.
struct RaceType {
    StableId raceTypeId;
    std::string name;
    race::Category category{race::Category::one};
    std::uint32_t laps{};       // 0: the track's default.
    std::uint32_t maxCrews{};   // 0: no limit.
};

struct Roster {
    std::uint32_t schemaVersion{roster_schema_version};
    StableId rosterId;
    std::vector<RosterCharacter> drivers;
    std::vector<RosterCharacter> horses;
    std::vector<Chariot> chariots;
    std::vector<race::ComponentType> componentTypes;
    // H2 (ADR-0024): display names of component types («Лёгкий каркас»), by type ID.
    std::map<StableId, std::string, std::less<>> componentNames;
    std::vector<RosterTrack> tracks;
    std::vector<RaceType> raceTypes;
    std::vector<race::Relationship> relationships;
    // H3 (ADR-0025): the skills and traits characters may have (optional;
    // when a list is given, characters may only have what it holds).
    std::vector<CatalogEntry> skills;
    std::vector<CatalogEntry> traits;
};

// One crew of a setup.
struct SetupCrew {
    StableId crewId;                      // Empty: "crew." + driverId without a leading "driver.".
    StableId driverId;
    std::vector<StableId> horseIds;       // As many as the race type's category.
    // The chariot: a roster chariot by ID, or (H2, ADR-0024) one assembled
    // from three component types, one of each kind. Exactly one of the two.
    StableId chariotId;
    StableId frameTypeId;
    StableId runningGearTypeId;
    StableId harnessTypeId;
    race::ControlMode controlMode{race::ControlMode::automatic};
    race::RacePlan plan;
    std::optional<std::uint32_t> startLane;  // Both or neither; without them the
    std::optional<std::uint32_t> startRow;   // crew takes the next free grid slot.
};

struct RaceSetup {
    std::uint32_t schemaVersion{setup_schema_version};
    StableId raceId;
    StableId raceTypeId;
    // The track: a roster track by ID, or (H1, ADR-0023) a track of its own,
    // built in the game's pre-start window. Exactly one of the two.
    StableId trackId;
    std::optional<RosterTrack> track;
    std::optional<std::uint32_t> laps;    // Else the race type's, else the track's.
    std::uint64_t seed{};
    std::uint32_t tickDurationUs{100'000};
    std::uint64_t maxTicks{};             // 0: worked out from the distance (autoMaxTicks).
    StableId rulesetId{"baseline"};
    std::uint32_t rulesetVersion{1};
    std::vector<SetupCrew> crews;
    std::vector<CharacterOverride> characters;  // H3: values for this race only.
    // H4 (ADR-0026): relationships for this race only, pair by pair: a pair
    // given replaces the roster's (0 0 0: no relationship); both characters race.
    std::vector<race::Relationship> relationships;
};

enum class RosterIssueCode {
    unsupportedSchema,
    missingId,
    duplicateId,
    unknownComponentType,
    wrongComponentKind,
    invalidComponentType,
    invalidTrack,
    invalidRaceType,
    invalidCharacter,
    invalidRelationship,
    unknownRaceType,
    unknownTrack,
    unknownDriver,
    unknownHorse,
    unknownChariot,
    wrongHorseCount,
    usedTwice,
    tooManyCrews,
    invalidStart,
    invalidSetup,
    invalidInput           // The built RaceInput failed race validation (see message).
};

struct RosterIssue {
    RosterIssueCode code;
    std::string field;
    std::string message;
};

[[nodiscard]] std::string_view toString(RosterIssueCode code) noexcept;

// Checks IDs and references, and judges every character, component type and
// track with the race's own rules (validateInput).
[[nodiscard]] std::vector<RosterIssue> validateRoster(const Roster& roster);

// A guard for maxTicks when a setup gives none: ten times the ticks the race
// distance takes at 3 m/s on the outermost lane, at least 600 and at most 10^12.
[[nodiscard]] std::uint64_t autoMaxTicks(const race::TrackDefinition& track, std::uint32_t laps,
                                         std::uint32_t tickDurationUs);

struct BuildResult {
    std::optional<race::RaceInput> input;
    std::vector<RosterIssue> issues;
    [[nodiscard]] bool ok() const noexcept { return input.has_value() && issues.empty(); }
};

// Builds the race input of a setup from a roster that passed validateRoster
// (only the roster's schema version is checked again here). The input has schema 5,
// the chosen track and laps, the setup's crews in its order with their
// characters (driver, then horses) and only the component types and
// relationships they use. Crews without a start slot fill the free slots of the
// grid in order: the first section's open lanes inward to outward, then the
// next row back. The result
// passes race::validateInput or comes with its issues (invalidInput).
[[nodiscard]] BuildResult buildRaceInput(const Roster& roster, const RaceSetup& setup);

// Display names of the roster's characters (drivers, then horses), by ID.
struct NameEntry {
    StableId id;
    std::string name;
};
[[nodiscard]] std::vector<NameEntry> characterNames(const Roster& roster);

} // namespace chariot::roster

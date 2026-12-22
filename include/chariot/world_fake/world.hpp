#pragma once

// P6 fake world (WORLD_INTEGRATION.md, ADR-0015): an in-memory stand-in for the
// world owners, to test how a race is prepared and how its outcome is applied:
// snapshot with source revisions, reservation, commit with idempotency,
// stale-revision detection, rollback on a downstream failure, abort. No
// database, no school; it does not claim to solve the real transaction design.

#include "chariot/race/contracts.hpp"
#include "chariot/race/session.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace chariot::world_fake {

using race::StableId;

// What the world owns about a character (the race reads a projection of it).
struct CharacterRecord {
    StableId characterId;
    race::ActorRole role{race::ActorRole::driver};
    race::CharacterAttributes attributes;
    std::map<StableId, std::uint32_t, std::less<>> skills;
    std::vector<StableId> traits;
    double stamina{100.0};
    double maxStamina{100.0};
    std::vector<StableId> injuries;   // Carried over from earlier races.
    bool dead{};
    std::uint64_t revision{1};        // Bumped by every change.
};

// A race day as the world schedules it; the snapshot fills in the characters.
struct RaceDay {
    StableId raceId;
    StableId rulesetId{"baseline"};
    std::uint32_t rulesetVersion{1};
    std::uint64_t seed{};
    std::uint32_t tickDurationUs{100'000};
    std::uint64_t maxTicks{20'000};
    race::Category category{race::Category::one};
    race::TrackDefinition track;
    std::vector<race::CrewEntry> crews;
    std::vector<race::ComponentType> componentTypes;
    std::vector<race::Relationship> relationships;
};

struct Snapshot {
    race::RaceInput input;                         // Schema 4.
    std::map<StableId, std::uint64_t> revisions;   // Source revision of every character read.
};

enum class WorldError : std::uint8_t {
    none,
    unknownCharacter,
    deadCharacter,
    alreadyReserved,       // A character is reserved by another race.
    reservationMissing,
    staleRevision,         // A character changed since the snapshot.
    invalidResult,         // Not a completed outcome of this race.
    conflict,              // Another result was already applied under this race ID.
    downstreamFailure,     // An owner failed while applying; nothing was applied.
};
[[nodiscard]] std::string_view toString(WorldError error) noexcept;

struct WorldResult {
    WorldError error{WorldError::none};
    std::string message;
    bool duplicate{};      // commit: the same result was already applied (no-op).
    [[nodiscard]] bool ok() const noexcept { return error == WorldError::none; }
};

struct AppliedResult {
    StableId raceId;
    std::uint64_t digest{};
    std::uint64_t worldRevision{};
};

class FakeWorld {
public:
    void addCharacter(CharacterRecord record);
    [[nodiscard]] const CharacterRecord* character(const StableId& id) const;
    // A change made by another mechanic (bumps the revision).
    WorldResult edit(const StableId& id, double stamina);

    // Reads the characters of a race day into a RaceInput with their revisions.
    [[nodiscard]] std::optional<Snapshot> snapshot(const RaceDay& day, WorldResult* error = nullptr) const;
    // Protects the snapshot's characters for this race; refuses a stale snapshot.
    WorldResult reserve(const Snapshot& snapshot);
    // Applies a completed outcome atomically: final Stamina, new injuries,
    // deaths, rating points by place, history. A repeated identical result is a
    // no-op; another result under the same race ID is a conflict.
    WorldResult commit(const Snapshot& snapshot, const race::RaceOutcome& outcome);
    // Releases the reservation of a race that will not be committed.
    WorldResult abort(const StableId& raceId);

    // Test hook: the next commit call fails at this stage ("characters", "rating",
    // "history"); that call spends it even when it returns earlier.
    void failNextCommitAt(std::string stage) { failAt_ = std::move(stage); }

    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }
    [[nodiscard]] const std::map<StableId, AppliedResult>& applied() const noexcept { return applied_; }
    [[nodiscard]] const std::map<StableId, std::int64_t>& rating() const noexcept { return state_.rating; }
    [[nodiscard]] const std::vector<StableId>& history() const noexcept { return state_.history; }
    [[nodiscard]] std::optional<StableId> reservedBy(const StableId& characterId) const;

private:
    struct State {
        std::map<StableId, CharacterRecord> characters;
        std::map<StableId, std::int64_t> rating;
        std::vector<StableId> history;
    };
    State state_;
    std::map<StableId, StableId> reservations_;    // characterId -> raceId.
    std::map<StableId, AppliedResult> applied_;    // raceId -> applied result.
    std::uint64_t revision_{1};
    std::optional<std::string> failAt_;
};

} // namespace chariot::world_fake

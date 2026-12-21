#pragma once

// RaceSession (P1): one local race in logical ticks. Owns all mutable race
// state; reads an immutable RaceInput and Ruleset; asks a policy for intents.

#include "chariot/race/contracts.hpp"
#include "chariot/race/policy.hpp"
#include "chariot/race/rules.hpp"
#include "chariot/race/track_model.hpp"
#include "chariot/race/validate.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chariot::race {

inline constexpr std::uint32_t outcome_schema_version = 1;
inline constexpr std::uint32_t event_schema_version = 1;

enum class SessionStatus : std::uint8_t { ready, running, waiting_for_input, completed, faulted, aborted };
enum class CrewStatus : std::uint8_t { racing, finished, dnf, withdrawn, incapacitated };
enum class FaultReason : std::uint8_t { none, tickGuard };
enum class EventType : std::uint8_t {
    started, section_entered, lap_completed, finish_crossed, completed, faulted,
    lane_change_started, lane_change_completed, lane_change_failed
};

struct RaceEvent {
    std::uint64_t sequence{};       // Strictly increasing from 1.
    std::uint64_t tick{};           // Tick whose stage produced the fact.
    std::int64_t timeUs{};          // Race time of the fact, inside the tick.
    EventType type{EventType::started};
    StableId crewId;                // Empty for race-wide facts.
    StableId sectionId;             // section_entered only.
    std::int32_t lap{};             // Completed laps after the fact.
    std::optional<std::uint32_t> lane;  // lane_change_*: the target lane.
    std::string reason;             // lane_change_failed: no_lane, lane_closed, no_room, failed.
};

struct CrewView {
    StableId crewId;
    CrewStatus status{CrewStatus::racing};
    std::int32_t lap{};             // Completed laps; -1 behind the start line.
    std::size_t sectionIndex{};
    StableId sectionId;
    double sectionFraction{};       // 0..1 along the current section.
    std::uint32_t lane{};           // While changing: the lane it left.
    std::optional<std::uint32_t> targetLane;  // Set while changing lanes.
    double laneChangeProgress{};    // 0..1 while changing.
    double speedMps{};
    double progressMeters{};        // Along lane 0 since the start line, laps included.
    bool blocked{};                 // Held back by a crew ahead in the lane this tick.
    std::optional<std::int64_t> finishTimeUs;
    std::optional<std::uint32_t> place;  // Only once the race is completed.
};

struct RaceView {
    std::uint64_t tick{};
    std::int64_t timeUs{};
    SessionStatus status{SessionStatus::ready};
    std::vector<CrewView> crews;    // Ordered by crewId.
};

struct ClassificationEntry {
    StableId crewId;
    CrewStatus status{CrewStatus::finished};
    std::optional<std::uint32_t> place;
    std::optional<std::int64_t> finishTimeUs;
};

struct ActorFinal {
    StableId characterId;
    double finalStamina{};
};

struct RaceOutcome {
    std::uint32_t outcomeSchemaVersion{outcome_schema_version};
    StableId raceId;
    StableId inputRulesetId;
    std::uint32_t inputRulesetVersion{};
    StableId rulesetId;             // The Ruleset the engine actually ran.
    std::uint32_t rulesetVersion{};
    std::uint64_t seed{};
    std::uint64_t ticks{};
    std::uint64_t digest{};         // Same build/platform profile only (ADR-0009).
    std::vector<ClassificationEntry> classification;  // By place, then crewId.
    std::vector<ActorFinal> actors;                    // By characterId.
};

struct StepResult {
    std::uint64_t ticksAdvanced{};
    SessionStatus status{SessionStatus::ready};
};

class RaceSession;

struct CreateResult {
    std::unique_ptr<RaceSession> session;
    std::vector<ValidationIssue> issues;  // Nonempty means no session.
};

class RaceSession {
public:
    // Validates input and ruleset, places the start grid. No partial session on error.
    [[nodiscard]] static CreateResult create(RaceInput input, Ruleset rules,
                                             std::shared_ptr<const ICrewPolicy> policy);

    // Runs at most maxTicks logical ticks; stops early when completed/faulted.
    StepResult advance(std::uint64_t maxTicks);

    [[nodiscard]] SessionStatus status() const noexcept { return status_; }
    [[nodiscard]] FaultReason faultReason() const noexcept { return fault_; }
    [[nodiscard]] RaceView view() const;
    // Events with sequence > afterSequence, in order.
    [[nodiscard]] std::vector<RaceEvent> events(std::uint64_t afterSequence = 0) const;
    // Only when completed; otherwise empty.
    [[nodiscard]] std::optional<RaceOutcome> outcome() const;
    // Canonical digest of the logical state and events (same build profile).
    [[nodiscard]] std::uint64_t digest() const;
    [[nodiscard]] const TrackModel& track() const noexcept { return track_; }
    [[nodiscard]] const RaceInput& input() const noexcept { return input_; }

    RaceSession(const RaceSession&) = delete;
    RaceSession& operator=(const RaceSession&) = delete;

private:
    struct Crew {
        StableId crewId;
        std::int32_t lap{};
        std::size_t section{};
        double fraction{};
        std::uint32_t lane{};
        double speed{};
        double length{};
        double intentSpeed{};
        bool decisionDue{true};
        std::optional<std::uint64_t> retryAtTick;
        std::optional<LaneChangeRequest> pendingChange;
        std::optional<std::uint32_t> toLane;
        std::int64_t changeElapsedUs{};
        std::uint64_t changeAttempts{};
        bool blocked{};
        CrewStatus status{CrewStatus::racing};
        std::optional<std::int64_t> finishTimeUs;
        std::optional<std::uint32_t> place;
    };

    RaceSession(RaceInput input, Ruleset rules, std::shared_ptr<const ICrewPolicy> policy);
    void tick();
    void emit(RaceEvent event);
    void emit(EventType type, std::int64_t timeUs, const StableId& crewId,
              const StableId& sectionId, std::int32_t lap);
    void classify();
    void startLaneChanges(std::int64_t t0Us);
    [[nodiscard]] bool hasRoom(const Crew& crew, std::uint32_t target) const;
    [[nodiscard]] bool occupies(const Crew& crew, std::uint32_t lane) const noexcept;
    [[nodiscard]] double changeProgress(const Crew& crew) const noexcept;
    [[nodiscard]] double effectiveLength(const Crew& crew, std::size_t section) const;
    [[nodiscard]] double lanePosition(const Crew& crew) const;
    [[nodiscard]] double positionOn(const Crew& crew, std::uint32_t lane) const;
    [[nodiscard]] double targetSpeed(const Crew& crew) const;

    RaceInput input_;
    Ruleset rules_;
    std::shared_ptr<const ICrewPolicy> policy_;
    TrackModel track_;
    std::vector<Crew> crews_;  // Sorted by crewId.
    std::vector<RaceEvent> events_;
    std::uint64_t tick_{};
    SessionStatus status_{SessionStatus::ready};
    FaultReason fault_{FaultReason::none};
};

[[nodiscard]] std::string_view toString(SessionStatus value) noexcept;
[[nodiscard]] std::string_view toString(CrewStatus value) noexcept;
[[nodiscard]] std::string_view toString(EventType value) noexcept;
[[nodiscard]] std::string_view toString(FaultReason value) noexcept;

} // namespace chariot::race

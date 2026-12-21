#pragma once

// RaceSession (P1/P2): one local race in logical ticks. Owns all mutable race
// state; reads an immutable RaceInput and Ruleset; asks a policy for intents
// and the race checks (ADR-0010) for every decision or chance on the track.

#include "chariot/race/checks.hpp"
#include "chariot/race/contracts.hpp"
#include "chariot/race/formulas.hpp"
#include "chariot/race/policy.hpp"
#include "chariot/race/rules.hpp"
#include "chariot/race/track_model.hpp"
#include "chariot/race/validate.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace chariot::race {

inline constexpr std::uint32_t outcome_schema_version = 1;
inline constexpr std::uint32_t event_schema_version = 1;

enum class SessionStatus : std::uint8_t { ready, running, waiting_for_input, completed, faulted, aborted };
enum class CrewStatus : std::uint8_t { racing, finished, dnf, withdrawn, incapacitated };
enum class FaultReason : std::uint8_t { none, tickGuard };
enum class DnfReason : std::uint8_t { none, wreck };
enum class EventType : std::uint8_t {
    started, section_entered, lap_completed, finish_crossed, completed, faulted,
    lane_change_started, lane_change_completed, lane_change_failed,
    contact, control_lost, control_regained, crew_wrecked
};

struct RaceEvent {
    std::uint64_t sequence{};       // Strictly increasing from 1.
    std::uint64_t tick{};           // Tick whose stage produced the fact.
    std::int64_t timeUs{};          // Race time of the fact, inside the tick.
    EventType type{EventType::started};
    StableId crewId;                // Empty for race-wide facts.
    StableId sectionId;             // section_entered only.
    std::int32_t lap{};             // Completed laps after the fact.
    std::optional<std::uint32_t> lane;  // lane_change_*: the target lane; control_lost, crew_wrecked: the lane slid into; control_regained: the lane it is in now.
    // lane_change_failed: no_lane, lane_closed, no_room, failed, yielded, braked, lost_merge, contact.
    // contact: side, rear, merge, obstacle. crew_wrecked: control, narrow.
    std::string reason;
    StableId otherCrewId;           // contact: the other crew (or the wreck's crew).
    std::uint64_t incidentId{};     // contact and its consequences share one incident.
    double severityMps{};           // contact: relative speed plus side term.
};

struct ActorView {
    StableId characterId;
    ActorRole role{ActorRole::horse};
    double stamina{};
    double maxStamina{};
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
    std::optional<std::uint32_t> driftLane;  // Neighbour lane a crew out of control slides into.
    bool controlLost{};
    bool wreck{};                   // Stopped as debris on its lanes.
    double speedMps{};
    double progressMeters{};        // Along lane 0 since the start line, laps included.
    bool blocked{};                 // Held back or slowed by a crew ahead in its lane this tick.
    std::optional<std::int64_t> finishTimeUs;
    std::optional<std::uint32_t> place;  // Only once the race is completed.
    // P3 performance: what the crew can do this tick (CrewCapability formula).
    double topSpeedMps{};
    double accelerationMps2{};
    double handling{};
    double coordination{};
    std::vector<ActorView> actors;  // Driver first, then horses in crew order.
    double frameCondition{1.0};     // 1 = as new.
    double runningGearCondition{1.0};
    double harnessCondition{1.0};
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
    DnfReason dnfReason{DnfReason::none};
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

// The ports a session asks. Only the policy is required; missing checks and
// formulas mean StubRaceChecks and BaselineFormulas with default settings.
struct SessionPorts {
    std::shared_ptr<const ICrewPolicy> policy;
    std::shared_ptr<const IRaceChecks> checks;
    std::shared_ptr<const IRaceFormulas> formulas;
};

struct CreateResult {
    std::unique_ptr<RaceSession> session;
    std::vector<ValidationIssue> issues;  // Nonempty means no session.
};

class RaceSession {
public:
    // Validates input and ruleset, places the start grid. No partial session on error.
    // Without checks the session uses StubRaceChecks with default settings.
    [[nodiscard]] static CreateResult create(RaceInput input, Ruleset rules,
                                             std::shared_ptr<const ICrewPolicy> policy,
                                             std::shared_ptr<const IRaceChecks> checks = nullptr);
    [[nodiscard]] static CreateResult create(RaceInput input, Ruleset rules, SessionPorts ports);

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
        Category category{Category::one};
        std::size_t driver{};                  // Index into actors_.
        std::vector<std::size_t> horses;       // Indices into actors_, crew order.
        ComponentProfile frame;
        ComponentProfile runningGear;
        ComponentProfile harness;
        CrewCapability capability;             // Refreshed at the start of each tick.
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
        LaneChangeMode changeMode{LaneChangeMode::careful};
        std::int64_t changeElapsedUs{};
        std::uint64_t changeAttempts{};
        std::optional<std::uint32_t> driftLane;
        std::int64_t controlLostUntilUs{-1};   // >= 0 while out of control.
        std::uint64_t controlIncident{};
        double controlSpeedAtLoss{};           // Speed when control was lost.
        std::uint64_t manoeuvres{};            // Lane changes and slides started so far.
        double controlSeverity{};              // Of the contact that cost control.
        std::int64_t controlLostAtUs{};
        bool wreck{};
        bool wasBlocked{};
        DnfReason dnfReason{DnfReason::none};
        bool blocked{};
        CrewStatus status{CrewStatus::racing};
        std::optional<std::int64_t> finishTimeUs;
        std::optional<std::uint32_t> place;
    };

    RaceSession(RaceInput input, Ruleset rules, SessionPorts ports);
    void tick();
    void emit(RaceEvent event);
    void emit(EventType type, std::int64_t timeUs, const StableId& crewId,
              const StableId& sectionId, std::int32_t lap);
    void classify();
    void refreshCapabilities();
    void spendStamina(Crew& crew, double startSpeed, double endSpeed, double distance, double seconds);
    void wearComponents(Crew& crew, ContactKind kind, bool ranIn, double severity);
    void startLaneChanges(std::int64_t t0Us);
    void resolveSideContacts(std::int64_t t0Us);
    void resolveMerge(std::size_t a, std::size_t b, std::int64_t t0Us);
    void contact(std::size_t hitter, std::size_t hit, ContactKind kind, double severity, std::int64_t atUs,
                 std::uint64_t incident = 0);
    // (lower crewId, higher crewId, lane) -> both crews' manoeuvre counters.
    using TouchKey = std::tuple<StableId, StableId, std::uint32_t>;
    using TouchMap = std::map<TouchKey, std::pair<std::uint64_t, std::uint64_t>>;
    [[nodiscard]] bool stillTouching(const TouchMap& map, std::size_t a, std::size_t b, std::uint32_t lane) const;
    void markTouching(TouchMap& map, std::size_t a, std::size_t b, std::uint32_t lane) const;
    [[nodiscard]] double distanceToFinish(const Crew& crew) const;
    void maybeLoseControl(std::size_t crew, std::size_t other, ContactKind kind, bool ranIn, double severity,
                          std::uint64_t incident, std::int64_t atUs);
    [[nodiscard]] CheckFrame frame(std::int64_t atUs, std::uint64_t incident) const;
    [[nodiscard]] CheckCrew checkCrew(const Crew& crew) const;
    void wreckCrew(std::size_t crew, const char* reason, std::uint64_t incident, std::int64_t atUs);
    // setback: the crew loses speed by the LaneChangeSetback formula.
    void abortChange(Crew& crew, const char* reason, bool setback, std::int64_t atUs);
    [[nodiscard]] std::optional<double> obstacleAhead(const Crew& crew) const;
    [[nodiscard]] std::optional<double> obstacleAheadOn(const Crew& crew, std::uint32_t lane) const;
    [[nodiscard]] bool sawDebris(const Crew& crew, const Crew& wreck) const;
    void noticeDebris(std::int64_t t0Us);
    void noticeNarrowings(std::int64_t t0Us);
    [[nodiscard]] bool reactsToNarrowing(const Crew& crew, std::int64_t sectionKey) const;
    [[nodiscard]] bool closedAhead(const Crew& crew) const;
    [[nodiscard]] bool hasRoom(const Crew& crew, std::uint32_t target) const;
    [[nodiscard]] bool occupies(const Crew& crew, std::uint32_t lane) const noexcept;
    [[nodiscard]] double changeProgress(const Crew& crew) const noexcept;
    [[nodiscard]] double effectiveLength(const Crew& crew, std::size_t section) const;
    [[nodiscard]] double lanePosition(const Crew& crew) const;
    [[nodiscard]] double positionOn(const Crew& crew, std::uint32_t lane) const;
    [[nodiscard]] double targetSpeed(const Crew& crew, bool* heldBack = nullptr) const;

    RaceInput input_;
    Ruleset rules_;
    std::shared_ptr<const ICrewPolicy> policy_;
    std::shared_ptr<const IRaceChecks> checks_;
    std::shared_ptr<const IRaceFormulas> formulas_;
    TrackModel track_;
    std::vector<Crew> crews_;  // Sorted by crewId.
    struct Actor {
        StableId characterId;
        ActorProfile profile;
    };
    std::vector<Actor> actors_;  // Sorted by characterId.
    CrewCapabilityInput capabilityInput_;  // Reused buffer, not state.
    std::vector<RaceEvent> events_;
    std::uint64_t tick_{};
    std::uint64_t incidents_{};
    // Pairs in contact (or overlapping) at the last tick, with both crews'
    // manoeuvre counters: a contact counts once, not again every tick while they
    // still touch, but a newly started change or slide is always checked.
    TouchMap touching_;
    TouchMap sideTouching_;
    // ObstacleNotice answers per (crew, wreck): asked once, kept to the end.
    std::map<std::pair<StableId, StableId>, bool> debrisSeen_;
    // NarrowingApproach answers per (crew, lap * sections + section).
    std::map<std::pair<StableId, std::int64_t>, bool> narrowingReact_;
    SessionStatus status_{SessionStatus::ready};
    FaultReason fault_{FaultReason::none};
};

[[nodiscard]] std::string_view toString(SessionStatus value) noexcept;
[[nodiscard]] std::string_view toString(CrewStatus value) noexcept;
[[nodiscard]] std::string_view toString(EventType value) noexcept;
[[nodiscard]] std::string_view toString(FaultReason value) noexcept;
[[nodiscard]] std::string_view toString(DnfReason value) noexcept;

} // namespace chariot::race

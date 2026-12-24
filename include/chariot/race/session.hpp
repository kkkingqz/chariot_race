#pragma once

// RaceSession (P1/P2): one local race in logical ticks. Owns all mutable race
// state; reads an immutable RaceInput and Ruleset; asks a policy for intents
// and the race checks (ADR-0010) for every decision or chance on the track.

#include "chariot/race/actions.hpp"
#include "chariot/race/checks.hpp"
#include "chariot/race/contracts.hpp"
#include "chariot/race/formulas.hpp"
#include "chariot/race/injuries.hpp"
#include "chariot/race/policy.hpp"
#include "chariot/race/rules.hpp"
#include "chariot/race/track_model.hpp"
#include "chariot/race/validate.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <array>
#include <optional>
#include <set>
#include <utility>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace chariot::race {

inline constexpr std::uint32_t outcome_schema_version = 3;  // 2: injuries, deaths, components (P5); 3: result (race stopped by a crash).
inline constexpr std::uint32_t event_schema_version = 6;    // 2: decisions (P4); 3: aggression and harm (P5); 4: horse initiative, riderless crews; 5: race_stopped; 6: obstacle_cleared, obstacleId, control_lost reason rough (ADR-0018).

enum class SessionStatus : std::uint8_t { ready, running, waiting_for_input, completed, faulted, aborted };
enum class CrewStatus : std::uint8_t { racing, finished, dnf, withdrawn, incapacitated };
enum class FaultReason : std::uint8_t { none, tickGuard };
enum class DnfReason : std::uint8_t { none, wreck, componentFailure, injury, death, withdrawn, raceStopped };
// How a completed race ended (owner, 2026-12-22): finished when at least one
// crew finished and no crew is racing; stopped by a crash when debris left no
// way through (RaceStoppage) or every crew crashed or went out (withdrawals by
// the owner included) and nobody finished.
enum class RaceResult : std::uint8_t { finished, stoppedByCrash };
enum class EventType : std::uint8_t {
    started, section_entered, lap_completed, finish_crossed, completed, faulted,
    lane_change_started, lane_change_completed, lane_change_failed,
    contact, control_lost, control_regained, crew_wrecked,
    decision_taken, horse_refused, horse_panicked,
    aggression, component_failed, injury_sustained, actor_incapacitated, actor_died, crew_withdrawn,
    dodged, horse_initiative, crew_riderless, crew_left_track, race_stopped,
    obstacle_cleared  // ADR-0018: got over or round a fixed obstacle of the track.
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
    // lane_change_failed: no_lane, lane_closed, no_room, failed, yielded, braked, lost_merge, contact, rough (ADR-0018).
    // contact: side, rear, merge, obstacle. crew_wrecked: control, narrow.
    // decision_taken: the driver's action ID. horse_refused: the refused change
    // (inward, outward). horse_panicked: empty. aggression: cut, press, strike,
    // press_avoided, strike_avoided. component_failed: frame, running_gear,
    // harness. injury_sustained: the injury ID. crew_wrecked (P5): also
    // component, injury. crew_withdrawn: owner. dodged: the crew that got out
    // of the way of a slide (otherCrewId: the sliding crew). horse_initiative:
    // the horse's own action ID (actorId: the horse). crew_riderless: injury or
    // death (actorId: the driver). crew_left_track: riderless. race_stopped:
    // crash (race-wide, before completed). control_lost (ADR-0018): rough when
    // rough ground cost control, else empty (a contact).
    std::string reason;
    StableId otherCrewId;           // contact: the other crew (or the wreck's crew).
    std::uint64_t incidentId{};     // contact and its consequences share one incident.
    double severityMps{};           // contact: relative speed plus side term.
    StableId actorId;               // decision_taken, aggression: the driver; injury_sustained, actor_*: the actor.
    StableId obstacleId;            // ADR-0018: contact with reason obstacle against a fixed obstacle (otherCrewId empty), obstacle_cleared.
};

struct ActorView {
    StableId characterId;
    ActorRole role{ActorRole::horse};
    double stamina{};
    double maxStamina{};
    RaceStates states;              // P4: fear, will to win, excitement, pain (0..100).
    StableId lastAction;            // P4: the actor's latest catalogue action, if any.
    std::vector<StableId> injuries; // P5: injuries taken this race, in order.
    bool incapacitated{};
    bool dead{};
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
    // P4 decisions.
    bool player{};                  // controlMode player_driver: the driver waits for commands.
    StableId actionId;              // The driver's latest catalogue action, empty if none.
    std::optional<StableId> signal; // The owner's latest signal: push, hold, careful.
    bool panic{};                   // The team bolted (CrewDynamics) until the next decision.
    double controlFocus{};
    bool driverExhausted{};         // The driver's Stamina is spent: ExhaustionPenalty applies.
    bool riderless{};               // The driver is out; the horses run on, then leave the track.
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
    bool incapacitated{};           // P5.
    bool dead{};
};

// P5 outcome facts.
struct InjuryFact {
    StableId characterId;
    StableId crewId;
    StableId injuryId;
    std::uint32_t severity{};
    std::uint64_t incidentId{};
    std::uint64_t tick{};
};
struct DeathFact {
    StableId characterId;
    StableId crewId;
    std::uint64_t incidentId{};
    std::uint64_t tick{};
};
struct CrewEquipmentFinal {
    StableId crewId;
    double frameCondition{1.0};
    double runningGearCondition{1.0};
    double harnessCondition{1.0};
    std::optional<ComponentKind> failed;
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
    RaceResult result{RaceResult::finished};
    std::vector<ClassificationEntry> classification;  // By place, then crewId.
    std::vector<ActorFinal> actors;                    // By characterId.
    std::vector<InjuryFact> injuries;                  // In the order they happened.
    std::vector<DeathFact> deaths;
    std::vector<CrewEquipmentFinal> equipment;         // By crewId.
};

// P4 player commands (ADR-0013). An action command answers a pending decision
// of a player crew while the session waits for input; a signal (push, hold,
// careful, none) reaches any racing crew from the next tick on and makes its
// decision due; the signal withdraw takes the crew out of the race at that
// tick (P5, DNF withdrawn, no debris). Accepted commands go to the journal with the tick they apply
// at, so that a replay can feed them again.
enum class CommandKind : std::uint8_t { action, signal };
struct PlayerCommand {
    std::uint64_t tick{};           // Set by the session on acceptance.
    StableId crewId;
    CommandKind kind{CommandKind::action};
    StableId value;                 // Action ID or signal.
};
enum class CommandRejection : std::uint8_t {
    none,
    sessionOver,          // Completed, faulted or aborted.
    unknownCrew,
    crewNotRacing,
    notWaiting,           // An action command while no decision is pending.
    noDecisionPending,    // This crew has no pending decision.
    alreadyAnswered,
    unknownAction,
    horseAction,          // A horse action: horses decide for themselves.
    actionUnavailable,    // A requirement of the action does not hold now.
    unknownSignal,
};
struct SubmitResult {
    bool accepted{};
    CommandRejection rejection{CommandRejection::none};
    std::string message;
};
// A decision of a player crew the session waits for, with every driver action
// of the catalogue, its availability and its utility as the reference rules see it.
struct PendingDecision {
    StableId crewId;
    std::uint64_t tick{};
    std::vector<ActionEvaluation> options;
};

struct StepResult {
    std::uint64_t ticksAdvanced{};
    SessionStatus status{SessionStatus::ready};
};

// P6 (ADR-0015): everything needed to bring a session back to this moment by
// re-running it from its input: identity of what it runs (fingerprints of the
// input, ruleset and catalogues, the policy's ID), where it stands (the next
// tick, inside it or not), what it was told (the command journal and the
// signals not yet applied) and the digest to verify against.
inline constexpr std::uint32_t checkpoint_schema_version = 1;
struct Checkpoint {
    std::uint32_t schemaVersion{checkpoint_schema_version};
    StableId raceId;
    std::uint64_t inputFingerprint{};
    std::uint64_t rulesFingerprint{};
    std::uint64_t catalogFingerprint{};
    std::uint64_t injuriesFingerprint{};
    std::string policyId;
    std::string settingsId;        // RaceSession::settingsId(): checks, formulas, session options.
    std::uint64_t tick{};          // currentTick() at the checkpoint.
    bool inTick{};                 // Stage 1 of that tick has run (a pause, answered or not).
    std::vector<PlayerCommand> journal;
    std::vector<PlayerCommand> pendingSignals;  // Accepted, applied at the next tick start.
    std::uint64_t digest{};
    std::uint64_t pendingDigest{};  // Answers given in the paused tick and the pending signals.
};

class RaceSession;

// The ports a session asks. Only the policy is required; missing checks and
// formulas mean StubRaceChecks and BaselineFormulas with default settings.
// Missing catalogue means starterCatalog().
struct SessionOptions {
    bool trace{};                   // Keep a DecisionTrace of every decision (never in the digest).
    double horseTemperature{1.0};   // Softmax temperature of horse decisions; <= 0 picks the best.
};
struct SessionPorts {
    std::shared_ptr<const ICrewPolicy> policy;
    std::shared_ptr<const IRaceChecks> checks;
    std::shared_ptr<const IRaceFormulas> formulas;
    std::shared_ptr<const ActionCatalog> catalog;   // Validated at create (invalid_catalog).
    std::shared_ptr<const InjuryCatalog> injuries;  // P5; missing: starterInjuries(); validated (invalid_injury).
    SessionOptions options;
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

    // Runs at most maxTicks logical ticks; stops early when completed/faulted,
    // or when a player crew's decision is due (waiting_for_input, in the middle
    // of a tick: the next advance after the answers resumes it at stage 2).
    StepResult advance(std::uint64_t maxTicks);

    // P4 player commands and decision trace.
    [[nodiscard]] const std::vector<PendingDecision>& pendingDecisions() const noexcept { return pending_; }
    SubmitResult submit(PlayerCommand command);
    // Commands that took effect, in tick order (stable), each with the tick it
    // applies at: answers when accepted, signals when applied at the start of
    // their tick (a signal whose crew stopped racing first is not journalled).
    [[nodiscard]] const std::vector<PlayerCommand>& commandJournal() const noexcept { return journal_; }
    [[nodiscard]] const std::vector<DecisionTrace>& traces() const noexcept { return traces_; }
    [[nodiscard]] const ActionCatalog& catalog() const noexcept { return *catalog_; }
    // The tick the next advance runs (or resumes).
    [[nodiscard]] std::uint64_t currentTick() const noexcept { return tick_; }
    // True between stage 1 and the end of the current tick (a pause for input).
    [[nodiscard]] bool inTick() const noexcept { return midTick_; }
    // P6 (ADR-0015): a checkpoint of this moment, and a session brought back to
    // a checkpoint by re-running the input with its journal. Resume refuses a
    // different input, ruleset, catalogue or policy, and a digest that does not
    // match (checkpoint_mismatch); same build profile only (ADR-0009).
    [[nodiscard]] Checkpoint checkpoint() const;
    // Names the checks, the formulas and the session options (horse
    // temperature) for checkpoints and replay records; trace is left out.
    [[nodiscard]] std::string settingsId() const;
    [[nodiscard]] static CreateResult resume(RaceInput input, Ruleset rules, SessionPorts ports, const Checkpoint& checkpoint);
    [[nodiscard]] const ICrewPolicy& policy() const noexcept { return *policy_; }
    [[nodiscard]] const InjuryCatalog& injuryCatalog() const noexcept { return *injuryCatalog_; }
    [[nodiscard]] const Ruleset& rules() const noexcept { return rules_; }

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
    // P5 harm, collected during the tick and resolved at stage 7.
    struct Harm {
        std::size_t crew{};
        bool driverOnly{};                     // A strike harms the driver only.
        InjuryCause cause{InjuryCause::contact};
        double severity{};
        double speed{};
        double attackerStrength{3.0};
        std::uint64_t incident{};
    };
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
        // Out of control and found no free lane to settle in: it then holds
        // only the lane it slid into, so two such crews cannot keep each other
        // waiting for ever (H1 review of generated tracks).
        bool waitingForLane{};
        // ADR-0029: braking to fall in behind this crew (index) to settle in
        // its lane; and the crew this slide already made a contact with.
        std::optional<std::size_t> fallingBehind;
        std::optional<std::size_t> regainContacted;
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
        // P4 decisions.
        bool player{};
        RacePlan plan;
        StableId actionId;
        double controlFocus{};
        std::optional<StableId> signal;
        bool panic{};
        double tickSeverity{};                 // Hardest contact this tick (race states).
        std::uint64_t decisions{};             // Decisions taken: the key of their random draws.
        std::optional<AggressionIntent> pendingAggression;  // Press or strike, resolved at stage 3.
        std::optional<ComponentKind> failedComponent;
        std::uint32_t tickManoeuvres{};        // Driver efforts this tick (driver Stamina).
        bool driverExhausted{};
        double unfocusedHandling{1.0};         // CrewCapability handling before control focus.
        double driverTargetSpeed{};            // The driver's last wanted speed (horses' own decisions reuse it).
        // Owner, 2026-12-22: the driver is out, the horses run on (RiderlessRun formula).
        bool riderless{};
        std::int64_t riderlessSinceUs{};
        double riderlessSpeedAtLoss{};
        DnfReason riderlessDnf{DnfReason::injury};
    };

    RaceSession(RaceInput input, Ruleset rules, SessionPorts ports);
    // Returns false when it stopped at stage 2 to wait for input.
    bool tick();
    // Stage 2: false when a player crew's decision has no answer yet.
    bool decide(std::int64_t t0Us);
    void updateRaceStates();
    // Debris left no way through: the RaceStoppage check may end the race (owner, 2026-12-22).
    [[nodiscard]] bool maybeStopRace(std::int64_t atUs);
    [[nodiscard]] DecisionContext contextFor(std::size_t crew, const std::optional<double>& obstacle) const;
    // Horses of crews whose driver did not decide this tick (HorseInitiative check).
    void horseInitiatives(std::int64_t t0Us, const std::vector<bool>& decided);
    void becomeRiderless(Crew& crew, bool died, std::int64_t atUs);
    void runRiderless(std::int64_t atUs);
    // Takes a riderless crew off the track (no debris); events go to facts when given.
    void leaveTrack(Crew& crew, std::int64_t atUs, std::vector<RaceEvent>* facts = nullptr);
    [[nodiscard]] std::uint64_t pendingDigest() const;
    void journalAdd(PlayerCommand command);
    struct Neighbours {
        std::optional<double> aheadGap;        // Bumper gap to the nearest crew ahead in its lane.
        std::optional<double> behindGap;
        std::optional<std::size_t> ahead;
        std::optional<std::size_t> behind;
    };
    [[nodiscard]] Neighbours neighbours(const Crew& crew) const;
    [[nodiscard]] double progressOf(const Crew& crew) const;
    [[nodiscard]] double leadingShare(const Crew& crew) const;
    [[nodiscard]] DecisionSituation situationFor(const Crew& crew, std::size_t actor,
                                                 const DecisionContext& context, bool risky) const;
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
    // Applies an answer of ControlLoss or RoughGround: the slide, its timer and
    // the control_lost event (reason: empty for a contact, "rough").
    void applyControlLoss(std::size_t crew, const ControlLoss& loss, bool innerOpen, bool outerOpen, double severity,
                          std::uint64_t incident, std::int64_t atUs, const char* reason);
    // ---- Section surfaces (ADR-0018) ----
    struct FixedObstacle {
        const TrackObstacle* obstacle{};
        std::size_t section{};
    };
    // Lap in which the crew next reaches this point of the track (its own lap
    // when the point is still ahead in it, else the next one).
    [[nodiscard]] std::int32_t occurrenceLap(const Crew& crew, std::size_t section, double atFraction) const;
    [[nodiscard]] bool sawObstacle(const Crew& crew, const StableId& obstacleId, std::int32_t lap) const;
    // Noticed fixed obstacle ahead on a lane within the lookahead: distance
    // from the crew's front to it.
    [[nodiscard]] std::optional<double> trackObstacleAheadOn(const Crew& crew, std::uint32_t lane) const;
    // Debris or a noticed fixed obstacle ahead on the crew's own lane (decisions
    // and race states read it as a hazard).
    [[nodiscard]] std::optional<double> hazardAhead(const Crew& crew) const;
    void noticeObstacles(std::int64_t t0Us);
    // A crew hits a fixed obstacle: a contact with no other crew.
    // section: where the obstacle lies (for the lanes a slide may take).
    void obstacleContact(std::size_t crew, const StableId& obstacleId, std::size_t section, double severity,
                         std::int64_t atUs);
    [[nodiscard]] CheckFrame frame(std::int64_t atUs, std::uint64_t incident) const;
    [[nodiscard]] CheckCrew checkCrew(const Crew& crew) const;
    // Stops a crew as debris on its lanes. status/dnf: how it ends; harm: queue
    // wreck injuries for its actors with this severity (the incident's).
    void wreckCrew(std::size_t crew, const char* reason, std::uint64_t incident, std::int64_t atUs,
                   CrewStatus status, DnfReason dnf, bool harm, double severity = 0.0);
    [[nodiscard]] std::optional<std::pair<std::size_t, std::int32_t>> rivalBeside(const Crew& crew) const;
    void resolveAggression(std::int64_t t0Us);
    void resolveHarm(std::int64_t atUs);
    void injure(std::size_t crew, std::size_t actor, const Harm& harm, std::int64_t atUs);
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
    std::pair<double, double> leadAndOverlap(const Crew& a, const Crew& b, std::uint32_t lane) const;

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
        RaceStates states;
        StableId lastAction;
        std::vector<std::pair<StableId, std::uint32_t>> injuries;  // ID, severity.
        double speedFactor{1.0};               // Product over injuries.
        double handlingFactor{1.0};
        bool incapacitated{};
        bool dead{};
        // Horses: the last reaction (CrewDynamics input), own decisions taken
        // (the key of their draws) and when the horse last decided.
        HorseReaction reaction;
        std::uint64_t ownDecisions{};
        std::optional<std::int64_t> lastDecisionUs;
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
    std::vector<FixedObstacle> obstacles_;     // Fixed obstacles of the track (ADR-0018), track order.
    // TrackObstacleNotice answers per (crew, obstacle, lap) (ADR-0018).
    std::map<std::tuple<StableId, StableId, std::int32_t>, bool> obstacleSeen_;
    SessionStatus status_{SessionStatus::ready};
    RaceResult result_{RaceResult::finished};
    std::optional<std::int64_t> stillSinceUs_;  // Every racing crew has stood still since then.
    FaultReason fault_{FaultReason::none};
    // P4.
    std::shared_ptr<const ActionCatalog> catalog_;
    SessionOptions options_;
    std::map<std::pair<StableId, StableId>, std::array<double, 3>> relations_;  // (from, to) -> affection, trust, respect.
    bool midTick_{};                           // Stage 1 of tick_ is done; resume at stage 2.
    std::vector<PendingDecision> pending_;
    std::map<StableId, StableId> answers_;     // crewId -> action ID, for the waiting tick.
    std::vector<PlayerCommand> journal_;
    std::vector<PlayerCommand> signalQueue_;   // Accepted signals not yet applied.
    std::vector<DecisionTrace> traces_;
    // P5.
    std::shared_ptr<const InjuryCatalog> injuryCatalog_;
    std::vector<Harm> harm_;                   // Empty between ticks.
    std::vector<InjuryFact> injuryFacts_;
    std::vector<DeathFact> deathFacts_;
};

[[nodiscard]] std::string_view toString(SessionStatus value) noexcept;
[[nodiscard]] std::string_view toString(CrewStatus value) noexcept;
[[nodiscard]] std::string_view toString(EventType value) noexcept;
[[nodiscard]] std::string_view toString(FaultReason value) noexcept;
[[nodiscard]] std::string_view toString(DnfReason value) noexcept;
[[nodiscard]] std::string_view toString(CommandKind value) noexcept;
[[nodiscard]] std::string_view toString(CommandRejection value) noexcept;

} // namespace chariot::race

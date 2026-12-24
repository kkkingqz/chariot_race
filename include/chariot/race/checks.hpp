#pragma once

// Decision and check points on the track (ADR-0010).
//
// Every place where the race needs a decision or a roll of chance is a named
// question below, with its facts in a context struct. The session asks the
// question through IRaceChecks and acts on the answer; it never decides these
// things itself.
//
// For now the only implementation is StubRaceChecks: fixed, deterministic
// answers with no randomness and no crew attributes. How each answer really
// depends on the actors (driver and horses, their parameters and coefficients,
// GDD §24) is a separate later stage. The contexts already carry what a real
// rule will need to roll replayable chances: the race seed, the incident ID and
// the crews involved.
//
// Lane-change wishes and target pace are not here: they come from the crew's
// policy (ICrewPolicy). These checks cover what happens once a manoeuvre or an
// incident is under way.

#include "chariot/race/contracts.hpp"
#include "chariot/race/policy.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <optional>

namespace chariot::race {

// Who answers a check inside a crew: the driver or the horses (owner, 2026-12-21).
enum class CrewActor : std::uint8_t { driver, horses };

// Facts about the race moment shared by every check.
struct CheckFrame {
    std::uint64_t seed{};          // Race seed, for future replayable rolls (ADR-0009).
    std::uint64_t tick{};
    std::int64_t timeUs{};
    std::uint64_t incidentId{};    // The incident the check belongs to (its contact carries it); 0 when none.
};

// One crew as a check sees it.
struct CheckCrew {
    StableId crewId;
    Category category{Category::one};
    std::uint32_t lane{};
    std::optional<std::uint32_t> targetLane;  // Set while changing lanes.
    double speedMps{};
    std::size_t sectionIndex{};
    SectionKind sectionKind{SectionKind::straight};
    bool driverExhausted{};        // The driver's Stamina is spent (owner, 2026-12-22).
    bool riderless{};              // The driver is out; the horses run on (owner, 2026-12-22, ADR-0016).
};

// ---- Lane change ---------------------------------------------------------

// LaneChangeAttempt: a crew starts moving into the neighbour lane (the target
// lane is open and, for a careful change, has room). Does the manoeuvre itself
// work: the horses respond and the driver handles it? A change that starts on
// a turn is meant to be riskier. A failed attempt costs speed and the crew
// stays in its lane.
struct LaneChangeAttemptCheck {
    CheckFrame frame;
    CheckCrew crew;
    std::uint32_t targetLane{};
    LaneChangeMode mode{LaneChangeMode::careful};
    bool onTurn{};
    std::uint32_t attempt{};       // Attempts by this crew so far in the race.
};
struct LaneChangeAttemptAnswer {
    bool succeeds{true};
};

// ForcedSideEntry: a crew moving into a lane finds another racing crew
// alongside it there. Does the intruder push in and touch the other crew, or
// does it back off to its own lane in time? (Debris cannot be avoided this way:
// running into a wreck is always a contact.)
struct ForcedSideEntryCheck {
    CheckFrame frame;
    CheckCrew intruder;
    CheckCrew other;
    LaneChangeMode mode{LaneChangeMode::careful};  // How the intruder started the change.
};
enum class ForcedSideEntryOutcome : std::uint8_t { contact, backOff };
struct ForcedSideEntryAnswer {
    ForcedSideEntryOutcome outcome{ForcedSideEntryOutcome::contact};
};

// ---- Two crews changing into one lane at once (owner, 2026-12-21) --------
// Steps: each actor of each crew notices the other's move or not (MergeNotice),
// then chooses what to do (MergeChoice); the crew's action combines the
// driver's choice and the horses' reaction (MergeCrewAction). If both crews
// keep going, MergeContest says who gets the lane, and MergePullback whether
// the loser gets back to its lane cleanly.

enum class MergeAction : std::uint8_t {
    keepGoing,  // Continue into the lane.
    yield,      // Return to its own lane, keeping its speed.
    brake       // Brake and tuck in behind (costs speed), returning to its lane.
};

// MergeNotice: does this actor see the other crew moving into the same lane?
struct MergeNoticeCheck {
    CheckFrame frame;
    CrewActor actor{CrewActor::driver};
    CheckCrew self;
    CheckCrew rival;
    double leadMeters{};           // > 0: self is ahead of the rival along the lane.
};
struct MergeNoticeAnswer {
    bool noticed{};
};

// MergeChoice: what this actor wants to do now. Meant to depend on how much the
// driver wants the lane, how they rate their own technique, their attitude to
// the rival, and for horses their temperament.
struct MergeChoiceCheck {
    CheckFrame frame;
    CrewActor actor{CrewActor::driver};
    CheckCrew self;
    CheckCrew rival;
    bool noticed{};
    double leadMeters{};
};
struct MergeChoiceAnswer {
    MergeAction action{MergeAction::keepGoing};
};

// MergeCrewAction: what the crew actually does, from the driver's choice and
// the horses' reaction (the horses may not obey).
struct MergeCrewActionCheck {
    CheckFrame frame;
    CheckCrew self;
    CheckCrew rival;
    MergeAction driver{MergeAction::keepGoing};
    MergeAction horses{MergeAction::keepGoing};
};
struct MergeCrewActionAnswer {
    MergeAction action{MergeAction::keepGoing};
};

// MergeContest: both crews keep going. Who gets the lane? Meant to compare
// technique and speed, with an advantage to the crew ahead.
struct MergeContestCheck {
    CheckFrame frame;
    CheckCrew first;               // Lower crewId of the pair.
    CheckCrew second;
    double firstLeadMeters{};      // > 0: first is ahead of second.
};
enum class MergeWinner : std::uint8_t { first, second };
struct MergeContestAnswer {
    MergeWinner winner{MergeWinner::first};
};

// MergePullback: the crew that lost the contest goes back to its lane. Does it
// get back cleanly, or touch the winner on the way?
struct MergePullbackCheck {
    CheckFrame frame;
    CheckCrew loser;
    CheckCrew winner;
};
struct MergePullbackAnswer {
    bool contact{};
};

// ---- Narrow sections -------------------------------------------------------

// NarrowingApproach: the crew is in a lane that closes in a section ahead and
// that section is now within braking range. Does the driver react in time:
// brake to stop before the narrowing and wait for a gap? If not, the crew runs
// into the narrowing and wrecks there (owner, 2026-12-21). Asked once per
// crew and narrowing on each lap.
struct NarrowingApproachCheck {
    CheckFrame frame;
    CheckCrew crew;
    std::size_t narrowingSectionIndex{};
    double distanceMeters{};       // From the crew's front to the narrowing.
};
struct NarrowingApproachAnswer {
    bool reactsInTime{true};
};

// ---- Debris ---------------------------------------------------------------

// ObstacleNotice: a wreck lies ahead, within the lookahead, on a lane this crew
// is in or could move to. Does the driver see it in time? A crew that saw it
// brakes for it and can steer around it (its policy hears about it); one that
// did not runs on and may hit it. Asked once per crew and wreck.
struct ObstacleNoticeCheck {
    CheckFrame frame;
    CheckCrew crew;
    CheckCrew wreck;
    std::uint32_t lane{};          // Where it lies ahead: the crew's own lane if there, else the innermost.
    double distanceMeters{};       // From the crew's front to the debris' rear.
};
struct ObstacleNoticeAnswer {
    bool noticed{true};
};

// ---- Contacts and their consequences --------------------------------------

enum class ContactKind : std::uint8_t { side, rear, merge, obstacle };
enum class DriftSide : std::uint8_t { inner, outer };

// SlideContact: a crew out of control slides into a neighbour lane where a
// racing crew is alongside. Does the slide touch it, or does that crew get out
// of the way in time (owner, 2026-12-21)? Debris cannot dodge: a slide into a
// wreck is always a contact. A dodge is not free: the DodgeSpeed formula says
// what speed the dodging crew keeps (owner, 2026-12-22).
struct SlideContactCheck {
    CheckFrame frame;
    CheckCrew sliding;
    CheckCrew other;
    std::uint32_t lane{};          // The lane slid into.
};
struct SlideContactAnswer {
    bool contact{true};
};

// ControlLoss: after a contact, does this crew lose control? If it does: for
// how long, and which neighbour lane it slides into (only open lanes are
// offered; with none open it stays in its lane). When control returns the crew
// is in the lane it slid into (owner, 2026-12-21).
struct ControlLossCheck {
    CheckFrame frame;
    CheckCrew crew;
    CheckCrew other;               // Empty (no crewId) when it hit a fixed obstacle.
    StableId obstacleId;           // ADR-0018: the fixed obstacle it hit, else empty.
    ContactKind kind{ContactKind::side};
    bool crewRanIn{};              // This crew is the one that ran into the other.
    double severityMps{};
    bool innerLaneOpen{};
    bool outerLaneOpen{};
};
struct ControlLoss {
    std::int64_t durationUs{};     // Must be positive.
    std::optional<DriftSide> drift;  // Ignored when that side is not open.
};
struct ControlLossAnswer {
    std::optional<ControlLoss> loss;  // Empty: the crew keeps control.
};

// RegainLane: control returns. The owner's rule is that the crew stays in the
// lane it slid into (2026-12-21); this check decides what happens when that
// slot is taken (another crew there, or two crews slid into the same lane).
// The session settles the crew only into a free slot: if the chosen lane is
// taken, the crew stays out of control a little longer and the check is asked
// again.
enum class RegainLane : std::uint8_t { slideLane, ownLane };
struct RegainLaneCheck {
    CheckFrame frame;
    CheckCrew crew;
    std::uint32_t slideLane{};
    std::uint32_t ownLane{};
    bool slideLaneFree{};
    bool ownLaneFree{};
};
struct RegainLaneAnswer {
    RegainLane lane{RegainLane::slideLane};
};

// RegainBlocked (owner, 2026-12-24, «2 и 3 вместе»; ADR-0029): control
// returns, but the lane RegainLane chose is taken by a crew there (or debris).
// With room to brake, the crew falls in behind it: it slows to the
// FallBehindSpeed formula's speed and settles into the lane once it is clear
// behind the other. Too close, it is a contact (side; with debris an obstacle
// contact). After a contact with that crew the next look always falls behind,
// so one slide makes at most one contact with it.
enum class RegainBlocked : std::uint8_t { fallBehind, contact };
struct RegainBlockedCheck {
    CheckFrame frame;
    CheckCrew crew;
    CheckCrew other;               // The crew (or debris) in the way.
    std::uint32_t lane{};          // The lane chosen by RegainLane.
    double leadMeters{};           // How far the other's front is ahead of this crew's front (negative: behind).
    double overlapMeters{};        // How much of the two overlap along the lane.
    double speedMps{};
    double otherSpeedMps{};
    bool otherIsDebris{};
};
struct RegainBlockedAnswer {
    RegainBlocked outcome{RegainBlocked::fallBehind};
};

// ControlRecovery: the loss of control has run its time. Does the driver get
// the crew back, or does it end in a wreck (debris on its lanes, DNF)?
struct ControlRecoveryCheck {
    CheckFrame frame;
    CheckCrew crew;
    double severityMps{};          // Of the contact that cost control.
    std::int64_t lostForUs{};
};
enum class ControlRecoveryOutcome : std::uint8_t { regain, wreck };
struct ControlRecoveryAnswer {
    ControlRecoveryOutcome outcome{ControlRecoveryOutcome::regain};
};

// ---- Section surfaces (ADR-0018) -------------------------------------------

// RoughGround: the crew enters a rough section. Does the jolt cost it control?
// `shockMps` is the RoughShock formula's answer (how hard the ground hits the
// crew at its entry speed); a crew that braked to the RoughSpeed limit gets a
// small shock. A lost crew slides as after a contact (ControlRecovery and
// RegainLane apply). Asked once per crew and rough section on each lap, at the
// end of the tick of the entry, for crews in control that are not riderless.
// A crew that starts the race inside a rough section is not asked for it.
struct RoughGroundCheck {
    CheckFrame frame;
    CheckCrew crew;
    double roughness{};            // Of the section, 0..1.
    double speedLimitMps{};        // RoughSpeed formula for this crew.
    double shockMps{};             // RoughShock formula.
    bool innerLaneOpen{};
    bool outerLaneOpen{};
};
struct RoughGroundAnswer {
    std::optional<ControlLoss> loss;  // Empty: the crew keeps control.
};

// TrackObstacleNotice: a fixed obstacle of the track lies ahead, within the
// lookahead, on some lane (the crew's own or any other). Does the driver see
// it in time? A crew that saw it slows to the ObstacleApproachSpeed formula's
// speed and its policy hears about it (it may steer to a clear lane); one that
// did not runs on at speed. Asked once per crew, obstacle and lap.
struct TrackObstacleNoticeCheck {
    CheckFrame frame;
    CheckCrew crew;
    StableId obstacleId;
    std::uint32_t lane{};          // Where it lies ahead: the crew's own lane if there, else the innermost.
    double distanceMeters{};       // From the crew's front to the obstacle.
};
struct TrackObstacleNoticeAnswer {
    bool noticed{true};
};

// ObstacleCrossing: the crew's front reaches a fixed obstacle on a lane it
// occupies. Does it get over or round it cleanly (keeping the
// ObstacleClearSpeed formula's speed), or hit it (a contact of the
// ObstacleImpact formula's severity, with its usual consequences: speed,
// injuries, wear, perhaps a loss of control)? Asked at the end of the tick of
// the crossing, crewId order then crossing time; also for a crew that crossed
// the finish line later in that tick (its speed and control then stay as they
// are).
struct ObstacleCrossingCheck {
    CheckFrame frame;
    CheckCrew crew;
    StableId obstacleId;
    std::uint32_t lane{};          // The lane it crossed the obstacle on.
    bool noticed{};                // TrackObstacleNotice answered yes for this lap.
    double speedMps{};             // At the crossing (on the tick's motion profile).
    double approachSpeedMps{};     // ObstacleApproachSpeed formula for this crew.
};
enum class ObstacleCrossingOutcome : std::uint8_t { clear, hit };
struct ObstacleCrossingAnswer {
    ObstacleCrossingOutcome outcome{ObstacleCrossingOutcome::clear};
};

// ---- P5: aggression, failures, injuries (ADR-0014) --------------------------

// Aggression: a driver deliberately acts against the crew alongside in a
// neighbour lane. press: pushing it sideways (a side contact when it lands);
// strike: a whip blow at its driver and horses. Does it land, or does the
// target avoid it? (A cut, a forced change into the target's lane, is not
// asked here: the lane change checks decide what it leads to.)
enum class AggressionKind : std::uint8_t { press, strike };
struct AggressionCheck {
    CheckFrame frame;
    CheckCrew attacker;
    CheckCrew target;
    AggressionKind kind{AggressionKind::press};
};
struct AggressionAnswer {
    bool lands{true};
};

// ComponentFailure: a contact has worn a component. Does it break now? A
// broken frame, running gear or harness ends the crew's race on the spot
// (debris, DNF component_failure).
struct ComponentFailureCheck {
    CheckFrame frame;
    CheckCrew crew;
    ComponentKind component{ComponentKind::frame};
    double condition{1.0};         // After the wear, 0..1.
};
struct ComponentFailureAnswer {
    bool fails{};
};

// Injury: an actor of a crew is exposed to harm (a contact, a wreck, a strike).
// Which injury of the catalogue, if any, does it take? `risk` is the
// InjuryRisk formula's answer; the catalogue lists the injuries with the risk
// from which each becomes possible.
enum class InjuryCause : std::uint8_t { contact, wreck, strike };
struct InjuryCatalog;
struct InjuryCheck {
    CheckFrame frame;
    CheckCrew crew;
    StableId actorId;
    ActorRole role{ActorRole::horse};
    InjuryCause cause{InjuryCause::contact};
    double risk{};
    const InjuryCatalog* catalog{};  // Never null during a call.
};
struct InjuryAnswer {
    std::optional<StableId> injuryId;  // Must name an injury of the catalogue that applies to the role.
};

// FatalOutcome: an actor has just been injured. Does the chain of what
// happened (this injury and earlier ones, a wreck, the speed, the pain) end in
// death? `score` is the FatalityRisk formula's answer.
struct FatalOutcomeCheck {
    CheckFrame frame;
    CheckCrew crew;
    StableId actorId;
    ActorRole role{ActorRole::horse};
    double score{};
};
struct FatalOutcomeAnswer {
    bool fatal{};
};

// ---- The race as a whole (owner, 2026-12-22) ---------------------------------

// RaceStoppage: every crew still racing has stood still (speed 0, not
// changing lanes; in control or not, H1: a crew out of control may wait for a
// lane debris keeps taken) since `stillUs` ago: does the race end here, "not
// finished because of a crash"? The session does not work out whether the
// debris really blocks every lane; it only reports how many wrecks lie on the
// track and how many of the still crews are riderless (they leave the track on
// their own timer). The stub stops once there is any wreck and everyone stood
// long enough. Crews that finished keep their places; the others are DNF
// race_stopped (a riderless crew keeps its driver's injury or death).
struct RaceStoppageCheck {
    CheckFrame frame;
    std::int64_t stillUs{};
    std::uint32_t racingCrews{};
    std::uint32_t riderlessCrews{};
    std::uint32_t outOfControlCrews{};   // Of the still crews (H1).
    std::uint32_t wrecks{};
};
struct RaceStoppageAnswer {
    bool stop{};
};

// ---- Horses (owner, 2026-12-22) ---------------------------------------------

// HorseInitiative: the driver has no decision this tick. Does this horse decide
// something on its own now (bolt, slow down, press on)? Meant to depend on the
// horse's temperament, fear and excitement, what happens around it and how
// long ago it last decided. When it does, the horse picks a horse action of the
// catalogue and the CrewDynamics formula combines it with the driver's last
// intent. Horses never start a lane change on their own.
struct HorseInitiativeCheck {
    CheckFrame frame;
    CheckCrew crew;
    StableId horseId;
    double fear{};
    double excitement{};
    double pain{};
    double staminaShare{1.0};
    double rivalCloseness{};       // 0..1: how close the nearest rival is in its lane.
    bool hazardNear{};             // Debris or a closing lane ahead.
    std::int64_t sinceLastDecisionUs{};  // Since this horse last decided (with the driver or on its own).
};
struct HorseInitiativeAnswer {
    bool decides{};
};

// The port. Implementations must be pure functions of the check (replay relies
// on it): any chance must come from a keyed stream of the frame's seed and
// incident (ADR-0009), never from shared state.
class IRaceChecks {
public:
    virtual ~IRaceChecks() = default;
    // Names these checks and their settings for checkpoints and replay records
    // (ADR-0015); empty: cannot be checked.
    [[nodiscard]] virtual std::string checksId() const { return {}; }
    [[nodiscard]] virtual LaneChangeAttemptAnswer laneChangeAttempt(const LaneChangeAttemptCheck& check) const = 0;
    [[nodiscard]] virtual ForcedSideEntryAnswer forcedSideEntry(const ForcedSideEntryCheck& check) const = 0;
    [[nodiscard]] virtual MergeNoticeAnswer mergeNotice(const MergeNoticeCheck& check) const = 0;
    [[nodiscard]] virtual MergeChoiceAnswer mergeChoice(const MergeChoiceCheck& check) const = 0;
    [[nodiscard]] virtual MergeCrewActionAnswer mergeCrewAction(const MergeCrewActionCheck& check) const = 0;
    [[nodiscard]] virtual MergeContestAnswer mergeContest(const MergeContestCheck& check) const = 0;
    [[nodiscard]] virtual MergePullbackAnswer mergePullback(const MergePullbackCheck& check) const = 0;
    [[nodiscard]] virtual NarrowingApproachAnswer narrowingApproach(const NarrowingApproachCheck& check) const = 0;
    [[nodiscard]] virtual ObstacleNoticeAnswer obstacleNotice(const ObstacleNoticeCheck& check) const = 0;
    [[nodiscard]] virtual SlideContactAnswer slideContact(const SlideContactCheck& check) const = 0;
    [[nodiscard]] virtual ControlLossAnswer controlLoss(const ControlLossCheck& check) const = 0;
    [[nodiscard]] virtual ControlRecoveryAnswer controlRecovery(const ControlRecoveryCheck& check) const = 0;
    [[nodiscard]] virtual RegainLaneAnswer regainLane(const RegainLaneCheck& check) const = 0;
    [[nodiscard]] virtual RegainBlockedAnswer regainBlocked(const RegainBlockedCheck& check) const = 0;
    [[nodiscard]] virtual AggressionAnswer aggression(const AggressionCheck& check) const = 0;
    [[nodiscard]] virtual ComponentFailureAnswer componentFailure(const ComponentFailureCheck& check) const = 0;
    [[nodiscard]] virtual InjuryAnswer injury(const InjuryCheck& check) const = 0;
    [[nodiscard]] virtual FatalOutcomeAnswer fatalOutcome(const FatalOutcomeCheck& check) const = 0;
    [[nodiscard]] virtual HorseInitiativeAnswer horseInitiative(const HorseInitiativeCheck& check) const = 0;
    [[nodiscard]] virtual RaceStoppageAnswer raceStoppage(const RaceStoppageCheck& check) const = 0;
    [[nodiscard]] virtual RoughGroundAnswer roughGround(const RoughGroundCheck& check) const = 0;
    [[nodiscard]] virtual TrackObstacleNoticeAnswer trackObstacleNotice(const TrackObstacleNoticeCheck& check) const = 0;
    [[nodiscard]] virtual ObstacleCrossingAnswer obstacleCrossing(const ObstacleCrossingCheck& check) const = 0;
};

// Fixed answers of the stub. Defaults keep a race flowing and make each
// mechanic reachable in tests; they are placeholders, not game balance.
// A new field must also go into StubRaceChecks::checksId (checks.cpp).
struct StubCheckSettings {
    bool laneChangeSucceeds{true};
    ForcedSideEntryOutcome forcedSideEntry{ForcedSideEntryOutcome::contact};
    bool mergeNoticed{false};
    MergeAction mergeChoice{MergeAction::keepGoing};  // Every actor that noticed.
    bool mergePullbackContact{true};
    bool narrowingReactsInTime{true};
    bool obstacleNoticed{true};
    bool slideContact{true};
    double controlLossFromSeverityMps{6.0};  // Lose control at or above this severity.
    std::int64_t controlLossUs{2'000'000};
    double wreckFromSeverityMps{10.0};       // Recovery ends in a wreck at or above this.
    bool aggressionLands{true};
    double componentFailsAtCondition{0.15};  // A component breaks at or below this condition.
    double injuryFromRisk{0.0};              // Below this risk no injury (catalogue bands still apply).
    double fatalFromScore{100.0};            // Death at or above this FatalityRisk score.
    double horseInitiativeFear{60.0};        // A horse decides on its own from this fear...
    double horseInitiativeExcitement{80.0};  // ...or this excitement...
    std::int64_t horseInitiativeGapUs{2'000'000};  // ...at most once per this long.
    std::int64_t raceStoppageStillUs{5'000'000};   // Stop a race with debris after everyone stood this long.
    // Section surfaces (ADR-0018).
    double roughLossFromShockMps{4.0};       // Rough ground costs control at or above this shock.
    bool trackObstacleNoticed{true};
    double obstacleClearMarginMps{1.0};      // A noticed obstacle is cleared up to approach speed plus this.
    // Lane after a slide (ADR-0029).
    double fallBehindMinLeadMeters{1.0};     // Falls in behind when the other's front leads by at least this.
};

// Stub answers (no randomness, no attributes):
// - a lane change attempt succeeds (settings);
// - a forced side entry ends in contact (settings);
// - nobody notices a merge; an actor that noticed takes settings.mergeChoice;
//   the crew follows the driver;
// - the merge contest goes to the crew ahead; level: the faster one; then the
//   lower crewId;
// - the pullback touches the winner (settings);
// - a crew reacts in time to a narrowing ahead (settings);
// - debris ahead is noticed (settings);
// - a slide touches the crew alongside (settings);
// - control is lost from a severity threshold for a fixed time, sliding outward
//   when the outer lane is open, else inward;
// - recovery ends in a wreck from a severity threshold, else control returns;
// - after regaining control: the slide lane if free, else its own lane if free,
//   else the slide lane (and the crew waits for the slot);
// - a taken lane after regaining control: falls in behind the crew there when
//   that crew's front leads by settings.fallBehindMinLeadMeters, else a contact;
// - aggression lands (settings);
// - a component breaks at or below a condition (settings);
// - injury: the most severe injury for the role whose minimum risk the risk
//   reaches (none below settings.injuryFromRisk);
// - death from a FatalityRisk score (settings; the default is out of reach of
//   the baseline formula, so no one dies unless a test or a rule says so);
// - a horse decides on its own when its fear or excitement reaches a threshold,
//   at most once per settings.horseInitiativeGapUs;
// - a race with debris stops once every racing crew stood still for
//   settings.raceStoppageStillUs;
// - rough ground costs control from a shock threshold, for settings.controlLossUs,
//   sliding outward when the outer lane is open, else inward;
// - a fixed obstacle ahead is noticed (settings);
// - an obstacle is cleared when it was noticed and the crew is no faster than
//   its approach speed plus a margin; otherwise the crew hits it.
// Not final: a test or a partial rule set can override single answers.
class StubRaceChecks : public IRaceChecks {
public:
    StubRaceChecks() = default;
    explicit StubRaceChecks(StubCheckSettings settings) : settings_(settings) {}
    [[nodiscard]] const StubCheckSettings& settings() const noexcept { return settings_; }
    [[nodiscard]] std::string checksId() const override;  // "stub/1 <hash of every setting>".

    [[nodiscard]] LaneChangeAttemptAnswer laneChangeAttempt(const LaneChangeAttemptCheck& check) const override;
    [[nodiscard]] ForcedSideEntryAnswer forcedSideEntry(const ForcedSideEntryCheck& check) const override;
    [[nodiscard]] MergeNoticeAnswer mergeNotice(const MergeNoticeCheck& check) const override;
    [[nodiscard]] MergeChoiceAnswer mergeChoice(const MergeChoiceCheck& check) const override;
    [[nodiscard]] MergeCrewActionAnswer mergeCrewAction(const MergeCrewActionCheck& check) const override;
    [[nodiscard]] MergeContestAnswer mergeContest(const MergeContestCheck& check) const override;
    [[nodiscard]] MergePullbackAnswer mergePullback(const MergePullbackCheck& check) const override;
    [[nodiscard]] NarrowingApproachAnswer narrowingApproach(const NarrowingApproachCheck& check) const override;
    [[nodiscard]] ObstacleNoticeAnswer obstacleNotice(const ObstacleNoticeCheck& check) const override;
    [[nodiscard]] SlideContactAnswer slideContact(const SlideContactCheck& check) const override;
    [[nodiscard]] ControlLossAnswer controlLoss(const ControlLossCheck& check) const override;
    [[nodiscard]] ControlRecoveryAnswer controlRecovery(const ControlRecoveryCheck& check) const override;
    [[nodiscard]] RegainLaneAnswer regainLane(const RegainLaneCheck& check) const override;
    [[nodiscard]] RegainBlockedAnswer regainBlocked(const RegainBlockedCheck& check) const override;
    [[nodiscard]] AggressionAnswer aggression(const AggressionCheck& check) const override;
    [[nodiscard]] ComponentFailureAnswer componentFailure(const ComponentFailureCheck& check) const override;
    [[nodiscard]] InjuryAnswer injury(const InjuryCheck& check) const override;
    [[nodiscard]] FatalOutcomeAnswer fatalOutcome(const FatalOutcomeCheck& check) const override;

    [[nodiscard]] HorseInitiativeAnswer horseInitiative(const HorseInitiativeCheck& check) const override;
    [[nodiscard]] RaceStoppageAnswer raceStoppage(const RaceStoppageCheck& check) const override;
    [[nodiscard]] RoughGroundAnswer roughGround(const RoughGroundCheck& check) const override;
    [[nodiscard]] TrackObstacleNoticeAnswer trackObstacleNotice(const TrackObstacleNoticeCheck& check) const override;
    [[nodiscard]] ObstacleCrossingAnswer obstacleCrossing(const ObstacleCrossingCheck& check) const override;

private:
    StubCheckSettings settings_;
};

} // namespace chariot::race

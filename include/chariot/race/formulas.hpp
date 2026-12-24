#pragma once

// Behaviour formulas on the track (ADR-0011).
//
// Where the race needs a number that describes behaviour (how much speed a
// contact costs, how fast a crew out of control slows down), the session asks
// a named formula through IRaceFormulas. Each formula has an input struct with
// its facts and a comment on what it describes.
//
// BaselineFormulas gives simple behaviour chosen for now, tunable through
// FormulaSettings. Tuning the formulas (shape, coefficients, which actor
// parameters they read) is a separate later stage, like the decision rules
// behind the race checks (ADR-0010). Physical constants of the model (braking
// rate, lengths, durations) stay in the Ruleset.

#include "chariot/race/checks.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace chariot::race {

// ContactSeverity: how hard a contact is, in m/s, from the speeds involved.
// It feeds the ControlLoss and ControlRecovery checks and the event.
struct ContactSeverityInput {
    ContactKind kind{ContactKind::side};
    double hitterSpeedMps{};       // For a rear contact: the speed left at the leader's rear.
    double hitSpeedMps{};          // Zero for debris.
    bool hitIsDebris{};
    bool fromSide{};               // A change or a slide into the lane, not a catch-up from behind.
};

// ContactSpeed: the speed a crew keeps right after a contact.
struct ContactSpeedInput {
    ContactKind kind{ContactKind::side};
    bool ranIn{};                  // This crew is the one that ran into the other.
    double speedMps{};
    double severityMps{};
};

// ControlLossSpeed: the speed a crew out of control falls toward, at a moment
// of its loss of control. The crew brakes toward it at the ruleset rate.
struct ControlLossSpeedInput {
    double speedAtLossMps{};
    std::int64_t elapsedUs{};      // Since control was lost.
    std::int64_t durationUs{};     // Of the whole loss of control.
    double speedMps{};             // Now.
};

// LaneChangeSetbackSpeed: the speed a crew keeps when a lane change does not
// work out: a failed attempt, a back-off, braking to tuck in, a lost merge.
struct LaneChangeSetbackInput {
    std::string_view reason;       // failed, no_room, braked, lost_merge.
    double speedMps{};
};

// ---- Crew performance (P3, ADR-0012) --------------------------------------

// One actor as the formulas see it.
struct ActorProfile {
    ActorRole role{ActorRole::horse};
    CharacterAttributes attributes;
    std::map<StableId, std::uint32_t, std::less<>> skills;  // A missing skill counts as average (3).
    std::vector<StableId> traits;
    double stamina{};
    double maxStamina{1.0};
};

// A piece of equipment: its type's named parameters and its condition (1 = new).
struct ComponentProfile {
    ComponentKind kind{ComponentKind::frame};
    std::map<std::string, double, std::less<>> parameters;  // Missing ones take baseline defaults.
    double condition{1.0};
};

// HorseCapability: what one horse can give right now: its top speed and its
// acceleration, from its attributes, skills and how tired it is.
// Inputs refer to the session's own profiles (pointers are never null and
// valid only during the call), so that a formula call copies nothing.
struct HorseCapabilityInput {
    const ActorProfile* horse{};
    double baseTopSpeedMps{};      // Ruleset maxSpeedMps: the average fresh horse.
    double baseAccelerationMps2{}; // Ruleset accelerationMps2: the average fresh horse.
};
struct HorseCapability {
    double topSpeedMps{};
    double accelerationMps2{};
};

// CrewCapability: what the crew can do together this tick: top speed,
// acceleration and handling (a multiplier of the corner speed limit), from its
// horses (one weak horse holds the team back), how well they pull together, its
// driver and its equipment.
struct CrewCapabilityInput {
    Category category{Category::one};
    std::vector<HorseCapability> horses;   // In crew order.
    std::vector<const ActorProfile*> horseProfiles;
    const ActorProfile* driver{};
    const ComponentProfile* frame{};
    const ComponentProfile* runningGear{};
    const ComponentProfile* harness{};
};
struct CrewCapability {
    double topSpeedMps{};
    double accelerationMps2{};
    double handling{1.0};
    double coordination{1.0};      // 0..1: how well the horses pull together.
};

// CornerSpeed: the highest safe speed on a lane of radius R for this crew.
struct CornerSpeedInput {
    double radiusMeters{};         // Infinite on a straight.
    double lateralAccelMps2{};     // Ruleset cornerLateralAccelMps2.
    double handling{1.0};
};

// StaminaUse: how much Stamina an actor spends in one tick, from the actual
// load of that tick (not from the number of ticks or snapshots). A horse's
// effort is measured against the crew's current (tired) top speed. A driver
// spends Stamina on holding the reins (more with more horses and more speed)
// and on manoeuvres; Stamina never recovers during a race (owner, 2026-12-22).
struct StaminaUseInput {
    const ActorProfile* actor{};
    double startSpeedMps{};
    double endSpeedMps{};
    double distanceMeters{};
    double seconds{};
    double crewTopSpeedMps{};      // Effort is measured against it.
    std::uint32_t horsesInCrew{1};
    std::uint32_t manoeuvres{};    // Driver: lane changes, aggression and dodges started this tick.
    bool outOfControl{};           // Driver: fighting a slide this tick.
};

// ExhaustionPenalty: what a spent driver costs the crew. At zero Stamina the
// owner wants a serious penalty to everything (2026-12-22); the factors
// multiply the crew's capability, and the check contexts carry the flag.
struct ExhaustionPenaltyInput {
    double driverStaminaShare{1.0};   // 0..1.
};
struct ExhaustionPenalty {
    double topSpeedFactor{1.0};
    double accelerationFactor{1.0};
    double handlingFactor{1.0};
    double coordinationFactor{1.0};
};

// DodgeSpeed: the speed kept by a crew that got out of the way of a slide.
struct DodgeSpeedInput {
    double speedMps{};
    double avoidedSeverityMps{};      // The contact it avoided.
    double handling{1.0};
};

// FallBehindSpeed (ADR-0029): the speed a crew that regained control brakes to
// so that the crew in the lane it settles into draws ahead of it.
struct FallBehindSpeedInput {
    double speedMps{};
    double otherSpeedMps{};
    double overlapMeters{};
};

// RiderlessRun (owner, 2026-12-22): the driver is out (incapacitated or dead)
// but the horses can still run. They run on for a short while without control
// along their lane and then leave the track (no debris). Says how fast they run
// and when they leave.
struct RiderlessRunInput {
    double speedAtLossMps{};          // Speed when the driver went out.
    double crewTopSpeedMps{};
    double horseFear{};               // Mean fear of the horses, 0..100.
    double elapsedSeconds{};          // Since the driver went out.
};
struct RiderlessRun {
    double targetSpeedMps{};
    bool leaveTrack{};
};

// ---- Section surfaces (ADR-0018) -------------------------------------------

// RoughSpeed: the highest speed this crew holds on rough ground of this
// roughness. Like a corner limit, the crew brakes for it in advance. Infinite
// for roughness 0.
struct RoughSpeedInput {
    double roughness{};            // 0..1.
    double baseSpeedMps{};         // Ruleset horseTopSpeedMps: the average fresh crew.
    double handling{1.0};
};

// RoughShock: how hard the ground hits the crew as it enters a rough section,
// in m/s like a contact severity, from the roughness and how far above the
// RoughSpeed limit it came in. The RoughGround check reads it; it also counts
// as the severity of a loss of control it causes.
struct RoughShockInput {
    double roughness{};
    double speedMps{};
    double speedLimitMps{};
    double handling{1.0};
};

// ObstacleApproachSpeed: the speed at which a crew that noticed a fixed
// obstacle on its lane means to reach it (it brakes for it in advance).
struct ObstacleApproachSpeedInput {
    double handling{1.0};
    Category category{Category::one};
};

// ObstacleImpact: the severity, in m/s, of hitting a fixed obstacle.
struct ObstacleImpactInput {
    double speedMps{};
    double approachSpeedMps{};
};

// ObstacleClearSpeed: the speed a crew keeps after clearing a fixed obstacle.
struct ObstacleClearSpeedInput {
    double speedMps{};
    double handling{1.0};
};

// ComponentWear: the condition a component has after a contact.
struct ComponentWearInput {
    const ComponentProfile* component{};
    ContactKind contact{ContactKind::side};
    bool ranIn{};
    double severityMps{};
};

// ---- Decisions (P4, ADR-0013) ----------------------------------------------

// Race states of one actor, 0..100 each (GDD): fear, will to win, excitement,
// pain. Decisions read them as factors.
struct RaceStates {
    double fear{};
    double willToWin{};
    double excitement{};
    double pain{};
};

// RaceStateStart: an actor's race states when the race starts.
struct RaceStateStartInput {
    const ActorProfile* actor{};
};

// RaceStateUpdate: an actor's race states after one tick, from what happened to
// its crew in that tick. Facts are per crew.
struct RaceStateUpdateInput {
    const ActorProfile* actor{};
    RaceStates current;
    double seconds{};
    double contactSeverityMps{};   // Hardest contact of the crew this tick, 0 if none.
    bool outOfControl{};
    bool hazardNear{};             // Debris seen ahead or a lane closing ahead.
    double rivalCloseness{};       // 0..1: how close the nearest crew in its lane is.
    double leading{};              // 1 for the leader, 0 for the last crew.
    bool lastLap{};
    double staminaShare{1.0};      // Of this actor.
};

// CrewDynamics: what the crew actually does, from the driver's intent and each
// horse's reaction: the target speed, whether a risky lane change is refused,
// whether the team bolts.
struct HorseReaction {
    double pace{1.0};              // horsePace effect value (1 = obeys).
    bool refuseRisky{};
    bool panic{};
};
struct CrewDynamicsInput {
    double driverTargetSpeedMps{};
    double crewTopSpeedMps{};
    double coordination{1.0};
    bool riskyChange{};            // The driver started a forced lane change.
    std::vector<HorseReaction> horses;  // In crew order.
};
struct CrewDynamics {
    double targetSpeedMps{};
    bool laneChangeRefused{};
    bool panic{};
};

// ---- Harm (P5, ADR-0014) ----------------------------------------------------

// InjuryRisk: how exposed an actor is to injury, 0..1 (the Injury check reads
// it against the catalogue), from what happened and the actor itself.
struct InjuryRiskInput {
    const ActorProfile* actor{};
    InjuryCause cause{InjuryCause::contact};
    double severityMps{};          // Contact or wreck severity; 0 for a strike.
    double speedMps{};             // Of the actor's crew at the moment.
    double attackerStrength{3.0};  // Strike: the striking driver's strength.
};

// FatalityRisk: a score for how close an injury chain comes to death; the
// FatalOutcome check reads it.
struct FatalityRiskInput {
    const ActorProfile* actor{};
    std::uint32_t injuries{};       // Injuries this race, the new one included.
    std::uint32_t worstSeverity{};  // 1..5.
    bool wreck{};                   // The crew is (or just became) a wreck.
    double speedMps{};
    double pain{};                  // 0..100, after the new injury.
};

// StrikeImpact: an actor's race states after a whip blow lands on its crew.
struct StrikeImpactInput {
    const ActorProfile* target{};
    RaceStates current;
    double attackerStrength{3.0};
};

// The port. Implementations must be pure functions of their input (replay).
class IRaceFormulas {
public:
    virtual ~IRaceFormulas() = default;
    // Names these formulas and their settings for checkpoints and replay records
    // (ADR-0015); empty: cannot be checked.
    [[nodiscard]] virtual std::string formulasId() const { return {}; }
    [[nodiscard]] virtual double contactSeverity(const ContactSeverityInput& input) const = 0;
    [[nodiscard]] virtual double contactSpeed(const ContactSpeedInput& input) const = 0;
    [[nodiscard]] virtual double controlLossSpeed(const ControlLossSpeedInput& input) const = 0;
    [[nodiscard]] virtual double laneChangeSetbackSpeed(const LaneChangeSetbackInput& input) const = 0;
    [[nodiscard]] virtual HorseCapability horseCapability(const HorseCapabilityInput& input) const = 0;
    [[nodiscard]] virtual CrewCapability crewCapability(const CrewCapabilityInput& input) const = 0;
    [[nodiscard]] virtual double cornerSpeed(const CornerSpeedInput& input) const = 0;
    [[nodiscard]] virtual double staminaUse(const StaminaUseInput& input) const = 0;
    [[nodiscard]] virtual double componentWear(const ComponentWearInput& input) const = 0;
    [[nodiscard]] virtual RaceStates raceStateStart(const RaceStateStartInput& input) const = 0;
    [[nodiscard]] virtual RaceStates raceStateUpdate(const RaceStateUpdateInput& input) const = 0;
    [[nodiscard]] virtual CrewDynamics crewDynamics(const CrewDynamicsInput& input) const = 0;
    [[nodiscard]] virtual double injuryRisk(const InjuryRiskInput& input) const = 0;
    [[nodiscard]] virtual double fatalityRisk(const FatalityRiskInput& input) const = 0;
    [[nodiscard]] virtual RaceStates strikeImpact(const StrikeImpactInput& input) const = 0;
    [[nodiscard]] virtual ExhaustionPenalty exhaustionPenalty(const ExhaustionPenaltyInput& input) const = 0;
    [[nodiscard]] virtual double dodgeSpeed(const DodgeSpeedInput& input) const = 0;
    [[nodiscard]] virtual double fallBehindSpeed(const FallBehindSpeedInput& input) const = 0;
    [[nodiscard]] virtual RiderlessRun riderlessRun(const RiderlessRunInput& input) const = 0;
    [[nodiscard]] virtual double roughSpeed(const RoughSpeedInput& input) const = 0;
    [[nodiscard]] virtual double roughShock(const RoughShockInput& input) const = 0;
    [[nodiscard]] virtual double obstacleApproachSpeed(const ObstacleApproachSpeedInput& input) const = 0;
    [[nodiscard]] virtual double obstacleImpact(const ObstacleImpactInput& input) const = 0;
    [[nodiscard]] virtual double obstacleClearSpeed(const ObstacleClearSpeedInput& input) const = 0;
};

// Reads a named parameter of a component, or its baseline default.
[[nodiscard]] double componentParameter(const ComponentProfile& component, std::string_view name, double fallback);
// The level of a skill, 3 (average) when the actor does not have it.
[[nodiscard]] std::uint32_t skillLevel(const ActorProfile& actor, std::string_view skill);

// Settings of the baseline formulas: placeholders, not game balance.
// A new field must also go into BaselineFormulas::formulasId (formulas.cpp).
struct FormulaSettings {
    double sideContactTermMps{3.0};        // Added to the relative speed of a side, merge or obstacle-side contact.
    double contactKeepRanIn{0.85};         // Share of speed kept by the crew that ran in.
    double contactKeepHit{0.92};           // Share of speed kept by the crew that was hit.
    double controlLossKeep{0.5};           // Out of control: falls toward this share of the speed at the loss.
    double laneChangeSetbackKeep{0.9};     // Share of speed kept when a lane change does not work out.
    // Horse: factors around 1.0 for an average horse (attributes 3).
    double horseTopSpeedBase{0.9};         // Top speed factor = base + spread * mean(strength, agility) normalised.
    double horseTopSpeedSpread{0.25};
    double horseAccelBase{0.8};            // Acceleration factor = base + spread * strength normalised.
    double horseAccelSpread{0.5};
    double fatigueBelowShare{0.4};         // Stamina share below which a horse slows down...
    double fatigueFloor{0.4};              // ...down to this factor at zero Stamina.
    // Crew.
    double weakLinkWeight{0.6};            // Share of the weakest horse in the team's top speed and acceleration.
    double coordinationLossPerHorse{0.02}; // Per extra horse, scaled by the driver's lack of driving skill.
    double driverHandlingBase{0.9};        // Handling factor = base + spread * mean(agility, driving) normalised.
    double driverHandlingSpread{0.25};
    double wornEfficiency{0.7};            // Efficiency of a component at condition 0 (1 at condition 1).
    double referenceMassKg{150.0};         // Frame mass with no effect on acceleration...
    double massExponent{0.5};              // ...acceleration scales with (reference / mass) ^ exponent.
    // Stamina use per second.
    double horseStaminaPerSecond{0.9};     // At full effort; it grows with effort squared.
    double horseStaminaAccelPerMps{0.4};   // Extra per m/s of speed gained.
    double driverStaminaPerSecond{0.1};    // Holding the reins of one horse at full speed...
    double driverStaminaPerExtraHorse{0.25};  // ...plus this share per extra horse...
    double driverStaminaSpeedShare{0.5};   // ...of which this share grows with the speed share.
    double driverStaminaPerManoeuvre{0.6}; // Per lane change, aggression or dodge.
    double driverStaminaOutOfControlPerSecond{0.5};
    double enduranceSaving{0.08};          // Per endurance point above 3 (and the reverse below).
    double minEnduranceFactor{0.1};
    double maxEffort{1.5};                 // Effort (speed / crew top speed) counted at most.
    // Component wear per m/s of contact severity, divided by the component's durability.
    double wearPerSeverityMps{0.01};
    double minDurability{0.05};
    // Race states at the start (attributes 3 give the base).
    double startFear{15.0};
    double startFearPerWill{-5.0};         // Per will point above 3.
    double startWillToWin{30.0};
    double startWillPerPride{8.0};         // Per pride point above 3, and likewise per will point.
    double startExcitement{20.0};
    double startExcitementPerTemperament{5.0};
    // Race states per tick: drift back toward the start values, plus pushes.
    double stateRelaxPerSecond{0.05};      // Share of the gap closed per second.
    double painRelaxPerSecond{0.01};
    double fearPerSeverityMps{4.0};
    double fearOutOfControlPerSecond{10.0};
    double fearHazardPerSecond{5.0};
    double willLastLapPerSecond{2.0};
    double willRivalPerSecond{1.0};        // Times rival closeness.
    double excitementRivalPerSecond{4.0};
    double painPerSeverityMps{3.0};
    double painFatiguePerSecond{2.0};      // Times (0.5 - Stamina share) / 0.5 when below half.
    // Crew dynamics.
    double refuseShareToStop{0.5};         // Share of horses refusing that stops a risky change.
    double panicShareToBolt{0.5};          // Share of horses panicking that makes the team bolt.
    // Harm.
    double injuryRiskPerSeverityMps{0.04}; // Contact risk = severity times this...
    double injuryRiskWreck{0.25};          // ...plus this for a wreck...
    double injuryRiskPerSpeedMps{0.01};    // ...plus speed times this for a wreck.
    double injuryRiskStrike{0.12};         // Strike risk at attacker strength 3...
    double injuryRiskStrikePerStrength{0.04};  // ...per strength point above 3.
    double injuryEnduranceSaving{0.08};    // Share of risk saved per endurance point above 3.
    double fatalityPerSeverity{12.0};      // Score per point of the worst severity...
    double fatalityPerInjury{8.0};         // ...per injury this race...
    double fatalityWreck{15.0};            // ...for a wreck...
    double fatalityPerSpeedMps{1.0};       // ...per m/s...
    double fatalityPerPain{0.2};           // ...per point of pain.
    double strikeFear{20.0};               // Race-state pushes when a blow lands (at strength 3).
    double strikePain{10.0};
    double strikeExcitement{10.0};
    // Exhaustion: penalties below a driver Stamina share, full at zero.
    double exhaustionBelowShare{0.05};
    double exhaustedTopSpeed{0.7};
    double exhaustedAcceleration{0.6};
    double exhaustedHandling{0.6};
    double exhaustedCoordination{0.8};
    // Dodging a slide.
    double dodgeKeep{0.92};
    double dodgeKeepPerSeverityMps{0.005};  // Less kept for a harder avoided contact...
    double dodgeMinKeep{0.7};               // ...down to this.
    // FallBehindSpeed: this much slower than the crew it falls in behind.
    double fallBehindMarginMps{1.0};
    // RiderlessRun: the horses settle from the speed at the loss toward this
    // share of the crew's top speed over riderlessSettleSeconds, and leave the track after
    // riderlessSeconds plus riderlessSecondsPerFear per point of mean fear.
    double riderlessKeep{0.75};
    double riderlessSettleSeconds{2.0};
    double riderlessSeconds{5.0};
    double riderlessSecondsPerFear{0.04};
    // Section surfaces (ADR-0018).
    double roughSlowdown{0.5};             // RoughSpeed = base * (1 - this * roughness) * handling.
    double roughShockPerRoughness{2.0};    // RoughShock = (roughness * this...
    double roughShockPerOverMps{1.0};      // ...+ m/s above the limit * this) / handling.
    double obstacleApproachMps{7.0};       // ObstacleApproachSpeed = this * handling.
    double obstacleImpactShare{0.6};       // ObstacleImpact = speed * this.
    double obstacleClearKeep{0.85};        // ObstacleClearSpeed = speed * this.
};

// Baseline formulas:
// - severity: rear and obstacle from behind = speed difference; side, merge and
//   obstacle from the side = speed difference + side term;
// - contact speed: a fixed share, smaller for the crew that ran in;
// - out of control: toward a fixed share of the speed at the loss;
// - lane change setback: a fixed share;
// - horse: top speed and acceleration factors around 1 for attributes 3, slowing
//   when Stamina falls below a share of its maximum;
// - crew: a blend of the weakest horse and the mean, a small coordination loss
//   for 2 and 4 horses, component factors and condition; handling from the
//   driver and the equipment;
// - corner speed: sqrt(a * R) * handling;
// - Stamina: horses by effort squared and speed gained, drivers a flat rate,
//   endurance saves or costs a share;
// - wear: severity over durability;
// - race states: start from attributes, drift back toward the start values,
//   pushed up by contacts, loss of control, hazards, the last lap, close rivals
//   and tiredness;
// - crew dynamics: the driver's target times the mean horse pace; a risky change
//   refused when enough horses refuse; the team bolts at top speed when enough
//   horses panic;
// - injury risk: contact severity, plus a wreck share and speed for a wreck, a
//   fixed share for a strike (more for a strong striker), less for endurance;
// - fatality score: a weighted sum of the injury chain;
// - strike impact: fear, pain and excitement pushed up;
// - driver Stamina: reins (by horses and speed), manoeuvres, fighting a slide;
// - exhaustion: capability factors falling linearly to the exhausted values
//   as the driver's Stamina share goes from the threshold to zero;
// - dodge: a share of speed, smaller for a harder avoided contact, better
//   handling keeps more;
// - rough ground: a speed limit falling linearly with roughness (times
//   handling); a shock from the roughness plus the speed above that limit;
// - fixed obstacle: a fixed approach speed (times handling), an impact of a
//   share of the speed, a share of speed kept after clearing it.
// Component parameters and defaults: frame massKg 150, handling 1, durability 1;
// running gear rollingDrag 0, handling 1, durability 1; harness transfer 1,
// control 1, durability 1.
class BaselineFormulas final : public IRaceFormulas {
public:
    BaselineFormulas() = default;
    explicit BaselineFormulas(FormulaSettings settings) : settings_(settings) {}
    [[nodiscard]] const FormulaSettings& settings() const noexcept { return settings_; }
    [[nodiscard]] std::string formulasId() const override;  // "baseline/1 <hash of every setting>".

    [[nodiscard]] double contactSeverity(const ContactSeverityInput& input) const override;
    [[nodiscard]] double contactSpeed(const ContactSpeedInput& input) const override;
    [[nodiscard]] double controlLossSpeed(const ControlLossSpeedInput& input) const override;
    [[nodiscard]] double laneChangeSetbackSpeed(const LaneChangeSetbackInput& input) const override;
    [[nodiscard]] HorseCapability horseCapability(const HorseCapabilityInput& input) const override;
    [[nodiscard]] CrewCapability crewCapability(const CrewCapabilityInput& input) const override;
    [[nodiscard]] double cornerSpeed(const CornerSpeedInput& input) const override;
    [[nodiscard]] double staminaUse(const StaminaUseInput& input) const override;
    [[nodiscard]] double componentWear(const ComponentWearInput& input) const override;
    [[nodiscard]] RaceStates raceStateStart(const RaceStateStartInput& input) const override;
    [[nodiscard]] RaceStates raceStateUpdate(const RaceStateUpdateInput& input) const override;
    [[nodiscard]] CrewDynamics crewDynamics(const CrewDynamicsInput& input) const override;
    [[nodiscard]] double injuryRisk(const InjuryRiskInput& input) const override;
    [[nodiscard]] double fatalityRisk(const FatalityRiskInput& input) const override;
    [[nodiscard]] RaceStates strikeImpact(const StrikeImpactInput& input) const override;
    [[nodiscard]] ExhaustionPenalty exhaustionPenalty(const ExhaustionPenaltyInput& input) const override;
    [[nodiscard]] double dodgeSpeed(const DodgeSpeedInput& input) const override;
    [[nodiscard]] double fallBehindSpeed(const FallBehindSpeedInput& input) const override;
    [[nodiscard]] RiderlessRun riderlessRun(const RiderlessRunInput& input) const override;
    [[nodiscard]] double roughSpeed(const RoughSpeedInput& input) const override;
    [[nodiscard]] double roughShock(const RoughShockInput& input) const override;
    [[nodiscard]] double obstacleApproachSpeed(const ObstacleApproachSpeedInput& input) const override;
    [[nodiscard]] double obstacleImpact(const ObstacleImpactInput& input) const override;
    [[nodiscard]] double obstacleClearSpeed(const ObstacleClearSpeedInput& input) const override;

private:
    FormulaSettings settings_;
};

} // namespace chariot::race

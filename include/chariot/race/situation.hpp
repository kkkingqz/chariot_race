#pragma once

// Action catalogue, decision situation and utility (P4, ADR-0013).
//
// An action is data: who performs it (driver or horse), hard requirements that
// make it available, primary and secondary factors with weights -3..+3, trait
// bonuses, and effects on the crew's intent. Utility follows the GDD outline:
//   U = base + sum M(w) * x (primary) + sum w * x (secondary) + traits,
//   M(w) = sign(w) * (2^|w| - 1),
// with sources normalised (attributes and skills 1..6 -> 0..1, relationships
// -3..+3 -> -1..+1, race states 0..100 -> 0..1, situation 0..1).
//
// The catalogue's numbers are placeholders: the decision rules (which factors,
// which weights) are tuned in a later stage (owner, 2026-12-21). Only the
// machinery is fixed here. Adding an action with existing effects needs data
// only; a new kind of requirement, source or effect needs code and a test.

#include "chariot/race/contracts.hpp"
#include "chariot/race/validate.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chariot::race {

// What must hold for an action to be offered at all.
enum class Requirement : std::uint8_t {
    notChangingLane,     // The crew is not in the middle of a lane change.
    laneInsideOpen,      // There is an open lane one step inward.
    laneOutsideOpen,     // There is an open lane one step outward.
    rivalAheadClose,     // A crew is close ahead in the same lane.
    rivalBehindClose,    // A crew is close behind in the same lane.
    hazardAhead,         // Debris seen ahead, or the lane closes ahead.
    riskySignal,         // Horses only: the driver asks for something risky.
    rivalBeside,         // P5: a racing crew alongside in a neighbour lane (target of aggression).
    count
};

// Where a factor's value comes from. All values are normalised (see above).
enum class FactorSource : std::uint8_t {
    attribute,           // key: strength, agility, endurance, temperament, intelligence, pride, will
    skill,               // key: a skill ID
    raceState,           // key: fear, willToWin, excitement, pain
    situation,           // key: one of situationKeys()
    relation,            // key: affection, trust, respect (toward the rival close ahead, else behind)
    plan,                // key: pace, risk (the crew's RacePlan)
    signal,              // key: push, hold, careful (the owner's latest signal, 1 when given)
};

// How an action changes the crew's intent.
enum class EffectKind : std::uint8_t {
    paceShare,           // Driver: target speed = value * crew top speed.
    laneChangeInward,    // Driver: one lane inward; value > 0.5 means forced, else careful.
    laneChangeOutward,   // Driver: one lane outward; value as above.
    laneChangeAway,      // Driver: toward the nearest free lane away from a hazard (inward first);
                         // with no free lane the action only sets its pace.
    controlFocus,        // Driver: handling multiplied by (1 + value) until the next decision.
    horsePace,           // Horse: the crew's target speed multiplied by value.
    horseRefuseRisky,    // Horse: a risky lane change of the driver does not start.
    horsePanic,          // Horse: the crew runs at top speed and starts no careful change.
    cutIn,               // P5 driver: a forced lane change into the lane of the crew alongside.
    press,               // P5 driver: push the crew alongside (Aggression check, side contact).
    strike,              // P5 driver: whip blow at the crew alongside (Aggression check, StrikeImpact, Injury).
};

struct ActionFactor {
    FactorSource source{FactorSource::situation};
    std::string key;
    std::int32_t weight{};   // -3..+3.
    bool primary{};          // Primary: nonlinear curve M(w); secondary: linear w.
};

struct ActionEffect {
    EffectKind kind{EffectKind::paceShare};
    double value{};
};

struct ActionDefinition {
    StableId actionId;
    ActorRole actor{ActorRole::driver};
    double base{};
    std::vector<Requirement> requirements;
    std::vector<ActionFactor> factors;
    std::map<StableId, double> traitBonus;   // Added when the actor has the trait.
    std::vector<ActionEffect> effects;
};

struct ActionCatalog {
    StableId catalogId{"starter"};
    std::uint32_t version{1};
    std::vector<ActionDefinition> actions;
};

// The built-in starter catalogue (placeholder weights): driver accelerate,
// hold_pace, restrain, focus_control, overtake, block, avoid, safe_line,
// cut_in, press, strike (P5); horse obey, hold_back, refuse_risky, panic.
[[nodiscard]] const ActionCatalog& starterCatalog();

[[nodiscard]] std::string_view toString(Requirement value) noexcept;
[[nodiscard]] std::string_view toString(FactorSource value) noexcept;
[[nodiscard]] std::string_view toString(EffectKind value) noexcept;
[[nodiscard]] bool requirementFrom(std::string_view text, Requirement& out) noexcept;
[[nodiscard]] bool factorSourceFrom(std::string_view text, FactorSource& out) noexcept;
[[nodiscard]] bool effectKindFrom(std::string_view text, EffectKind& out) noexcept;
// Situation keys a factor may read.
[[nodiscard]] const std::vector<std::string_view>& situationKeys();

// Checks a catalogue: unique IDs, weights -3..+3, known keys per source,
// effects allowed for the actor, finite numbers, effect values (pace_share and
// horse_pace 0..1.5, others 0..1), at least one horse action and at least one
// driver action without requirements. IssueCode::invalidCatalog.
[[nodiscard]] std::vector<ValidationIssue> validateCatalog(const ActionCatalog& catalog);

// Everything an actor's decision can read, already normalised.
struct DecisionSituation {
    ActorRole actor{ActorRole::driver};
    CharacterAttributes attributes;
    const std::map<StableId, std::uint32_t, std::less<>>* skills{};   // Never null during a call.
    const std::vector<StableId>* traits{};                            // Never null during a call.
    std::array<double, 4> raceStates{};     // fear, willToWin, excitement, pain (0..100).
    std::map<std::string, double, std::less<>> situation;  // Situation key -> 0..1.
    std::array<double, 3> relation{};       // affection, trust, respect (-3..+3).
    double planPace{0.85};                  // RacePlan pace share 0..1.
    double planRisk{};                      // RacePlan risk -3..+3.
    std::optional<StableId> signal;         // Owner's latest signal: push, hold, careful.
    std::array<bool, static_cast<std::size_t>(Requirement::count)> holds{};  // Which requirements hold.
};

struct FactorContribution {
    std::string source;      // "attribute.strength", "situation.blocked", ...
    double value{};          // Normalised source value.
    double contribution{};   // To the utility.
};

struct ActionEvaluation {
    StableId actionId;
    bool available{};
    std::optional<Requirement> failed;       // First requirement that does not hold.
    double utility{};
    double probability{};                    // Filled by the selection.
    std::vector<FactorContribution> contributions;
};

// Utility of one action for a situation (GDD outline). Unavailable actions get
// utility 0 and the failed requirement.
[[nodiscard]] ActionEvaluation evaluateAction(const ActionDefinition& action, const DecisionSituation& situation);

// One decision as it was taken, for DecisionTrace.
struct DecisionTrace {
    std::uint64_t tick{};
    StableId crewId;
    StableId actorId;                        // Driver or horse character ID.
    ActorRole actor{ActorRole::driver};
    std::vector<ActionEvaluation> alternatives;
    StableId chosen;
    bool byCommand{};                        // Chosen by the player.
};


// Softmax over the available evaluations with temperature tau (> 0), filling
// each probability; picks by one uniform draw u in [0, 1). Returns the index
// into evals, or evals.size() when nothing is available. tau <= 0 picks the
// highest utility (ties: catalogue order).
[[nodiscard]] std::size_t softmaxChoose(std::vector<ActionEvaluation>& evals, double tau, double u);

} // namespace chariot::race

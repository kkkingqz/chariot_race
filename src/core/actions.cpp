#include "chariot/race/actions.hpp"
#include "chariot/race/situation.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace chariot::race {
namespace {

constexpr std::pair<const char*, Requirement> requirementNames[] = {
    {"not_changing_lane", Requirement::notChangingLane}, {"lane_inside_open", Requirement::laneInsideOpen},
    {"lane_outside_open", Requirement::laneOutsideOpen}, {"rival_ahead_close", Requirement::rivalAheadClose},
    {"rival_behind_close", Requirement::rivalBehindClose}, {"hazard_ahead", Requirement::hazardAhead},
    {"risky_signal", Requirement::riskySignal}, {"rival_beside", Requirement::rivalBeside}};
constexpr std::pair<const char*, FactorSource> sourceNames[] = {
    {"attribute", FactorSource::attribute}, {"skill", FactorSource::skill}, {"race_state", FactorSource::raceState},
    {"situation", FactorSource::situation}, {"relation", FactorSource::relation}, {"plan", FactorSource::plan},
    {"signal", FactorSource::signal}};
constexpr std::pair<const char*, EffectKind> effectNames[] = {
    {"pace_share", EffectKind::paceShare}, {"lane_change_inward", EffectKind::laneChangeInward},
    {"lane_change_outward", EffectKind::laneChangeOutward}, {"lane_change_away", EffectKind::laneChangeAway},
    {"control_focus", EffectKind::controlFocus}, {"horse_pace", EffectKind::horsePace},
    {"horse_refuse_risky", EffectKind::horseRefuseRisky}, {"horse_panic", EffectKind::horsePanic},
    {"cut_in", EffectKind::cutIn}, {"press", EffectKind::press}, {"strike", EffectKind::strike}};

template<class Enum, std::size_t N>
std::string_view nameOf(const std::pair<const char*, Enum> (&table)[N], Enum value) {
    for (const auto& [name, v] : table)
        if (v == value) return name;
    return "unknown";
}
template<class Enum, std::size_t N>
bool fromName(const std::pair<const char*, Enum> (&table)[N], std::string_view text, Enum& out) {
    for (const auto& [name, v] : table)
        if (text == name) { out = v; return true; }
    return false;
}

const std::vector<std::string_view>& attributeKeys() {
    static const std::vector<std::string_view> keys = {"strength", "agility", "endurance", "temperament",
                                                       "intelligence", "pride", "will"};
    return keys;
}
const std::vector<std::string_view>& stateKeys() {
    static const std::vector<std::string_view> keys = {"fear", "willToWin", "excitement", "pain"};
    return keys;
}
const std::vector<std::string_view>& relationKeys() {
    static const std::vector<std::string_view> keys = {"affection", "trust", "respect"};
    return keys;
}
bool has(const std::vector<std::string_view>& keys, std::string_view key) {
    return std::find(keys.begin(), keys.end(), key) != keys.end();
}
std::size_t indexOf(const std::vector<std::string_view>& keys, std::string_view key) {
    return static_cast<std::size_t>(std::find(keys.begin(), keys.end(), key) - keys.begin());
}

double norm16(double v) { return std::clamp((v - 1.0) / 5.0, 0.0, 1.0); }

double attributeValue(const CharacterAttributes& a, std::string_view key) {
    if (key == "strength") return a.strength;
    if (key == "agility") return a.agility;
    if (key == "endurance") return a.endurance;
    if (key == "temperament") return a.temperament;
    if (key == "intelligence") return a.intelligence;
    if (key == "pride") return a.pride;
    return a.will;
}

double curve(std::int32_t w) {  // GDD working curve M(w) = sign(w) * (2^|w| - 1).
    const double magnitude = std::pow(2.0, std::abs(w)) - 1.0;
    return w < 0 ? -magnitude : magnitude;
}

ActionDefinition action(StableId id, ActorRole actor, double base, std::vector<Requirement> requirements,
                        std::vector<ActionFactor> factors, std::vector<ActionEffect> effects,
                        std::map<StableId, double> traits = {}) {
    return {std::move(id), actor, base, std::move(requirements), std::move(factors), std::move(traits), std::move(effects)};
}

} // namespace

std::string_view toString(Requirement value) noexcept { return nameOf(requirementNames, value); }
std::string_view toString(FactorSource value) noexcept { return nameOf(sourceNames, value); }
std::string_view toString(EffectKind value) noexcept { return nameOf(effectNames, value); }
bool requirementFrom(std::string_view text, Requirement& out) noexcept { return fromName(requirementNames, text, out); }
bool factorSourceFrom(std::string_view text, FactorSource& out) noexcept { return fromName(sourceNames, text, out); }
bool effectKindFrom(std::string_view text, EffectKind& out) noexcept { return fromName(effectNames, text, out); }

const std::vector<std::string_view>& situationKeys() {
    static const std::vector<std::string_view> keys = {
        "blocked",          // 1 when held back by a crew ahead in its lane.
        "rival_ahead",      // Closeness of the crew ahead in its lane: 1 touching, 0 at 40 m or more.
        "rival_behind",     // Closeness of the crew behind in its lane, likewise.
        "hazard_ahead",     // 1 when debris was seen ahead or its lane closes ahead.
        "last_lap",         // 1 on the last lap.
        "on_turn",          // 1 in a turn section.
        "inner_lane",       // 1 on lane 0, falling to 0 on the outermost lane.
        "leading",          // 1 for the race leader, 0 for the last crew.
        "progress",         // Share of the race distance done, 0..1.
        "stamina",          // The crew's lowest horse Stamina share, 0..1.
        "speed",            // Speed as a share of the crew's top speed, 0..1.
        "risky",            // Horses only: 1 when the driver asks for a risky move.
        "rival_beside",     // P5: 1 when a racing crew is alongside in a neighbour lane.
    };
    return keys;
}

std::vector<ValidationIssue> validateCatalog(const ActionCatalog& catalog) {
    std::vector<ValidationIssue> issues;
    auto add = [&](std::string field, std::string message) {
        issues.push_back({IssueCode::invalidCatalog, std::move(field), std::move(message)});
    };
    if (catalog.catalogId.empty()) add("catalogId", "catalogue ID must be nonempty");
    if (catalog.version == 0) add("version", "must be positive");
    std::set<StableId> ids;
    bool driver = false, horse = false;
    for (std::size_t i = 0; i < catalog.actions.size(); ++i) {
        const auto& a = catalog.actions[i];
        const auto field = "actions[" + std::to_string(i) + "]";
        if (a.actionId.empty()) add(field + ".actionId", "action ID must be nonempty");
        else if (!ids.insert(a.actionId).second) add(field + ".actionId", "action ID is already used");
        if (a.actor != ActorRole::driver && a.actor != ActorRole::horse) add(field + ".actor", "unknown actor");
        else if (a.actor == ActorRole::horse) horse = true;
        else if (a.requirements.empty()) driver = true;
        if (!std::isfinite(a.base)) add(field + ".base", "must be finite");
        for (const auto r : a.requirements) {
            if (r >= Requirement::count) add(field + ".requirements", "unknown requirement");
            if (r == Requirement::riskySignal && a.actor != ActorRole::horse)
                add(field + ".requirements", "risky_signal is for horses");
        }
        for (std::size_t j = 0; j < a.factors.size(); ++j) {
            const auto& f = a.factors[j];
            const auto path = field + ".factors[" + std::to_string(j) + "]";
            if (f.weight < -3 || f.weight > 3) add(path + ".weight", "must be -3..+3");
            bool known = true;
            switch (f.source) {
                case FactorSource::attribute: known = has(attributeKeys(), f.key); break;
                case FactorSource::skill: known = !f.key.empty(); break;
                case FactorSource::raceState: known = has(stateKeys(), f.key); break;
                case FactorSource::situation: known = has(situationKeys(), f.key); break;
                case FactorSource::relation: known = has(relationKeys(), f.key); break;
                case FactorSource::plan: known = f.key == "pace" || f.key == "risk"; break;
                case FactorSource::signal: known = f.key == "push" || f.key == "hold" || f.key == "careful"; break;
                default: known = false;
            }
            if (!known) add(path + ".key", "unknown key for this source");
        }
        for (const auto& [trait, bonus] : a.traitBonus) {
            if (trait.empty()) add(field + ".traitBonus", "trait ID must be nonempty");
            if (!std::isfinite(bonus)) add(field + ".traitBonus." + trait, "must be finite");
        }
        for (std::size_t j = 0; j < a.effects.size(); ++j) {
            const auto& e = a.effects[j];
            const auto path = field + ".effects[" + std::to_string(j) + "]";
            const bool horseEffect = e.kind == EffectKind::horsePace || e.kind == EffectKind::horseRefuseRisky ||
                                     e.kind == EffectKind::horsePanic;
            if (horseEffect != (a.actor == ActorRole::horse)) add(path + ".kind", "effect is not for this actor");
            const double limit = e.kind == EffectKind::paceShare || e.kind == EffectKind::horsePace ? 1.5 : 1.0;
            if (!std::isfinite(e.value) || e.value < 0.0 || e.value > limit)
                add(path + ".value", limit > 1.0 ? "must be finite, 0..1.5" : "must be finite, 0..1");
        }
    }
    // A driver action without requirements is always available, so a decision
    // always has a choice (a player crew could otherwise wait forever).
    if (!driver) add("actions", "at least one driver action without requirements required");
    if (!horse) add("actions", "at least one horse action required");
    return issues;
}

ActionEvaluation evaluateAction(const ActionDefinition& action, const DecisionSituation& s) {
    ActionEvaluation out;
    out.actionId = action.actionId;
    out.available = true;
    for (const auto r : action.requirements) {
        const auto index = static_cast<std::size_t>(r);
        if (index >= s.holds.size() || !s.holds[index]) {
            out.available = false;
            out.failed = r;
            return out;
        }
    }
    double u = action.base;
    for (const auto& f : action.factors) {
        double x = 0.0;
        switch (f.source) {
            case FactorSource::attribute: x = norm16(attributeValue(s.attributes, f.key)); break;
            case FactorSource::skill: {
                std::uint32_t level = 3;
                if (s.skills) {
                    const auto it = s.skills->find(f.key);
                    if (it != s.skills->end()) level = it->second;
                }
                x = norm16(level);
                break;
            }
            case FactorSource::raceState: {
                const auto i = indexOf(stateKeys(), f.key);
                x = i < s.raceStates.size() ? std::clamp(s.raceStates[i] / 100.0, 0.0, 1.0) : 0.0;
                break;
            }
            case FactorSource::situation: {
                const auto it = s.situation.find(f.key);
                x = it == s.situation.end() ? 0.0 : std::clamp(it->second, 0.0, 1.0);
                break;
            }
            case FactorSource::relation: {
                const auto i = indexOf(relationKeys(), f.key);
                x = i < s.relation.size() ? std::clamp(s.relation[i] / 3.0, -1.0, 1.0) : 0.0;
                break;
            }
            case FactorSource::plan: x = f.key == "pace" ? std::clamp(s.planPace, 0.0, 1.0) : std::clamp(s.planRisk / 3.0, -1.0, 1.0); break;
            case FactorSource::signal: x = s.signal && *s.signal == f.key ? 1.0 : 0.0; break;
        }
        if (!std::isfinite(x)) x = 0.0;
        const double c = (f.primary ? curve(f.weight) : static_cast<double>(f.weight)) * x;
        u += c;
        out.contributions.push_back({std::string(toString(f.source)) + "." + f.key, x, c});
    }
    if (s.traits)
        for (const auto& t : *s.traits) {
            const auto it = action.traitBonus.find(t);
            if (it != action.traitBonus.end()) {
                u += it->second;
                out.contributions.push_back({"trait." + t, 1.0, it->second});
            }
        }
    out.utility = u;
    return out;
}

std::size_t softmaxChoose(std::vector<ActionEvaluation>& evals, double tau, double u) {
    std::size_t best = evals.size();
    for (std::size_t i = 0; i < evals.size(); ++i) {
        evals[i].probability = 0.0;
        if (evals[i].available && (best == evals.size() || evals[i].utility > evals[best].utility)) best = i;
    }
    if (best == evals.size()) return best;
    if (!(tau > 0.0) || !std::isfinite(tau)) {
        evals[best].probability = 1.0;
        return best;
    }
    double total = 0.0;
    for (auto& e : evals)
        if (e.available) {
            e.probability = std::exp((e.utility - evals[best].utility) / tau);
            total += e.probability;
        }
    double acc = 0.0;
    std::size_t pick = best;
    bool picked = false;
    for (std::size_t i = 0; i < evals.size(); ++i) {
        if (!evals[i].available) continue;
        evals[i].probability /= total;
        acc += evals[i].probability;
        if (!picked && u < acc) { pick = i; picked = true; }
    }
    return pick;
}

const ActionDefinition* findAction(const ActionCatalog& catalog, std::string_view actionId,
                                   std::optional<ActorRole> actor) {
    for (const auto& a : catalog.actions)
        if (a.actionId == actionId && (!actor || a.actor == *actor)) return &a;
    return nullptr;
}

std::vector<ActionEvaluation> evaluateAll(const ActionCatalog& catalog, ActorRole actor,
                                          const DecisionSituation& situation) {
    std::vector<ActionEvaluation> out;
    for (const auto& a : catalog.actions)
        if (a.actor == actor) out.push_back(evaluateAction(a, situation));
    return out;
}

CrewIntent intentFromAction(const ActionDefinition& action, const DecisionContext& context) {
    CrewIntent intent;
    intent.actionId = action.actionId;
    intent.targetSpeedMps = context.speedMps;
    const auto& blocked = context.lanesBlockedAhead;
    auto free = [&](std::int64_t lane) {
        return lane >= 0 && lane < static_cast<std::int64_t>(context.laneCount) &&
               (static_cast<std::size_t>(lane) >= blocked.size() || !blocked[static_cast<std::size_t>(lane)]);
    };
    const auto lane = static_cast<std::int64_t>(context.lane);
    for (const auto& e : action.effects) {
        const auto mode = e.value > 0.5 ? LaneChangeMode::forced : LaneChangeMode::careful;
        switch (e.kind) {
            case EffectKind::paceShare: intent.targetSpeedMps = e.value * context.topSpeedMps; break;
            case EffectKind::controlFocus: intent.controlFocus = e.value; break;
            case EffectKind::laneChangeInward:
                if (!context.changingLane && !intent.laneChange && free(lane - 1))
                    intent.laneChange = LaneChangeRequest{-1, mode};
                break;
            case EffectKind::laneChangeOutward:
                if (!context.changingLane && !intent.laneChange && free(lane + 1))
                    intent.laneChange = LaneChangeRequest{1, mode};
                break;
            case EffectKind::laneChangeAway: {
                if (context.changingLane || intent.laneChange) break;
                const bool urgent = context.nextSectionOpenLanes <= context.lane &&
                                    context.distanceToSectionEndMeters < 2.0 * context.speedMps + 10.0;
                for (std::int64_t step = 1; step < static_cast<std::int64_t>(context.laneCount) && !intent.laneChange; ++step)
                    for (const int dir : {-1, 1})
                        if (free(lane + dir * step)) {
                            intent.laneChange = LaneChangeRequest{dir, urgent ? LaneChangeMode::forced : mode};
                            break;
                        }
                break;
            }
            case EffectKind::cutIn:
                if (!context.changingLane && !intent.laneChange && context.rivalBesideSide &&
                    free(lane + *context.rivalBesideSide)) {
                    intent.laneChange = LaneChangeRequest{*context.rivalBesideSide, LaneChangeMode::forced};
                    intent.aggression = AggressionIntent{AggressionAct::cut, *context.rivalBesideSide};
                }
                break;
            case EffectKind::press:
            case EffectKind::strike:
                if (context.rivalBesideSide && !intent.aggression)
                    intent.aggression = AggressionIntent{e.kind == EffectKind::press ? AggressionAct::press : AggressionAct::strike,
                                                         *context.rivalBesideSide};
                break;
            default: break;  // Horse effects are read by the session.
        }
    }
    return intent;
}

const ActionCatalog& starterCatalog() {
    using R = Requirement;
    using S = FactorSource;
    using E = EffectKind;
    const auto D = ActorRole::driver;
    const auto H = ActorRole::horse;
    static const ActionCatalog catalog{"starter", 1, {
        action("accelerate", D, 0.5, {}, {{S::raceState, "willToWin", 2, true}, {S::situation, "last_lap", 2, false},
                                          {S::situation, "stamina", 1, false}, {S::raceState, "fear", -1, false},
                                          {S::signal, "push", 2, false}, {S::plan, "pace", 1, false}},
               {{E::paceShare, 1.0}}),
        action("hold_pace", D, 1.0, {}, {{S::plan, "pace", 1, false}, {S::signal, "hold", 2, false}},
               {{E::paceShare, 0.9}}),
        action("restrain", D, 0.0, {}, {{S::situation, "stamina", -2, false}, {S::raceState, "fear", 1, false},
                                        {S::situation, "progress", -1, false}, {S::signal, "careful", 2, false}},
               {{E::paceShare, 0.75}}),
        action("focus_control", D, 0.0, {}, {{S::situation, "on_turn", 1, false}, {S::raceState, "fear", 1, false},
                                             {S::skill, "driving", -1, false}},
               {{E::paceShare, 0.85}, {E::controlFocus, 0.1}}),
        action("overtake", D, -0.5, {R::notChangingLane, R::rivalAheadClose, R::laneOutsideOpen},
               {{S::situation, "blocked", 2, true}, {S::raceState, "willToWin", 1, false},
                {S::plan, "risk", 1, false}, {S::relation, "respect", -1, false}},
               {{E::paceShare, 1.0}, {E::laneChangeOutward, 0.0}}),
        action("block", D, -1.0, {R::notChangingLane, R::rivalBehindClose},
               {{S::situation, "rival_behind", 2, false}, {S::attribute, "pride", 1, false},
                {S::relation, "affection", -1, false}, {S::plan, "risk", 1, false}},
               {{E::paceShare, 0.95}}),
        action("avoid", D, 0.0, {R::notChangingLane, R::hazardAhead}, {{S::situation, "hazard_ahead", 3, true}},
               {{E::paceShare, 0.85}, {E::laneChangeAway, 0.0}}),
        action("safe_line", D, -0.5, {R::notChangingLane, R::laneInsideOpen},
               {{S::situation, "inner_lane", -2, false}, {S::raceState, "fear", 1, false}, {S::plan, "risk", -1, false}},
               {{E::paceShare, 0.85}, {E::laneChangeInward, 0.0}}),
        action("cut_in", D, -2.5, {R::notChangingLane, R::rivalBeside},
               {{S::raceState, "willToWin", 2, true}, {S::plan, "risk", 2, false},
                {S::relation, "affection", -1, false}, {S::attribute, "pride", 1, false}},
               {{E::paceShare, 1.0}, {E::cutIn, 1.0}}),
        action("press", D, -3.0, {R::notChangingLane, R::rivalBeside},
               {{S::plan, "risk", 2, false}, {S::relation, "affection", -2, false},
                {S::attribute, "temperament", 1, false}, {S::raceState, "excitement", 1, false}},
               {{E::paceShare, 1.0}, {E::press, 1.0}}),
        action("strike", D, -4.0, {R::rivalBeside},
               {{S::relation, "affection", -2, false}, {S::attribute, "temperament", 2, false},
                {S::plan, "risk", 1, false}},
               {{E::paceShare, 1.0}, {E::strike, 1.0}}),
        action("obey", H, 2.0, {}, {{S::attribute, "temperament", -1, false}, {S::raceState, "fear", -1, false}},
               {{E::horsePace, 1.0}}),
        action("hold_back", H, -0.5, {}, {{S::situation, "stamina", -2, false}, {S::raceState, "pain", 1, false}},
               {{E::horsePace, 0.9}}),
        action("refuse_risky", H, -1.5, {R::riskySignal}, {{S::raceState, "fear", 2, true}, {S::attribute, "will", 1, false}},
               {{E::horseRefuseRisky, 1.0}}),
        action("panic", H, -6.0, {}, {{S::raceState, "fear", 3, true}, {S::attribute, "temperament", 1, false}},
               {{E::horsePanic, 1.0}}),
    }};
    return catalog;
}

} // namespace chariot::race

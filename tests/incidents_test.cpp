// P5 tests (ADR-0014): aggression (cut, press, strike), component failures,
// injuries from the catalogue, death by a chain of factors, DNF rules and the
// outcome facts; owner answers of 2026-12-22: horses' own decisions, riderless
// crews.

#include "chariot/race/actions.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race_policies/utility.hpp"
#include "lanes_input.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <string_view>

using namespace chariot::race;

namespace {

int failures = 0;
int checkCount = 0;

void check(bool condition, std::string_view scenario) {
    ++checkCount;
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << scenario << '\n';
    }
}

// Two crews side by side on a straight, lanes 0 and 1 (and a third behind if asked).
RaceInput sideBySide(unsigned crews = 2, double length = 400.0) {
    RaceInput input = fixtures::decisionsDemoInput(Category::one, crews);
    input.relationships.clear();
    input.track.laps = 1;
    input.track.laneCount = 3;
    input.track.sections = {{"straight", SectionKind::straight, length, 3, 0.0, 0.0}};
    for (unsigned i = 0; i < crews; ++i) {
        input.crews[i].startLane = i % 2;
        input.crews[i].startRow = i / 2;
    }
    return input;
}

// crew.1 does `act` against the crew alongside whenever it can.
class Aggressor final : public ICrewPolicy {
public:
    explicit Aggressor(std::string action) : action_(std::move(action)) {}
    CrewIntent decide(const DecisionContext& c) const override {
        if (c.crewId == "crew.1" && c.rivalBesideSide) {
            if (const auto* a = findAction(*c.catalog, action_, ActorRole::driver)) return intentFromAction(*a, c);
        }
        CrewIntent intent;
        intent.targetSpeedMps = c.topSpeedMps * 0.9;
        return intent;
    }

private:
    std::string action_;
};

struct Setup {
    StubCheckSettings checks;
    FormulaSettings formulas;
    std::shared_ptr<const InjuryCatalog> injuries;
    std::shared_ptr<const IRaceChecks> checksOverride;  // Used instead of a stub built from `checks`.
    bool trace{};
};

// Records every RaceStoppage the session asks, then answers as the stub does.
class StoppageSpy : public StubRaceChecks {
public:
    using StubRaceChecks::StubRaceChecks;
    RaceStoppageAnswer raceStoppage(const RaceStoppageCheck& check) const override {
        asked.push_back({check.frame.tick, check.frame.timeUs, check.stillUs});
        return StubRaceChecks::raceStoppage(check);
    }
    struct Asked {
        std::uint64_t tick{};
        std::int64_t timeUs{};
        std::int64_t stillUs{};
    };
    mutable std::vector<Asked> asked;
};

std::unique_ptr<RaceSession> make(RaceInput input, std::shared_ptr<const ICrewPolicy> policy, Setup s = {}) {
    SessionPorts p;
    p.policy = std::move(policy);
    p.checks = s.checksOverride ? s.checksOverride : std::make_shared<StubRaceChecks>(s.checks);
    p.formulas = std::make_shared<BaselineFormulas>(s.formulas);
    p.injuries = s.injuries;
    p.options.trace = s.trace;
    auto created = RaceSession::create(std::move(input), {}, std::move(p));
    for (const auto& issue : created.issues)
        std::cerr << "  create issue " << toString(issue.code) << " at " << issue.field << ": " << issue.message << '\n';
    return std::move(created.session);
}

void runAll(RaceSession& s, std::uint64_t chunk = 100000) {
    while (s.status() == SessionStatus::ready || s.status() == SessionStatus::running) s.advance(chunk);
}

std::vector<RaceEvent> eventsOf(const RaceSession& s, EventType type) {
    std::vector<RaceEvent> out;
    for (const auto& e : s.events())
        if (e.type == type) out.push_back(e);
    return out;
}

const CrewView& crewOf(const RaceView& v, const StableId& id) {
    return *std::find_if(v.crews.begin(), v.crews.end(), [&](const CrewView& c) { return c.crewId == id; });
}

void press() {
    auto s = make(sideBySide(), std::make_shared<Aggressor>("press"));
    s->advance(1);
    const auto aggression = eventsOf(*s, EventType::aggression);
    check(!aggression.empty() && aggression[0].reason == "press" && aggression[0].crewId == "crew.1" &&
          aggression[0].otherCrewId == "crew.2", "press lands on the crew alongside");
    const auto contacts = eventsOf(*s, EventType::contact);
    check(!contacts.empty() && contacts[0].incidentId == aggression[0].incidentId && contacts[0].reason == "side",
          "a landed press is a side contact of the same incident");
    Setup missed;
    missed.checks.aggressionLands = false;
    auto m = make(sideBySide(), std::make_shared<Aggressor>("press"), missed);
    m->advance(1);
    const auto avoided = eventsOf(*m, EventType::aggression);
    check(!avoided.empty() && avoided[0].reason == "press_avoided" && eventsOf(*m, EventType::contact).empty(),
          "an avoided press makes no contact");
}

void strike() {
    auto calm = make(sideBySide(), std::make_shared<Aggressor>("hold_pace"));
    calm->advance(1);
    const double before = crewOf(calm->view(), "crew.2").actors[0].states.fear;
    Setup hard;
    hard.formulas.injuryRiskStrike = 0.6;  // Sprain band.
    auto s = make(sideBySide(), std::make_shared<Aggressor>("strike"), hard);
    s->advance(1);
    const auto after = crewOf(s->view(), "crew.2");
    check(!eventsOf(*s, EventType::aggression).empty() && eventsOf(*s, EventType::aggression)[0].reason == "strike",
          "strike event");
    check(after.actors[0].states.fear > before + 1.0 && after.actors[1].states.fear > before + 1.0,
          "a strike frightens the driver and the horses");
    const auto injuries = eventsOf(*s, EventType::injury_sustained);
    check(injuries.size() == 1 && injuries[0].actorId == after.actors[0].characterId && injuries[0].reason == "sprain",
          "a strike can injure the driver only");
    check(eventsOf(*s, EventType::contact).empty(), "a strike is not a contact");
}

void cut() {
    auto s = make(sideBySide(), std::make_shared<Aggressor>("cut_in"));
    s->advance(1);
    const auto aggression = eventsOf(*s, EventType::aggression);
    const auto started = eventsOf(*s, EventType::lane_change_started);
    const auto failed = eventsOf(*s, EventType::lane_change_failed);
    check(!aggression.empty() && aggression[0].reason == "cut" && aggression[0].lane == std::optional<std::uint32_t>{1},
          "a cut is reported with the target lane");
    const bool intoTarget =
        std::any_of(started.begin(), started.end(), [](const RaceEvent& e) { return e.crewId == "crew.1" && e.lane == 1u; }) ||
        std::any_of(failed.begin(), failed.end(), [](const RaceEvent& e) { return e.crewId == "crew.1" && e.lane == 1u; });
    check(intoTarget, "a cut is a lane change of the attacker into the target's lane");
    // A cut whose lane change goes the other way is not a cut.
    class WrongWay final : public ICrewPolicy {
    public:
        CrewIntent decide(const DecisionContext& c) const override {
            CrewIntent intent;
            intent.targetSpeedMps = c.topSpeedMps * 0.9;
            if (c.crewId == "crew.2" && c.rivalBesideSide) {
                intent.aggression = AggressionIntent{AggressionAct::cut, *c.rivalBesideSide};
                intent.laneChange = LaneChangeRequest{-*c.rivalBesideSide, LaneChangeMode::forced};
            }
            return intent;
        }
    };
    auto w = make(sideBySide(), std::make_shared<WrongWay>());
    w->advance(1);
    check(eventsOf(*w, EventType::aggression).empty(), "a cut away from the target is dropped");
}

// The second crew behind changes into the lane of a crew that becomes debris
// by injury (a horse out) at the end of the tick: one contact, not a second one
// next tick.
void injuryWreckFootprint() {
    class Policy final : public ICrewPolicy {
    public:
        CrewIntent decide(const DecisionContext& c) const override {
            if (c.crewId == "crew.1" && c.rivalBesideSide)
                return intentFromAction(*findAction(*c.catalog, "press", ActorRole::driver), c);
            CrewIntent intent;
            intent.targetSpeedMps = c.topSpeedMps * (c.crewId == "crew.3" ? 1.0 : 0.9);
            if (c.crewId == "crew.3" && c.tick == 0 && !c.changingLane)
                intent.laneChange = LaneChangeRequest{-1, LaneChangeMode::forced};
            return intent;
        }
    };
    auto input = sideBySide(3);
    input.crews[2].startLane = 2;
    input.crews[2].startRow = 1;
    Setup s;
    // The press injures every actor of both crews badly: horses are out too, so
    // the pressed crew stops as debris (without a horse it cannot run on).
    s.formulas.injuryRiskPerSeverityMps = 1.0;
    auto race = make(input, std::make_shared<Policy>(), s);
    race->advance(12);
    bool wreckedByInjury = false;
    for (const auto& e : eventsOf(*race, EventType::crew_wrecked))
        wreckedByInjury = wreckedByInjury || (e.crewId == "crew.2" && e.reason == "injury");
    check(wreckedByInjury, "the press wrecks the pressed crew by injury");
    std::size_t pair = 0;
    for (const auto& e : eventsOf(*race, EventType::contact))
        if (e.crewId == "crew.3" && e.otherCrewId == "crew.2") ++pair;
    check(pair == 1, "the injury wreck's footprint is one contact, not one per tick");
}

// The driver is incapacitated first; a horse then dies: the crew is DNF death.
void deathAfterIncapacitation() {
    class Grim final : public StubRaceChecks {
    public:
        InjuryAnswer injury(const InjuryCheck&) const override { return {StableId{"fracture"}}; }
        FatalOutcomeAnswer fatalOutcome(const FatalOutcomeCheck& c) const override { return {c.role == ActorRole::horse}; }
    };
    SessionPorts p;
    p.policy = std::make_shared<Aggressor>("press");
    p.checks = std::make_shared<Grim>();
    auto s = std::move(RaceSession::create(sideBySide(), {}, p).session);
    runAll(*s);
    const auto outcome = s->outcome();
    check(outcome.has_value(), "grim race completes");
    if (!outcome) return;
    const auto entry = std::find_if(outcome->classification.begin(), outcome->classification.end(),
                                    [](const ClassificationEntry& e) { return e.crewId == "crew.2"; });
    check(entry->status == CrewStatus::incapacitated && entry->dnfReason == DnfReason::death,
          "a death after incapacitation makes the crew DNF death");
}

void componentFailure() {
    Setup brittle;
    brittle.checks.componentFailsAtCondition = 0.999;
    auto s = make(sideBySide(), std::make_shared<Aggressor>("press"), brittle);
    runAll(*s);
    const auto failed = eventsOf(*s, EventType::component_failed);
    check(failed.size() >= 1 && failed[0].reason == "frame", "worn component breaks");
    if (failed.empty()) return;
    const auto outcome = s->outcome();
    check(outcome.has_value(), "race completes after a failure");
    if (!outcome) return;
    const auto entry = std::find_if(outcome->classification.begin(), outcome->classification.end(),
                                    [&](const ClassificationEntry& e) { return e.crewId == failed[0].crewId; });
    check(entry->dnfReason == DnfReason::componentFailure && !entry->place, "component failure is DNF without place");
    const auto eq = std::find_if(outcome->equipment.begin(), outcome->equipment.end(),
                                 [&](const CrewEquipmentFinal& e) { return e.crewId == failed[0].crewId; });
    check(eq->failed == std::optional<ComponentKind>{ComponentKind::frame} && eq->frameCondition < 1.0,
          "outcome reports the broken component and condition");
    const auto wrecks = eventsOf(*s, EventType::crew_wrecked);
    check(!wrecks.empty() && wrecks[0].reason == "component", "a broken crew becomes debris");
}

void injuries() {
    Setup rough;
    rough.formulas.injuryRiskPerSeverityMps = 1.0;  // Any real contact reaches fracture.
    auto s = make(sideBySide(), std::make_shared<Aggressor>("press"), rough);
    runAll(*s);
    const auto injured = eventsOf(*s, EventType::injury_sustained);
    const auto out = eventsOf(*s, EventType::actor_incapacitated);
    check(!injured.empty() && !out.empty(), "a hard contact injures and incapacitates");
    if (injured.empty()) return;
    const auto outcome = s->outcome();
    check(outcome && !outcome->injuries.empty() && outcome->injuries[0].injuryId == injured[0].reason &&
          outcome->injuries[0].incidentId == injured[0].incidentId, "outcome lists injuries with their incident");
    if (outcome) {
        bool incapacitated = false;
        for (const auto& c : outcome->classification)
            if (c.status == CrewStatus::incapacitated) incapacitated = incapacitated || (c.dnfReason == DnfReason::injury && !c.place);
        check(incapacitated, "an incapacitated crew is DNF injury without place");
        bool flagged = false;
        for (const auto& a : outcome->actors) flagged = flagged || a.incapacitated;
        check(flagged && outcome->deaths.empty(), "outcome flags the actor; nobody died");
    }
    // A minor injury slows a horse for the rest of the race.
    InjuryCatalog lame{"lame", 1, {{"lame", 2, 0.0, {ActorRole::horse}, 0.5, 1.0, 5.0, false}}};
    Setup lameSetup;
    lameSetup.injuries = std::make_shared<InjuryCatalog>(lame);
    auto l = make(sideBySide(), std::make_shared<Aggressor>("press"), lameSetup);
    l->advance(3);
    auto base = make(sideBySide(), std::make_shared<Aggressor>("hold_pace"));
    base->advance(3);
    const auto lv = crewOf(l->view(), "crew.2");
    const auto bv = crewOf(base->view(), "crew.2");
    check(lv.actors[1].injuries == std::vector<StableId>{"lame"} && lv.topSpeedMps < 0.6 * bv.topSpeedMps,
          "a horse injury lowers the crew's top speed");
    check(lv.actors[0].injuries.empty(), "a horse-only injury spares the driver");
}

void death() {
    Setup grim;
    grim.formulas.injuryRiskPerSeverityMps = 1.0;
    grim.checks.fatalFromScore = 0.0;
    auto s = make(sideBySide(), std::make_shared<Aggressor>("press"), grim);
    runAll(*s);
    const auto died = eventsOf(*s, EventType::actor_died);
    check(!died.empty(), "an injury chain can end in death");
    if (died.empty()) return;
    const auto outcome = s->outcome();
    check(outcome && !outcome->deaths.empty() && outcome->deaths[0].characterId == died[0].actorId, "outcome lists deaths");
    if (outcome) {
        const auto entry = std::find_if(outcome->classification.begin(), outcome->classification.end(),
                                        [&](const ClassificationEntry& e) { return e.crewId == died[0].crewId; });
        check(entry->dnfReason == DnfReason::death && !entry->place, "death is DNF death");
    }
    // The baseline formula never reaches the stub's default threshold.
    Setup rough;
    rough.formulas.injuryRiskPerSeverityMps = 1.0;
    auto r = make(sideBySide(), std::make_shared<Aggressor>("press"), rough);
    runAll(*r);
    check(eventsOf(*r, EventType::actor_died).empty(), "no death by default");
}

void withdraw() {
    auto s = make(sideBySide(3), std::make_shared<Aggressor>("hold_pace"));
    s->advance(5);
    check(s->submit({0, "crew.2", CommandKind::signal, "withdraw"}).accepted, "withdraw accepted");
    runAll(*s);
    const auto events = eventsOf(*s, EventType::crew_withdrawn);
    check(events.size() == 1 && events[0].crewId == "crew.2" && events[0].tick == 5, "crew_withdrawn at the next tick");
    const auto v = crewOf(s->view(), "crew.2");
    check(v.status == CrewStatus::withdrawn && !v.wreck, "a withdrawn crew leaves no debris");
    const auto outcome = s->outcome();
    check(outcome.has_value(), "race completes");
    if (outcome) {
        const auto entry = std::find_if(outcome->classification.begin(), outcome->classification.end(),
                                        [&](const ClassificationEntry& e) { return e.crewId == "crew.2"; });
        check(entry->dnfReason == DnfReason::withdrawn && !entry->place, "withdrawn without place");
    }
    check(s->commandJournal().size() == 1 && s->commandJournal()[0].value == "withdraw", "withdraw is journalled");
    check(!s->submit({0, "crew.2", CommandKind::signal, "push"}).accepted, "no signals after withdrawal");
}

void catalogues() {
    check(validateInjuryCatalog(starterInjuries()).empty(), "starter injuries valid");
    check(validateCatalog(starterCatalog()).empty(), "starter catalogue with aggression valid");
    InjuryCatalog bad = starterInjuries();
    bad.injuries[0].severity = 9;
    bad.injuries[1].roles.clear();
    bad.injuries[2].speedFactor = 0.0;
    bad.injuries[3].injuryId = bad.injuries[4].injuryId;
    const auto issues = validateInjuryCatalog(bad);
    check(issues.size() >= 4 && std::all_of(issues.begin(), issues.end(),
                                            [](const ValidationIssue& i) { return i.code == IssueCode::invalidInjury; }),
          "injury catalogue errors are invalid_injury");
    Setup badSetup;
    badSetup.injuries = std::make_shared<InjuryCatalog>(bad);
    SessionPorts p;
    p.policy = std::make_shared<Aggressor>("hold_pace");
    p.injuries = badSetup.injuries;
    check(!RaceSession::create(sideBySide(), {}, p).session, "an invalid injury catalogue stops create");
}

void determinism() {
    // An aggressive catalogue over seeds: chunking and trace do not change the race.
    auto wild = std::make_shared<ActionCatalog>(starterCatalog());
    for (auto& a : wild->actions)
        if (a.actionId == "cut_in" || a.actionId == "press" || a.actionId == "strike") a.base = 3.0;
    std::size_t aggressive = 0, harmed = 0;
    for (std::uint64_t seed = 1; seed <= 8; ++seed) {
        auto input = fixtures::decisionsDemoInput(Category::two, 8);
        input.seed = seed;
        Setup rough;
        rough.formulas.injuryRiskPerSeverityMps = 0.08;
        auto build = [&](bool trace) {
            SessionPorts p;
            p.policy = std::make_shared<policies::UtilityPolicy>();
            p.catalog = wild;
            p.formulas = std::make_shared<BaselineFormulas>(rough.formulas);
            p.options.trace = trace;
            return std::move(RaceSession::create(input, {}, p).session);
        };
        auto a = build(false);
        auto b = build(true);
        runAll(*a);
        runAll(*b, 3);
        check(a->digest() == b->digest(), "aggressive race independent of chunking and trace");
        check(a->status() == SessionStatus::completed || a->status() == SessionStatus::faulted, "aggressive race ends");
        aggressive += eventsOf(*a, EventType::aggression).size();
        // A player crew that presses whenever it can, an owner withdrawal, and
        // a journal replay one tick at a time.
        auto mixed = input;
        mixed.crews[0].controlMode = ControlMode::player_driver;
        auto play = [&](RaceSession& r, const std::vector<PlayerCommand>* journal) {
            std::size_t next = 0;
            for (int guard = 0; guard < 200000; ++guard) {
                if (r.status() == SessionStatus::waiting_for_input) {
                    if (journal) {
                        while (next < journal->size() && (*journal)[next].tick == r.currentTick()) r.submit((*journal)[next++]);
                    } else {
                        for (const auto& pd : r.pendingDecisions()) {
                            const bool press = std::any_of(pd.options.begin(), pd.options.end(), [](const ActionEvaluation& o) {
                                return o.actionId == "press" && o.available; });
                            r.submit({0, pd.crewId, CommandKind::action, press ? "press" : "accelerate"});
                        }
                    }
                    continue;
                }
                if (r.status() != SessionStatus::ready && r.status() != SessionStatus::running) return;
                if (journal) {
                    while (next < journal->size() && (*journal)[next].tick == r.currentTick() &&
                           (*journal)[next].kind == CommandKind::signal) r.submit((*journal)[next++]);
                } else if (r.currentTick() == 40) {
                    r.submit({0, input.crews[3].crewId, CommandKind::signal, "withdraw"});
                }
                r.advance(1);
            }
        };
        SessionPorts mp;
        mp.policy = std::make_shared<policies::UtilityPolicy>();
        mp.catalog = wild;
        mp.formulas = std::make_shared<BaselineFormulas>(rough.formulas);
        auto m1 = std::move(RaceSession::create(mixed, {}, mp).session);
        play(*m1, nullptr);
        auto m2 = std::move(RaceSession::create(mixed, {}, mp).session);
        const auto journal = m1->commandJournal();
        play(*m2, &journal);
        check(m1->digest() == m2->digest() && m2->commandJournal().size() == journal.size(),
              "a pressing player crew and a withdrawal replay exactly");
        harmed += eventsOf(*a, EventType::injury_sustained).size();
        for (const auto& c : a->view().crews)
            for (const auto& act : c.actors)
                check(act.states.pain >= 0.0 && act.states.pain <= 100.0, "pain stays 0..100");
    }
    check(aggressive > 0 && harmed > 0, "aggression and injuries happen in the sweep");
}

// Owner 2026-12-22: a dodge costs speed (DodgeSpeed formula); the driver
// spends Stamina on the reins and manoeuvres, and a spent driver is a serious
// penalty to the whole crew (ExhaustionPenalty formula).
void dodgeAndDriverStamina() {
    class LatePress final : public ICrewPolicy {
    public:
        CrewIntent decide(const DecisionContext& c) const override {
            if (c.crewId == "crew.1" && c.tick >= 30 && c.rivalBesideSide)
                return intentFromAction(*findAction(*c.catalog, "press", ActorRole::driver), c);
            CrewIntent intent;
            intent.targetSpeedMps = c.topSpeedMps * 0.9;
            return intent;
        }
    };
    auto input = sideBySide(3);
    input.crews[2].startLane = 2;
    input.crews[2].startRow = 0;
    Setup s;
    s.checks.controlLossFromSeverityMps = 1.0;
    s.checks.wreckFromSeverityMps = 1e9;
    s.checks.slideContact = false;  // Everyone alongside gets out of the way.
    auto race = make(input, std::make_shared<LatePress>(), s);
    race->advance(30);
    race->submit({0, "crew.1", CommandKind::signal, "hold"});  // Makes the next decision due.
    double before = 0.0, after = 0.0;
    bool dodged = false;
    for (int t = 0; t < 20 && !dodged; ++t) {
        before = crewOf(race->view(), "crew.3").speedMps;
        race->advance(1);
        for (const auto& e : eventsOf(*race, EventType::dodged)) dodged = dodged || e.crewId == "crew.3";
        after = crewOf(race->view(), "crew.3").speedMps;
    }
    check(dodged, "the crew alongside dodges a slide");
    check(after < before, "a dodge costs speed");

    // A driver with almost no Stamina: spent within a few ticks, then the
    // crew is slower and handles worse than its twin.
    auto tired = sideBySide();
    for (auto& c : tired.characters)
        if (c.characterId == tired.crews[0].driverId) c.currentStamina = 0.05;
    auto a = make(tired, std::make_shared<Aggressor>("hold_pace"));
    auto b = make(sideBySide(), std::make_shared<Aggressor>("hold_pace"));
    a->advance(20);
    b->advance(20);
    const auto ta = crewOf(a->view(), "crew.1");
    const auto tb = crewOf(b->view(), "crew.1");
    bool stays = ta.actors[0].stamina == 0.0 && ta.driverExhausted;
    for (int i = 0; i < 10 && a->status() == SessionStatus::running; ++i) {  // Slow ticks, a stop: nothing restores it.
        a->advance(20);
        const auto later = crewOf(a->view(), "crew.1");
        stays = stays && later.actors[0].stamina == 0.0 && later.driverExhausted;
    }
    check(stays, "the driver's Stamina runs out and does not recover");
    check(ta.topSpeedMps < 0.8 * tb.topSpeedMps && ta.handling < 0.8 * tb.handling &&
          ta.accelerationMps2 < 0.8 * tb.accelerationMps2, "a spent driver is a serious penalty to the crew");
    check(tb.actors[0].stamina < 100.0 && !tb.driverExhausted, "the reins cost the driver Stamina");
    // Manoeuvres cost more: a pressing driver spends more than a calm one.
    auto p = make(sideBySide(), std::make_shared<Aggressor>("press"));
    auto q = make(sideBySide(), std::make_shared<Aggressor>("hold_pace"));
    p->advance(3);
    q->advance(3);
    check(crewOf(p->view(), "crew.1").actors[0].stamina < crewOf(q->view(), "crew.1").actors[0].stamina,
          "a manoeuvre costs the driver Stamina");
}

} // namespace

// Owner, 2026-12-22: horses may decide on their own between the driver's
// decisions (HorseInitiative check); never in a tick the driver decided.
void horseInitiative() {
    Setup eager;
    eager.checks.horseInitiativeFear = 0.0;  // Every horse may decide, once a second.
    eager.checks.horseInitiativeGapUs = 1'000'000;
    auto s = make(sideBySide(2, 1200.0), std::make_shared<policies::UtilityPolicy>(), eager);
    runAll(*s, 1);
    const auto own = eventsOf(*s, EventType::horse_initiative);
    check(!own.empty(), "horses decide on their own between the driver's decisions");
    bool apart = true;
    for (const auto& e : own)
        for (const auto& d : eventsOf(*s, EventType::decision_taken))
            if (d.crewId == e.crewId && d.tick == e.tick) apart = false;
    check(apart, "a horse's own decision never falls in a tick its driver decided");
    std::map<StableId, std::int64_t> last;
    bool gaps = true;
    for (const auto& e : own) {
        if (const auto it = last.find(e.actorId); it != last.end() && e.timeUs - it->second < 1'000'000) gaps = false;
        last[e.actorId] = e.timeUs;
    }
    check(gaps, "the stub keeps its gap between one horse's own decisions");
    // A driver who never asks for a lane change: eager horses never start one.
    class Straight final : public ICrewPolicy {
    public:
        CrewIntent decide(const DecisionContext& c) const override {
            CrewIntent intent;
            intent.targetSpeedMps = c.topSpeedMps * 0.9;
            return intent;
        }
    };
    auto straight = make(sideBySide(2, 1200.0), std::make_shared<Straight>(), eager);
    runAll(*straight, 1);
    check(!eventsOf(*straight, EventType::horse_initiative).empty() &&
              eventsOf(*straight, EventType::lane_change_started).empty(),
          "horses never start a lane change on their own");
    auto chunked = make(sideBySide(2, 1200.0), std::make_shared<policies::UtilityPolicy>(), eager);
    runAll(*chunked, 1000);
    check(chunked->digest() == s->digest(), "horse initiative replays the same in any chunking");
    auto calm = make(sideBySide(2, 1200.0), std::make_shared<policies::UtilityPolicy>());
    runAll(*calm);
    check(eventsOf(*calm, EventType::horse_initiative).empty(), "calm horses leave the decisions to the driver");
}

// Owner, 2026-12-22: without the driver the horses run on for a while, then
// leave the track; no debris, no place.
void riderless() {
    Setup hard;
    hard.formulas.injuryRiskStrike = 0.95;  // Concussion: the driver is out.
    auto s = make(sideBySide(2, 2000.0), std::make_shared<Aggressor>("strike"), hard);
    std::uint64_t outAt = 0;
    for (int i = 0; i < 2000 && outAt == 0; ++i) {
        s->advance(1);
        if (!eventsOf(*s, EventType::crew_riderless).empty()) outAt = s->currentTick();
    }
    check(outAt > 0, "a driver knocked out leaves the horses riderless");
    const auto right = crewOf(s->view(), "crew.2");
    check(right.riderless && right.status == CrewStatus::racing && right.speedMps > 0.0, "riderless horses keep running");
    s->advance(30);
    const auto later = crewOf(s->view(), "crew.2");
    check(later.status == CrewStatus::racing && later.speedMps > right.speedMps &&
              later.speedMps <= 0.75 * later.topSpeedMps + 1e-9,
          "they run on toward the RiderlessRun pace, never above it");
    runAll(*s);
    const auto left = eventsOf(*s, EventType::crew_left_track);
    check(left.size() == 1 && left[0].crewId == "crew.2" && left[0].reason == "riderless", "then they leave the track");
    bool debris = false;
    for (const auto& e : eventsOf(*s, EventType::crew_wrecked)) debris = debris || e.crewId == "crew.2";
    check(!debris, "a riderless crew leaves no debris");
    const auto outcome = s->outcome();
    const auto entry = std::find_if(outcome->classification.begin(), outcome->classification.end(),
                                    [](const ClassificationEntry& c) { return c.crewId == "crew.2"; });
    check(entry->status == CrewStatus::incapacitated && entry->dnfReason == DnfReason::injury && !entry->place,
          "a riderless crew is DNF injury without place");
    // With a long run they reach the line: they do not finish, they leave there.
    hard.formulas.riderlessSeconds = 1e6;
    auto far = make(sideBySide(2, 400.0), std::make_shared<Aggressor>("strike"), hard);
    runAll(*far);
    const auto atLine = eventsOf(*far, EventType::crew_left_track);
    bool crossed = false;
    for (const auto& e : eventsOf(*far, EventType::finish_crossed)) crossed = crossed || e.crewId == "crew.2";
    check(atLine.size() == 1 && !crossed, "riderless horses do not finish, they leave at the line");
    // The driver dies: the owner then withdraws the horses; the crew stays DNF death.
    Setup grim = hard;
    grim.checks.fatalFromScore = 0.0;
    grim.formulas.riderlessSeconds = 1e6;
    auto withdrawn = make(sideBySide(2, 2000.0), std::make_shared<Aggressor>("strike"), grim);
    for (int i = 0; i < 2000 && eventsOf(*withdrawn, EventType::crew_riderless).empty(); ++i) withdrawn->advance(1);
    const double reinsBefore = crewOf(withdrawn->view(), "crew.2").actors[0].stamina;
    withdrawn->advance(40);
    check(crewOf(withdrawn->view(), "crew.2").actors[0].stamina == reinsBefore, "nobody holds the reins of a riderless crew");
    withdrawn->submit({0, "crew.2", CommandKind::signal, "withdraw"});
    runAll(*withdrawn);
    const auto wo = withdrawn->outcome();
    const auto we = std::find_if(wo->classification.begin(), wo->classification.end(),
                                 [](const ClassificationEntry& c) { return c.crewId == "crew.2"; });
    check(we->status == CrewStatus::withdrawn && we->dnfReason == DnfReason::death,
          "withdrawn riderless horses keep the driver's death as the DNF reason");
    // The same horses run into a narrowing and wreck: still DNF death.
    auto narrow = sideBySide(2, 2000.0);
    narrow.track.sections = {{"wide", SectionKind::straight, 200.0, 3, 0.0, 0.0}, {"narrow", SectionKind::straight, 1800.0, 1, 0.0, 0.0}};
    Setup grimNarrow = grim;
    grimNarrow.formulas.injuryRiskWreck = 0.0;
    grimNarrow.formulas.injuryRiskPerSpeedMps = 0.0;
    auto narrowed = make(narrow, std::make_shared<Aggressor>("strike"), grimNarrow);
    runAll(*narrowed);
    const auto no = narrowed->outcome();
    if (no) {
        const auto ne = std::find_if(no->classification.begin(), no->classification.end(),
                                     [](const ClassificationEntry& c) { return c.crewId == "crew.2"; });
        bool wrecked = false;
        for (const auto& e : eventsOf(*narrowed, EventType::crew_wrecked)) wrecked = wrecked || e.crewId == "crew.2";
        check(!eventsOf(*narrowed, EventType::crew_riderless).empty() && wrecked && ne->dnfReason == DnfReason::death,
              "a riderless crew wrecked later keeps the driver's death as the DNF reason");
    } else {
        check(false, "the narrowing race completes");
    }
    // A player crew without its driver never waits for an answer.
    auto input = sideBySide(2, 2000.0);
    input.crews[1].controlMode = ControlMode::player_driver;
    auto player = make(input, std::make_shared<Aggressor>("strike"), hard);
    bool waitedWhileRiderless = false;
    for (int guard = 0; guard < 100000; ++guard) {
        if (player->status() == SessionStatus::waiting_for_input) {
            waitedWhileRiderless = waitedWhileRiderless || crewOf(player->view(), "crew.2").riderless;
            for (const auto& pd : player->pendingDecisions()) player->submit({0, pd.crewId, CommandKind::action, "hold_pace"});
            continue;
        }
        if (player->status() != SessionStatus::ready && player->status() != SessionStatus::running) break;
        player->advance(1);
    }
    check(!eventsOf(*player, EventType::crew_riderless).empty() && !waitedWhileRiderless,
          "a riderless player crew is not asked for decisions");
}

// Owner, 2026-12-22: debris on every lane ends the race "not finished because
// of a crash" (RaceStoppage check) instead of a fault on the tick guard.
void raceStoppedByCrash() {
    auto input = sideBySide(3, 2000.0);
    input.track.laneCount = 2;
    input.track.sections[0].laneCount = 2;
    Setup s;
    s.formulas.injuryRiskPerSeverityMps = 1.0;  // The press puts everyone of both crews out: two wrecks.
    auto race = make(input, std::make_shared<Aggressor>("press"), s);
    runAll(*race, 1);
    std::size_t wrecks = 0;
    for (const auto& e : eventsOf(*race, EventType::crew_wrecked)) wrecks += e.crewId != "crew.3";
    check(wrecks == 2, "both crews in front are debris across both lanes");
    check(race->status() == SessionStatus::completed, "the race completes instead of faulting");
    const auto stopped = eventsOf(*race, EventType::race_stopped);
    check(stopped.size() == 1 && stopped[0].reason == "crash", "race_stopped: crash");
    const auto outcome = race->outcome();
    if (!outcome) return;
    check(outcome->result == RaceResult::stoppedByCrash, "the outcome says the race was stopped by a crash");
    const auto third = std::find_if(outcome->classification.begin(), outcome->classification.end(),
                                    [](const ClassificationEntry& c) { return c.crewId == "crew.3"; });
    check(third->status == CrewStatus::dnf && third->dnfReason == DnfReason::raceStopped && !third->place,
          "the crew held behind the debris is DNF race_stopped");
    // The stop comes exactly when the stub's 5 s of standing still have run:
    // the session asks every tick from the moment everyone came to rest, the
    // still time grows by one tick each time, and the last ask is the stop.
    auto spy = std::make_shared<StoppageSpy>(s.checks);
    Setup spied = s;
    spied.checksOverride = spy;
    auto watched = make(input, std::make_shared<Aggressor>("press"), spied);
    runAll(*watched, 1);
    check(watched->digest() == race->digest(), "the spy does not change the race");
    const auto& asked = spy->asked;
    bool steady = !asked.empty() && asked.front().stillUs == 0;
    for (std::size_t i = 1; i < asked.size(); ++i)
        steady = steady && asked[i].tick == asked[i - 1].tick + 1 &&
                 asked[i].stillUs - asked[i - 1].stillUs == asked[i].timeUs - asked[i - 1].timeUs;
    check(steady, "still time counts from the first tick everyone stood and grows every tick");
    check(!asked.empty() && asked.back().stillUs >= 5'000'000 &&
              (asked.size() < 2 || asked[asked.size() - 2].stillUs < 5'000'000) &&
              asked.back().timeUs == stopped[0].timeUs,
          "the race stops on the first ask with 5 s of standing still");
    // Chunk size does not change where the race stops.
    auto chunked = make(input, std::make_shared<Aggressor>("press"), s);
    runAll(*chunked, 7);
    check(chunked->digest() == race->digest() && chunked->outcome() && chunked->outcome()->result == RaceResult::stoppedByCrash,
          "advancing in chunks of 7 stops the race at the same point");
    // A calm race with the same crews ends as finished.
    auto calm = make(input, std::make_shared<Aggressor>("hold_pace"));
    runAll(*calm);
    check(calm->outcome() && calm->outcome()->result == RaceResult::finished, "a race everyone finishes is finished");
}

// Owner, 2026-12-22: a race in which every crew crashed or went out and
// nobody finished ends "stopped by a crash" too.
void everyoneOut() {
    auto input = sideBySide(2, 2000.0);
    input.track.laneCount = 2;
    input.track.sections[0].laneCount = 2;
    Setup s;
    s.formulas.injuryRiskPerSeverityMps = 1.0;  // The press puts both crews out.
    auto race = make(input, std::make_shared<Aggressor>("press"), s);
    runAll(*race);
    const auto outcome = race->outcome();
    check(race->status() == SessionStatus::completed && outcome, "the race completes");
    if (!outcome) return;
    const bool nobodyFinished = std::none_of(outcome->classification.begin(), outcome->classification.end(),
                                             [](const ClassificationEntry& c) { return c.place.has_value(); });
    check(nobodyFinished, "nobody finished");
    check(outcome->result == RaceResult::stoppedByCrash, "everyone out: the race is stopped by a crash");
    const auto stopped = eventsOf(*race, EventType::race_stopped);
    check(stopped.size() == 1 && stopped[0].reason == "all_out", "race_stopped: all_out");
    const auto events = race->events();
    check(!events.empty() && events.back().type == EventType::completed &&
              events.size() >= 2 && events[events.size() - 2].type == EventType::race_stopped,
          "race_stopped comes right before completed");
    // Every crew withdrawn by its owner also counts as everyone out.
    auto gone = make(sideBySide(2), std::make_shared<Aggressor>("hold_pace"));
    check(gone->submit({0, "crew.1", CommandKind::signal, "withdraw"}).accepted &&
              gone->submit({0, "crew.2", CommandKind::signal, "withdraw"}).accepted,
          "both withdrawals accepted");
    runAll(*gone);
    check(gone->outcome() && gone->outcome()->result == RaceResult::stoppedByCrash,
          "every crew withdrawn: stopped, nobody finished");
    // One crew finishes and the others go out: the race is finished.
    auto one = make(sideBySide(3), std::make_shared<Aggressor>("hold_pace"));
    one->advance(5);
    check(one->submit({0, "crew.1", CommandKind::signal, "withdraw"}).accepted &&
              one->submit({0, "crew.2", CommandKind::signal, "withdraw"}).accepted,
          "two withdrawals accepted");
    runAll(*one);
    check(one->outcome() && one->outcome()->result == RaceResult::finished &&
              eventsOf(*one, EventType::race_stopped).empty(),
          "one finisher: finished, no race_stopped");
}

int main() {
    press();
    strike();
    cut();
    injuryWreckFootprint();
    deathAfterIncapacitation();
    componentFailure();
    injuries();
    death();
    withdraw();
    catalogues();
    dodgeAndDriverStamina();
    determinism();
    horseInitiative();
    riderless();
    raceStoppedByCrash();
    everyoneOut();
    std::cout << checkCount << " checks; " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}

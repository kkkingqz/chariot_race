// P4 tests (ADR-0013): action catalogue and utility, reference policies, horse
// reactions, race states, player commands with waiting_for_input, signals,
// command journal and decision trace.

#include "chariot/race/actions.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race_policies/scripted.hpp"
#include "chariot/race_policies/utility.hpp"
#include "lanes_input.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>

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

std::shared_ptr<const ICrewPolicy> utility() { return std::make_shared<policies::UtilityPolicy>(); }

SessionPorts ports(std::shared_ptr<const ICrewPolicy> policy, bool trace = false,
                   std::shared_ptr<const ActionCatalog> catalog = nullptr) {
    SessionPorts p;
    p.policy = std::move(policy);
    p.catalog = std::move(catalog);
    p.options.trace = trace;
    return p;
}

std::unique_ptr<RaceSession> make(RaceInput input, SessionPorts p) {
    auto created = RaceSession::create(std::move(input), {}, std::move(p));
    for (const auto& issue : created.issues)
        std::cerr << "  create issue " << toString(issue.code) << " at " << issue.field << ": " << issue.message << '\n';
    return std::move(created.session);
}

RaceInput allPlayers(RaceInput input) {
    for (auto& crew : input.crews) crew.controlMode = ControlMode::player_driver;
    return input;
}

std::size_t countEvents(const RaceSession& s, EventType type) {
    const auto events = s.events();
    return static_cast<std::size_t>(std::count_if(events.begin(), events.end(), [&](const RaceEvent& e) { return e.type == type; }));
}

void catalogueAndUtility() {
    check(validateCatalog(starterCatalog()).empty(), "starter catalogue is valid");
    ActionDefinition a{"probe", ActorRole::driver, 0.5, {Requirement::rivalAheadClose},
                       {{FactorSource::situation, "blocked", 2, true}, {FactorSource::situation, "last_lap", 2, false},
                        {FactorSource::attribute, "will", -1, false}},
                       {{"trait.bold", 0.75}}, {{EffectKind::paceShare, 1.0}}};
    std::vector<StableId> traits{"trait.bold"};
    std::map<StableId, std::uint32_t, std::less<>> skills;
    DecisionSituation s;
    s.skills = &skills;
    s.traits = &traits;
    s.attributes.will = 6;
    s.situation = {{"blocked", 1.0}, {"last_lap", 1.0}};
    auto off = evaluateAction(a, s);
    check(!off.available && off.failed == Requirement::rivalAheadClose, "unavailable action names its requirement");
    s.holds[static_cast<std::size_t>(Requirement::rivalAheadClose)] = true;
    auto on = evaluateAction(a, s);
    // 0.5 + M(2)*1 = 3 + 2*1 - 1*1 + 0.75.
    check(on.available && std::abs(on.utility - (0.5 + 3.0 + 2.0 - 1.0 + 0.75)) < 1e-12, "utility follows the GDD outline");
    check(on.contributions.size() == 4, "every factor and trait is in the trace");

    std::vector<ActionEvaluation> evals(3);
    evals[0] = {"a", true, std::nullopt, 1.0, 0.0, {}};
    evals[1] = {"b", false, Requirement::hazardAhead, 9.0, 0.0, {}};
    evals[2] = {"c", true, std::nullopt, 2.0, 0.0, {}};
    const auto pick = softmaxChoose(evals, 1.0, 0.999);
    check(std::abs(evals[0].probability + evals[2].probability - 1.0) < 1e-12 && evals[1].probability == 0.0,
          "softmax over available actions only");
    check(pick == 2, "last band picks the last available action");
    check(softmaxChoose(evals, 0.0, 0.0) == 2, "temperature 0 picks the best");

    ActionCatalog bad = starterCatalog();
    bad.actions[0].factors[0].weight = 5;
    bad.actions[1].actionId = bad.actions[0].actionId;
    bad.actions[2].factors[0].key = "nonsense";
    bad.actions[3].effects.push_back({EffectKind::horsePanic, 1.0});
    bad.actions[4].effects[0].value = 1.2;  // overtake pace share is fine up to 1.5 ...
    bad.actions[3].effects[1].value = 1.2;  // ... control focus is not
    const auto issues = validateCatalog(bad);
    check(issues.size() >= 4 && std::all_of(issues.begin(), issues.end(),
                                            [](const ValidationIssue& i) { return i.code == IssueCode::invalidCatalog; }),
          "catalogue errors are invalid_catalog");
    ActionCatalog noFree = starterCatalog();
    noFree.actions.erase(std::remove_if(noFree.actions.begin(), noFree.actions.end(), [](const ActionDefinition& a) {
        return a.actor == ActorRole::driver && a.requirements.empty(); }), noFree.actions.end());
    check(!validateCatalog(noFree).empty(), "a catalogue needs a driver action without requirements");
    auto created = RaceSession::create(fixtures::decisionsDemoInput(), {}, ports(utility(), false, std::make_shared<ActionCatalog>(bad)));
    check(!created.session && !created.issues.empty(), "an invalid catalogue stops create");
}

std::uint64_t runAll(RaceSession& s, std::uint64_t chunk = 100000) {
    while (s.status() == SessionStatus::ready || s.status() == SessionStatus::running) s.advance(chunk);
    return s.digest();
}

void utilityRace() {
    auto a = make(fixtures::decisionsDemoInput(), ports(utility()));
    check(a != nullptr, "utility session created");
    if (!a) return;
    runAll(*a);
    check(a->status() == SessionStatus::completed, "utility race completes");
    check(countEvents(*a, EventType::decision_taken) > 0, "decisions are events");
    auto b = make(fixtures::decisionsDemoInput(), ports(utility()));
    runAll(*b, 7);
    check(a->digest() == b->digest(), "utility race is independent of advance chunking");
    auto traced = make(fixtures::decisionsDemoInput(), ports(utility(), true));
    runAll(*traced);
    check(traced->digest() == a->digest(), "trace on does not change the digest");
    check(!traced->traces().empty() && a->traces().empty(), "trace kept only when asked");
    bool sums = true, horse = false;
    for (const auto& t : traced->traces()) {
        double total = 0.0;
        for (const auto& alt : t.alternatives) total += alt.probability;
        if (std::abs(total - 1.0) > 1e-9) sums = false;
        horse = horse || t.actor == ActorRole::horse;
    }
    check(sums, "traced probabilities sum to 1");
    check(horse, "horse decisions are traced");
    // Race states moved and stay in range.
    bool moved = false, range = true;
    const auto start = make(fixtures::decisionsDemoInput(), ports(utility()))->view();
    const auto end = a->view();
    for (std::size_t c = 0; c < end.crews.size(); ++c)
        for (std::size_t k = 0; k < end.crews[c].actors.size(); ++k) {
            const auto& s0 = start.crews[c].actors[k].states;
            const auto& s1 = end.crews[c].actors[k].states;
            for (const double v : {s1.fear, s1.willToWin, s1.excitement, s1.pain}) range = range && v >= 0.0 && v <= 100.0;
            moved = moved || std::abs(s0.willToWin - s1.willToWin) > 1e-6 || std::abs(s0.excitement - s1.excitement) > 1e-6;
        }
    check(moved, "race states change during a race");
    check(range, "race states stay 0..100");
    // The decisions depend on the seed.
    auto other = fixtures::decisionsDemoInput();
    other.seed += 1;
    auto c = make(other, ports(utility()));
    runAll(*c);
    check(c->digest() != a->digest(), "another seed gives another race");
}

void policySwap() {
    auto greedy = make(fixtures::decisionsDemoInput(), ports(std::make_shared<policies::GreedyPolicy>()));
    runAll(*greedy);
    check(greedy->status() == SessionStatus::completed, "greedy policy through the same port");
    auto scripted = make(fixtures::decisionsDemoInput(), ports(std::make_shared<policies::ScriptedPolicy>(policies::ScriptedPlan{})));
    runAll(*scripted);
    check(scripted->status() == SessionStatus::completed && countEvents(*scripted, EventType::decision_taken) == 0,
          "scripted policy keeps working, no catalogue decisions");
    auto utilityRun = make(fixtures::decisionsDemoInput(), ports(utility()));
    runAll(*utilityRun);
    check(greedy->digest() != utilityRun->digest(), "policies differ in behaviour");
}

// Feeds a session from a map (tick, crew) -> action; returns false on a rejection.
bool feed(RaceSession& s, const std::map<std::pair<std::uint64_t, StableId>, StableId>& answers,
          std::uint64_t chunk = 100000) {
    for (int guard = 0; guard < 1000000; ++guard) {
        if (s.status() == SessionStatus::waiting_for_input) {
            for (const auto& p : s.pendingDecisions()) {
                const auto it = answers.find({p.tick, p.crewId});
                if (it == answers.end()) return false;
                if (!s.submit({0, p.crewId, CommandKind::action, it->second}).accepted) return false;
            }
            continue;
        }
        if (s.status() != SessionStatus::ready && s.status() != SessionStatus::running) return true;
        s.advance(chunk);
    }
    return false;
}

void commandParity() {
    auto ai = make(fixtures::decisionsDemoInput(), ports(utility(), true));
    runAll(*ai);
    std::map<std::pair<std::uint64_t, StableId>, StableId> chosen;
    std::size_t driverDecisions = 0;
    for (const auto& t : ai->traces())
        if (t.actor == ActorRole::driver) {
            chosen[{t.tick, t.crewId}] = t.chosen;
            ++driverDecisions;
        }
    auto player = make(allPlayers(fixtures::decisionsDemoInput()), ports(utility()));
    const auto view0 = player->view();
    check(std::all_of(view0.crews.begin(), view0.crews.end(), [](const CrewView& c) { return c.player; }), "player crews in the view");
    player->advance(1);
    check(player->status() == SessionStatus::waiting_for_input && !player->pendingDecisions().empty(),
          "a player crew's decision waits for input");
    check(player->currentTick() == 0, "waiting in the middle of tick 0");
    const auto again = player->advance(5);
    check(again.ticksAdvanced == 0 && player->status() == SessionStatus::waiting_for_input, "advance does not pass a pending decision");
    check(feed(*player, chosen), "every pending decision answered with the AI's choice");
    check(player->status() == SessionStatus::completed, "player race completes");
    check(player->digest() == ai->digest(), "autorace parity: fed commands give the same race");
    check(player->commandJournal().size() == driverDecisions, "journal holds one command per decision");
    // Chunking with pauses: one tick at a time.
    auto stepped = make(allPlayers(fixtures::decisionsDemoInput()), ports(utility()));
    check(feed(*stepped, chosen, 1) && stepped->digest() == ai->digest(), "parity with one-tick steps");
}

void rejections() {
    auto clean = make(allPlayers(fixtures::decisionsDemoInput()), ports(utility(), true));
    auto s = make(allPlayers(fixtures::decisionsDemoInput()), ports(utility(), true));
    const auto early = s->submit({0, "crew.1", CommandKind::action, "hold_pace"});
    check(!early.accepted && early.rejection == CommandRejection::notWaiting, "action before any wait is rejected");
    s->advance(10);
    clean->advance(10);
    const auto& pending = s->pendingDecisions();
    check(!pending.empty(), "decision pending");
    if (pending.empty()) return;
    const auto crew = pending.front().crewId;
    auto expect = [&](PlayerCommand c, CommandRejection why, const char* name) {
        const auto r = s->submit(std::move(c));
        check(!r.accepted && r.rejection == why && !r.message.empty(), name);
    };
    expect({0, crew, CommandKind::action, "fly"}, CommandRejection::unknownAction, "unknown action rejected");
    expect({0, crew, CommandKind::action, "obey"}, CommandRejection::horseAction, "horse action rejected");
    expect({0, "crew.none", CommandKind::action, "hold_pace"}, CommandRejection::unknownCrew, "unknown crew rejected");
    expect({0, crew, CommandKind::signal, "fly"}, CommandRejection::unknownSignal, "unknown signal rejected");
    for (const auto& o : pending.front().options)
        if (!o.available) {
            expect({0, crew, CommandKind::action, o.actionId}, CommandRejection::actionUnavailable, "unavailable action rejected");
            break;
        }
    check(s->commandJournal().empty(), "rejected commands are not journalled");
    // The same answers afterwards: rejections had no effect.
    std::map<std::pair<std::uint64_t, StableId>, StableId> answers;
    for (const auto& p : clean->pendingDecisions()) answers[{p.tick, p.crewId}] = "hold_pace";
    for (const auto& p : s->pendingDecisions()) {
        const auto r = s->submit({0, p.crewId, CommandKind::action, "hold_pace"});
        check(r.accepted, "valid answer accepted");
    }
    const auto twice = s->submit({0, crew, CommandKind::action, "hold_pace"});
    check(!twice.accepted && twice.rejection == CommandRejection::alreadyAnswered, "a second answer is already_answered");
    for (const auto& p : clean->pendingDecisions()) clean->submit({0, p.crewId, CommandKind::action, "hold_pace"});
    // Run both to the end with hold_pace everywhere.
    auto holdAll = [](RaceSession& r) {
        for (int guard = 0; guard < 1000000 && r.status() != SessionStatus::completed && r.status() != SessionStatus::faulted; ++guard) {
            if (r.status() == SessionStatus::waiting_for_input) {
                for (const auto& p : r.pendingDecisions()) {
                    const bool ok = r.submit({0, p.crewId, CommandKind::action, "hold_pace"}).accepted;
                    if (!ok) return;
                }
            } else {
                r.advance(1000);
            }
        }
    };
    holdAll(*s);
    holdAll(*clean);
    check(s->digest() == clean->digest(), "rejected commands change nothing");
    const auto over = s->submit({0, crew, CommandKind::signal, "push"});
    check(!over.accepted && over.rejection == CommandRejection::sessionOver, "commands after the race are rejected");
    bool byCommand = true;
    for (const auto& t : s->traces())
        if (t.actor == ActorRole::driver) byCommand = byCommand && t.byCommand;
    check(byCommand, "trace marks player decisions");
}

// Replays a journal tick by tick; false if any command is rejected or left over.
bool replay(RaceSession& s, const std::vector<PlayerCommand>& journal) {
    std::size_t next = 0;
    for (int guard = 0; guard < 1000000; ++guard) {
        if (s.status() == SessionStatus::waiting_for_input) {
            bool any = false;
            while (next < journal.size() && journal[next].tick == s.currentTick()) {
                if (!s.submit(journal[next++]).accepted) return false;
                any = true;
            }
            if (!any) return false;
            continue;
        }
        if (s.status() != SessionStatus::ready && s.status() != SessionStatus::running) return next == journal.size();
        while (next < journal.size() && journal[next].tick == s.currentTick() && journal[next].kind == CommandKind::signal)
            if (!s.submit(journal[next++]).accepted) return false;
        s.advance(1);
    }
    return false;
}

void signalToFinishingCrew() {
    // A signal sent during a pause to a crew that finishes in that same tick
    // never takes effect: it is not journalled, and the journal replays.
    auto input = fixtures::decisionsDemoInput();
    input.crews[5].controlMode = ControlMode::player_driver;
    const StableId player = input.crews[5].crewId;
    auto answer = [](RaceSession& s) {
        for (const auto& p : s.pendingDecisions()) s.submit({0, p.crewId, CommandKind::action, "hold_pace"});
    };
    std::uint64_t finishTick = 0;
    StableId finisher;
    {
        auto s = make(input, ports(utility()));
        for (int guard = 0; guard < 100000 && finisher.empty() && s->status() != SessionStatus::completed; ++guard) {
            if (s->status() == SessionStatus::waiting_for_input) answer(*s);
            s->advance(1);
            for (const auto& e : s->events())
                if (e.type == EventType::finish_crossed && e.crewId != player && finisher.empty()) {
                    finisher = e.crewId;
                    finishTick = e.tick;
                }
        }
    }
    check(!finisher.empty(), "a crew finishes before the player");
    auto s = make(input, ports(utility()));
    bool sent = false, paused = false;
    for (int guard = 0; guard < 100000 && s->status() != SessionStatus::completed && s->status() != SessionStatus::faulted; ++guard) {
        if (s->status() != SessionStatus::waiting_for_input && s->currentTick() == finishTick && !sent) {
            s->submit({0, player, CommandKind::signal, "none"});  // Makes the player's decision due in that tick.
            sent = true;
        }
        if (s->status() == SessionStatus::waiting_for_input) {
            if (s->currentTick() == finishTick) {
                paused = true;
                check(s->submit({0, finisher, CommandKind::signal, "push"}).accepted, "signal to the finishing crew accepted");
            }
            answer(*s);
        }
        s->advance(1);
    }
    check(paused, "paused in the finish tick");
    bool pushed = false;
    for (const auto& c : s->commandJournal()) pushed = pushed || (c.crewId == finisher && c.value == "push");
    check(!pushed, "a signal that never took effect is not journalled");
    auto again = make(input, ports(utility()));
    check(replay(*again, s->commandJournal()) && again->digest() == s->digest(), "journal with a pause signal replays exactly");
}

void signals() {
    auto base = make(fixtures::decisionsDemoInput(), ports(utility()));
    runAll(*base);
    auto pushed = make(fixtures::decisionsDemoInput(), ports(utility()));
    check(pushed->submit({0, "crew.2", CommandKind::signal, "push"}).accepted, "signal accepted before the start");
    pushed->advance(50);
    check(pushed->submit({0, "crew.4", CommandKind::signal, "careful"}).accepted, "signal accepted mid-race");
    const auto view = pushed->view();
    runAll(*pushed);
    check(pushed->digest() != base->digest(), "signals change the race");
    const auto journal = pushed->commandJournal();
    check(journal.size() == 2 && journal[0].tick == 0 && journal[1].tick == 50, "signals journalled with the tick they apply at");
    (void)view;
    // Replay from the journal.
    auto replay = make(fixtures::decisionsDemoInput(), ports(utility()));
    std::size_t next = 0;
    while (replay->status() == SessionStatus::ready || replay->status() == SessionStatus::running) {
        while (next < journal.size() && journal[next].tick == replay->currentTick()) replay->submit(journal[next++]);
        replay->advance(1);
    }
    check(replay->digest() == pushed->digest(), "journal replay gives the same race");
    // A signal while waiting applies (and is journalled) from the next tick.
    auto waiting = make(allPlayers(fixtures::decisionsDemoInput()), ports(utility()));
    waiting->advance(1);
    const auto pauseTick = waiting->currentTick();
    const auto r = waiting->submit({0, "crew.1", CommandKind::signal, "hold"});
    for (const auto& p : waiting->pendingDecisions()) waiting->submit({0, p.crewId, CommandKind::action, "hold_pace"});
    waiting->advance(2);
    bool journalled = false;
    for (const auto& c : waiting->commandJournal())
        journalled = journalled || (c.kind == CommandKind::signal && c.tick == pauseTick + 1);
    check(r.accepted && journalled, "signal while waiting applies next tick");
    auto signalView = make(fixtures::decisionsDemoInput(), ports(utility()));
    signalView->submit({0, "crew.3", CommandKind::signal, "push"});
    signalView->advance(1);
    const auto v = signalView->view();
    check(v.crews[2].signal == std::optional<StableId>{"push"}, "the view shows the crew's signal");
}

// Policy: always a forced change outward when possible.
class ForcedOut final : public ICrewPolicy {
public:
    CrewIntent decide(const DecisionContext& c) const override {
        CrewIntent intent;
        intent.targetSpeedMps = c.topSpeedMps * 0.9;
        if (!c.changingLane && c.lane + 1 < c.laneCount) intent.laneChange = LaneChangeRequest{1, LaneChangeMode::forced};
        return intent;
    }
};

// Baseline formulas with broken race-state starts.
class BadStart final : public IRaceFormulas {
public:
    double contactSeverity(const ContactSeverityInput& i) const override { return b_.contactSeverity(i); }
    double contactSpeed(const ContactSpeedInput& i) const override { return b_.contactSpeed(i); }
    double controlLossSpeed(const ControlLossSpeedInput& i) const override { return b_.controlLossSpeed(i); }
    double laneChangeSetbackSpeed(const LaneChangeSetbackInput& i) const override { return b_.laneChangeSetbackSpeed(i); }
    HorseCapability horseCapability(const HorseCapabilityInput& i) const override { return b_.horseCapability(i); }
    CrewCapability crewCapability(const CrewCapabilityInput& i) const override { return b_.crewCapability(i); }
    double cornerSpeed(const CornerSpeedInput& i) const override { return b_.cornerSpeed(i); }
    double staminaUse(const StaminaUseInput& i) const override { return b_.staminaUse(i); }
    double componentWear(const ComponentWearInput& i) const override { return b_.componentWear(i); }
    RaceStates raceStateStart(const RaceStateStartInput&) const override {
        return {std::numeric_limits<double>::quiet_NaN(), 500.0, -50.0, 0.0};
    }
    RaceStates raceStateUpdate(const RaceStateUpdateInput& i) const override { return b_.raceStateUpdate(i); }
    CrewDynamics crewDynamics(const CrewDynamicsInput& i) const override { return b_.crewDynamics(i); }
    double injuryRisk(const InjuryRiskInput& i) const override { return b_.injuryRisk(i); }
    double fatalityRisk(const FatalityRiskInput& i) const override { return b_.fatalityRisk(i); }
    RaceStates strikeImpact(const StrikeImpactInput& i) const override { return b_.strikeImpact(i); }
    ExhaustionPenalty exhaustionPenalty(const ExhaustionPenaltyInput& i) const override { return b_.exhaustionPenalty(i); }
    double dodgeSpeed(const DodgeSpeedInput& i) const override { return b_.dodgeSpeed(i); }
    double fallBehindSpeed(const FallBehindSpeedInput& i) const override { return b_.fallBehindSpeed(i); }
    RiderlessRun riderlessRun(const RiderlessRunInput& i) const override { return b_.riderlessRun(i); }
    double roughSpeed(const RoughSpeedInput& i) const override { return b_.roughSpeed(i); }
    double roughShock(const RoughShockInput& i) const override { return b_.roughShock(i); }
    double obstacleApproachSpeed(const ObstacleApproachSpeedInput& i) const override { return b_.obstacleApproachSpeed(i); }
    double obstacleImpact(const ObstacleImpactInput& i) const override { return b_.obstacleImpact(i); }
    double obstacleClearSpeed(const ObstacleClearSpeedInput& i) const override { return b_.obstacleClearSpeed(i); }

private:
    BaselineFormulas b_;
};

void badFormulaAnswers() {
    auto p = ports(utility(), true);
    p.formulas = std::make_shared<BadStart>();
    auto s = make(fixtures::decisionsDemoInput(), p);
    const auto v = s->view();
    const auto& st = v.crews[0].actors[0].states;
    check(st.fear == 0.0 && st.willToWin == 100.0 && st.excitement == 0.0, "race-state starts are clamped to 0..100");
    s->advance(1);
    bool finite = !s->traces().empty();
    for (const auto& t : s->traces())
        for (const auto& a : t.alternatives) finite = finite && std::isfinite(a.utility) && std::isfinite(a.probability);
    check(finite, "utilities stay finite");
}

void horses() {
    auto refusing = std::make_shared<ActionCatalog>(starterCatalog());
    for (auto& a : refusing->actions)
        if (a.actionId == "refuse_risky") a.base = 50.0;
    auto s = make(fixtures::decisionsDemoInput(), ports(std::make_shared<ForcedOut>(), false, refusing));
    runAll(*s);
    check(countEvents(*s, EventType::horse_refused) > 0, "horses refuse a risky change");
    check(countEvents(*s, EventType::lane_change_started) == 0, "refused changes do not start");
    auto obedient = make(fixtures::decisionsDemoInput(), ports(std::make_shared<ForcedOut>()));
    runAll(*obedient);
    check(countEvents(*obedient, EventType::lane_change_started) > 0, "obedient horses let the change start");

    auto panicking = std::make_shared<ActionCatalog>(starterCatalog());
    for (auto& a : panicking->actions)
        if (a.actionId == "panic") a.base = 50.0;
    auto p = make(fixtures::decisionsDemoInput(), ports(std::make_shared<policies::ScriptedPolicy>(policies::ScriptedPlan{}), false, panicking));
    p->advance(30);
    check(countEvents(*p, EventType::horse_panicked) > 0, "horses panic");
    const auto v = p->view();
    check(std::any_of(v.crews.begin(), v.crews.end(), [](const CrewView& c) { return c.panic; }), "panic shows in the view");
}

} // namespace

int main() {
    catalogueAndUtility();
    utilityRace();
    policySwap();
    commandParity();
    rejections();
    signals();
    signalToFinishingCrew();
    badFormulaAnswers();
    horses();
    std::cout << checkCount << " checks; " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}

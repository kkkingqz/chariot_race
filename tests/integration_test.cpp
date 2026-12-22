// P6 tests (ADR-0015): fingerprints, journal replay, checkpoint and resume,
// batch over seeds, and the fake world (snapshot, reserve, commit, repeated
// delivery, conflict, stale revision, rollback, abort).

#include "chariot/race/replay.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race_policies/utility.hpp"
#include "chariot/world_fake/world.hpp"
#include "lanes_input.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <string_view>

using namespace chariot::race;
using namespace chariot::world_fake;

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

SessionPorts ports(double tau = 1.0) {
    SessionPorts p;
    p.policy = std::make_shared<policies::UtilityPolicy>(policies::UtilitySettings{tau});
    return p;
}

RaceInput withPlayers(RaceInput input) {
    input.crews[0].controlMode = ControlMode::player_driver;
    input.crews[3].controlMode = ControlMode::player_driver;
    return input;
}

// Plays a race: players accelerate or hold by tick parity; owner signals at a
// few ticks; returns the finished session.
std::unique_ptr<RaceSession> play(RaceInput input, SessionPorts p, std::uint64_t stopTick = ~0ULL) {
    auto s = std::move(RaceSession::create(std::move(input), {}, std::move(p)).session);
    for (int guard = 0; guard < 200000; ++guard) {
        if (s->currentTick() >= stopTick && !s->inTick()) break;
        if (s->status() == SessionStatus::waiting_for_input) {
            for (const auto& pd : s->pendingDecisions())
                s->submit({0, pd.crewId, CommandKind::action, pd.tick % 2 ? "accelerate" : "hold_pace"});
            continue;
        }
        if (s->status() != SessionStatus::ready && s->status() != SessionStatus::running) break;
        if (!s->inTick() && (s->currentTick() == 30 || s->currentTick() == 200))
            s->submit({0, "crew.2", CommandKind::signal, s->currentTick() == 30 ? "push" : "careful"});
        s->advance(1);
    }
    return s;
}

void fingerprints() {
    const auto a = fixtures::decisionsDemoInput();
    auto b = a;
    check(fingerprint(a) == fingerprint(b), "equal inputs, equal fingerprints");
    b.crews[2].plan.risk = 1;
    check(fingerprint(a) != fingerprint(b), "a changed plan changes the fingerprint");
    Ruleset r;
    auto r2 = r;
    r2.brakingMps2 += 0.5;
    check(fingerprint(r) != fingerprint(r2), "a changed ruleset changes the fingerprint");
    auto c = starterCatalog();
    c.actions[0].base += 0.1;
    check(fingerprint(c) != fingerprint(starterCatalog()), "a changed catalogue changes the fingerprint");
    check(policies::UtilityPolicy(policies::UtilitySettings{1.0}).policyId() !=
          policies::UtilityPolicy(policies::UtilitySettings{0.5}).policyId(), "policy IDs carry settings");
}

void replayExact() {
    auto original = play(withPlayers(fixtures::decisionsDemoInput()), ports());
    check(original->status() == SessionStatus::completed, "played race completes");
    auto again = std::move(RaceSession::create(withPlayers(fixtures::decisionsDemoInput()), {}, ports()).session);
    const auto result = replayJournal(*again, original->commandJournal());
    check(result.ok && result.digest == original->digest(), "journal replay reproduces the digest");
    auto other = std::move(RaceSession::create(withPlayers(fixtures::decisionsDemoInput()), {}, ports(0.5)).session);
    const auto differs = replayJournal(*other, original->commandJournal());
    check(!differs.ok || differs.digest != original->digest(), "another policy does not reproduce the race");
    // A truncated journal leaves a decision without an answer.
    auto cut = original->commandJournal();
    cut.pop_back();
    auto partial = std::move(RaceSession::create(withPlayers(fixtures::decisionsDemoInput()), {}, ports()).session);
    const auto missing = replayJournal(*partial, cut);
    check(!missing.ok && (missing.missingAnswer.has_value() || missing.digest != original->digest()),
          "a truncated journal is reported");
}

void checkpointResume() {
    const auto full = play(withPlayers(fixtures::decisionsDemoInput()), ports());
    // Between ticks.
    for (const std::uint64_t at : {1ULL, 57ULL, 200ULL, 431ULL}) {
        auto part = play(withPlayers(fixtures::decisionsDemoInput()), ports(), at);
        const auto cp = part->checkpoint();
        auto resumed = RaceSession::resume(withPlayers(fixtures::decisionsDemoInput()), {}, ports(), cp);
        check(resumed.session && resumed.session->digest() == cp.digest && resumed.session->currentTick() == cp.tick,
              "resume between ticks reaches the checkpoint");
        if (!resumed.session) continue;
        // Continue both with the same answers.
        auto continueRace = [](RaceSession& s) {
            for (int guard = 0; guard < 200000; ++guard) {
                if (s.status() == SessionStatus::waiting_for_input) {
                    for (const auto& pd : s.pendingDecisions())
                        s.submit({0, pd.crewId, CommandKind::action, pd.tick % 2 ? "accelerate" : "hold_pace"});
                    continue;
                }
                if (s.status() != SessionStatus::ready && s.status() != SessionStatus::running) return;
                if (!s.inTick() && (s.currentTick() == 30 || s.currentTick() == 200))
                    s.submit({0, "crew.2", CommandKind::signal, s.currentTick() == 30 ? "push" : "careful"});
                s.advance(1);
            }
        };
        continueRace(*resumed.session);
        check(resumed.session->digest() == full->digest(), "a resumed race ends like the uninterrupted one");
    }
    // In a pause, with one answer given and a signal pending.
    auto paused = std::move(RaceSession::create(withPlayers(fixtures::decisionsDemoInput()), {}, ports()).session);
    for (int guard = 0; guard < 100000 && paused->status() != SessionStatus::waiting_for_input; ++guard) paused->advance(1);
    for (int i = 0; i < 3 && paused->status() == SessionStatus::waiting_for_input; ++i) {  // Get to a later pause.
        for (const auto& pd : paused->pendingDecisions()) paused->submit({0, pd.crewId, CommandKind::action, "hold_pace"});
        while (paused->status() == SessionStatus::running || paused->status() == SessionStatus::ready) paused->advance(1);
    }
    check(paused->status() == SessionStatus::waiting_for_input, "paused for input");
    paused->submit({0, "crew.5", CommandKind::signal, "push"});
    const auto pending = paused->pendingDecisions();
    if (pending.size() > 1) paused->submit({0, pending.front().crewId, CommandKind::action, "accelerate"});
    const auto cp = paused->checkpoint();
    check(cp.inTick && !cp.pendingSignals.empty(), "checkpoint in a pause keeps the pending signal");
    auto resumed = RaceSession::resume(withPlayers(fixtures::decisionsDemoInput()), {}, ports(), cp);
    check(resumed.session && resumed.session->digest() == cp.digest &&
          resumed.session->pendingDecisions().size() == paused->pendingDecisions().size(), "resume in a pause");
    if (resumed.session) {
        auto finish = [](RaceSession& s) {
            for (int guard = 0; guard < 200000; ++guard) {
                if (s.status() == SessionStatus::waiting_for_input) {
                    for (const auto& pd : s.pendingDecisions()) s.submit({0, pd.crewId, CommandKind::action, "hold_pace"});
                    continue;
                }
                if (s.status() != SessionStatus::ready && s.status() != SessionStatus::running) return;
                s.advance(7);
            }
        };
        finish(*resumed.session);
        finish(*paused);
        check(resumed.session->digest() == paused->digest(), "a race resumed in a pause ends like the original");
    }
    // Refusals.
    auto other = withPlayers(fixtures::decisionsDemoInput());
    other.crews[1].plan.pace = 0.9;
    const auto refused = RaceSession::resume(other, {}, ports(), cp);
    check(!refused.session && !refused.issues.empty() && refused.issues[0].code == IssueCode::checkpointMismatch,
          "resume with another input is refused");
    check(!RaceSession::resume(withPlayers(fixtures::decisionsDemoInput()), {}, ports(0.25), cp).session,
          "resume with another policy is refused");
    auto tampered = cp;
    tampered.digest ^= 1;
    check(!RaceSession::resume(withPlayers(fixtures::decisionsDemoInput()), {}, ports(), tampered).session,
          "a digest that does not match is refused");
}


// A signal sent in a pause for a crew that stops racing (finishes, wrecks or
// withdraws) in the rest of that tick waits in the queue at the next tick
// boundary and is dropped at the next tick start; resume keeps it as it was.
void pendingSignalForStoppedCrew() {
    auto input = withPlayers(fixtures::decisionsDemoInput());
    auto s = std::move(RaceSession::create(input, {}, ports()).session);
    int cases = 0, refused = 0;
    std::uint64_t lastChecked = ~0ULL;
    for (int guard = 0; guard < 200000; ++guard) {
        if (s->status() == SessionStatus::waiting_for_input) {
            for (const auto& c : s->view().crews)
                if (c.status == CrewStatus::racing) s->submit({0, c.crewId, CommandKind::signal, "hold"});
            for (const auto& pd : s->pendingDecisions()) s->submit({0, pd.crewId, CommandKind::action, "hold_pace"});
            continue;
        }
        const bool over = s->status() != SessionStatus::ready && s->status() != SessionStatus::running;
        if (!s->inTick() && s->currentTick() != lastChecked) {
            lastChecked = s->currentTick();
            const auto cp = s->checkpoint();
            const auto view = s->view();
            bool stopped = over && !cp.pendingSignals.empty();
            for (const auto& signal : cp.pendingSignals)
                for (const auto& c : view.crews)
                    if (c.crewId == signal.crewId && c.status != CrewStatus::racing) stopped = true;
            if (stopped) {
                ++cases;
                auto resumed = RaceSession::resume(input, {}, ports(), cp);
                if (!resumed.session || resumed.session->digest() != cp.digest) ++refused;
            }
        }
        if (over) break;
        s->advance(1);
    }
    check(cases > 0, "the race has signals pending for crews that stopped racing");
    check(refused == 0, "resume keeps signals pending for crews that stopped racing");
}

// Tampered or mismatched checkpoints never give a session.
void checkpointRefusals() {
    auto input = fixtures::decisionsDemoInput();
    for (auto& crew : input.crews) crew.controlMode = ControlMode::player_driver;  // Pauses with several decisions.
    auto s = std::move(RaceSession::create(input, {}, ports()).session);
    // A pause with two decisions: one answered, a signal pending.
    int pauses = 0;
    for (int guard = 0; guard < 100000; ++guard) {
        if (s->status() == SessionStatus::waiting_for_input && ++pauses >= 4 && s->pendingDecisions().size() > 1) break;
        if (s->status() == SessionStatus::waiting_for_input) {
            for (const auto& pd : s->pendingDecisions()) s->submit({0, pd.crewId, CommandKind::action, "hold_pace"});
            continue;
        }
        s->advance(1);
    }
    check(s->status() == SessionStatus::waiting_for_input, "a later pause reached");
    s->submit({0, "crew.5", CommandKind::signal, "push"});
    const auto pending = s->pendingDecisions();
    for (std::size_t i = 0; i + 1 < pending.size(); ++i) s->submit({0, pending[i].crewId, CommandKind::action, "accelerate"});
    const auto cp = s->checkpoint();
    auto resumes = [&](const Checkpoint& c, SessionPorts p = ports()) {
        return RaceSession::resume(input, {}, std::move(p), c).session != nullptr;
    };
    check(resumes(cp), "untouched checkpoint resumes");
    auto warmer = ports();
    warmer.options.horseTemperature = 0.0;
    check(!resumes(cp, warmer), "other session options are refused");
    auto otherChecks = ports();
    StubCheckSettings settings;
    settings.slideContact = false;
    otherChecks.checks = std::make_shared<StubRaceChecks>(settings);
    check(!resumes(cp, otherChecks), "other check settings are refused");
    auto otherFormulas = ports();
    FormulaSettings formulas;
    formulas.dodgeKeep = 0.8;
    otherFormulas.formulas = std::make_shared<BaselineFormulas>(formulas);
    check(!resumes(cp, otherFormulas), "other formula settings are refused");
    check(pending.size() > 1, "that pause has two decisions (one answered)");
    if (pending.size() > 1) {
        auto answer = cp;
        for (auto it = answer.journal.rbegin(); it != answer.journal.rend(); ++it)
            if (it->kind == CommandKind::action && it->tick == cp.tick) {
                it->value = it->value == "accelerate" ? "restrain" : "accelerate";
                break;
            }
        check(!resumes(answer), "a changed answer in the paused tick is refused");
    }
    auto withdraw = cp;
    withdraw.pendingSignals.push_back({cp.tick + 1, "crew.4", CommandKind::signal, "withdraw"});
    check(!resumes(withdraw), "an added pending signal is refused");
    auto action = cp;
    action.pendingSignals.push_back({cp.tick + 1, pending.back().crewId, CommandKind::action, "hold_pace"});
    check(!resumes(action), "an action among the pending signals is refused");
    auto wrongTick = cp;
    if (!wrongTick.pendingSignals.empty()) wrongTick.pendingSignals[0].tick += 5;
    check(!resumes(wrongTick), "a pending signal for another tick is refused");
    auto trailing = cp;
    trailing.journal.push_back({cp.tick + 50, "crew.2", CommandKind::signal, "careful"});
    check(!resumes(trailing), "journal entries past the checkpoint are refused");
}

void batch() {
    BatchRequest request;
    request.input = fixtures::decisionsDemoInput(Category::two, 6);
    request.seeds = {1, 2, 3, 4, 5, 6, 7, 8};
    request.ports = [] { return ports(); };
    const auto races = runBatch(request);
    check(races.size() == 8, "one result per seed");
    bool parity = true;
    for (const auto& r : races) {
        auto input = request.input;
        input.seed = r.seed;
        auto single = std::move(RaceSession::create(input, {}, ports()).session);
        while (single->status() == SessionStatus::ready || single->status() == SessionStatus::running) single->advance(1);
        parity = parity && single->digest() == r.digest;
    }
    check(parity, "batch digests equal single step-by-step runs");
    const auto summary = summarize(races);
    std::uint32_t wins = 0, starts = 0;
    for (const auto& c : summary.crews) {
        wins += c.wins;
        starts += c.starts;
    }
    check(summary.races == 8 && summary.completed + summary.faulted + summary.invalid >= 8, "summary counts races");
    check(starts == summary.completed * 6 && wins >= summary.completed, "summary counts starts and wins");
    // The summary agrees with the outcomes counted here.
    bool agrees = true;
    for (const auto& c : summary.crews) {
        std::uint32_t podiums = 0, finishes = 0, dnf = 0, dnfSummary = 0;
        double places = 0.0;
        for (const auto& r : races) {
            if (!r.outcome) continue;
            for (const auto& e : r.outcome->classification) {
                if (e.crewId != c.crewId) continue;
                if (e.place) {
                    ++finishes;
                    places += *e.place;
                    if (*e.place <= 3) ++podiums;
                } else {
                    ++dnf;
                }
            }
        }
        for (const auto& [reason, n] : c.dnf) dnfSummary += n;
        agrees = agrees && c.podiums == podiums && c.finishes == finishes && dnfSummary == dnf &&
                 (finishes == 0 || std::abs(c.meanPlace - places / finishes) < 1e-12);
    }
    check(agrees, "summary podiums, finishes, DNF and mean place agree with the outcomes");
    BatchRequest players = request;
    players.input = withPlayers(request.input);
    const auto refused = runBatch(players);
    check(!refused.empty() && !refused[0].issues.empty() && refused[0].issues[0].code == IssueCode::invalidBatch,
          "a batch refuses player crews");
}

// ---- Fake world -----------------------------------------------------------

FakeWorld worldFrom(const RaceInput& input) {
    FakeWorld world;
    for (const auto& c : input.characters) {
        CharacterRecord r;
        r.characterId = c.characterId;
        r.role = c.role;
        r.attributes = c.attributes;
        r.skills = c.skills;
        r.traits = c.traits;
        r.stamina = c.currentStamina;
        r.maxStamina = c.maxStamina;
        world.addCharacter(r);
    }
    return world;
}

RaceDay dayFrom(const RaceInput& input, StableId raceId) {
    RaceDay day;
    day.raceId = std::move(raceId);
    day.seed = input.seed;
    day.tickDurationUs = input.tickDurationUs;
    day.maxTicks = input.maxTicks;
    day.category = input.category;
    day.track = input.track;
    day.crews = input.crews;
    day.componentTypes = input.componentTypes;
    day.relationships = input.relationships;
    return day;
}

RaceOutcome run(const Snapshot& snap) {
    auto s = std::move(RaceSession::create(snap.input, {}, ports()).session);
    while (s->status() == SessionStatus::ready || s->status() == SessionStatus::running) s->advance(100000);
    return *s->outcome();
}

void fakeWorld() {
    const auto base = fixtures::decisionsDemoInput();
    auto world = worldFrom(base);
    const auto day = dayFrom(base, "day1.race1");
    WorldResult error;
    const auto snap = world.snapshot(day, &error);
    check(snap.has_value() && validateInput(snap->input).ok(), "snapshot gives a valid race input");
    if (!snap) return;
    check(world.reserve(*snap).ok(), "reserve");
    const auto outcome = run(*snap);
    const auto before = world.revision();
    const auto applied = world.commit(*snap, outcome);
    check(applied.ok() && !applied.duplicate && world.revision() == before + 1, "commit applies once");
    bool stamina = true;
    for (const auto& a : outcome.actors) stamina = stamina && world.character(a.characterId)->stamina == a.finalStamina;
    check(stamina, "final Stamina applied");
    const auto& winner = outcome.classification.front();
    const auto crew = std::find_if(snap->input.crews.begin(), snap->input.crews.end(),
                                   [&](const CrewEntry& c) { return c.crewId == winner.crewId; });
    check(world.rating().at(crew->driverId) == 10, "winner's driver rated");
    check(world.history() == std::vector<StableId>{"day1.race1"} && world.applied().count("day1.race1") == 1,
          "history and result-applied registry");
    check(!world.reservedBy(base.characters[0].characterId), "commit releases the reservation");
    // Repeated delivery and conflict.
    const auto again = world.commit(*snap, outcome);
    check(again.ok() && again.duplicate && world.revision() == before + 1 && world.rating().at(crew->driverId) == 10,
          "repeated delivery is a no-op");
    auto forged = outcome;
    forged.digest ^= 1;
    check(world.commit(*snap, forged).error == WorldError::conflict, "another result under the same ID conflicts");

    // Stale revision: someone changes a character after the snapshot.
    auto day2 = dayFrom(base, "day1.race2");
    const auto snap2 = world.snapshot(day2);
    check(world.reserve(*snap2).ok(), "second race reserved");
    world.edit(base.characters[0].characterId, 10.0);
    const auto stale = world.commit(*snap2, run(*snap2));
    check(stale.error == WorldError::staleRevision && world.applied().count("day1.race2") == 0 &&
          world.character(base.characters[0].characterId)->stamina == 10.0, "stale revision applies nothing");
    check(world.abort("day1.race2").ok() && !world.reservedBy(base.characters[1].characterId), "abort releases");

    // Downstream failure rolls everything back; the retry then succeeds.
    auto day3 = dayFrom(base, "day1.race3");
    const auto snap3 = world.snapshot(day3);
    check(world.reserve(*snap3).ok(), "third race reserved");
    const auto out3 = run(*snap3);
    const auto staminaBefore = world.character(base.characters[1].characterId)->stamina;
    const auto ratingBefore = world.rating();
    world.failNextCommitAt("rating");
    const auto failed = world.commit(*snap3, out3);
    check(failed.error == WorldError::downstreamFailure && world.character(base.characters[1].characterId)->stamina == staminaBefore &&
          world.rating() == ratingBefore && world.applied().count("day1.race3") == 0, "a downstream failure rolls back");
    check(world.reservedBy(base.characters[1].characterId) == std::optional<StableId>{"day1.race3"},
          "the reservation stays for a retry");
    check(world.commit(*snap3, out3).ok() && world.applied().count("day1.race3") == 1, "the retry applies");

    // Overlapping reservation, unknown and dead characters, reservation missing.
    auto day4 = dayFrom(base, "day2.race1");
    auto day5 = dayFrom(base, "day2.race2");
    const auto s4 = world.snapshot(day4);
    const auto s5 = world.snapshot(day5);
    check(world.reserve(*s4).ok() && world.reserve(*s5).error == WorldError::alreadyReserved, "one race per character");
    check(world.commit(*s5, run(*s5)).error == WorldError::reservationMissing, "commit needs the reservation");
    world.abort("day2.race1");
    auto ghost = day4;
    ghost.crews[0].driverId = "driver.ghost";
    WorldResult ghostError;
    check(!world.snapshot(ghost, &ghostError) && ghostError.error == WorldError::unknownCharacter, "unknown character");
    auto wrongRace = out3;
    wrongRace.raceId = "elsewhere";
    world.reserve(*s4);
    check(world.commit(*s4, wrongRace).error == WorldError::invalidResult, "an outcome of another race is invalid");
    // Injuries and deaths must name characters of the snapshot.
    const auto out4 = run(*s4);
    auto stranger = out4;
    stranger.injuries.push_back({"driver.nobody", "crew.1", "bruise", 1, 1, 1});
    check(world.commit(*s4, stranger).error == WorldError::invalidResult, "an injury of an unknown character is invalid");
    auto bystander = out4;
    bystander.deaths.push_back({"driver.ghost", "crew.1", 1, 1});
    check(world.commit(*s4, bystander).error == WorldError::invalidResult, "a death outside the snapshot is invalid");
    // The failure hook is spent by the call that returned early.
    world.failNextCommitAt("history");
    check(world.commit(*s4, wrongRace).error == WorldError::invalidResult, "early return with the hook armed");
    check(world.commit(*s4, out4).ok(), "the hook does not outlive its call");
}

void deathsReachTheWorld() {
    // A grim race: the outcome's deaths and injuries are applied, and a dead
    // character cannot be entered again.
    auto base = fixtures::decisionsDemoInput();
    auto world = worldFrom(base);
    const auto snap = world.snapshot(dayFrom(base, "grim"));
    world.reserve(*snap);
    RaceOutcome outcome = run(*snap);
    // Mark one actor dead as a race could (the fake world only reads the outcome).
    outcome.actors[0].dead = true;
    outcome.injuries.push_back({outcome.actors[0].characterId, "crew.x", "fracture", 4, 1, 10});
    check(world.commit(*snap, outcome).ok(), "grim outcome applied");
    const auto* c = world.character(outcome.actors[0].characterId);
    check(c->dead && c->injuries == std::vector<StableId>{"fracture"}, "death and injuries applied");
    WorldResult err;
    check(!world.snapshot(dayFrom(base, "after"), &err) && err.error == WorldError::deadCharacter, "the dead do not race");
}

} // namespace

int main() {
    fingerprints();
    replayExact();
    checkpointResume();
    pendingSignalForStoppedCrew();
    checkpointRefusals();
    batch();
    fakeWorld();
    deathsReachTheWorld();
    std::cout << checkCount << " checks; " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}

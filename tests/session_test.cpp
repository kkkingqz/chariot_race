// P1 scenario and property tests: lane geometry, kinematics, random streams,
// a full race with scripted pace, replay, permutation and grid rules.

#include "chariot/race/kinematics.hpp"
#include "chariot/race/random.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race/track_model.hpp"
#include "chariot/race_policies/scripted.hpp"
#include "demo_input.hpp"
#include "lanes_input.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>

using namespace chariot::race;

namespace {

SessionPorts portsOf(std::shared_ptr<const ICrewPolicy> policy, std::shared_ptr<const IRaceChecks> checks,
                     std::shared_ptr<const IRaceFormulas> formulas) {
    SessionPorts ports;
    ports.policy = std::move(policy);
    ports.checks = std::move(checks);
    ports.formulas = std::move(formulas);
    return ports;
}
int failures = 0;
int checkCount = 0;

void check(bool condition, std::string_view scenario) {
    ++checkCount;
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << scenario << '\n';
    }
}

std::shared_ptr<const ICrewPolicy> pace(policies::ScriptedPlan plan = {}) {
    return std::make_shared<policies::ScriptedPolicy>(std::move(plan));
}

policies::ScriptedPlan demoScript() {
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].defaultSpeedMps = 15.0;
    plan.crews["crew.2"].defaultSpeedMps = 15.5;
    plan.crews["crew.3"].defaultSpeedMps = 16.0;
    plan.crews["crew.3"].sectionSpeedMps["straight.back"] = 17.0;
    plan.crews["crew.4"].defaultSpeedMps = 14.5;
    plan.crews["crew.5"].defaultSpeedMps = 16.5;
    plan.crews["crew.6"].defaultSpeedMps = 15.0;
    plan.crews["crew.6"].sectionSpeedMps["straight.home"] = 17.5;
    return plan;
}

std::unique_ptr<RaceSession> makeWith(RaceInput input, policies::ScriptedPlan plan, Ruleset rules,
                                      std::shared_ptr<const IRaceChecks> checks) {
    auto created = RaceSession::create(std::move(input), std::move(rules), pace(std::move(plan)), std::move(checks));
    for (const auto& issue : created.issues)
        std::cerr << "  create issue " << toString(issue.code) << " at " << issue.field << ": " << issue.message << '\n';
    return std::move(created.session);
}

std::unique_ptr<RaceSession> make(RaceInput input, policies::ScriptedPlan plan = {}, Ruleset rules = {},
                                  StubCheckSettings settings = {}) {
    return makeWith(std::move(input), std::move(plan), std::move(rules), std::make_shared<StubRaceChecks>(settings));
}

// Stub answers that never cost control: keeps contact tests about the contact.
StubCheckSettings keepControl() {
    StubCheckSettings c;
    c.controlLossFromSeverityMps = 1e9;
    return c;
}

// Every contact costs control, and every loss of control ends in a wreck.
StubCheckSettings alwaysWreck() {
    StubCheckSettings c;
    c.controlLossFromSeverityMps = 0.0;
    c.wreckFromSeverityMps = 0.0;
    return c;
}

RaceInput straightTrack(unsigned crews, unsigned lanes, double length = 400.0) {
    RaceInput input = fixtures::laneDemoInput(Category::one, crews);
    input.track.laps = 1;
    input.track.laneCount = lanes;
    input.track.sections = {{"straight", SectionKind::straight, length, lanes, 0.0, 0.0}};
    for (unsigned i = 0; i < crews; ++i) {
        input.crews[i].startLane = i % lanes;
        input.crews[i].startRow = i / lanes;
    }
    return input;
}

void kinematicsTests() {
    const auto m = integrateTick(0.0, 15.0, 2.5, 5.0, 1.0);
    check(std::abs(m.endSpeedMps - 2.5) < 1e-12 && std::abs(m.distanceMeters - 1.25) < 1e-12, "accelerate one second");
    const auto reach = integrateTick(14.0, 15.0, 2.5, 5.0, 1.0);  // Target reached at 0.4 s.
    check(std::abs(reach.endSpeedMps - 15.0) < 1e-12 &&
          std::abs(reach.distanceMeters - (14.0 * 0.4 + 0.5 * 2.5 * 0.16 + 15.0 * 0.6)) < 1e-12, "reach target mid-tick");
    const auto brake = integrateTick(15.0, 10.0, 2.5, 5.0, 2.0);  // Braking for 1 s, then hold.
    check(std::abs(brake.endSpeedMps - 10.0) < 1e-12 && std::abs(brake.distanceMeters - 22.5) < 1e-12, "brake then hold");
    const auto t = timeToCover(0.0, 15.0, 2.5, 5.0, 1.0, 1.25);
    check(t && std::abs(*t - 1.0) < 1e-12, "time to cover under acceleration");
    const auto t2 = timeToCover(14.0, 15.0, 2.5, 5.0, 1.0, reach.distanceMeters);
    check(t2 && std::abs(*t2 - 1.0) < 1e-9, "time to cover across phases");
    check(!timeToCover(0.0, 0.0, 2.5, 5.0, 1.0, 1.0).has_value(), "standing crew covers nothing");
}

void randomTests() {
    auto a = makeStream(42, RngDomain::contact, "crew.1", 7);
    auto b = makeStream(42, RngDomain::contact, "crew.1", 7);
    bool same = true;
    for (int i = 0; i < 100; ++i) same = same && a.nextU32() == b.nextU32();
    check(same, "same key, same stream");
    auto c = makeStream(42, RngDomain::contact, "crew.2", 7);
    auto d = makeStream(42, RngDomain::injury, "crew.1", 7);
    auto e = makeStream(42, RngDomain::contact, "crew.1", 8);
    auto f = makeStream(42, RngDomain::contact, "crew.1", 7);
    const auto first = f.nextU32();
    check(c.nextU32() != first && d.nextU32() != first && e.nextU32() != first, "keys give distinct streams");
    auto u = makeStream(1, RngDomain::decision, "x", 0);
    bool inRange = true;
    double sum = 0.0;
    for (int i = 0; i < 10000; ++i) {
        const double v = u.nextUnit();
        inRange = inRange && v >= 0.0 && v < 1.0;
        sum += v;
    }
    check(inRange && std::abs(sum / 10000.0 - 0.5) < 0.02, "unit draws in [0,1) with mean near 0.5");
    // Pinned output: a change here means rng_algorithm_version must change.
    auto pinned = makeStream(42, RngDomain::decision, "crew.1", 0);
    const auto p0 = pinned.nextU32();
    const auto p1 = pinned.nextU32();
    check(p0 == 2912120213u && p1 == 4221931288u, "pinned random output (algorithm version 1)");
}

void trackTests() {
    const auto input = fixtures::laneDemoInput();
    const TrackModel track(input);
    check(track.laneCount() == 4, "four lanes");
    check(track.laneLength(0, 0) == 120.0 && track.laneLength(0, 3) == 120.0, "straight lanes equal");
    check(std::abs(track.laneLength(1, 3) - 94.25 * 34.5 / 30.0) < 1e-9, "outer lane longer on a turn");
    check(track.lapLength(0) < track.lapLength(1) && track.lapLength(1) < track.lapLength(3), "inner lap is shortest");
    check(std::abs(cornerSpeedLimit(30.0, 6.0) - std::sqrt(180.0)) < 1e-12, "corner limit sqrt(aR)");
    check(std::isinf(cornerSpeedLimit(0.0, 6.0)), "no limit on straight");
    const TrackModel p0(fixtures::demoInput());
    check(p0.laneCount() == 2 && p0.laneLength(1, 0) == p0.laneLength(1, 1), "schema 1 lanes have equal length");
}

void analyticFinish() {
    auto input = straightTrack(1, 1);
    auto session = make(input);
    check(session != nullptr, "single crew session");
    if (!session) return;
    session->advance(100000);
    const auto out = session->outcome();
    check(out.has_value(), "single crew completes");
    if (!out) return;
    // 0 -> 15 m/s at 2.5 m/s^2: 6 s and 45 m, then 355 m at 15 m/s.
    const double expected = 6.0 + 355.0 / 15.0;
    const auto actual = *out->classification[0].finishTimeUs;
    check(std::llabs(actual - std::llround(expected * 1e6)) <= 1, "finish time matches hand calculation within 1 us");
    check(out->classification[0].place == 1u, "single crew first");
}

void innerLaneWins() {
    auto input = fixtures::laneDemoInput(Category::one, 2);
    input.crews[0].startLane = 0;
    input.crews[1].startLane = 3;
    policies::ScriptedPlan plan;
    plan.defaultSpeedMps = 13.0;  // Below every corner limit: only distance differs.
    auto session = make(input, plan);
    if (!session) { check(false, "inner lane session"); return; }
    session->advance(100000);
    const auto out = session->outcome();
    check(out && out->classification[0].crewId == "crew.1", "inner lane wins at equal pace");
}

RaceOutcome runDemo(RaceInput input, std::uint64_t chunk = 0) {
    auto session = make(std::move(input), demoScript());
    if (!session) return {};
    if (chunk == 0) session->advance(1'000'000);
    else while (session->status() == SessionStatus::ready || session->status() == SessionStatus::running)
        session->advance(chunk);
    return session->outcome().value_or(RaceOutcome{});
}

void demoRace() {
    auto session = make(fixtures::laneDemoInput(), demoScript());
    check(session != nullptr, "demo session created");
    if (!session) return;
    const auto initial = session->view();
    std::map<std::string, CrewView> start;
    for (const auto& c : initial.crews) start[c.crewId] = c;
    check(start["crew.5"].lap == -1 && start["crew.5"].progressMeters < 0.0, "second-row crew starts behind the line");
    check(start["crew.1"].lap == 0 && start["crew.1"].progressMeters == 0.0, "front-row crew starts on the line");

    const Ruleset rules;
    const auto& track = session->track();
    bool gapsKept = true, cornerKept = true, monotone = true;
    std::map<std::string, double> last;
    for (const auto& c : initial.crews) last[c.crewId] = c.progressMeters;
    while (session->status() == SessionStatus::ready || session->status() == SessionStatus::running) {
        session->advance(1);
        const auto view = session->view();
        std::map<std::uint32_t, std::vector<const CrewView*>> lanes;
        for (const auto& c : view.crews) {
            if (c.progressMeters + 1e-9 < last[c.crewId]) monotone = false;
            last[c.crewId] = c.progressMeters;
            if (c.status != CrewStatus::racing) continue;
            lanes[c.lane].push_back(&c);
            const double limit = cornerSpeedLimit(track.turnRadius(c.sectionIndex, c.lane), rules.cornerLateralAccelMps2);
            if (c.speedMps > limit + rules.brakingMps2 * 0.1 + 1e-9) cornerKept = false;
        }
        for (auto& [lane, crews] : lanes) {
            for (const auto* a : crews)
                for (const auto* b : crews) {
                    if (a == b) continue;
                    const double lap = track.lapLength(lane);
                    const double pa = track.laneSectionStart(a->sectionIndex, lane) + a->sectionFraction * track.laneLength(a->sectionIndex, lane);
                    const double pb = track.laneSectionStart(b->sectionIndex, lane) + b->sectionFraction * track.laneLength(b->sectionIndex, lane);
                    double gap = std::fmod(pb - pa + lap, lap);
                    if (gap > 0.0 && gap < rules.crewLengthMeters[0] + rules.followGapMeters - 1e-6) gapsKept = false;
                }
        }
    }
    check(session->status() == SessionStatus::completed, "demo race completes");
    check(monotone, "progress never goes backward");
    check(gapsKept, "no crew runs into the crew ahead in its lane");
    check(cornerKept, "turn speed stays within corner limit plus one tick of braking");
    const auto out = session->outcome();
    check(out && out->classification.size() == 6, "six crews classified");
    if (out) {
        bool ordered = out->classification.front().place == 1u;
        for (std::size_t i = 1; i < out->classification.size(); ++i) {
            const auto& prev = out->classification[i - 1];
            const auto& c = out->classification[i];
            if (*c.place < *prev.place) ordered = false;
            if (*c.place == *prev.place && std::llabs(*c.finishTimeUs - *prev.finishTimeUs) >= rules.finishTieUs) ordered = false;
            if (*c.place > *prev.place && (*c.place != i + 1 || *c.finishTimeUs < *prev.finishTimeUs)) ordered = false;
        }
        check(ordered, "places follow finish times, ties within 1 ms share a place");
    }
    const auto events = session->events();
    check(!events.empty() && events.front().type == EventType::started && events.back().type == EventType::completed,
          "events start with started and end with completed");
    bool sequence = true;
    for (std::size_t i = 0; i < events.size(); ++i) sequence = sequence && events[i].sequence == i + 1;
    check(sequence, "event sequence strictly increasing");
    const auto finishes = std::count_if(events.begin(), events.end(), [](const RaceEvent& e) { return e.type == EventType::finish_crossed; });
    check(finishes == 6, "one finish fact per crew");
    const auto entries = std::count_if(events.begin(), events.end(), [](const RaceEvent& e) {
        return e.type == EventType::section_entered && e.timeUs == 0;
    });
    check(entries == 4, "the four front-row crews enter section 0 at the start");
    check(session->events(events.size()).empty(), "event cursor at end returns nothing");
}

void replayAndOrder() {
    const auto a = runDemo(fixtures::laneDemoInput());
    const auto b = runDemo(fixtures::laneDemoInput());
    check(a.digest != 0 && a.digest == b.digest, "same input, same digest");
    const auto chunked = runDemo(fixtures::laneDemoInput(), 7);
    const auto single = runDemo(fixtures::laneDemoInput(), 1);
    check(chunked.digest == a.digest && single.digest == a.digest, "advance chunking does not change the result");
    auto reversed = fixtures::laneDemoInput();
    std::reverse(reversed.crews.begin(), reversed.crews.end());
    std::reverse(reversed.characters.begin(), reversed.characters.end());
    const auto r = runDemo(reversed);
    check(r.digest == a.digest, "entry order does not change the result");
}

std::int64_t straightTime(double speed, double length = 400.0) {
    const Ruleset rules;
    return std::llround((speed / (2.0 * rules.accelerationMps2) + length / speed) * 1e6);
}

void tieWindow() {
    // Finish times about 0.6 ms apart: C, then B (shares C's place), then A
    // 1.2 ms after C (no chaining through B: A is third).
    auto input = straightTrack(3, 3);
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].defaultSpeedMps = 15.0;
    plan.crews["crew.2"].defaultSpeedMps = 15.00038;
    plan.crews["crew.3"].defaultSpeedMps = 15.00076;
    auto session = make(input, plan);
    if (!session) { check(false, "tie window session"); return; }
    session->advance(100000);
    const auto out = session->outcome();
    if (!out) { check(false, "tie window completes"); return; }
    std::map<std::string, ClassificationEntry> byCrew;
    for (const auto& c : out->classification) byCrew[c.crewId] = c;
    const auto t1 = *byCrew["crew.1"].finishTimeUs, t2 = *byCrew["crew.2"].finishTimeUs, t3 = *byCrew["crew.3"].finishTimeUs;
    check(t3 < t2 && t2 - t3 > 0 && t2 - t3 < 1000 && t1 - t3 >= 1000 && t1 - t2 < 1000, "tie window fixture spacing");
    check(byCrew["crew.3"].place == 1u && byCrew["crew.2"].place == 1u && byCrew["crew.1"].place == 3u,
          "under 1 ms shares a place, groups do not chain");
}

void finishDetails() {
    // A turn right after the line does not slow a crew on its last lap.
    auto withTurn = straightTrack(1, 1);
    withTurn.track.sections = {{"tight", SectionKind::turn, 1.0, 1, 3.0, 1.0},
                               {"straight", SectionKind::straight, 400.0, 1, 0.0, 0.0}};
    auto plain = withTurn;
    plain.track.sections[0] = {"tight", SectionKind::straight, 1.0, 1, 0.0, 0.0};
    auto a = make(withTurn), b = make(plain);
    if (!a || !b) { check(false, "finish detail sessions"); return; }
    a->advance(100000);
    b->advance(100000);
    const auto oa = a->outcome(), ob = b->outcome();
    check(oa && ob && std::llabs(*oa->classification[0].finishTimeUs - *ob->classification[0].finishTimeUs) <= 1,
          "no braking for a turn beyond the finish line");
    check(oa && oa->classification[0].finishTimeUs == straightTime(15.0, 401.0), "finish time with a start turn");
    const auto view = a->view();
    check(view.crews[0].speedMps == 0.0 && view.crews[0].status == CrewStatus::finished, "finished crew stands still");
    const auto events = a->events();
    check(events.size() >= 2 && events[1].type == EventType::section_entered && events[1].timeUs == 0,
          "front row enters section 0 at the start");
    const auto& last = events.back();
    const auto& finish = events[events.size() - 2];
    check(last.type == EventType::completed && finish.type == EventType::finish_crossed && last.tick == finish.tick,
          "completed carries the tick that produced it");
    // A race that ends on its last allowed tick completes, not faults.
    auto exact = plain;
    exact.maxTicks = ob ? ob->ticks : 1;
    auto c = make(exact);
    if (c) c->advance(100000);
    check(c && c->status() == SessionStatus::completed, "finish on the last allowed tick completes");
    auto short1 = plain;
    short1.maxTicks = ob ? ob->ticks - 1 : 1;
    auto d = make(short1);
    if (d) d->advance(100000);
    check(d && d->status() == SessionStatus::faulted, "one tick fewer faults");
}

void followerAtFinish() {
    auto input = straightTrack(2, 1, 300.5);  // Leader crosses the line mid-tick.
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].defaultSpeedMps = 12.0;
    plan.crews["crew.2"].defaultSpeedMps = 16.0;
    auto session = make(input, plan);
    if (!session) { check(false, "follower session"); return; }
    const Ruleset rules;
    bool apart = true, sawFinishTick = false;
    bool leaderWasRacing = true;
    while (session->status() == SessionStatus::ready || session->status() == SessionStatus::running) {
        session->advance(1);
        const auto view = session->view();
        // Check while the leader races and on the tick it finishes; after that
        // a finished crew is off the track (ADR-0008) and blocks nobody.
        if (leaderWasRacing) {
            const double gap = view.crews[0].progressMeters - view.crews[1].progressMeters;
            if (gap < rules.crewLengthMeters[0] + rules.followGapMeters - 1e-6) apart = false;
            if (view.crews[0].status == CrewStatus::finished) sawFinishTick = true;
        }
        leaderWasRacing = view.crews[0].status == CrewStatus::racing;
    }
    check(apart && sawFinishTick, "follower never ends inside a crew on the tick it finishes");
}

void planChecks() {
    auto plan = demoScript();
    check(policies::validateScriptedPlan(plan, fixtures::laneDemoInput()).empty(), "demo plan fits the race");
    plan.crews["crew.99"].defaultSpeedMps = 10.0;
    plan.crews["crew.1"].sectionSpeedMps["no.such.section"] = 10.0;
    plan.crews["crew.2"].defaultSpeedMps = -1.0;
    const auto issues = policies::validateScriptedPlan(plan, fixtures::laneDemoInput());
    check(issues.size() == 3 && std::all_of(issues.begin(), issues.end(), [](const ValidationIssue& i) {
              return i.code == IssueCode::invalidPolicy; }), "unknown crew, unknown section, negative speed rejected");
}

std::vector<RaceEvent> eventsOf(const RaceSession& s, EventType type, const std::string& crew = {}) {
    std::vector<RaceEvent> out;
    for (const auto& e : s.events())
        if (e.type == type && (crew.empty() || e.crewId == crew)) out.push_back(e);
    return out;
}

void runToEnd(RaceSession& s) {
    while (s.status() == SessionStatus::ready || s.status() == SessionStatus::running) s.advance(1);
}

void laneChangeBasics() {
    // One crew moves from lane 0 to lane 2 in two careful steps on a straight.
    auto input = straightTrack(1, 4);
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].sectionLane["straight"] = 2;
    Ruleset sure;
    auto s = make(input, plan, sure);
    if (!s) { check(false, "lane change session"); return; }
    runToEnd(*s);
    const auto started = eventsOf(*s, EventType::lane_change_started);
    const auto done = eventsOf(*s, EventType::lane_change_completed);
    check(started.size() == 2 && done.size() == 2, "two one-lane steps to reach lane 2");
    check(done.size() == 2 && done[0].lane == 1u && done[1].lane == 2u, "steps go 0 -> 1 -> 2");
    check(started.size() == 2 && done.size() == 2 && done[0].timeUs - started[0].timeUs == sure.laneChangeDurationUs,
          "a change lasts the ruleset duration");
    check(s->view().crews[0].lane == 2 && !s->view().crews[0].targetLane, "crew ends on lane 2");

    // Asking beyond the track edge fails with no_lane.
    plan.crews["crew.1"].sectionLane["straight"] = 0;
    auto edgeInput = straightTrack(1, 4);
    edgeInput.crews[0].startLane = 0;
    struct Outward final : ICrewPolicy {
        CrewIntent decide(const DecisionContext&) const override {
            CrewIntent i; i.targetSpeedMps = 15.0; i.laneChange = LaneChangeRequest{-1, LaneChangeMode::careful}; return i;
        }
    };
    auto edge = RaceSession::create(edgeInput, sure, std::make_shared<Outward>());
    if (edge.session) {
        edge.session->advance(3);
        const auto failed = eventsOf(*edge.session, EventType::lane_change_failed);
        check(!failed.empty() && failed[0].reason == "no_lane", "no lane inside lane 0");
    } else check(false, "edge session");

    // A section with fewer open lanes refuses a change into a closed lane.
    auto narrow = straightTrack(1, 4);
    narrow.track.sections[0].laneCount = 2;
    narrow.crews[0].startLane = 1;
    struct Inward final : ICrewPolicy {
        CrewIntent decide(const DecisionContext&) const override {
            CrewIntent i; i.targetSpeedMps = 15.0; i.laneChange = LaneChangeRequest{1, LaneChangeMode::careful}; return i;
        }
    };
    auto created = RaceSession::create(narrow, sure, std::make_shared<Inward>());
    auto n = std::move(created.session);
    if (n) {
        n->advance(3);
        const auto failed = eventsOf(*n, EventType::lane_change_failed);
        check(!failed.empty() && failed[0].reason == "lane_closed", "closed lane refused");
    } else check(false, "narrow session");

    // When the LaneChangeAttempt check says no, every attempt fails and costs speed.
    StubCheckSettings never;
    never.laneChangeSucceeds = false;
    policies::ScriptedPlan one;
    one.crews["crew.1"].sectionLane["straight"] = 1;
    auto f = make(straightTrack(1, 4), one, sure, never);
    if (f) {
        runToEnd(*f);
        const auto failed = eventsOf(*f, EventType::lane_change_failed);
        check(!failed.empty() && failed[0].reason == "failed" && eventsOf(*f, EventType::lane_change_started).empty(),
              "failed rolls never start a change");
        check(failed.size() >= 2 && failed[1].tick - failed[0].tick == sure.decisionRetryUs / input.tickDurationUs,
              "a failed attempt is retried after the retry delay");
    } else check(false, "failing session");
}

void carefulNeedsRoom() {
    // crew.2 sits right beside crew.1 on lane 1: crew.1 may not move over.
    auto input = straightTrack(2, 2, 400.0);
    input.crews[0].startLane = 0; input.crews[0].startRow = 0;
    input.crews[1].startLane = 1; input.crews[1].startRow = 0;
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].sectionLane["straight"] = 1;
    plan.crews["crew.1"].defaultSpeedMps = 15.0;
    plan.crews["crew.2"].defaultSpeedMps = 15.0;
    Ruleset sure;
    auto s = make(input, plan, sure);
    if (!s) { check(false, "careful session"); return; }
    s->advance(5);
    const auto failed = eventsOf(*s, EventType::lane_change_failed, "crew.1");
    check(!failed.empty() && failed[0].reason == "no_room", "careful change refused beside another crew");
    check(eventsOf(*s, EventType::lane_change_started).empty(), "no change starts without room");
}

void overtake() {
    // Fast crew behind a slow one in the same lane moves out and passes.
    auto input = straightTrack(2, 2, 600.0);
    input.crews[0].startLane = 0; input.crews[0].startRow = 0;
    input.crews[1].startLane = 0; input.crews[1].startRow = 1;
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].defaultSpeedMps = 11.0;
    plan.crews["crew.2"].defaultSpeedMps = 16.0;
    plan.crews["crew.2"].sectionLane["straight"] = 1;
    Ruleset sure;
    auto s = make(input, plan, sure);
    if (!s) { check(false, "overtake session"); return; }
    const Ruleset rules;
    bool apart = true;
    while (s->status() == SessionStatus::ready || s->status() == SessionStatus::running) {
        s->advance(1);
        const auto v = s->view();
        // While crew.2 still shares lane 0 with crew.1 it must stay behind it.
        const auto& a = v.crews[0];
        const auto& b = v.crews[1];
        const bool shared = a.status == CrewStatus::racing && b.status == CrewStatus::racing &&
                            (b.lane == 0 || b.targetLane == 0u);
        if (shared && b.progressMeters > a.progressMeters - rules.crewLengthMeters[0] - rules.followGapMeters + 1e-6 &&
            b.progressMeters < a.progressMeters) apart = false;
    }
    const auto out = s->outcome();
    check(out && out->classification[0].crewId == "crew.2", "fast crew passes after moving out");
    check(apart, "no overlap while the passing crew still occupies the shared lane");
}

void changingCrewBlocksBothLanes() {
    // crew.1 moves into lane 1 ahead of crew.2: crew.2 must hold back.
    auto input = straightTrack(2, 2, 500.0);
    input.crews[0].startLane = 0; input.crews[0].startRow = 0;
    input.crews[1].startLane = 1; input.crews[1].startRow = 2;
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].defaultSpeedMps = 10.0;
    plan.crews["crew.1"].sectionLane["straight"] = 1;
    plan.crews["crew.2"].defaultSpeedMps = 16.0;
    Ruleset sure;
    auto s = make(input, plan, sure);
    if (!s) { check(false, "both lanes session"); return; }
    bool blocked = false;
    while (s->status() == SessionStatus::ready || s->status() == SessionStatus::running) {
        s->advance(1);
        for (const auto& c : s->view().crews) if (c.crewId == "crew.2" && c.blocked) blocked = true;
    }
    check(!eventsOf(*s, EventType::lane_change_completed, "crew.1").empty(), "slow crew completed its change");
    check(blocked, "crew behind on the target lane is held back");
}

void laneChangeDeterminism() {
    auto plan = demoScript();
    plan.crews["crew.2"].sectionLane["straight.back"] = 3;
    plan.crews["crew.3"].sectionLane["straight.home"] = 0;
    plan.crews["crew.5"].sectionLane["straight.back"] = 1;
    plan.crews["crew.6"].sectionLane["turn.south"] = 2;
    auto run = [&](RaceInput in, std::uint64_t chunk) {
        auto s = make(std::move(in), plan);
        if (!s) return std::uint64_t{0};
        while (s->status() == SessionStatus::ready || s->status() == SessionStatus::running) s->advance(chunk);
        return s->digest();
    };
    auto reversed = fixtures::laneDemoInput();
    std::reverse(reversed.crews.begin(), reversed.crews.end());
    const auto a = run(fixtures::laneDemoInput(), 1000000);
    check(a != 0 && a == run(fixtures::laneDemoInput(), 3) && a == run(reversed, 1000000),
          "lane changes keep replay, chunking and order independence");
}

// Two crews side by side on lanes `a` and `b` of a long straight.
RaceInput sideBySide(std::uint32_t a, std::uint32_t b, double length = 600.0) {
    auto input = straightTrack(2, 4, length);
    input.crews[0].startLane = a; input.crews[0].startRow = 0;
    input.crews[1].startLane = b; input.crews[1].startRow = 0;
    return input;
}


void forcedIntoOccupied() {
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].sectionLane["straight"] = 1;
    plan.crews["crew.1"].laneChangeMode = LaneChangeMode::forced;
    plan.crews["crew.2"].defaultSpeedMps = 15.0;
    const Ruleset rules;
    auto s = make(sideBySide(0, 1), plan, rules, keepControl());
    if (!s) { check(false, "forced session"); return; }
    s->advance(5);
    const auto contacts = eventsOf(*s, EventType::contact);
    check(!eventsOf(*s, EventType::lane_change_started, "crew.1").empty(), "forced change starts beside a crew");
    check(contacts.size() == 1 && contacts[0].crewId == "crew.1" && contacts[0].otherCrewId == "crew.2" &&
          contacts[0].reason == "side" && contacts[0].severityMps >= FormulaSettings{}.sideContactTermMps,
          "forced change into an occupied slot is a side contact");
    const auto failed = eventsOf(*s, EventType::lane_change_failed, "crew.1");
    check(!failed.empty() && failed[0].reason == "contact" && s->view().crews[0].lane == 0 &&
          !s->view().crews[0].targetLane, "the intruder goes back to its own lane");
    auto backOff = keepControl();
    backOff.forcedSideEntry = ForcedSideEntryOutcome::backOff;
    auto clean = make(sideBySide(0, 1), plan, rules, backOff);
    if (clean) {
        clean->advance(5);
        const auto f = eventsOf(*clean, EventType::lane_change_failed, "crew.1");
        check(eventsOf(*clean, EventType::contact).empty() && !f.empty() && f[0].reason == "no_room",
              "without contact the intruder pulls back cleanly");
    } else check(false, "clean session");
}

void mergeConflict() {
    // Lanes 0 and 2 both change into lane 1 side by side.
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].sectionLane["straight"] = 1;
    plan.crews["crew.2"].sectionLane["straight"] = 1;
    // Stub: nobody notices, both go on, the pullback touches.
    auto s = make(sideBySide(0, 2), plan, {}, keepControl());
    if (!s) { check(false, "merge session"); return; }
    s->advance(30);
    const auto contacts = eventsOf(*s, EventType::contact);
    check(contacts.size() == 1 && contacts[0].reason == "merge", "both going on into one lane: one merge contact");
    const auto view = s->view();
    const bool oneWins = (view.crews[0].lane == 1) != (view.crews[1].lane == 1);
    check(oneWins, "exactly one crew gets the lane");

    // Both notice and both yield: both go back.
    auto yield = keepControl();
    yield.mergeNoticed = true;
    yield.mergeChoice = MergeAction::yield;
    auto y = make(sideBySide(0, 2), plan, {}, yield);
    if (y) {
        y->advance(3);
        const auto f1 = eventsOf(*y, EventType::lane_change_failed, "crew.1");
        const auto f2 = eventsOf(*y, EventType::lane_change_failed, "crew.2");
        check(!f1.empty() && !f2.empty() && f1[0].reason == "yielded" && f2[0].reason == "yielded" &&
              eventsOf(*y, EventType::contact).empty(), "both yield, no contact");
    } else check(false, "yield session");

    // A clean pullback: the loser returns with lost_merge. Level and equally
    // fast, the stub contest goes to the lower crewId.
    auto clean = keepControl();
    clean.mergePullbackContact = false;
    auto l = make(sideBySide(0, 2), plan, {}, clean);
    if (l) {
        l->advance(30);
        const auto f = eventsOf(*l, EventType::lane_change_failed, "crew.2");
        check(!f.empty() && f[0].reason == "lost_merge" && eventsOf(*l, EventType::contact).empty(),
              "the contest loser pulls back cleanly");
        check(l->view().crews[0].lane == 1 && l->view().crews[1].lane == 2, "the contest winner takes the lane");
    } else check(false, "clean merge session");
}

void stubAnswers() {
    // The stub's fixed answers, asked directly.
    const StubRaceChecks stub;
    MergeContestCheck contest;
    contest.first.speedMps = 10.0;
    contest.second.speedMps = 12.0;
    contest.firstLeadMeters = 2.0;
    check(stub.mergeContest(contest).winner == MergeWinner::first, "stub contest: the crew ahead wins");
    contest.firstLeadMeters = -2.0;
    check(stub.mergeContest(contest).winner == MergeWinner::second, "stub contest: from behind it loses");
    contest.firstLeadMeters = 0.0;
    check(stub.mergeContest(contest).winner == MergeWinner::second, "stub contest: level, the faster wins");
    contest.second.speedMps = 10.0;
    check(stub.mergeContest(contest).winner == MergeWinner::first, "stub contest: level and equal, the lower ID");
    MergeChoiceCheck choice;
    check(stub.mergeChoice(choice).action == MergeAction::keepGoing, "stub: an actor that did not notice keeps going");
    MergeCrewActionCheck crew;
    crew.driver = MergeAction::brake;
    crew.horses = MergeAction::keepGoing;
    check(stub.mergeCrewAction(crew).action == MergeAction::brake, "stub: the crew follows its driver");
    ControlLossCheck loss;
    loss.severityMps = 5.9;
    loss.innerLaneOpen = loss.outerLaneOpen = true;
    check(!stub.controlLoss(loss).loss, "stub: below the threshold control stays");
    loss.severityMps = 6.0;
    const auto lost = stub.controlLoss(loss).loss;
    check(lost && lost->durationUs == 2'000'000 && lost->drift == DriftSide::outer, "stub: 2 s, sliding outward");
    loss.outerLaneOpen = false;
    check(stub.controlLoss(loss).loss->drift == DriftSide::inner, "stub: inward when the outer lane is closed");
    ControlRecoveryCheck recovery;
    recovery.severityMps = 9.9;
    check(stub.controlRecovery(recovery).outcome == ControlRecoveryOutcome::regain, "stub: a softer contact regains");
    recovery.severityMps = 10.0;
    check(stub.controlRecovery(recovery).outcome == ControlRecoveryOutcome::wreck, "stub: a hard contact wrecks");
}

void controlLossAndWreck() {
    // Forced side contact that always costs control and always ends in a wreck.
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].sectionLane["straight"] = 1;
    plan.crews["crew.1"].laneChangeMode = LaneChangeMode::forced;
    auto checks = alwaysWreck();
    auto s = make(sideBySide(0, 1, 400.0), plan, {}, checks);
    if (!s) { check(false, "wreck session"); return; }
    runToEnd(*s);
    const auto lost = eventsOf(*s, EventType::control_lost);
    const auto wrecks = eventsOf(*s, EventType::crew_wrecked);
    check(lost.size() == 2, "both crews in a hard contact lose control");
    check(wrecks.size() == 2 && wrecks[0].reason == "control", "loss of control ends in a wreck");
    check(!lost.empty() && !wrecks.empty() && wrecks[0].incidentId == lost[0].incidentId,
          "wreck carries the incident of the contact");
    const auto out = s->outcome();
    check(out && out->classification.size() == 2 && out->classification[0].status == CrewStatus::dnf &&
          out->classification[0].dnfReason == DnfReason::wreck && !out->classification[0].place &&
          !out->classification[0].finishTimeUs, "wrecked crews are DNF without place or time");
    bool spanOk = true;
    for (std::size_t i = 0; i < lost.size() && i < wrecks.size(); ++i) {
        const auto span = wrecks[i].timeUs - lost[i].timeUs;
        if (span < checks.controlLossUs || span > checks.controlLossUs + 100'000) spanOk = false;
    }
    check(spanOk, "loss of control lasts the time the ControlLoss check gave");

    // Regain instead of wreck when the ControlRecovery check says so. Here
    // crew.1 forces in only once, at the start.
    struct OnceForced final : ICrewPolicy {
        CrewIntent decide(const DecisionContext& c) const override {
            CrewIntent i;
            i.targetSpeedMps = 15.0;
            if (c.tick == 0 && c.crewId == "crew.1") i.laneChange = LaneChangeRequest{1, LaneChangeMode::forced};
            return i;
        }
    };
    checks.wreckFromSeverityMps = 1e9;
    auto created = RaceSession::create(sideBySide(0, 1, 400.0), {}, std::make_shared<OnceForced>(),
                                       std::make_shared<StubRaceChecks>(checks));
    auto r = std::move(created.session);
    if (r) {
        runToEnd(*r);
        check(eventsOf(*r, EventType::control_regained).size() >= 2 && eventsOf(*r, EventType::crew_wrecked).empty() &&
              r->outcome().has_value(), "crews regain control and finish");
    } else check(false, "regain session");
}

void debrisIsAvoidedOrHit() {
    // crew.1 forces into lane 3 beside crew.2: both wreck there, leaving debris
    // on lanes 2 and 3. crew.3 follows on lane 2.
    auto input = straightTrack(3, 4, 800.0);
    input.crews[0].startLane = 2; input.crews[0].startRow = 0;
    input.crews[1].startLane = 3; input.crews[1].startRow = 0;
    input.crews[2].startLane = 2; input.crews[2].startRow = 3;
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].sectionLane["straight"] = 3;
    plan.crews["crew.1"].laneChangeMode = LaneChangeMode::forced;
    plan.crews["crew.3"].defaultSpeedMps = 12.0;
    auto s = make(input, plan, {}, alwaysWreck());
    if (!s) { check(false, "debris session"); return; }
    runToEnd(*s);
    const auto wrecks = eventsOf(*s, EventType::crew_wrecked);
    check(wrecks.size() == 2, "two crews wreck");
    const auto out = s->outcome();
    bool crew3Done = false;
    if (out) for (const auto& c : out->classification) if (c.crewId == "crew.3") crew3Done = c.status == CrewStatus::finished;
    check(out.has_value() && crew3Done, "the crew behind gets around the debris and finishes");
    check(!eventsOf(*s, EventType::lane_change_started, "crew.3").empty() &&
          eventsOf(*s, EventType::contact, "crew.3").empty(), "the crew behind changed lanes to avoid debris");

    // When the ObstacleNotice check says it did not see the debris, crew.3 runs on into it.
    auto blind = alwaysWreck();
    blind.obstacleNoticed = false;
    auto b = make(input, plan, {}, blind);
    if (!b) { check(false, "blind debris session"); return; }
    runToEnd(*b);
    const auto hits = eventsOf(*b, EventType::contact, "crew.3");
    check(!hits.empty() && hits[0].reason == "obstacle", "a crew that did not see the debris hits it");
}

void narrowSection() {
    // Four lanes, then a section with two open lanes.
    auto input = straightTrack(1, 4, 200.0);
    input.track.laps = 1;
    input.track.sections = {{"wide", SectionKind::straight, 150.0, 4, 0.0, 0.0},
                            {"neck", SectionKind::narrow, 60.0, 2, 0.0, 0.0},
                            {"exit", SectionKind::straight, 100.0, 4, 0.0, 0.0}};
    input.crews[0].startLane = 3;
    auto s = make(input, {}, Ruleset{});
    if (!s) { check(false, "narrow session"); return; }
    runToEnd(*s);
    check(s->status() == SessionStatus::completed && eventsOf(*s, EventType::crew_wrecked).empty() &&
          eventsOf(*s, EventType::lane_change_completed).size() >= 2, "crew moves in before the narrowing");

    // It cannot change lanes and the driver does not react in time: wreck at the narrowing.
    StubCheckSettings stuck;
    stuck.laneChangeSucceeds = false;
    auto late = stuck;
    late.narrowingReactsInTime = false;
    auto w = make(input, {}, {}, late);
    if (!w) { check(false, "narrow wreck session"); return; }
    runToEnd(*w);
    const auto wrecks = eventsOf(*w, EventType::crew_wrecked);
    check(wrecks.size() == 1 && wrecks[0].reason == "narrow", "too late for the narrowing is a wreck");

    // It cannot change lanes but brakes normally: it stops and waits.
    auto stop = input;
    stop.maxTicks = 600;
    auto st = make(stop, {}, {}, stuck);
    if (!st) { check(false, "narrow wait session"); return; }
    runToEnd(*st);
    const auto v = st->view();
    check(st->status() == SessionStatus::faulted && v.crews[0].sectionIndex == 0 && v.crews[0].speedMps < 0.5 &&
          eventsOf(*st, EventType::crew_wrecked).empty(), "a crew that cannot get out stops before the narrowing");
}

// Test checks: the stub, with the LaneChangeAttempt answer and a call log
// replaced. Counters are mutable: the session only calls the checks from one thread.
class RecordingChecks final : public IRaceChecks {
public:
    explicit RecordingChecks(StubCheckSettings settings = {}, bool failOnTurn = false)
        : stub_(settings), failOnTurn_(failOnTurn) {}
    mutable std::map<std::string, int> calls;
    mutable std::vector<bool> attemptsOnTurn;

    LaneChangeAttemptAnswer laneChangeAttempt(const LaneChangeAttemptCheck& c) const override {
        ++calls["laneChangeAttempt"];
        attemptsOnTurn.push_back(c.onTurn);
        if (failOnTurn_ && c.onTurn) return {false};
        return stub_.laneChangeAttempt(c);
    }
    ForcedSideEntryAnswer forcedSideEntry(const ForcedSideEntryCheck& c) const override {
        ++calls["forcedSideEntry"]; return stub_.forcedSideEntry(c);
    }
    MergeNoticeAnswer mergeNotice(const MergeNoticeCheck& c) const override {
        ++calls[c.actor == CrewActor::driver ? "mergeNotice.driver" : "mergeNotice.horses"]; return stub_.mergeNotice(c);
    }
    MergeChoiceAnswer mergeChoice(const MergeChoiceCheck& c) const override {
        ++calls["mergeChoice"]; return stub_.mergeChoice(c);
    }
    MergeCrewActionAnswer mergeCrewAction(const MergeCrewActionCheck& c) const override {
        ++calls["mergeCrewAction"]; return stub_.mergeCrewAction(c);
    }
    MergeContestAnswer mergeContest(const MergeContestCheck& c) const override {
        ++calls["mergeContest"]; return stub_.mergeContest(c);
    }
    MergePullbackAnswer mergePullback(const MergePullbackCheck& c) const override {
        ++calls["mergePullback"]; return stub_.mergePullback(c);
    }
    NarrowingApproachAnswer narrowingApproach(const NarrowingApproachCheck& c) const override {
        ++calls["narrowingApproach"]; return stub_.narrowingApproach(c);
    }
    ObstacleNoticeAnswer obstacleNotice(const ObstacleNoticeCheck& c) const override {
        ++calls["obstacleNotice"]; return stub_.obstacleNotice(c);
    }
    SlideContactAnswer slideContact(const SlideContactCheck& c) const override {
        ++calls["slideContact"]; return stub_.slideContact(c);
    }
    ControlLossAnswer controlLoss(const ControlLossCheck& c) const override {
        ++calls["controlLoss"]; return stub_.controlLoss(c);
    }
    ControlRecoveryAnswer controlRecovery(const ControlRecoveryCheck& c) const override {
        ++calls["controlRecovery"]; return stub_.controlRecovery(c);
    }
    RegainBlockedAnswer regainBlocked(const RegainBlockedCheck& c) const override {
        ++calls["regainBlocked"]; return stub_.regainBlocked(c);
    }
    RegainLaneAnswer regainLane(const RegainLaneCheck& c) const override {
        ++calls["regainLane"]; return stub_.regainLane(c);
    }
    AggressionAnswer aggression(const AggressionCheck& c) const override {
        ++calls["aggression"]; return stub_.aggression(c);
    }
    ComponentFailureAnswer componentFailure(const ComponentFailureCheck& c) const override {
        ++calls["componentFailure"]; return stub_.componentFailure(c);
    }
    InjuryAnswer injury(const InjuryCheck& c) const override {
        ++calls["injury"]; return stub_.injury(c);
    }
    FatalOutcomeAnswer fatalOutcome(const FatalOutcomeCheck& c) const override {
        ++calls["fatalOutcome"]; return stub_.fatalOutcome(c);
    }
    HorseInitiativeAnswer horseInitiative(const HorseInitiativeCheck& c) const override {
        ++calls["horseInitiative"]; return stub_.horseInitiative(c);
    }
    RaceStoppageAnswer raceStoppage(const RaceStoppageCheck& c) const override {
        ++calls["raceStoppage"]; return stub_.raceStoppage(c);
    }
    RoughGroundAnswer roughGround(const RoughGroundCheck& c) const override {
        ++calls["roughGround"]; return stub_.roughGround(c);
    }
    TrackObstacleNoticeAnswer trackObstacleNotice(const TrackObstacleNoticeCheck& c) const override {
        ++calls["trackObstacleNotice"]; return stub_.trackObstacleNotice(c);
    }
    ObstacleCrossingAnswer obstacleCrossing(const ObstacleCrossingCheck& c) const override {
        ++calls["obstacleCrossing"]; return stub_.obstacleCrossing(c);
    }

private:
    StubRaceChecks stub_;
    bool failOnTurn_;
};

void turnRisk() {
    // The LaneChangeAttempt check knows a change starts on a turn; a rule that
    // refuses turns keeps the crew in its lane there.
    auto input = straightTrack(1, 4, 300.0);
    input.track.sections = {{"bend", SectionKind::turn, 300.0, 4, 200.0, 1.5}};
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].sectionLane["bend"] = 1;
    auto checks = std::make_shared<RecordingChecks>(StubCheckSettings{}, true);
    auto s = makeWith(input, plan, {}, checks);
    if (!s) { check(false, "turn risk session"); return; }
    s->advance(200);
    check(!checks->attemptsOnTurn.empty() &&
              std::all_of(checks->attemptsOnTurn.begin(), checks->attemptsOnTurn.end(), [](bool t) { return t; }),
          "a change on a turn reaches the check marked as on a turn");
    check(eventsOf(*s, EventType::lane_change_started).empty() && eventsOf(*s, EventType::lane_change_failed).size() > 3,
          "a refused attempt on the turn keeps the crew in its lane");
}

void checkPointsAreAsked() {
    // Merge: each crew asks notice and choice for driver and horses, then the
    // crew action; both go on, so contest and pullback are asked once.
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].sectionLane["straight"] = 1;
    plan.crews["crew.2"].sectionLane["straight"] = 1;
    auto merge = std::make_shared<RecordingChecks>(keepControl());
    auto s = makeWith(sideBySide(0, 2), plan, {}, merge);
    if (!s) { check(false, "check points session"); return; }
    s->advance(3);
    auto& c = merge->calls;
    check(c["mergeNotice.driver"] == 2 && c["mergeNotice.horses"] == 2 && c["mergeChoice"] == 4 &&
          c["mergeCrewAction"] == 2 && c["mergeContest"] == 1 && c["mergePullback"] == 1,
          "a merge asks notice and choice of drivers and horses, then crew action, contest and pullback");
    check(c["controlLoss"] == 2, "the pullback contact asks ControlLoss for both crews");

    // Forced side entry, loss of control and recovery.
    policies::ScriptedPlan forced;
    forced.crews["crew.1"].sectionLane["straight"] = 1;
    forced.crews["crew.1"].laneChangeMode = LaneChangeMode::forced;
    auto wreck = std::make_shared<RecordingChecks>(alwaysWreck());
    auto w = makeWith(sideBySide(0, 1, 400.0), forced, {}, wreck);
    if (!w) { check(false, "check points wreck session"); return; }
    runToEnd(*w);
    check(wreck->calls["forcedSideEntry"] == 1 && wreck->calls["controlLoss"] == 2 &&
          wreck->calls["controlRecovery"] == 2, "forced entry, control loss and recovery are asked");
}

// Generated races (fixed seed): no overlap in a lane outside side contacts,
// finite non-negative speeds, termination, and replay across chunking.
void invariantSweep() {
    auto rng = makeStream(20261221, RngDomain::decision, "sweep", 0);
    auto pick = [&](std::uint32_t n) { return static_cast<std::uint32_t>(rng.nextU32() % n); };
    const Ruleset rules;
    int created = 0, overlaps = 0, badNumbers = 0, replayBreaks = 0, unfinished = 0;
    for (int run = 0; run < 200; ++run) {
        const unsigned lanes = 1 + pick(5);
        const unsigned crewCount = 2 + pick(7);
        RaceInput input = fixtures::laneDemoInput(Category::one, crewCount);
        input.seed = rng.nextU32();
        input.track.laps = 1 + pick(2);
        input.track.laneCount = lanes;
        input.track.sections.clear();
        const unsigned sections = 2 + pick(4);
        for (unsigned k = 0; k < sections; ++k) {
            TrackSection section;
            section.sectionId = "s" + std::to_string(k);
            section.lengthMeters = 60.0 + pick(200);
            section.laneCount = lanes;
            const auto kind = pick(3);
            if (kind == 1) {
                section.kind = SectionKind::turn;
                section.innerRadiusMeters = 20.0 + pick(40);
                section.laneSpacingMeters = 1.5;
            } else if (kind == 2 && k > 0 && lanes > 1) {
                section.kind = SectionKind::narrow;
                section.laneCount = 1 + pick(lanes - 1);
            }
            input.track.sections.push_back(section);
        }
        std::set<std::pair<std::uint32_t, std::uint32_t>> slots;
        for (unsigned c = 0; c < crewCount; ++c) {
            std::pair<std::uint32_t, std::uint32_t> slot;
            do slot = {pick(crewCount), pick(lanes)}; while (!slots.insert(slot).second);
            input.crews[c].startRow = slot.first;
            input.crews[c].startLane = slot.second;
        }
        input.maxTicks = 6000;
        policies::ScriptedPlan plan;
        for (const auto& crew : input.crews) {
            auto& script = plan.crews[crew.crewId];
            script.defaultSpeedMps = 10.0 + pick(8);
            script.laneChangeMode = pick(3) == 0 ? LaneChangeMode::forced : LaneChangeMode::careful;
            for (const auto& section : input.track.sections)
                if (pick(2) == 0) script.sectionLane[section.sectionId] = pick(lanes);
        }
        StubCheckSettings stub;
        stub.laneChangeSucceeds = pick(5) != 0;
        stub.forcedSideEntry = pick(2) == 0 ? ForcedSideEntryOutcome::contact : ForcedSideEntryOutcome::backOff;
        stub.mergeNoticed = pick(2) == 0;
        stub.mergeChoice = static_cast<MergeAction>(pick(3));
        stub.mergePullbackContact = pick(2) == 0;
        stub.obstacleNoticed = pick(4) != 0;
        stub.narrowingReactsInTime = pick(4) != 0;
        stub.controlLossFromSeverityMps = 2.0 + pick(8);
        stub.wreckFromSeverityMps = 4.0 + pick(10);
        auto s = make(input, plan, rules, stub);
        if (!s) continue;
        ++created;
        const auto& track = s->track();
        const double length = crewLength(rules, input.category);
        while (s->status() == SessionStatus::ready || s->status() == SessionStatus::running) {
            s->advance(1);
            const auto v = s->view();
            for (const auto& c : v.crews)
                if (!std::isfinite(c.speedMps) || c.speedMps < 0.0 || !std::isfinite(c.progressMeters)) ++badNumbers;
            for (std::uint32_t lane = 0; lane < lanes; ++lane) {
                for (std::size_t i = 0; i < v.crews.size(); ++i) {
                    for (std::size_t j = i + 1; j < v.crews.size(); ++j) {
                        const auto& a = v.crews[i];
                        const auto& b = v.crews[j];
                        if (a.status != CrewStatus::racing || b.status != CrewStatus::racing) continue;
                        if (a.lane != lane || b.lane != lane || a.targetLane || b.targetLane || a.driftLane || b.driftLane) continue;
                        if (a.controlLost || b.controlLost) continue;
                        const double lap = track.lapLength(lane);
                        const double pa = track.laneSectionStart(a.sectionIndex, lane) + a.sectionFraction * track.laneLength(a.sectionIndex, lane);
                        const double pb = track.laneSectionStart(b.sectionIndex, lane) + b.sectionFraction * track.laneLength(b.sectionIndex, lane);
                        const double d = std::fmod(std::fabs(pa - pb), lap);
                        if (std::min(d, lap - d) < length - 1e-6) ++overlaps;
                    }
                }
            }
        }
        if (s->status() != SessionStatus::completed) ++unfinished;
        auto again = make(input, plan, rules, stub);
        if (again) {
            while (again->status() == SessionStatus::ready || again->status() == SessionStatus::running) again->advance(1000000);
            if (again->digest() != s->digest()) ++replayBreaks;
        }
    }
    std::cerr << "  sweep: " << created << " races, " << unfinished << " stopped by the tick guard\n";
    check(created > 100, "the sweep creates most generated races");
    check(overlaps == 0, "no two crews overlap in a lane outside a side contact");
    check(badNumbers == 0, "speeds and progress stay finite and non-negative");
    check(replayBreaks == 0, "generated races replay with the same digest in one chunk");
}

void catchUpIsTimestepStable() {
    // A fast crew catches a slow one in its lane from many starting gaps: it
    // brakes in time at dt 0.1 s and 0.05 s alike, with no rear contact.
    int contacts[2]{};
    const std::uint32_t dts[2]{100'000, 50'000};
    for (int k = 0; k < 2; ++k) {
        for (int row = 1; row <= 20; ++row) {
            auto input = straightTrack(2, 1, 900.0);
            input.tickDurationUs = dts[k];
            input.maxTicks = 40000;
            input.crews[0].startRow = 0;
            input.crews[1].startRow = static_cast<std::uint32_t>(row);
            policies::ScriptedPlan plan;
            plan.crews["crew.1"].defaultSpeedMps = 2.0 + 0.02 * row;
            plan.crews["crew.2"].defaultSpeedMps = 18.0;
            auto s = make(input, plan);
            if (!s) continue;
            runToEnd(*s);
            contacts[k] += static_cast<int>(eventsOf(*s, EventType::contact).size());
        }
    }
    check(contacts[0] == 0 && contacts[1] == 0, "catching a slower crew brakes in time at both time steps");
}

void reviewEdgeCases() {
    // A ControlLoss answer far beyond the race is clamped: no overflow, and the
    // crew stays out of control (with its slide) until the tick guard.
    struct HugeLoss final : StubRaceChecks {
        HugeLoss() : StubRaceChecks([] { StubCheckSettings c; c.controlLossFromSeverityMps = 0.0; return c; }()) {}
        ControlLossAnswer controlLoss(const ControlLossCheck&) const override {
            return {ControlLoss{std::numeric_limits<std::int64_t>::max(), DriftSide::outer}};
        }
    };
    policies::ScriptedPlan forced;
    forced.crews["crew.1"].sectionLane["straight"] = 1;
    forced.crews["crew.1"].laneChangeMode = LaneChangeMode::forced;
    auto input = sideBySide(0, 1, 400.0);
    input.maxTicks = 300;
    auto h = makeWith(input, forced, {}, std::make_shared<HugeLoss>());
    if (!h) { check(false, "huge loss session"); return; }
    runToEnd(*h);
    const auto v = h->view();
    check(h->status() == SessionStatus::faulted && v.crews[0].controlLost && v.crews[0].driftLane.has_value() &&
          eventsOf(*h, EventType::control_regained).empty(), "a huge loss of control is clamped and stays coherent");

    // A careful change into a lane that closes before the change can be done is refused.
    struct OutwardAtWide final : ICrewPolicy {
        CrewIntent decide(const DecisionContext& c) const override {
            CrewIntent i;
            i.targetSpeedMps = 15.0;
            if (c.sectionId == "wide" && c.lane == 1) i.laneChange = LaneChangeRequest{1, LaneChangeMode::careful};
            return i;
        }
    };
    auto narrow = straightTrack(1, 4, 200.0);
    narrow.track.sections = {{"run", SectionKind::straight, 200.0, 4, 0.0, 0.0},
                             {"wide", SectionKind::straight, 15.0, 4, 0.0, 0.0},
                             {"neck", SectionKind::narrow, 60.0, 2, 0.0, 0.0}};
    narrow.crews[0].startLane = 1;
    auto created = RaceSession::create(narrow, {}, std::make_shared<OutwardAtWide>());
    if (!created.session) { check(false, "lane closing session"); return; }
    runToEnd(*created.session);
    const auto failed = eventsOf(*created.session, EventType::lane_change_failed);
    check(!failed.empty() && failed[0].reason == "lane_closing" &&
          eventsOf(*created.session, EventType::crew_wrecked).empty() &&
          created.session->status() == SessionStatus::completed, "no change into a lane that closes before it is done");

    // Running into debris from the side: severity is the speed relative to the
    // debris plus the side term, and the racing crew is the one that ran in.
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].sectionLane["straight"] = 1;
    plan.crews["crew.1"].laneChangeMode = LaneChangeMode::forced;
    auto input3 = straightTrack(3, 4, 800.0);
    input3.crews[0].startLane = 0; input3.crews[0].startRow = 0;
    input3.crews[1].startLane = 1; input3.crews[1].startRow = 0;
    input3.crews[2].startLane = 2; input3.crews[2].startRow = 2;
    plan.crews["crew.3"].sectionLane["straight"] = 1;
    plan.crews["crew.3"].laneChangeMode = LaneChangeMode::forced;
    auto blind = alwaysWreck();
    blind.obstacleNoticed = false;
    auto d = make(input3, plan, {}, blind);
    if (!d) { check(false, "side debris session"); return; }
    runToEnd(*d);
    std::map<std::string, std::int64_t> wreckedAt;
    for (const auto& e : eventsOf(*d, EventType::crew_wrecked)) wreckedAt[e.crewId] = e.timeUs;
    bool wreckRanIn = false;
    for (const auto& e : eventsOf(*d, EventType::contact)) {
        const auto it = wreckedAt.find(e.crewId);
        if (it != wreckedAt.end() && it->second <= e.timeUs) wreckRanIn = true;
    }
    check(!wreckedAt.empty(), "the side debris scenario has a wreck");
    check(!wreckRanIn, "debris is never reported as running into a crew");
}

void slideAndRegain() {
    // crew.1 forces into crew.2 once; both lose control and slide (stub: outward
    // when open). After control returns each is in the lane it slid into.
    struct OnceForced final : ICrewPolicy {
        CrewIntent decide(const DecisionContext& c) const override {
            CrewIntent i;
            i.targetSpeedMps = 15.0;
            if (c.tick == 0 && c.crewId == "crew.1") i.laneChange = LaneChangeRequest{1, LaneChangeMode::forced};
            return i;
        }
    };
    StubCheckSettings settings;
    settings.controlLossFromSeverityMps = 0.0;
    settings.wreckFromSeverityMps = 1e9;
    auto created = RaceSession::create(sideBySide(0, 1, 400.0), {},
                                       portsOf(std::make_shared<OnceForced>(), std::make_shared<StubRaceChecks>(settings), nullptr));
    auto s = std::move(created.session);
    if (!s) { check(false, "slide session"); return; }
    runToEnd(*s);
    const auto lost = eventsOf(*s, EventType::control_lost);
    const auto back = eventsOf(*s, EventType::control_regained);
    bool sameLane = lost.size() == 2 && back.size() == 2;
    for (std::size_t k = 0; sameLane && k < 2; ++k) sameLane = lost[k].lane && back[k].lane == lost[k].lane;
    check(sameLane, "after regaining control a crew stays in the lane it slid into");
    check(s->status() == SessionStatus::completed, "the race completes after the slides");

    // The SlideContact check: three crews side by side; crew.2 slides into
    // lane 2 where crew.3 runs alongside. When crew.3 gets out of the way
    // there is no contact with it.
    auto three = straightTrack(3, 3, 500.0);
    three.crews[0].startLane = 0; three.crews[0].startRow = 0;
    three.crews[1].startLane = 1; three.crews[1].startRow = 0;
    three.crews[2].startLane = 2; three.crews[2].startRow = 0;
    auto dodge = settings;
    dodge.slideContact = false;
    auto withSlides = [&](StubCheckSettings c) {
        auto r = RaceSession::create(three, {}, portsOf(std::make_shared<OnceForced>(),
                                                             std::make_shared<StubRaceChecks>(c), nullptr));
        if (r.session) runToEnd(*r.session);
        return std::move(r.session);
    };
    auto hit = withSlides(settings);
    auto miss = withSlides(dodge);
    if (!hit || !miss) { check(false, "slide contact sessions"); return; }
    auto contactsWith3 = [&](const RaceSession& r) {
        std::size_t n = 0;
        for (const auto& e : eventsOf(r, EventType::contact)) n += e.otherCrewId == "crew.3" || e.crewId == "crew.3";
        return n;
    };
    check(contactsWith3(*hit) > 0 && contactsWith3(*miss) == 0, "the SlideContact check decides whether a slide touches");
}

void formulasArePorts() {
    // The ControlLossSpeed formula sets how far speed falls without control.
    policies::ScriptedPlan forced;
    forced.crews["crew.1"].sectionLane["straight"] = 1;
    forced.crews["crew.1"].laneChangeMode = LaneChangeMode::forced;
    StubCheckSettings settings;
    settings.controlLossFromSeverityMps = 0.0;
    settings.wreckFromSeverityMps = 1e9;
    settings.controlLossUs = 3'000'000;
    auto lowest = [&](double keep) {
        FormulaSettings f;
        f.controlLossKeep = keep;
        auto r = RaceSession::create(sideBySide(0, 1, 400.0), {},
                                     portsOf(pace(forced), std::make_shared<StubRaceChecks>(settings),
                                                  std::make_shared<BaselineFormulas>(f)));
        double low = 1e9;
        if (!r.session) return low;
        for (int k = 0; k < 40; ++k) {
            r.session->advance(1);
            for (const auto& c : r.session->view().crews)
                if (c.crewId == "crew.2" && c.controlLost) low = std::min(low, c.speedMps);
        }
        return low;
    };
    const double half = lowest(0.5);
    const double none = lowest(0.0);
    check(half < 1e9 && none < half && none < 0.5, "the ControlLossSpeed formula sets the speed without control");
}

// ---- P3: crew performance -------------------------------------------------

// One crew alone on a straight of the given length (schema 3, average actors).
RaceInput soloStraight(double length, Category category = Category::one) {
    auto input = fixtures::actorsDemoInput(category, 1);
    input.track.laps = 1;
    input.track.laneCount = 1;
    input.track.sections = {{"run", SectionKind::straight, length - 300.0, 1, 0.0, 0.0},
                            {"last", SectionKind::straight, 300.0, 1, 0.0, 0.0}};
    input.crews[0].startLane = 0;
    input.maxTicks = 100000;
    for (auto& c : input.characters) { c.attributes = {}; c.skills.clear(); c.traits.clear(); }
    input.crews[0].frameTypeId = "frame.light";
    return input;
}

struct SoloResult { double seconds{}; std::vector<double> stamina; };

SoloResult runSolo(const RaceInput& input, double pace, double lastPace) {
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].defaultSpeedMps = pace;
    plan.crews["crew.1"].sectionSpeedMps["last"] = lastPace;
    auto s = make(input, plan);
    SoloResult out;
    if (!s) return out;
    runToEnd(*s);
    const auto o = s->outcome();
    if (!o || !o->classification[0].finishTimeUs) return out;
    out.seconds = *o->classification[0].finishTimeUs / 1e6;
    const auto view = s->view();
    for (const auto& a : view.crews[0].actors) out.stamina.push_back(a.stamina);
    return out;
}

void performanceDirections() {
    // Stronger and more agile horses finish a sprint sooner.
    auto weak = soloStraight(800.0);
    auto strong = soloStraight(800.0);
    for (auto& c : weak.characters) if (c.role == ActorRole::horse) { c.attributes.strength = 2; c.attributes.agility = 2; }
    for (auto& c : strong.characters) if (c.role == ActorRole::horse) { c.attributes.strength = 5; c.attributes.agility = 5; }
    const auto w = runSolo(weak, 30.0, 30.0);
    const auto s = runSolo(strong, 30.0, 30.0);
    check(w.seconds > 0 && s.seconds > 0 && s.seconds < w.seconds, "stronger horses finish a sprint sooner");

    // Higher endurance spends less Stamina at the same pace.
    auto low = soloStraight(1200.0);
    auto high = soloStraight(1200.0);
    for (auto& c : low.characters) c.attributes.endurance = 2;
    for (auto& c : high.characters) c.attributes.endurance = 5;
    const auto l = runSolo(low, 14.0, 14.0);
    const auto h = runSolo(high, 14.0, 14.0);
    check(l.stamina.size() == 2 && h.stamina.size() == 2 && h.stamina[1] > l.stamina[1] && h.stamina[0] > l.stamina[0],
          "higher endurance keeps more Stamina for horse and driver");

    // Constant maximum pace is not always best: on a long run a managed pace
    // with a final push beats flat out.
    const auto flat = runSolo(soloStraight(2200.0), 18.0, 18.0);
    const auto managed = runSolo(soloStraight(2200.0), 15.0, 18.0);
    check(flat.seconds > 0 && managed.seconds > 0 && managed.seconds < flat.seconds,
          "a managed pace beats flat out on a long run");
    check(!flat.stamina.empty() && flat.stamina[1] < 1.0, "flat out runs the horse out of Stamina");

    // A strong team with one weak horse is worse than a team of the same mean.
    auto mixed = soloStraight(800.0, Category::four);
    auto even = soloStraight(800.0, Category::four);
    int k = 0;
    for (auto& c : mixed.characters) if (c.role == ActorRole::horse) c.attributes.strength = c.attributes.agility = (k++ == 0 ? 1 : 6);
    for (auto& c : even.characters) if (c.role == ActorRole::horse) { c.attributes.strength = 5; c.attributes.agility = 5; }
    // Means: mixed (1 + 6 + 6 + 6) / 4 = 4.75 < 5 even, but the weak link costs more than that gap.
    auto evenLower = even;
    k = 0;
    for (auto& c : evenLower.characters) if (c.role == ActorRole::horse) { c.attributes.strength = c.attributes.agility = (k++ == 0 ? 4 : 5); }
    const auto m = runSolo(mixed, 30.0, 30.0);
    const auto e = runSolo(evenLower, 30.0, 30.0);
    check(m.seconds > 0 && e.seconds > 0 && m.seconds > e.seconds, "one weak horse holds back a strong team");

    // Driving skill: more coordination for four horses and better handling.
    auto team = fixtures::actorsDemoInput(Category::four, 1);
    for (auto& c : team.characters) c.skills.clear();
    auto skilled = team;
    for (auto& c : skilled.characters) if (c.role == ActorRole::driver) c.skills["driving"] = 6;
    auto a = make(team);
    auto b = make(skilled);
    if (a && b) {
        a->advance(1);
        b->advance(1);
        const auto va = a->view().crews[0];
        const auto vb = b->view().crews[0];
        check(vb.coordination > va.coordination && vb.handling > va.handling, "driving skill raises coordination and handling");
        check(va.coordination < 1.0, "four horses lose a little coordination without driving skill");
    } else check(false, "skill sessions");
}

void equipmentAndCondition() {
    // A heavier frame accelerates more slowly; drag lowers top speed.
    auto light = soloStraight(400.0);
    auto heavy = soloStraight(400.0);
    heavy.crews[0].frameTypeId = "frame.heavy";
    const auto l = runSolo(light, 30.0, 30.0);
    const auto h = runSolo(heavy, 30.0, 30.0);
    check(l.seconds > 0 && h.seconds > l.seconds, "a heavier frame is slower off the line");

    // A contact wears the components; worn equipment lowers top speed.
    policies::ScriptedPlan forced;
    forced.crews["crew.1"].sectionLane["straight"] = 1;
    forced.crews["crew.1"].laneChangeMode = LaneChangeMode::forced;
    auto input = sideBySide(0, 1, 400.0);
    auto s = make(input, forced, {}, keepControl());
    if (!s) { check(false, "wear session"); return; }
    s->advance(3);
    const auto v = s->view();
    check(v.crews[0].frameCondition < 1.0 && v.crews[1].harnessCondition < 1.0, "a contact wears both crews' components");
    FormulaSettings f;
    BaselineFormulas formulas(f);
    CrewCapabilityInput in;
    in.horses = {{18.0, 2.5}};
    ActorProfile driver;
    driver.role = ActorRole::driver;
    ComponentProfile harness, gear;
    harness.kind = ComponentKind::harness;
    gear.kind = ComponentKind::running_gear;
    in.driver = &driver;
    in.harness = &harness;
    in.runningGear = &gear;
    const auto fresh = formulas.crewCapability(in);
    harness.condition = 0.2;
    gear.condition = 0.2;
    const auto worn = formulas.crewCapability(in);
    check(worn.topSpeedMps < fresh.topSpeedMps && worn.accelerationMps2 < fresh.accelerationMps2,
          "worn harness and running gear lower top speed and acceleration");
}

void staminaAccounting() {
    // Stamina falls only with motion and is reported in the outcome.
    auto input = fixtures::actorsDemoInput(Category::two, 4);
    auto s = make(input, demoScript());
    if (!s) { check(false, "stamina session"); return; }
    const auto start = s->view();
    runToEnd(*s);
    const auto end = s->view();
    const auto out = s->outcome();
    bool fell = true, matches = out.has_value();
    for (std::size_t i = 0; i < end.crews.size(); ++i)
        for (std::size_t j = 0; j < end.crews[i].actors.size(); ++j) {
            const auto& a = end.crews[i].actors[j];
            if (!(a.stamina < start.crews[i].actors[j].stamina) || a.stamina < 0.0) fell = false;
            if (out) for (const auto& f : out->actors) if (f.characterId == a.characterId && f.finalStamina != a.stamina) matches = false;
        }
    check(fell, "every actor spends Stamina in a race and none goes negative");
    check(matches, "the outcome reports each actor's final Stamina");

    // A series over one parameter: horse strength 1..6 gives finish times that
    // never get worse as strength rises (the seed changes nothing yet: the
    // stub checks roll no dice).
    double last = 1e18;
    bool monotone = true;
    for (std::uint32_t strength = 1; strength <= 6; ++strength) {
        auto run = soloStraight(800.0);
        for (auto& c : run.characters) if (c.role == ActorRole::horse) c.attributes.strength = strength;
        const double t = runSolo(run, 30.0, 30.0).seconds;
        if (!(t > 0.0) || t > last + 1e-9) monotone = false;
        last = t;
    }
    check(monotone, "a series over horse strength gives finish times that never get worse");
}

void regainIntoTakenLane() {
    // crew.1 (lane 0) and crew.3 (lane 2) both slide into lane 1 where crew.2
    // runs: whoever regains control there must not end up on top of another crew.
    struct Squeeze final : ICrewPolicy {
        CrewIntent decide(const DecisionContext& c) const override {
            CrewIntent i;
            i.targetSpeedMps = 15.0;
            if (c.tick == 0 && c.crewId == "crew.2") i.laneChange = LaneChangeRequest{-1, LaneChangeMode::forced};
            return i;
        }
    };
    struct Inward final : StubRaceChecks {
        Inward() : StubRaceChecks([] { StubCheckSettings c; c.controlLossFromSeverityMps = 0.0; c.wreckFromSeverityMps = 1e9; return c; }()) {}
        ControlLossAnswer controlLoss(const ControlLossCheck& c) const override {
            // Everyone slides toward lane 1.
            ControlLoss loss;
            loss.durationUs = 1'000'000;
            loss.drift = c.crew.lane == 0 ? DriftSide::outer : DriftSide::inner;
            return {loss};
        }
    };
    auto three = straightTrack(3, 3, 500.0);
    for (int k = 0; k < 3; ++k) { three.crews[k].startLane = static_cast<std::uint32_t>(k); three.crews[k].startRow = 0; }
    auto created = RaceSession::create(three, {}, portsOf(std::make_shared<Squeeze>(), std::make_shared<Inward>(), nullptr));
    auto s = std::move(created.session);
    if (!s) { check(false, "squeeze session"); return; }
    const double length = crewLength(Ruleset{}, Category::one);
    bool overlap = false;
    while (s->status() == SessionStatus::ready || s->status() == SessionStatus::running) {
        s->advance(1);
        const auto v = s->view();
        for (std::size_t i = 0; i < v.crews.size(); ++i)
            for (std::size_t j = i + 1; j < v.crews.size(); ++j) {
                const auto& a = v.crews[i];
                const auto& b = v.crews[j];
                if (a.status != CrewStatus::racing || b.status != CrewStatus::racing || a.lane != b.lane) continue;
                if (a.controlLost || b.controlLost || a.targetLane || b.targetLane) continue;
                if (std::fabs(a.progressMeters - b.progressMeters) < length - 1e-6) overlap = true;
            }
    }
    check(!eventsOf(*s, EventType::control_regained).empty() && !overlap,
          "regaining control never settles a crew on top of another");
    check(s->status() == SessionStatus::completed, "the squeeze race completes");
}

// ADR-0029 (owner, 2026-12-24, «2 и 3 вместе»): a crew that regains control
// into a taken lane falls in behind the crew there when it has room, else it
// is a contact; after one contact with that crew it always falls behind.
void regainBlockedLane() {
    struct Squeeze final : ICrewPolicy {
        CrewIntent decide(const DecisionContext& c) const override {
            CrewIntent i;
            i.targetSpeedMps = 15.0;
            if (c.tick == 0 && c.crewId == "crew.3") i.laneChange = LaneChangeRequest{-1, LaneChangeMode::forced};
            return i;
        }
    };
    struct Spy final : StubRaceChecks {
        explicit Spy(std::optional<RegainBlocked> forced)
            : StubRaceChecks([] { StubCheckSettings c; c.controlLossFromSeverityMps = 0.0; c.wreckFromSeverityMps = 1e9; return c; }()),
              forced_(forced) {}
        // Only crew.3 loses control, sliding into lane 1 beside crew.2; it
        // always wants that lane back.
        ControlLossAnswer controlLoss(const ControlLossCheck& c) const override {
            if (c.crew.crewId != "crew.3") return {};
            ControlLoss loss;
            loss.durationUs = 300'000;
            loss.drift = DriftSide::inner;
            return {loss};
        }
        RegainLaneAnswer regainLane(const RegainLaneCheck&) const override { return {RegainLane::slideLane}; }
        ControlRecoveryAnswer controlRecovery(const ControlRecoveryCheck& c) const override {
            ++recoveries[c.crew.crewId];
            return StubRaceChecks::controlRecovery(c);
        }
        RegainBlockedAnswer regainBlocked(const RegainBlockedCheck& c) const override {
            asked.push_back(c);
            return forced_ ? RegainBlockedAnswer{*forced_} : StubRaceChecks::regainBlocked(c);
        }
        std::optional<RegainBlocked> forced_;
        mutable std::vector<RegainBlockedCheck> asked;
        mutable std::map<StableId, int> recoveries;
    };
    auto run = [](std::optional<RegainBlocked> forced) {
        auto three = straightTrack(3, 3, 500.0);
        for (int k = 0; k < 3; ++k) { three.crews[k].startLane = static_cast<std::uint32_t>(k); three.crews[k].startRow = 0; }
        auto spy = std::make_shared<Spy>(forced);
        auto created = RaceSession::create(three, {}, portsOf(std::make_shared<Squeeze>(), spy, nullptr));
        auto s = std::move(created.session);
        while (s && (s->status() == SessionStatus::ready || s->status() == SessionStatus::running)) s->advance(1);
        return std::pair{std::move(s), spy};
    };
    const auto [stub, stubSpy] = run(std::nullopt);
    check(stub && !stubSpy->asked.empty(), "a crew regains control into a taken lane: RegainBlocked is asked");
    if (stub) check(stub->status() == SessionStatus::completed, "the race completes with the stub answers");
    bool stubRule = true;
    for (const auto& c : stubSpy->asked)
        if (!(c.overlapMeters > 0.0) || c.lane > 2) stubRule = false;
    check(stubRule, "the check sees the overlap and the lane");

    // Always a contact: each one belongs to the slide, and a crew makes at
    // most one such contact with the crew in the way.
    const auto [hit, hitSpy] = run(RegainBlocked::contact);
    if (hit) {
        std::map<std::pair<StableId, StableId>, int> perPair;
        for (const auto& c : hitSpy->asked) ++perPair[{c.crew.crewId, c.other.crewId}];
        bool once = true;
        for (const auto& [pair, n] : perPair) once = once && n == 1;
        check(!hitSpy->asked.empty() && once, "after a contact with that crew the next look falls behind without asking");
        bool contacts = true;
        for (const auto& c : hitSpy->asked) {
            bool found = false;
            for (const auto& e : eventsOf(*hit, EventType::contact))
                if (e.crewId == c.crew.crewId && e.otherCrewId == c.other.crewId && e.incidentId == c.frame.incidentId) found = true;
            contacts = contacts && found;
        }
        check(contacts, "the contact is the crew's with the one in the way, in the slide's incident");
        check(hit->status() == SessionStatus::completed, "the race completes with contacts on regaining");
    } else check(false, "contact session");

    // Always falling behind: no contact from regaining; the crew settles
    // behind, never on top of the other; the recovery roll is not repeated.
    const auto [back, backSpy] = run(RegainBlocked::fallBehind);
    if (back) {
        bool regained = true;
        for (const auto& c : backSpy->asked) {
            bool found = false;
            for (const auto& e : eventsOf(*back, EventType::control_regained))
                if (e.crewId == c.crew.crewId && e.timeUs > c.frame.timeUs) found = true;
            regained = regained && found;
        }
        check(!backSpy->asked.empty() && regained, "a crew falling behind regains control later");
        bool once = true;
        for (const auto& [crew, n] : backSpy->recoveries) once = once && n == 1;
        check(once, "waiting for a slot does not roll the recovery again");
        check(back->status() == SessionStatus::completed, "the race completes when crews fall behind");
    } else check(false, "fall-behind session");

    // The stub and the formula.
    StubRaceChecks stubChecks;
    RegainBlockedCheck ahead;
    ahead.leadMeters = 2.0;
    check(stubChecks.regainBlocked(ahead).outcome == RegainBlocked::fallBehind, "stub: the other ahead by 2 m: fall behind");
    ahead.leadMeters = 0.5;
    check(stubChecks.regainBlocked(ahead).outcome == RegainBlocked::contact, "stub: nearly level: contact");
    ahead.leadMeters = -1.0;
    check(stubChecks.regainBlocked(ahead).outcome == RegainBlocked::contact, "stub: this crew ahead: contact");
    BaselineFormulas f;
    check(std::fabs(f.fallBehindSpeed({15.0, 12.0, 1.0}) - 11.0) < 1e-12, "FallBehindSpeed: 1 m/s slower than the other");
    check(f.fallBehindSpeed({8.0, 12.0, 1.0}) == 8.0, "FallBehindSpeed never speeds a crew up");
    check(f.fallBehindSpeed({8.0, 0.5, 1.0}) == 0.0, "FallBehindSpeed stops behind a slow or standing crew");
}

// ADR-0029 review: the hard cases of a taken lane after a slide. Every race
// must end without a fault; no crew settles on top of another; a pair makes
// at most one contact per slide; debris is never "fallen in behind".
namespace regain_cases {
struct Pol final : ICrewPolicy {
    std::string slider; int dir; mutable bool done = false;
    Pol(std::string s, int d) : slider(std::move(s)), dir(d) {}
    CrewIntent decide(const DecisionContext& c) const override {
        CrewIntent i;
        i.targetSpeedMps = 15.0;
        if (!slider.empty() && c.sectionIndex == 1 && !done && c.crewId == slider && (done = true))
            i.laneChange = LaneChangeRequest{dir, LaneChangeMode::forced};
        return i;
    }
};
struct Chk final : StubRaceChecks {
    std::string slider, wrecker; DriftSide side; bool alwaysSlide;
    Chk(std::string s, std::string w, DriftSide d, bool a)
        : StubRaceChecks([] { StubCheckSettings c; c.controlLossFromSeverityMps = 0.0; c.wreckFromSeverityMps = 1e9; return c; }()),
          slider(std::move(s)), wrecker(std::move(w)), side(d), alwaysSlide(a) {}
    ControlLossAnswer controlLoss(const ControlLossCheck& c) const override {
        if (c.crew.crewId != slider && c.crew.crewId != wrecker) return {};
        ControlLoss loss;
        loss.durationUs = 300'000;
        if (c.crew.crewId == slider) loss.drift = side;
        return {loss};
    }
    ControlRecoveryAnswer controlRecovery(const ControlRecoveryCheck& c) const override {
        if (c.crew.crewId == wrecker) return {ControlRecoveryOutcome::wreck};
        return {ControlRecoveryOutcome::regain};
    }
    RegainLaneAnswer regainLane(const RegainLaneCheck& c) const override {
        return alwaysSlide ? RegainLaneAnswer{RegainLane::slideLane} : StubRaceChecks::regainLane(c);
    }
    RegainBlockedAnswer regainBlocked(const RegainBlockedCheck& c) const override {
        asked.push_back(c);
        return StubRaceChecks::regainBlocked(c);
    }
    mutable std::vector<RegainBlockedCheck> asked;
};
// Two crews slide into the lane between them side by side on rough ground.
struct Rough final : StubRaceChecks {
    mutable std::map<StableId, int> fired;
    Rough() : StubRaceChecks([] { StubCheckSettings c; c.wreckFromSeverityMps = 1e9; c.controlLossFromSeverityMps = 1e9; return c; }()) {}
    RoughGroundAnswer roughGround(const RoughGroundCheck& c) const override {
        if (c.crew.crewId == "crew.2" || fired[c.crew.crewId]++) return {};
        ControlLoss loss;
        loss.durationUs = c.crew.crewId == "crew.3" ? 700'000 : 300'000;
        loss.drift = c.crew.crewId == "crew.1" ? DriftSide::outer : DriftSide::inner;
        return {loss};
    }
    RegainLaneAnswer regainLane(const RegainLaneCheck&) const override { return {RegainLane::slideLane}; }
};

bool overlapSeen(RaceSession& s, std::uint64_t maxTicks) {
    const double length = crewLength(Ruleset{}, Category::one);
    bool overlap = false;
    for (std::uint64_t t = 0; t < maxTicks && (s.status() == SessionStatus::ready || s.status() == SessionStatus::running); ++t) {
        s.advance(1);
        const auto v = s.view();
        for (std::size_t i = 0; i < v.crews.size(); ++i)
            for (std::size_t j = i + 1; j < v.crews.size(); ++j) {
                const auto& a = v.crews[i];
                const auto& b = v.crews[j];
                if (a.status != CrewStatus::racing || b.status != CrewStatus::racing || a.lane != b.lane) continue;
                if (a.controlLost || b.controlLost || a.targetLane || b.targetLane) continue;
                if (std::fabs(a.progressMeters - b.progressMeters) < length - 1e-6) overlap = true;
            }
    }
    return overlap;
}

int pairContacts(const RaceSession& s, const StableId& a, const StableId& b) {
    int n = 0;
    for (const auto& e : eventsOf(s, EventType::contact))
        if ((e.crewId == a && e.otherCrewId == b) || (e.crewId == b && e.otherCrewId == a)) ++n;
    return n;
}
} // namespace regain_cases

void regainBlockedHardCases() {
    using namespace regain_cases;
    {
        // Abreast on three lanes, crew.3 forces into lane 1 and slides there
        // beside crew.2; it always wants that lane back.
        auto in = straightTrack(3, 3, 500.0);
        in.track.sections = {{"a", SectionKind::straight, 150.0, 3, 0.0, 0.0}, {"b", SectionKind::straight, 600.0, 3, 0.0, 0.0}};
        for (int k = 0; k < 3; ++k) { in.crews[k].startLane = static_cast<std::uint32_t>(k); in.crews[k].startRow = 0; }
        auto chk = std::make_shared<Chk>("crew.3", "", DriftSide::inner, true);
        auto created = RaceSession::create(in, {}, portsOf(std::make_shared<Pol>("crew.3", -1), chk, nullptr));
        if (created.session) {
            const bool overlap = overlapSeen(*created.session, 20000);
            check(!chk->asked.empty(), "abreast: the taken lane is judged by RegainBlocked");
            check(created.session->status() == SessionStatus::completed && !overlap,
                  "abreast: the race completes and nobody settles on top of another");
            // The forced change's contact starts the slide; regaining makes at
            // most one more with that crew.
            check(pairContacts(*created.session, "crew.3", "crew.2") <= 2, "abreast: one regain contact per pair and slide");
        } else check(false, "abreast session");
    }
    {
        // Two crews slide into the lane between them, side by side: only the
        // one behind brakes, so they part (it used to stop both for ever).
        auto in = fixtures::surfacesDemoInput(Category::one, 3);
        in.track.laps = 1;
        in.track.laneCount = 3;
        in.track.sections = {{"a", SectionKind::straight, 150.0, 3, 0.0, 0.0}, {"b", SectionKind::rough, 30.0, 3, 0.0, 0.0},
                             {"c", SectionKind::straight, 600.0, 3, 0.0, 0.0}};
        in.track.sections[1].roughness = 0.3;
        for (auto& ch : in.characters) { ch.attributes = CharacterAttributes{}; ch.skills.clear(); ch.traits.clear(); }
        for (auto& cr : in.crews) {
            cr.frameTypeId = in.crews[0].frameTypeId;
            cr.runningGearTypeId = in.crews[0].runningGearTypeId;
            cr.harnessTypeId = in.crews[0].harnessTypeId;
            cr.plan = in.crews[0].plan;
        }
        in.crews[0].startLane = 0; in.crews[0].startRow = 0;
        in.crews[1].startLane = 1; in.crews[1].startRow = 3;
        in.crews[2].startLane = 2; in.crews[2].startRow = 0;
        auto created = RaceSession::create(in, {}, portsOf(std::make_shared<Pol>("", 0), std::make_shared<Rough>(), nullptr));
        if (created.session) {
            const bool overlap = overlapSeen(*created.session, 20000);
            check(created.session->status() == SessionStatus::completed && !overlap,
                  "two crews sliding into one lane side by side part and the race completes");
            check(pairContacts(*created.session, "crew.1", "crew.3") <= 1, "side by side: at most one contact between them");
        } else check(false, "side-by-side session");
    }
    {
        // Debris in the slot: crew.1 wrecks in lane 0 while crew.2 slides in
        // beside it; crew.2 settles in its other lane instead of stopping
        // inside the debris.
        auto in = straightTrack(2, 2, 500.0);
        in.track.sections = {{"a", SectionKind::straight, 150.0, 2, 0.0, 0.0}, {"b", SectionKind::straight, 600.0, 2, 0.0, 0.0}};
        for (int k = 0; k < 2; ++k) { in.crews[k].startLane = static_cast<std::uint32_t>(k); in.crews[k].startRow = 0; }
        auto chk = std::make_shared<Chk>("crew.2", "crew.1", DriftSide::inner, true);
        auto created = RaceSession::create(in, {}, portsOf(std::make_shared<Pol>("crew.2", -1), chk, nullptr));
        if (created.session) {
            auto& s = *created.session;
            while (s.status() == SessionStatus::ready || s.status() == SessionStatus::running) s.advance(1);
            check(s.status() == SessionStatus::completed, "debris in the slot: the race ends without a fault");
            check(!eventsOf(s, EventType::control_regained, "crew.2").empty(),
                  "debris in the slot: the crew settles in its other lane and regains control");
        } else check(false, "debris session");
    }
}

void incidentDeterminism() {
    auto plan = demoScript();
    plan.crews["crew.1"].sectionLane["straight.back"] = 1;
    plan.crews["crew.1"].laneChangeMode = LaneChangeMode::forced;
    plan.crews["crew.3"].sectionLane["straight.back"] = 1;
    plan.crews["crew.2"].sectionLane["turn.north"] = 0;
    plan.crews["crew.2"].laneChangeMode = LaneChangeMode::forced;
    plan.crews["crew.5"].sectionLane["straight.home"] = 1;
    plan.crews["crew.5"].laneChangeMode = LaneChangeMode::forced;
    auto run = [&](RaceInput in, std::uint64_t chunk) {
        auto s = make(std::move(in), plan);
        if (!s) return std::pair<std::uint64_t, std::size_t>{0, 0};
        while (s->status() == SessionStatus::ready || s->status() == SessionStatus::running) s->advance(chunk);
        return std::pair<std::uint64_t, std::size_t>{s->digest(), eventsOf(*s, EventType::contact).size()};
    };
    auto reversed = fixtures::laneDemoInput();
    std::reverse(reversed.crews.begin(), reversed.crews.end());
    const auto a = run(fixtures::laneDemoInput(), 1000000);
    check(a.second > 0, "incident scenario has contacts");
    check(a.first != 0 && a.first == run(fixtures::laneDemoInput(), 3).first && a.first == run(reversed, 1000000).first,
          "contacts keep replay, chunking and order independence");
}

void ties() {
    auto input = straightTrack(3, 3);
    policies::ScriptedPlan plan;
    plan.defaultSpeedMps = 15.0;
    plan.crews["crew.3"].defaultSpeedMps = 14.0;
    auto session = make(input, plan);
    if (!session) { check(false, "tie session"); return; }
    session->advance(100000);
    const auto out = session->outcome();
    check(out && out->classification[0].place == 1u && out->classification[1].place == 1u &&
          out->classification[2].place == 3u, "equal finish shares first place, next is third");
}

void blockedBehind() {
    auto input = straightTrack(2, 1, 300.0);
    policies::ScriptedPlan plan;
    plan.crews["crew.1"].defaultSpeedMps = 10.0;  // Front row, slow.
    plan.crews["crew.2"].defaultSpeedMps = 16.0;  // Second row, fast, same lane.
    auto session = make(input, plan);
    if (!session) { check(false, "blocked session"); return; }
    bool everBlocked = false;
    while (session->status() == SessionStatus::ready || session->status() == SessionStatus::running) {
        session->advance(1);
        for (const auto& c : session->view().crews)
            if (c.crewId == "crew.2" && c.blocked) everBlocked = true;
    }
    const auto out = session->outcome();
    check(everBlocked, "fast crew is held behind the slow one");
    check(out && out->classification[0].crewId == "crew.1", "no passing without a lane change in P1");
}

void tickGuard() {
    auto input = fixtures::laneDemoInput();
    input.maxTicks = 50;
    auto session = make(input, demoScript());
    if (!session) { check(false, "guard session"); return; }
    session->advance(1000);
    check(session->status() == SessionStatus::faulted && session->faultReason() == FaultReason::tickGuard,
          "tick guard faults the race");
    check(!session->outcome().has_value(), "no outcome after a fault");
}

void dtSensitivity() {
    auto coarse = fixtures::laneDemoInput();
    auto fine = fixtures::laneDemoInput();
    fine.tickDurationUs = 50'000;
    fine.maxTicks = 12000;
    const auto a = runDemo(coarse);
    const auto b = runDemo(fine);
    bool close = a.classification.size() == b.classification.size() && !a.classification.empty();
    std::map<std::string, std::int64_t> times;
    for (const auto& c : a.classification) times[c.crewId] = *c.finishTimeUs;
    for (const auto& c : b.classification)
        if (std::llabs(times[c.crewId] - *c.finishTimeUs) > 300'000) close = false;
    check(close, "finish times at dt 0.1 s and 0.05 s differ by under 0.3 s");
}

void createErrors() {
    auto turnless = fixtures::laneDemoInput();
    turnless.track.sections[1].innerRadiusMeters = 0.0;
    check(make(turnless) == nullptr, "turn without radius rejected");
    auto tooDeep = fixtures::laneDemoInput(Category::one, 6);
    tooDeep.crews[5].startRow = 63;
    check(make(tooDeep) == nullptr, "start row beyond the lap rejected");
    Ruleset bad;
    bad.accelerationMps2 = 0.0;
    check(make(fixtures::laneDemoInput(), {}, bad) == nullptr, "invalid ruleset rejected");
    auto created = RaceSession::create(fixtures::laneDemoInput(), Ruleset{}, nullptr);
    check(!created.session && !created.issues.empty(), "missing policy rejected");
    Ruleset p0Rules;
    p0Rules.rulesetId = fixtures::demoInput().rulesetId;
    auto mismatch = RaceSession::create(fixtures::demoInput(), Ruleset{}, pace());
    check(!mismatch.session && mismatch.issues.size() == 1 && mismatch.issues[0].code == IssueCode::rulesetMismatch,
          "input naming another ruleset is rejected");
    Ruleset noTie;
    noTie.finishTieUs = 0;
    check(make(fixtures::laneDemoInput(), {}, noTie) == nullptr, "zero tie window rejected");
    auto p0 = make(fixtures::demoInput(), {}, p0Rules);
    check(p0 != nullptr, "schema 1 input still runs");
    if (p0) {
        p0->advance(100000);
        check(p0->status() == SessionStatus::completed, "schema 1 race completes");
    }
}
} // namespace

int main() {
    kinematicsTests();
    randomTests();
    trackTests();
    analyticFinish();
    innerLaneWins();
    demoRace();
    replayAndOrder();
    ties();
    tieWindow();
    planChecks();
    laneChangeBasics();
    carefulNeedsRoom();
    overtake();
    changingCrewBlocksBothLanes();
    laneChangeDeterminism();
    forcedIntoOccupied();
    mergeConflict();
    controlLossAndWreck();
    debrisIsAvoidedOrHit();
    narrowSection();
    turnRisk();
    stubAnswers();
    checkPointsAreAsked();
    catchUpIsTimestepStable();
    invariantSweep();
    reviewEdgeCases();
    slideAndRegain();
    formulasArePorts();
    performanceDirections();
    equipmentAndCondition();
    staminaAccounting();
    regainIntoTakenLane();
    regainBlockedLane();
    regainBlockedHardCases();
    incidentDeterminism();
    finishDetails();
    followerAtFinish();
    blockedBehind();
    tickGuard();
    dtSensitivity();
    createErrors();
    std::cout << checkCount - failures << '/' << checkCount << " session checks passed\n";
    return failures == 0 ? 0 : 1;
}

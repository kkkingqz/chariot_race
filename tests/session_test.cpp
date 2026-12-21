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
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>

using namespace chariot::race;

namespace {
int failures = 0;
int checks = 0;

void check(bool condition, std::string_view scenario) {
    ++checks;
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

std::unique_ptr<RaceSession> make(RaceInput input, policies::ScriptedPlan plan = {}, Ruleset rules = {}) {
    auto created = RaceSession::create(std::move(input), std::move(rules), pace(std::move(plan)));
    for (const auto& issue : created.issues)
        std::cerr << "  create issue " << toString(issue.code) << " at " << issue.field << ": " << issue.message << '\n';
    return std::move(created.session);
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
    sure.laneChangeSuccessChance = 1.0;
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
    policies::ScriptedPlan out;
    out.crews["crew.1"].sectionLane["straight"] = 3;
    auto n = make(narrow, out, sure);
    if (n) {
        n->advance(3);
        const auto failed = eventsOf(*n, EventType::lane_change_failed);
        check(!failed.empty() && failed[0].reason == "lane_closed", "closed lane refused");
    } else check(false, "narrow session");

    // With zero success chance every attempt fails and costs speed.
    Ruleset never = sure;
    never.laneChangeSuccessChance = 0.0;
    policies::ScriptedPlan one;
    one.crews["crew.1"].sectionLane["straight"] = 1;
    auto f = make(straightTrack(1, 4), one, never);
    if (f) {
        runToEnd(*f);
        const auto failed = eventsOf(*f, EventType::lane_change_failed);
        check(!failed.empty() && failed[0].reason == "failed" && eventsOf(*f, EventType::lane_change_started).empty(),
              "failed rolls never start a change");
        check(failed.size() >= 2 && failed[1].tick - failed[0].tick == never.decisionRetryUs / input.tickDurationUs,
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
    sure.laneChangeSuccessChance = 1.0;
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
    sure.laneChangeSuccessChance = 1.0;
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
    sure.laneChangeSuccessChance = 1.0;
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
    finishDetails();
    followerAtFinish();
    blockedBehind();
    tickGuard();
    dtSensitivity();
    createErrors();
    std::cout << checks - failures << '/' << checks << " session checks passed\n";
    return failures == 0 ? 0 : 1;
}

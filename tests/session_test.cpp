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
    auto p0 = make(fixtures::demoInput());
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
    blockedBehind();
    tickGuard();
    dtSensitivity();
    createErrors();
    std::cout << checks - failures << '/' << checks << " session checks passed\n";
    return failures == 0 ? 0 : 1;
}

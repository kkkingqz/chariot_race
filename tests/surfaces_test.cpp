// G1 tests (ADR-0018): section surfaces. Rough ground (RoughSpeed limit braked
// for in advance, RoughGround check at entry) and fixed obstacles of the track
// (TrackObstacleNotice, ObstacleApproachSpeed, ObstacleCrossing, contacts with
// no other crew); schema 5 validation; older inputs unchanged.

#include "chariot/race/session.hpp"
#include "chariot/race/validate.hpp"
#include "chariot/race_policies/scripted.hpp"
#include "chariot/race_policies/utility.hpp"
#include "lanes_input.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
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

// The stub with a call log and the answers it gave.
class SurfaceSpy final : public StubRaceChecks {
public:
    using StubRaceChecks::StubRaceChecks;
    mutable std::vector<RoughGroundCheck> rough;
    mutable std::vector<TrackObstacleNoticeCheck> notices;
    mutable std::vector<ObstacleCrossingCheck> crossings;
    mutable std::vector<ControlLossCheck> losses;
    RoughGroundAnswer roughGround(const RoughGroundCheck& c) const override {
        rough.push_back(c);
        return StubRaceChecks::roughGround(c);
    }
    TrackObstacleNoticeAnswer trackObstacleNotice(const TrackObstacleNoticeCheck& c) const override {
        notices.push_back(c);
        return StubRaceChecks::trackObstacleNotice(c);
    }
    ObstacleCrossingAnswer obstacleCrossing(const ObstacleCrossingCheck& c) const override {
        crossings.push_back(c);
        return StubRaceChecks::obstacleCrossing(c);
    }
    ControlLossAnswer controlLoss(const ControlLossCheck& c) const override {
        losses.push_back(c);
        return StubRaceChecks::controlLoss(c);
    }
};

struct Run {
    std::unique_ptr<RaceSession> session;
    std::shared_ptr<SurfaceSpy> spy;
};

std::shared_ptr<const ICrewPolicy> fast() {
    policies::ScriptedPlan plan;
    plan.defaultSpeedMps = 17.0;  // Above every surface limit: braking is the session's.
    return std::make_shared<policies::ScriptedPolicy>(plan);
}

Run make(RaceInput input, StubCheckSettings settings = {}, std::shared_ptr<const ICrewPolicy> policy = fast()) {
    Run run;
    run.spy = std::make_shared<SurfaceSpy>(settings);
    SessionPorts p;
    p.policy = std::move(policy);
    p.checks = run.spy;
    p.formulas = std::make_shared<BaselineFormulas>();
    auto created = RaceSession::create(std::move(input), {}, std::move(p));
    for (const auto& issue : created.issues)
        std::cerr << "  create issue " << toString(issue.code) << " at " << issue.field << ": " << issue.message << '\n';
    run.session = std::move(created.session);
    return run;
}

void runAll(RaceSession& s, const std::function<void(const RaceView&)>& each = {}) {
    while (s.status() == SessionStatus::ready || s.status() == SessionStatus::running) {
        s.advance(1);
        if (each) each(s.view());
    }
}

std::vector<RaceEvent> eventsOf(const RaceSession& s, EventType type) {
    std::vector<RaceEvent> out;
    for (const auto& e : s.events())
        if (e.type == type) out.push_back(e);
    return out;
}

bool rejectedWith(RaceInput input, IssueCode code) {
    const auto result = validateInput(input);
    return std::any_of(result.issues.begin(), result.issues.end(), [&](const ValidationIssue& i) { return i.code == code; });
}

void validation() {
    const auto base = fixtures::surfacesDemoInput();
    check(validateInput(base).ok(), "the schema 5 fixture is valid");
    auto older = base;
    older.schemaVersion = input_schema_version_decisions;
    check(rejectedWith(older, IssueCode::invalidSurface), "roughness and obstacles need schema 5");
    auto t = base;
    t.track.sections[0].roughness = 0.3;
    check(rejectedWith(t, IssueCode::invalidSurface), "only rough sections have a roughness");
    t = base;
    t.track.sections[2].roughness = 1.5;
    check(rejectedWith(t, IssueCode::invalidSurface), "roughness is 0..1");
    t = base;
    t.track.sections[3].obstacles.clear();
    check(rejectedWith(t, IssueCode::invalidSurface), "an obstacle section needs an obstacle");
    t = base;
    t.track.sections[0].obstacles.push_back({"stray", 0.5, {0}});
    check(rejectedWith(t, IssueCode::invalidSurface), "only obstacle sections have obstacles");
    t = base;
    t.track.sections[3].obstacles[0].lanes = {4};
    check(rejectedWith(t, IssueCode::invalidSurface), "an obstacle lies on open lanes");
    t = base;
    t.track.sections[3].obstacles[0].lanes = {1, 1};
    check(rejectedWith(t, IssueCode::invalidSurface), "a lane is not listed twice");
    t = base;
    t.track.sections[3].obstacles[0].lanes.clear();
    check(rejectedWith(t, IssueCode::invalidSurface), "an obstacle lies on some lane");
    t = base;
    t.track.sections[3].obstacles[0].atFraction = 1.2;
    check(rejectedWith(t, IssueCode::invalidSurface), "atFraction is 0..1");
    t = base;
    t.track.sections[3].obstacles.push_back({"log.back", 0.8, {2}});
    check(rejectedWith(t, IssueCode::duplicateId), "obstacle IDs are unique");
    t = base;
    t.track.sections[2].roughness = 0.0;
    t.track.sections[3].kind = SectionKind::straight;
    t.track.sections[3].obstacles.clear();
    check(validateInput(t).ok(), "a rough section without roughness and no obstacles is valid");
}

void roughGround() {
    auto run = make(fixtures::surfacesDemoInput());
    const BaselineFormulas formulas;
    const Ruleset rules;
    bool withinLimit = true;
    bool sawRough = false;
    runAll(*run.session, [&](const RaceView& v) {
        for (const auto& crew : v.crews) {
            if (crew.status != CrewStatus::racing || crew.sectionId != "rough.back" || crew.controlLost) continue;
            sawRough = true;
            RoughSpeedInput in;
            in.roughness = 0.6;
            in.baseSpeedMps = rules.horseTopSpeedMps;
            in.handling = crew.handling;
            // The handling changes a little from tick to tick (Stamina): allow 1%.
            if (crew.speedMps > formulas.roughSpeed(in) * 1.01 + 1e-6) withinLimit = false;
        }
    });
    check(run.session->status() == SessionStatus::completed, "the surfaces race completes");
    check(sawRough && withinLimit, "crews hold the RoughSpeed limit on rough ground (braked in advance)");
    const auto crews = run.session->view().crews.size();
    const auto laps = fixtures::surfacesDemoInput().track.laps;
    check(run.spy->rough.size() == crews * laps, "RoughGround is asked once per crew and lap");
    bool facts = !run.spy->rough.empty();
    for (const auto& c : run.spy->rough)
        facts = facts && c.roughness == 0.6 && std::isfinite(c.speedLimitMps) && c.speedLimitMps > 0.0 &&
                c.shockMps >= 0.6 * FormulaSettings{}.roughShockPerRoughness / 1.5 && c.crew.sectionKind == SectionKind::rough;
    check(facts, "RoughGround sees the roughness, the limit and the shock");
    bool lost = false;
    for (const auto& e : eventsOf(*run.session, EventType::control_lost)) lost = lost || e.reason == "rough";
    check(!lost, "a crew at the limit keeps control on the stub (small shock)");

    // Every jolt costs control: control_lost with reason rough, then the
    // usual recovery.
    StubCheckSettings jolt;
    jolt.roughLossFromShockMps = 0.0;
    auto shaken = make(fixtures::surfacesDemoInput(), jolt);
    runAll(*shaken.session);
    std::size_t rough = 0;
    for (const auto& e : eventsOf(*shaken.session, EventType::control_lost)) rough += e.reason == "rough" ? 1 : 0;
    check(rough > 0, "rough ground can cost control (reason rough)");
    check(!eventsOf(*shaken.session, EventType::control_regained).empty(), "control returns after a rough loss");
    check(shaken.session->status() == SessionStatus::completed, "a shaken race still completes");
}

void fixedObstacle() {
    const auto input = fixtures::surfacesDemoInput();
    auto run = make(input);
    runAll(*run.session);
    check(run.session->status() == SessionStatus::completed, "the obstacle race completes");
    // Crews on lanes 0 and 1 cross the log (some steer round it: the scripted
    // policy changes lanes for a hazard ahead); at most once per crew and lap.
    const auto cleared = eventsOf(*run.session, EventType::obstacle_cleared);
    std::map<std::pair<StableId, std::int32_t>, int> crossed;
    for (const auto& e : cleared) ++crossed[{e.crewId, e.lap}];
    bool once = !run.spy->crossings.empty();
    for (const auto& [key, n] : crossed) once = once && n == 1;
    check(once, "a crew crosses the log at most once a lap");
    check(cleared.size() == run.spy->crossings.size(), "noticed and slowed: every crossing is clean on the stub");
    bool onLog = !cleared.empty();
    for (const auto& e : cleared) onLog = onLog && e.obstacleId == "log.back" && e.lane && *e.lane <= 1;
    check(onLog, "obstacle_cleared names the obstacle and the lane");
    bool slowed = !run.spy->crossings.empty();
    for (const auto& c : run.spy->crossings)
        slowed = slowed && c.noticed && c.speedMps <= c.approachSpeedMps + StubCheckSettings{}.obstacleClearMarginMps;
    check(slowed, "a crew that noticed the log reaches it no faster than the approach speed");
    bool noticeFacts = !run.spy->notices.empty();
    for (const auto& n : run.spy->notices)
        noticeFacts = noticeFacts && n.obstacleId == "log.back" && n.distanceMeters <= Ruleset{}.obstacleLookaheadMeters && n.lane <= 1;
    check(noticeFacts, "TrackObstacleNotice: within the lookahead, on a lane the log covers");
    // Asked once per crew and lap (every crew is in or next to the log's lanes within the lookahead).
    std::map<StableId, std::size_t> perCrew;
    for (const auto& n : run.spy->notices) ++perCrew[n.crew.crewId];
    bool asked = !perCrew.empty();
    for (const auto& [id, count] : perCrew) asked = asked && count == input.track.laps;
    check(asked, "TrackObstacleNotice is asked once per crew and lap");
    check(eventsOf(*run.session, EventType::contact).empty(), "no contact with a noticed log");

    // Not noticed: the crews run on at speed and hit it.
    StubCheckSettings blind;
    blind.trackObstacleNoticed = false;
    auto hit = make(input, blind);
    runAll(*hit.session);
    std::size_t contacts = 0;
    bool shape = true;
    for (const auto& e : eventsOf(*hit.session, EventType::contact)) {
        if (e.obstacleId.empty()) continue;
        ++contacts;
        shape = shape && e.reason == "obstacle" && e.otherCrewId.empty() && e.obstacleId == "log.back" && e.severityMps > 0.0;
    }
    check(contacts > 0 && shape, "an unnoticed log is hit: a contact with the obstacle and no other crew");
    bool lossFacts = false;
    for (const auto& c : hit.spy->losses)
        if (c.obstacleId == "log.back") lossFacts = c.other.crewId.empty() && c.kind == ContactKind::obstacle && c.crewRanIn;
    check(lossFacts, "ControlLoss after hitting the log names it and no other crew");
    check(eventsOf(*hit.session, EventType::obstacle_cleared).empty(), "an unnoticed log is never cleared on the stub");
    check(hit.session->outcome().has_value(), "the race with hits completes");
}

// Holds its lane and asks for a speed above every surface limit.
class HoldLane final : public ICrewPolicy {
public:
    CrewIntent decide(const DecisionContext&) const override {
        CrewIntent intent;
        intent.targetSpeedMps = 17.0;
        return intent;
    }
};

// Crossings of the log by crews that never change lanes: each crew on lanes
// 0 and 1 must cross it once a lap, wherever it lies and whatever the tick.
std::size_t crossingsWith(double atFraction, std::size_t logSection, std::uint32_t tickUs = 100'000) {
    auto input = fixtures::surfacesDemoInput();
    auto log = input.track.sections[3];
    input.track.sections.erase(input.track.sections.begin() + 3);
    log.obstacles[0].atFraction = atFraction;
    input.track.sections.insert(input.track.sections.begin() + static_cast<std::ptrdiff_t>(logSection), log);
    input.tickDurationUs = tickUs;
    input.maxTicks = 6000ULL * 100'000 / tickUs;
    auto run = make(input, {}, std::make_shared<HoldLane>());
    runAll(*run.session);
    if (run.session->status() != SessionStatus::completed) return 0;
    return run.spy->crossings.size();
}

void obstacleEdges() {
    const auto input = fixtures::surfacesDemoInput();
    std::size_t inner = 0;
    for (const auto& crew : input.crews) inner += crew.startLane <= 1 ? 1 : 0;
    const auto expected = inner * input.track.laps;
    check(crossingsWith(0.5, 3) == expected, "a log mid-section is crossed once a lap per crew on its lanes");
    check(crossingsWith(0.0, 3) == expected, "a log at the start of its section is crossed");
    check(crossingsWith(1.0, 3) == expected, "a log at the end of its section is crossed (as the crew leaves it)");
    // The log at the very end of the lap: the last crossing comes in the tick
    // the crew finishes, whatever the tick length.
    // Crews of the second grid row on lanes 0 and 1 stand in the last section
    // behind the line, so they also cross it on their way to the start line.
    std::size_t secondRow = 0;
    for (const auto& crew : input.crews) secondRow += crew.startLane <= 1 && crew.startRow > 0 ? 1 : 0;
    bool finishing = true;
    for (const std::uint32_t tick : {50'000u, 100'000u, 200'000u})
        for (const double at : {0.99, 0.999, 1.0})
            finishing = finishing && crossingsWith(at, 4, tick) == expected + secondRow;
    check(finishing, "an obstacle crossed in the finishing tick is still resolved, for every tick length");
    // Section 0, where the start grid stands behind the line (lap -1).
    check(crossingsWith(0.3, 0) == expected, "a log in the first section is crossed once a lap, grid included");

    // Crossing speed: the speed at the moment of the crossing, at most the
    // approach speed plus the margin for a crew that noticed it.
    auto run = make(fixtures::surfacesDemoInput(), {}, std::make_shared<HoldLane>());
    runAll(*run.session);
    bool atMoment = !run.spy->crossings.empty();
    for (const auto& c : run.spy->crossings)
        atMoment = atMoment && c.speedMps > 0.0 && c.speedMps <= c.approachSpeedMps + 0.05;
    check(atMoment, "a crew that noticed the log reaches it at about the approach speed");
    // Events at the end of the tick: times never go backwards.
    bool ordered = true;
    std::int64_t last = 0;
    for (const auto& e : run.session->events()) {
        ordered = ordered && e.timeUs >= last - static_cast<std::int64_t>(fixtures::surfacesDemoInput().tickDurationUs);
        last = std::max(last, e.timeUs);
    }
    check(ordered, "surface events keep times within the tick");
}

void determinismAndOlderInputs() {
    auto a = make(fixtures::surfacesDemoInput());
    auto b = make(fixtures::surfacesDemoInput());
    runAll(*a.session);
    runAll(*b.session);
    check(a.session->digest() == b.session->digest(), "surface races replay to the same digest");
    // The same race on schema 4 (sections as plain straights) differs: the surfaces act.
    auto plain = fixtures::surfacesDemoInput();
    plain.schemaVersion = input_schema_version_decisions;
    plain.track.sections[2].roughness = 0.0;
    plain.track.sections[3].obstacles.clear();
    plain.track.sections[3].kind = SectionKind::straight;
    auto c = make(plain);
    runAll(*c.session);
    check(c.session->status() == SessionStatus::completed, "the plain twin completes");
    check(c.session->digest() != a.session->digest(), "surfaces change the race");
    check(eventsOf(*c.session, EventType::obstacle_cleared).empty() && c.spy->rough.empty() && c.spy->notices.empty(),
          "without surfaces no surface check is asked");

    // Utility policy: a crew that knows of the log ahead hears of it as a hazard.
    auto u = make(fixtures::surfacesDemoInput(), {}, std::make_shared<policies::UtilityPolicy>());
    runAll(*u.session);
    check(u.session->status() == SessionStatus::completed, "a utility race with surfaces completes");
}

} // namespace

int main() {
    validation();
    roughGround();
    fixedObstacle();
    obstacleEdges();
    determinismAndOlderInputs();
    std::cout << checkCount - failures << '/' << checkCount << " surface checks passed\n";
    return failures == 0 ? 0 : 1;
}

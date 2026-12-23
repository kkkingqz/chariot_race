// Stage V6: a real RaceSession shown through SessionProjection and the JSONL
// writer. Showing must not change the race, and every frame must be valid.

#include "chariot/presentation/session_projection.hpp"
#include "chariot/presentation_jsonl/jsonl_presenter.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race_policies/utility.hpp"
#include "lanes_input.hpp"

#include <algorithm>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <string_view>

namespace {
using namespace chariot;
using namespace chariot::presentation;

int checkCount = 0, failures = 0;
void check(bool condition, std::string_view scenario) {
    ++checkCount;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << scenario << '\n';
    }
}

std::unique_ptr<race::RaceSession> make(race::RaceInput input) {
    race::SessionPorts ports;
    ports.policy = std::make_shared<race::policies::UtilityPolicy>();
    auto created = race::RaceSession::create(std::move(input), race::Ruleset{}, std::move(ports));
    check(created.session != nullptr, "session created");
    return std::move(created.session);
}

struct Shown {
    std::string stream;
    std::uint64_t digest{};
    std::uint64_t ticks{};
    std::set<std::string> effects;
    bool writerOk{};
    bool sawLaneChange{};
    bool sawNegativeProgress{};
    bool debugOnlyInDebug{true};
};

Shown show(race::RaceInput input, Scope scope) {
    auto session = make(std::move(input));
    std::ostringstream out;
    presentation_jsonl::JsonlPresenter writer(out);
    SessionProjection projection(session->input(), scope);
    Shown shown;
    writer.begin(projection.begin());
    std::uint64_t seen = 0;
    auto publish = [&] {
        const auto view = session->view();
        auto events = session->events(seen);
        if (!events.empty()) seen = events.back().sequence;
        for (const auto& effect : projection.effects(events, view)) {
            shown.effects.insert(effect.effectId);
            writer.effect(effect);
        }
        const auto frame = projection.snapshot(view);
        for (const auto& crew : frame.crews) {
            if (crew.targetLane) shown.sawLaneChange = true;
            if (crew.progressMeters < 0) shown.sawNegativeProgress = true;
            if (!crew.debug.empty() && scope != Scope::debug) shown.debugOnlyInDebug = false;
        }
        writer.present(frame);
    };
    publish();
    while (session->status() == race::SessionStatus::ready || session->status() == race::SessionStatus::running) {
        session->advance(1);
        publish();
    }
    writer.end(SessionProjection::end(session->status()));
    shown.stream = out.str();
    shown.digest = session->digest();
    shown.ticks = session->currentTick();
    shown.writerOk = writer.ok();
    if (!writer.ok()) std::cerr << "writer: " << writer.error()->message << '\n';
    return shown;
}

void showingDoesNotChangeTheRace() {
    const auto input = race::fixtures::decisionsDemoInput();
    auto plain = make(input);
    plain->advance(input.maxTicks);
    const auto shown = show(input, Scope::public_view);
    check(plain->status() == race::SessionStatus::completed, "plain race completes");
    check(shown.writerOk, "every frame of a real race passes the writer's checks");
    check(shown.digest == plain->digest(), "showing tick by tick leaves the digest as it was");
    check(shown.ticks == plain->currentTick(), "same number of ticks");
    check(shown.stream.rfind(R"({"kind":"begin")", 0) == 0, "stream starts with begin");
    check(shown.stream.find(R"("laneCount":4},"crews")") != std::string::npos, "begin carries the track lane count");
    check(shown.stream.find(R"("innerRadiusMeters":30,"laneSpacingMeters":1.5)") != std::string::npos,
          "begin carries the turn geometry");
    check(shown.stream.find(R"({"kind":"end","reason":"completed"})") != std::string::npos, "stream ends completed");
    check(shown.effects.count("started") == 1 && shown.effects.count("finish_crossed") == 1 &&
              shown.effects.count("completed") == 1,
          "start, finish and completion become effects");
    check(shown.sawNegativeProgress, "the start grid behind the line has negative progress");
    check(shown.sawLaneChange, "a lane change is shown with its target lane");
    check(shown.debugOnlyInDebug, "no debug values in public scope");
    check(shown.stream.find("\"debug\"") == std::string::npos, "public stream has no debug object");
}

void debugScope() {
    const auto shown = show(race::fixtures::decisionsDemoInput(), Scope::debug);
    check(shown.writerOk, "debug stream passes the writer's checks");
    check(shown.stream.find(R"("scope":"debug")") != std::string::npos, "begin says debug");
    check(shown.stream.find(R"("debug":{"sectionFraction":)") != std::string::npos, "snapshots carry debug values");
    check(shown.stream.find(R"("driver.stamina":)") != std::string::npos, "debug has the driver's stamina");
}

// G4: player scope shows hidden values of the player's crews only.
void playerScope() {
    auto input = race::fixtures::decisionsDemoInput();
    input.crews[0].controlMode = race::ControlMode::player_driver;
    const auto player = input.crews[0].crewId;
    auto session = make(input);
    SessionProjection projection(session->input(), Scope::player);
    check(projection.begin().scope == Scope::player, "begin says player");
    const auto frame = projection.snapshot(session->view());
    bool own = false, rivals = false;
    for (const auto& crew : frame.crews) {
        if (crew.crewId == player)
            own = std::any_of(crew.debug.begin(), crew.debug.end(), [](const auto& v) { return v.key == "driver.stamina"; });
        else
            rivals = rivals || !crew.debug.empty();
    }
    check(own, "the player's crew carries its hidden values");
    check(!rivals, "rivals carry no hidden values in player scope");
    check(validateSnapshot(projection.begin(), frame).empty(), "a player-scope snapshot passes the checks");
    auto leaked = frame;
    for (auto& crew : leaked.crews)
        if (crew.crewId != player) crew.debug.push_back({"driver.fear", 0.5});
    check(!validateSnapshot(projection.begin(), leaked).empty(), "a rival's hidden value is refused in player scope");
    std::ostringstream out;
    presentation_jsonl::JsonlPresenter writer(out);
    writer.begin(projection.begin());
    writer.present(frame);
    check(writer.ok() && out.str().find(R"("scope":"player")") != std::string::npos, "the writer takes player scope");
}

void projectionPieces() {
    const auto input = race::fixtures::laneDemoInput();
    SessionProjection projection(input);
    race::RaceView view;
    view.tick = 3;
    view.timeUs = 300'000;
    view.status = race::SessionStatus::running;
    race::CrewView a;
    a.crewId = "crew.1";
    a.lap = -1;
    a.sectionId = input.track.sections.back().sectionId;
    a.progressMeters = -4;
    a.lane = 1;
    a.targetLane = 2;
    a.laneChangeProgress = 0.5;
    a.speedMps = 3;
    view.crews.push_back(a);
    const auto frame = projection.snapshot(view);
    check(frame.revision == 1 && frame.tick == 3, "first snapshot is revision 1 at the view's tick");
    check(frame.crews[0].lap == 1, "a crew on the grid shows lap 1");
    check(frame.crews[0].lateralMeters == 1.5 * 1.5, "lateral follows the lane change halfway");
    check(frame.crews[0].laneChange && *frame.crews[0].laneChange == 0.5, "lane change progress kept");
    check(SessionProjection::end(race::SessionStatus::faulted).reason == EndReason::faulted, "faulted race ends faulted");
    check(SessionProjection::end(race::SessionStatus::waiting_for_input).reason == EndReason::stopped,
          "an unfinished race ends as stopped");

    race::RaceEvent contact;
    contact.sequence = 1;
    contact.tick = 3;
    contact.timeUs = 290'000;
    contact.type = race::EventType::contact;
    contact.crewId = "crew.1";
    contact.otherCrewId = "crew.2";
    const auto effects = projection.effects({contact}, view);
    check(effects.size() == 1 && effects[0].effectId == "contact" && effects[0].subjects.size() == 2,
          "contact becomes an effect with both crews");
    auto has = [](const PresentationSnapshot& f, std::string_view badge) {
        const auto& b = f.crews[0].badges;
        return std::find(b.begin(), b.end(), badge) != b.end();
    };
    const auto after = projection.snapshot(view);
    check(has(after, "contact"), "a recent contact shows a badge");
    view.timeUs += SessionProjection::badge_window_us + 1;
    const auto later = projection.snapshot(view);
    check(later.crews[0].badges.empty(), "the contact badge goes after its window");

    // A contact long before the next snapshot (race-cli present --every) still
    // shows its badge once.
    race::RaceEvent refused;
    refused.sequence = 2;
    refused.tick = 4;
    refused.timeUs = view.timeUs;
    refused.type = race::EventType::horse_refused;
    refused.crewId = "crew.1";
    (void)projection.effects({refused}, view);
    view.timeUs += 10 * SessionProjection::badge_window_us;
    check(has(projection.snapshot(view), "refused"), "a refusal shows once even after its window");
    check(!has(projection.snapshot(view), "refused"), "and is gone the next time");

    // State badges.
    view.crews[0].actors.resize(2);
    view.crews[0].actors[1].injuries = {"injury.leg"};
    view.crews[0].driverExhausted = true;
    view.crews[0].harnessCondition = SessionProjection::component_damage_below - 0.01;
    const auto hurt = projection.snapshot(view);
    check(has(hurt, "injury") && has(hurt, "exhausted") && has(hurt, "component_damage"),
          "injury, exhaustion and damage show as badges");

    // Sliding out of control is drawn between the lane and the drift lane.
    view.crews[0].targetLane.reset();
    view.crews[0].controlLost = true;
    view.crews[0].driftLane = 2u;
    check(projection.snapshot(view).crews[0].lateralMeters == 1.5 * 1.5, "a slide is drawn halfway to the drift lane");
}

void overtakes() {
    SessionProjection projection(race::fixtures::laneDemoInput());
    race::RaceView view;
    view.status = race::SessionStatus::running;
    race::CrewView a, b;
    a.crewId = "crew.1";
    b.crewId = "crew.2";
    a.progressMeters = 10;
    b.progressMeters = 9;
    view.crews = {a, b};
    auto passes = [&](double pa, double pb) {
        view.tick += 1;
        view.crews[0].progressMeters = pa;
        view.crews[1].progressMeters = pb;
        std::size_t n = 0;
        for (const auto& e : projection.effects({}, view))
            if (e.effectId == "pass_completed") ++n;
        return n;
    };
    check(passes(10, 9) == 0, "the first view only records who leads");
    check(passes(10, 10.5) == 0, "side by side, a lead of centimetres is no pass");
    check(passes(10, 11.9) == 0, "under the margin no pass");
    check(passes(10, 12.1) == 1, "past the margin crew.2 passed crew.1");
    check(passes(11, 12) == 0, "no pass again while the order holds");
    check(passes(15, 12) == 1, "crew.1 passes back past the margin");
}

} // namespace

// G1 (ADR-0018): the begin frame carries roughness and fixed obstacles, and a
// clean crossing of an obstacle becomes an effect.
void surfacesAreShown() {
    const auto input = race::fixtures::surfacesDemoInput();
    const auto shown = show(input, Scope::public_view);
    check(shown.writerOk, "every frame of a surfaces race passes the writer's checks");
    check(shown.stream.find(R"("kind":"rough","lengthMeters":60,"laneCount":4,"roughness":0.6})") != std::string::npos,
          "begin carries the roughness");
    check(shown.stream.find(R"("obstacles":[{"obstacleId":"log.back","atFraction":0.5,"lanes":[0,1]}])") != std::string::npos,
          "begin carries the obstacles");
    check(shown.effects.count("obstacle_cleared") == 1, "a clean crossing becomes an obstacle_cleared effect");
}

int main() {
    showingDoesNotChangeTheRace();
    surfacesAreShown();
    debugScope();
    playerScope();
    projectionPieces();
    overtakes();
    std::cout << "projection checks: " << checkCount << ", failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}

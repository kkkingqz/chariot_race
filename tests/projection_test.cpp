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

int checks = 0, failures = 0;
void check(bool condition, std::string_view scenario) {
    ++checks;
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
        const auto frame = projection.snapshot(view);
        for (const auto& crew : frame.crews) {
            if (crew.targetLane) shown.sawLaneChange = true;
            if (crew.progressMeters < 0) shown.sawNegativeProgress = true;
            if (!crew.debug.empty() && scope != Scope::debug) shown.debugOnlyInDebug = false;
        }
        writer.present(frame);
        for (const auto& effect : projection.effects(events, view)) {
            shown.effects.insert(effect.effectId);
            writer.effect(effect);
        }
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
    const auto after = projection.snapshot(view);
    check(std::find(after.crews[0].badges.begin(), after.crews[0].badges.end(), "contact") != after.crews[0].badges.end(),
          "a recent contact shows a badge");
    view.timeUs += SessionProjection::badge_window_us + 1;
    const auto later = projection.snapshot(view);
    check(later.crews[0].badges.empty(), "the contact badge goes after its window");
}

} // namespace

int main() {
    showingDoesNotChangeTheRace();
    debugScope();
    projectionPieces();
    std::cout << "projection checks: " << checks << ", failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}

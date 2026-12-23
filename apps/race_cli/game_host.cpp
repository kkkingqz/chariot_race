#include "game_host.hpp"

#include <algorithm>
#include <iostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace race_cli {

namespace json = chariot::race::json;
using chariot::race::RaceSession;
using chariot::race::SessionStatus;

namespace {
const char* commandName(json::SessionCommandKind kind) {
    switch (kind) {
        case json::SessionCommandKind::start: return "start";
        case json::SessionCommandKind::step: return "step";
        case json::SessionCommandKind::action: return "action";
        case json::SessionCommandKind::signal: return "signal";
        case json::SessionCommandKind::quit: return "quit";
    }
    return "unknown";
}

bool over(SessionStatus status) {
    return status == SessionStatus::completed || status == SessionStatus::faulted || status == SessionStatus::aborted;
}
} // namespace

GameHost::GameHost(chariot::roster::Roster roster, GameHostOptions options, std::ostream& out)
    : roster_(std::move(roster)), options_(std::move(options)), out_(out) {}

void GameHost::line(const std::string& text) {
    out_ << text << '\n';
    out_.flush();
}

void GameHost::hello() {
    line(json::writeSessionHello(roster_, options_.stepTicks, options_.scope == chariot::presentation::Scope::debug));
}

// A frame the presenter refused is a bug of the host: the race's stream
// stopped, so the session cannot go on.
bool GameHost::presenterBroken() const {
    if (!presenter_ || presenter_->ok()) return false;
    return presenter_->error()->code != chariot::presentation_jsonl::StreamErrorCode::writeFailed;
}

int GameHost::run(std::istream& in) {
    hello();
    std::string text;
    while (out_ && std::getline(in, text)) {
        if (text.find_first_not_of(" \t\r") == std::string::npos) continue;
        if (!handle(text)) break;
    }
    if (presenterBroken()) {
        std::cerr << "race-cli serve: the race stream stopped: "
                  << chariot::presentation_jsonl::toString(presenter_->error()->code) << ": "
                  << presenter_->error()->message << '\n';
        return 1;
    }
    // Input ended or quit: a race still open ends as aborted.
    if (raceOpen_) closeRace(chariot::presentation::EndReason::aborted);
    return out_ ? 0 : 1;
}

bool GameHost::handle(std::string_view text) {
    const auto parsed = json::parseSessionCommand(text);
    if (!parsed.ok()) {
        std::vector<std::string> issues;
        for (const auto& issue : parsed.issues) issues.push_back(issue.path + ": " + issue.message);
        line(json::writeSessionRejected(json::sessionCommandName(text), "invalid_command", issues));
        return true;
    }
    const auto& command = *parsed.value;
    bool more = true;
    switch (command.kind) {
        case json::SessionCommandKind::quit:
            if (raceOpen_) closeRace(chariot::presentation::EndReason::aborted);
            line(json::writeSessionAccepted("quit"));
            more = false;
            break;
        case json::SessionCommandKind::start: start(*command.setup); break;
        case json::SessionCommandKind::step: step(command.ticks); break;
        case json::SessionCommandKind::action:
        case json::SessionCommandKind::signal: submit(command); break;
    }
    return more && !presenterBroken();
}

void GameHost::start(const chariot::roster::RaceSetup& setup) {
    auto built = chariot::roster::buildRaceInput(roster_, setup);
    if (!built.ok()) {
        std::vector<std::string> issues;
        for (const auto& issue : built.issues)
            issues.push_back(std::string(chariot::roster::toString(issue.code)) + " at " + issue.field + ": " + issue.message);
        line(json::writeSessionRejected("start", "invalid_setup", issues));
        return;
    }
    auto ports = options_.ports ? options_.ports(*built.input) : std::nullopt;
    if (!ports) {
        line(json::writeSessionRejected("start", "ports_unavailable"));
        return;
    }
    auto created = RaceSession::create(*built.input, options_.rules, std::move(*ports));
    if (!created.session) {
        std::vector<std::string> issues;
        for (const auto& issue : created.issues)
            issues.push_back(std::string(chariot::race::toString(issue.code)) + " at " + issue.field + ": " + issue.message);
        line(json::writeSessionRejected("start", "invalid_race", issues));
        return;
    }
    // A new race replaces the one in progress (its stream ends as aborted).
    if (raceOpen_) closeRace(chariot::presentation::EndReason::aborted);
    session_ = std::move(created.session);
    projection_ = std::make_unique<chariot::presentation::SessionProjection>(session_->input(), options_.scope);
    presenter_ = std::make_unique<chariot::presentation_jsonl::JsonlPresenter>(out_);
    seen_ = 0;
    std::vector<chariot::race::StableId> players;
    for (const auto& crew : session_->input().crews)
        if (crew.controlMode == chariot::race::ControlMode::player_driver) players.push_back(crew.crewId);
    line(json::writeSessionStarted(session_->input(), players));
    presenter_->begin(projection_->begin());
    raceOpen_ = true;
    show();
    line(json::writeSessionPaused(session_->currentTick(), "step"));
}

void GameHost::show() {
    const auto view = session_->view();
    auto events = session_->events(seen_);
    if (!events.empty()) seen_ = events.back().sequence;
    // Effects first: their events set the badges of the snapshot.
    for (const auto& effect : projection_->effects(events, view)) presenter_->effect(effect);
    presenter_->present(projection_->snapshot(view));
}

void GameHost::closeRace(chariot::presentation::EndReason reason) {
    if (!raceOpen_) return;
    presenter_->end({reason});
    raceOpen_ = false;
}

// After the race ended: its last frames, the end of its stream, the outcome.
void GameHost::finishIfOver() {
    if (!session_ || !over(session_->status()) || !raceOpen_) return;
    closeRace(chariot::presentation::SessionProjection::end(session_->status()).reason);
    if (auto outcome = session_->outcome()) {
        // Outside debug scope the rivals' final Stamina and equipment stay
        // hidden, as in the frames: only the player's crews keep them.
        // Classification, injuries and deaths are public (badges, states).
        if (options_.scope != chariot::presentation::Scope::debug) {
            std::set<chariot::race::StableId> crews, actors;
            for (const auto& crew : session_->input().crews) {
                if (crew.controlMode != chariot::race::ControlMode::player_driver) continue;
                crews.insert(crew.crewId);
                actors.insert(crew.driverId);
                actors.insert(crew.horseIds.begin(), crew.horseIds.end());
            }
            std::erase_if(outcome->actors, [&](const auto& a) { return actors.count(a.characterId) == 0; });
            std::erase_if(outcome->equipment, [&](const auto& e) { return crews.count(e.crewId) == 0; });
        }
        line(json::writeSessionOutcome(*outcome));
    }
    line(json::writeSessionPaused(session_->currentTick(),
                                  session_->status() == SessionStatus::completed ? "completed" : "faulted"));
}

void GameHost::step(std::uint64_t ticks) {
    if (!session_ || !raceOpen_) {
        line(json::writeSessionRejected("step", "no_race"));
        return;
    }
    if (session_->status() == SessionStatus::waiting_for_input) {
        line(json::writeSessionRejected("step", "decision_pending"));
        return;
    }
    // Stops simulating once the window has gone (the output failed).
    for (std::uint64_t i = 0; i < ticks && out_; ++i) {
        session_->advance(1);
        if (session_->status() == SessionStatus::waiting_for_input) {
            // The tick stopped at a player decision: show the events that led
            // there (the state itself has not moved yet), then the decision.
            if (!session_->events(seen_).empty()) show();
            for (const auto& pending : session_->pendingDecisions()) line(json::writeSessionDecision(pending));
            line(json::writeSessionPaused(session_->currentTick(), "decision"));
            return;
        }
        show();
        if (over(session_->status())) {
            finishIfOver();
            return;
        }
    }
    line(json::writeSessionPaused(session_->currentTick(), "step"));
}

void GameHost::submit(const json::SessionCommand& command) {
    const char* name = commandName(command.kind);
    if (!session_ || !raceOpen_) {
        line(json::writeSessionRejected(name, "no_race"));
        return;
    }
    chariot::race::PlayerCommand player;
    player.crewId = command.crewId;
    player.kind = command.kind == json::SessionCommandKind::action ? chariot::race::CommandKind::action
                                                                   : chariot::race::CommandKind::signal;
    player.value = command.value;
    const auto result = session_->submit(player);
    if (!result.accepted) {
        line(json::writeSessionRejected(name, chariot::race::toString(result.rejection),
                                        result.message.empty() ? std::vector<std::string>{}
                                                               : std::vector<std::string>{result.message}));
        return;
    }
    line(json::writeSessionAccepted(name));
}

} // namespace race_cli

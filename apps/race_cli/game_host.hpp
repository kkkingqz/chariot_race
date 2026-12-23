#pragma once

// race-cli serve (stage G3, ADR-0020): the game host. Reads race-session/1
// commands (one JSON object per line) and answers with session messages and,
// for each race, a race-presentation/1 stream (docs/contracts/SESSION.md).
//
// The host holds a roster. A `start` command carries a race setup; the host
// builds the race input from the roster and runs one race at a time. A `step`
// runs up to N ticks and shows a snapshot after each one; it stops early when
// a player crew's decision is due (the race waits for an `action`) or when the
// race ends. Showing never changes the race (as for race-cli present).

#include "chariot/presentation/session_projection.hpp"
#include "chariot/presentation_jsonl/jsonl_presenter.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race_json/race_json.hpp"
#include "chariot/race_roster/roster.hpp"

#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>

namespace race_cli {

struct GameHostOptions {
    chariot::race::Ruleset rules;
    std::uint64_t stepTicks{10};    // Announced in session.hello: the window's default step.
    // player: hidden values of the player's crews only; rivals' stay hidden
    // (owner, 22.12). public: none; debug: all, for development.
    chariot::presentation::Scope scope{chariot::presentation::Scope::player};
    // The ports of a race (policy, catalogues); nullopt: the race cannot run.
    std::function<std::optional<chariot::race::SessionPorts>(const chariot::race::RaceInput&)> ports;
};

class GameHost {
public:
    GameHost(chariot::roster::Roster roster, GameHostOptions options, std::ostream& out);

    // Writes session.hello. Call once before the first command.
    void hello();
    // Handles one command line; returns false after quit.
    bool handle(std::string_view line);
    // hello, then every line of `in` until quit or the end of input. Returns
    // the process exit code: 0, or 1 when the output failed or the race
    // stream stopped on a frame the presenter refused (a host bug; stderr
    // says why and the host stops reading commands).
    int run(std::istream& in);

    [[nodiscard]] const chariot::race::RaceSession* session() const noexcept { return session_.get(); }
    [[nodiscard]] bool outputFailed() const noexcept { return !out_; }

private:
    void line(const std::string& text);
    void start(const chariot::roster::RaceSetup& setup);
    void step(std::uint64_t ticks);
    void submit(const chariot::race::json::SessionCommand& command);
    void show();
    void closeRace(chariot::presentation::EndReason reason);
    void finishIfOver();
    [[nodiscard]] bool presenterBroken() const;

    chariot::roster::Roster roster_;
    GameHostOptions options_;
    std::ostream& out_;
    std::unique_ptr<chariot::race::RaceSession> session_;
    std::unique_ptr<chariot::presentation_jsonl::JsonlPresenter> presenter_;
    std::unique_ptr<chariot::presentation::SessionProjection> projection_;
    std::uint64_t seen_{};
    bool raceOpen_{};               // Presentation stream of the current race not ended yet.
};

} // namespace race_cli

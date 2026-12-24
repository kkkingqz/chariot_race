#include "chariot/presentation/session_projection.hpp"
#include "chariot/presentation_jsonl/jsonl_presenter.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race/validate.hpp"
#include "chariot/race_json/race_json.hpp"
#include "chariot/race_policies/scripted.hpp"
#include "chariot/race_policies/utility.hpp"
#include "chariot/race_roster/roster.hpp"
#include "game_host.hpp"
#include "demo_input.hpp"
#include "lanes_input.hpp"
#include "paced_presenter.hpp"
#include "presentation/scripted_demo.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <locale>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#if !defined(_WIN32)
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
using namespace chariot::race;

// A viewer reading stdout may go away: that stops the showing, the race
// itself played on, so the exit code stays 0. A failed write to a file is a
// real failure (a full disk must not look like success).
int presentDemo(std::ostream& out, double pace, bool readerMayLeave) {
    chariot::presentation_jsonl::JsonlPresenter jsonl(out);
    // Once the output failed there is nobody to wait for.
    race_cli::PacedPresenter paced(jsonl, pace, [&jsonl] { return jsonl.error().has_value(); });
    chariot::presentation::fixtures::playScriptedDemo(paced);
    if (const auto& error = jsonl.error()) {
        std::cerr << "present-demo: " << chariot::presentation_jsonl::toString(error->code) << ": "
                  << error->message << '\n';
        const bool readerLeft = error->code == chariot::presentation_jsonl::StreamErrorCode::writeFailed;
        return readerLeft && readerMayLeave ? 0 : 1;
    }
    return 0;
}

// Only a reader on a pipe (or socket) can "leave"; stdout redirected to a
// file or a device fails for real. Windows keeps the lenient reading.
bool stdoutIsPipe() {
#if defined(_WIN32)
    return true;
#else
    struct stat info {};
    if (fstat(STDOUT_FILENO, &info) != 0) return true;
    return S_ISFIFO(info.st_mode) || S_ISSOCK(info.st_mode);
#endif
}

bool parsePace(std::string_view text, double& pace) {
    // The classic locale reads "1.5" whatever the user's locale says.
    std::istringstream stream{std::string(text)};
    stream.imbue(std::locale::classic());
    double value = 0;
    if (!(stream >> value) || !stream.eof() || !std::isfinite(value) || value < 0) return false;
    pace = value;
    return true;
}


void help() {
    std::cout << "race-cli 0.6.0 - chariot race host (P6: batch, replay, checkpoint)\n"
              << "Usage:\n"
              << "  race-cli --help\n"
              << "  race-cli validate-demo\n"
              << "  race-cli validate <input.json>\n"
              << "  race-cli catalog                 print the starter action catalogue\n"
              << "  race-cli injuries                print the starter injury catalogue\n"
              << "  race-cli run <input.json> [--rules rules.json] [--policy scripted|utility|greedy]\n"
              << "               [--script script.json] [--catalog catalog.json] [--commands commands.jsonl]\n"
              << "               [--out outcome.json] [--events events.jsonl] [--trace trace.jsonl]\n"
              << "               [--journal journal.jsonl] [--injuries injuries.json]\n"
              << "  race-cli play <input.json> [same options as run, without --commands]\n"
              << "      Player crews (controlMode player_driver) wait for commands: each pending\n"
              << "      decision is one JSON line on stdout; answer with command lines on stdin:\n"
              << "      {\"crewId\": \"crew.1\", \"kind\": \"action\", \"value\": \"accelerate\"}\n"
              << "      or a signal {\"crewId\": ..., \"kind\": \"signal\", \"value\": \"push|hold|careful|none|withdraw\"}.\n"
              << "  race-cli run ... --stop-at T --checkpoint cp.json   stop before tick T, write a checkpoint\n"
              << "  race-cli resume <input.json> --checkpoint cp.json [run options]   continue from a checkpoint\n"
              << "  race-cli run ... --record replay.json   also write a self-contained replay record (utility, greedy)\n"
              << "  race-cli replay <replay.json>          re-run a record and check its digest\n"
              << "  race-cli batch <input.json> --seeds 1..100 [--rules] [--policy] [--catalog] [--injuries] [--out]\n"
              << "  race-cli run-demo [--out outcome.json] [--events events.jsonl]\n"
              << "  race-cli roster <roster.json> [--relations relations.json]\n"
              << "      checks a roster (G2) and lists what it holds; a relations file's relationships\n"
              << "      replace the roster's own (H4)\n"
              << "  race-cli build <roster.json> <setup.json> [--relations relations.json] [--out input.json]\n"
              << "      builds the race input of a setup from a roster (stdout unless --out)\n"
              << "  race-cli serve <roster.json> [--relations F] [--rules] [--policy utility|greedy] [--catalog] [--injuries]\n"
              << "               [--step ticks] [--scope player|public|debug]\n"
              << "      the game host (G3): reads race-session/1 commands on stdin (start, step,\n"
              << "      action, signal, quit), answers on stdout with session messages and each\n"
              << "      race's race-presentation/1 frames; --step is the window's default step (10);\n"
              << "      --scope player (default) shows hidden values of the player's crews only,\n"
              << "      public none, debug all (and the whole roster in session.hello)\n"
              << "  race-cli present <input.json> [--rules] [--policy] [--script] [--catalog] [--injuries]\n"
              << "               [--out stream.jsonl] [--pace speed] [--every ticks] [--scope public|debug]\n"
              << "      runs the race and writes it as race-presentation/1 (stdout unless --out),\n"
              << "      a snapshot every --every ticks (default 1); --scope debug adds hidden values\n"
              << "  race-cli present-demo [--out file.jsonl] [--pace speed]\n"
              << "      the scripted race-presentation/1 stream (hand-written, not simulated);\n"
              << "      --pace plays it in wall-clock time (1 = real time, 0 = at once)\n"
              << "--commands replays a journal: signals at their tick, actions when the crew's\n"
              << "decision is pending at that tick; give the --policy and --catalog of the recorded\n"
              << "run (the journal does not store them). --script works with the scripted policy only.\n"
              << "Outcome goes to stdout unless --out is given; diagnostics go to stderr.\n"
              << "Exit codes: 0 completed, 1 invalid input, rejected command or race fault, 2 usage error.\n";
}

std::optional<std::string> readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

bool writeFile(const std::string& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary);
    file << text;
    return static_cast<bool>(file);
}

template<class T>
std::optional<T> load(const std::string& path, json::Parsed<T> (*parse)(std::string_view)) {
    const auto text = readFile(path);
    if (!text) {
        std::cerr << "cannot read " << path << '\n';
        return std::nullopt;
    }
    auto parsed = parse(*text);
    for (const auto& issue : parsed.issues) std::cerr << path << ": " << issue.path << ": " << issue.message << '\n';
    if (!parsed.ok()) return std::nullopt;
    return std::move(*parsed.value);
}

int printIssues(const std::vector<ValidationIssue>& issues) {
    for (const auto& issue : issues)
        std::cerr << toString(issue.code) << " at " << issue.field << ": " << issue.message << '\n';
    return issues.empty() ? 0 : 1;
}

struct RunOptions {
    std::optional<std::string> rules, script, out, events, catalog, commands, trace, journal, injuries;
    std::optional<std::string> record, checkpoint, seeds;
    std::optional<std::uint64_t> stopAt;
    std::string policy{"scripted"};
};

template<class Item, class Writer>
bool writeLines(const std::optional<std::string>& path, const std::vector<Item>& items, Writer writer) {
    if (!path) return true;
    std::string lines;
    for (const auto& item : items) lines += writer(item) + "\n";
    if (writeFile(*path, lines)) return true;
    std::cerr << "cannot write " << *path << '\n';
    return false;
}

int finish(RaceSession& session, const RunOptions& options) {
    if (!writeLines(options.events, session.events(), json::writeEventLine)) return 1;
    if (!writeLines(options.trace, session.traces(), json::writeTraceLine)) return 1;
    if (!writeLines(options.journal, session.commandJournal(), json::writeCommandLine)) return 1;
    const auto outcome = session.outcome();
    if (!outcome) {
        std::cerr << "race did not complete: status " << toString(session.status())
                  << ", fault " << toString(session.faultReason()) << '\n';
        return 1;
    }
    const auto text = json::writeOutcome(*outcome);
    if (options.out) {
        if (!writeFile(*options.out, text)) {
            std::cerr << "cannot write " << *options.out << '\n';
            return 1;
        }
    } else {
        // SIGPIPE is ignored (for the presentation commands), so a reader that
        // went away shows up here as a failed stream, not as a dead process.
        std::cout << text << std::flush;
        if (!std::cout) {
            std::cerr << "cannot write the outcome to stdout\n";
            return 1;
        }
    }
    return 0;
}

bool running(const RaceSession& s) {
    return s.status() == SessionStatus::ready || s.status() == SessionStatus::running ||
           s.status() == SessionStatus::waiting_for_input;
}

bool report(const SubmitResult& result, const PlayerCommand& command) {
    if (result.accepted) return true;
    std::cerr << "command rejected (" << toString(result.rejection) << ") for " << command.crewId << " at tick "
              << command.tick << ": " << result.message << '\n';
    return false;
}

// Feeds a command journal (replayJournal); without one, player crews cannot
// be answered. With --stop-at it stops before that tick and writes a checkpoint.
int runBatch(RaceSession& session, const std::vector<PlayerCommand>& commands, const RunOptions& options) {
    std::optional<ReplayStop> stop;
    if (options.stopAt) stop = ReplayStop{*options.stopAt, false};
    const auto result = replayJournal(session, commands, stop);
    if (result.rejectedAt) {
        report(result.rejection, commands[*result.rejectedAt]);
        return 1;
    }
    if (result.missingAnswer) {
        std::cerr << "no command for " << *result.missingAnswer << " at tick " << session.currentTick() << '\n';
        return 1;
    }
    if (!result.ok) {
        std::cerr << "the commands do not fit this race (a command for a past tick, or a signal after its tick's answers)\n";
        return 1;
    }
    if (stop) {
        if (session.currentTick() != stop->tick) {
            std::cerr << "the race ended before tick " << stop->tick << '\n';
            return 1;
        }
        if (!writeFile(*options.checkpoint, json::writeCheckpoint(session.checkpoint()))) {
            std::cerr << "cannot write " << *options.checkpoint << '\n';
            return 1;
        }
        std::cout << "checkpoint at tick " << stop->tick << " written to " << *options.checkpoint << '\n';
        return 0;
    }
    if (result.unused > 0) std::cerr << "warning: " << result.unused << " commands were not used\n";
    if (options.record) {
        json::ReplayRecord record;
        record.input = session.input();
        record.rules = session.rules();
        record.policy = options.policy;
        record.policyId = session.policy().policyId();
        record.settingsId = session.settingsId();
        record.catalog = session.catalog();
        record.injuries = session.injuryCatalog();
        record.commands = session.commandJournal();
        record.digest = session.digest();
        if (!writeFile(*options.record, json::writeReplayRecord(record))) {
            std::cerr << "cannot write " << *options.record << '\n';
            return 1;
        }
    }
    return finish(session, options);
}

int runInteractive(RaceSession& session, const RunOptions& options) {
    while (running(session)) {
        if (session.status() != SessionStatus::waiting_for_input) {
            session.advance(session.input().maxTicks);
            continue;
        }
        for (const auto& p : session.pendingDecisions()) std::cout << json::writePendingLine(p) << '\n';
        std::cout.flush();
        if (!std::cout) {
            std::cerr << "cannot write the pending decisions to stdout\n";
            return 1;
        }
        while (session.status() == SessionStatus::waiting_for_input) {
            std::string line;
            if (!std::getline(std::cin, line)) {
                std::cerr << "input ended while a decision was pending\n";
                return 1;
            }
            if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
            auto parsed = json::parseCommandLine(line);
            if (!parsed.ok()) {
                std::cout << R"({"kind":"rejected","reason":"invalid_command"})" << '\n' << std::flush;
                continue;
            }
            const auto result = session.submit(*parsed.value);
            if (!result.accepted)
                std::cout << R"({"kind":"rejected","reason":")" << toString(result.rejection) << "\"}\n" << std::flush;
        }
    }
    return finish(session, options);
}

std::shared_ptr<const ICrewPolicy> makePolicy(const std::string& name, policies::ScriptedPlan plan) {
    if (name == "utility") return std::make_shared<policies::UtilityPolicy>();
    if (name == "greedy") return std::make_shared<policies::GreedyPolicy>();
    if (name == "scripted") return std::make_shared<policies::ScriptedPolicy>(std::move(plan));
    return nullptr;
}

enum class Mode { run, play, resume };

// The ports a run uses, from the options; empty policy on a load error.
std::optional<SessionPorts> buildPorts(const RunOptions& options, const RaceInput& input) {
    policies::ScriptedPlan plan;
    if (options.script) {
        auto loaded = load<policies::ScriptedPlan>(*options.script, json::parseScriptedPlan);
        if (!loaded) return std::nullopt;
        plan = std::move(*loaded);
        if (const auto planIssues = policies::validateScriptedPlan(plan, input); !planIssues.empty()) {
            printIssues(planIssues);
            return std::nullopt;
        }
    }
    SessionPorts ports;
    ports.policy = makePolicy(options.policy, std::move(plan));
    if (options.catalog) {
        auto loaded = load<ActionCatalog>(*options.catalog, json::parseActionCatalog);
        if (!loaded) return std::nullopt;
        ports.catalog = std::make_shared<const ActionCatalog>(std::move(*loaded));
    }
    if (options.injuries) {
        auto loaded = load<InjuryCatalog>(*options.injuries, json::parseInjuryCatalog);
        if (!loaded) return std::nullopt;
        ports.injuries = std::make_shared<const InjuryCatalog>(std::move(*loaded));
    }
    ports.options.trace = options.trace.has_value();
    return ports;
}

int runRace(RaceInput input, Ruleset rules, const RunOptions& options, Mode mode) {
    auto ports = buildPorts(options, input);
    if (!ports) return 1;
    std::vector<PlayerCommand> commands;
    if (options.commands) {
        auto loaded = load<std::vector<PlayerCommand>>(*options.commands, json::parseCommands);
        if (!loaded) return 1;
        commands = std::move(*loaded);
    }
    CreateResult created;
    if (mode == Mode::resume) {
        auto checkpoint = load<Checkpoint>(*options.checkpoint, json::parseCheckpoint);
        if (!checkpoint) return 1;
        // A full journal may be given: the part the checkpoint already holds
        // (its journal, then its pending signals) is dropped from the front.
        auto same = [](const PlayerCommand& a, const PlayerCommand& b) {
            return a.tick == b.tick && a.crewId == b.crewId && a.kind == b.kind && a.value == b.value;
        };
        // In a paused tick the remaining answers of that tick come before the
        // pending signals in the full journal, so those are removed one by one.
        const auto& held = checkpoint->journal;
        if (held.size() <= commands.size() && std::equal(held.begin(), held.end(), commands.begin(), same)) {
            commands.erase(commands.begin(), commands.begin() + static_cast<std::ptrdiff_t>(held.size()));
            for (const auto& signal : checkpoint->pendingSignals) {
                const auto at = std::find_if(commands.begin(), commands.end(),
                                             [&](const PlayerCommand& c) { return same(c, signal); });
                if (at != commands.end()) commands.erase(at);
            }
        }
        created = RaceSession::resume(std::move(input), std::move(rules), std::move(*ports), *checkpoint);
    } else {
        created = RaceSession::create(std::move(input), std::move(rules), std::move(*ports));
    }
    if (!created.session) return printIssues(created.issues);
    return mode == Mode::play ? runInteractive(*created.session, options) : runBatch(*created.session, commands, options);
}

// A plain decimal number: digits only, no sign, spaces or other characters.
std::optional<std::uint64_t> parseUnsigned(std::string_view text) {
    std::uint64_t value = 0;
    if (text.empty()) return std::nullopt;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

// "1..100" or "3,5,8" (at most 100001 seeds).
std::optional<std::vector<std::uint64_t>> parseSeeds(std::string_view text) {
    std::vector<std::uint64_t> seeds;
    if (const auto dots = text.find(".."); dots != std::string_view::npos) {
        const auto from = parseUnsigned(text.substr(0, dots));
        const auto to = parseUnsigned(text.substr(dots + 2));
        if (!from || !to || *to < *from || *to - *from > 100000) return std::nullopt;
        for (auto v = *from;; ++v) {
            seeds.push_back(v);
            if (v == *to) break;
        }
        return seeds;
    }
    std::size_t start = 0;
    while (true) {
        const auto comma = text.find(',', start);
        const auto seed = parseUnsigned(text.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start));
        if (!seed || seeds.size() > 100000) return std::nullopt;
        seeds.push_back(*seed);
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    return seeds;
}

int runSeries(RaceInput input, Ruleset rules, const RunOptions& options) {
    const auto seeds = parseSeeds(*options.seeds);
    if (!seeds) {
        std::cerr << "--seeds expects A..B or a,b,c\n";
        return 2;
    }
    auto ports = buildPorts(options, input);
    if (!ports) return 1;
    BatchRequest request;
    request.input = std::move(input);
    request.rules = std::move(rules);
    request.seeds = *seeds;
    request.ports = [p = *ports] { return p; };
    const auto races = runBatch(request);
    for (const auto& r : races)
        if (!r.issues.empty()) return printIssues(r.issues);
    const auto text = json::writeBatchSummary(summarize(races), races);
    if (options.out) {
        if (!writeFile(*options.out, text)) {
            std::cerr << "cannot write " << *options.out << '\n';
            return 1;
        }
    } else {
        std::cout << text;
    }
    return 0;
}

int runReplayRecord(const std::string& path) {
    auto record = load<json::ReplayRecord>(path, json::parseReplayRecord);
    if (!record) return 1;
    SessionPorts ports;
    ports.policy = makePolicy(record->policy, {});
    if (!ports.policy) {
        std::cerr << "the record names no policy this build has\n";
        return 1;
    }
    ports.catalog = std::make_shared<const ActionCatalog>(record->catalog);
    ports.injuries = std::make_shared<const InjuryCatalog>(record->injuries);
    if (ports.policy->policyId() != record->policyId) {
        std::cerr << "the recorded policy settings are not available here (" << record->policyId << ")\n";
        return 1;
    }
    auto created = RaceSession::create(record->input, record->rules, ports);
    if (!created.session) return printIssues(created.issues);
    if (created.session->settingsId() != record->settingsId) {
        std::cerr << "the recorded checks, formulas or session options are not available here\n";
        return 1;
    }
    const auto result = replayJournal(*created.session, record->commands);
    if (!result.ok) {
        std::cerr << "the recorded commands do not replay\n";
        return 1;
    }
    if (result.digest != record->digest) {
        std::cerr << "replay digest differs from the record (same build profile only, ADR-0009)\n";
        return 1;
    }
    std::cout << "replay matches the recorded digest\n";
    return 0;
}

// Options of `present` that `run` does not take.
struct PresentOptions {
    double pace{};
    std::uint64_t every{1};
    chariot::presentation::Scope scope{chariot::presentation::Scope::public_view};
};

// Runs the race tick by tick and shows it as race-presentation/1 (stage V6).
// Showing never changes the race: the session is advanced exactly as `run`
// advances it; a reader that leaves only stops the showing.
int presentRace(RaceInput input, Ruleset rules, const RunOptions& options, const PresentOptions& present) {
    for (const auto& crew : input.crews) {
        if (crew.controlMode == ControlMode::player_driver) {
            std::cerr << "present does not answer player decisions (" << crew.crewId
                      << " is player_driver); use play, or run --commands\n";
            return 1;
        }
    }
    auto ports = buildPorts(options, input);
    if (!ports) return 1;
    auto created = RaceSession::create(std::move(input), std::move(rules), std::move(*ports));
    if (!created.session) return printIssues(created.issues);
    auto& session = *created.session;

    std::ofstream file;
    if (options.out) {
        file.open(*options.out, std::ios::binary | std::ios::trunc);
        if (!file) {
            std::cerr << "present: cannot open " << *options.out << '\n';
            return 1;
        }
    }
    std::ostream& out = options.out ? static_cast<std::ostream&>(file) : std::cout;
    const bool readerMayLeave = !options.out && stdoutIsPipe();
    chariot::presentation_jsonl::JsonlPresenter jsonl(out);
    race_cli::PacedPresenter paced(jsonl, present.pace, [&jsonl] { return jsonl.error().has_value(); });
    chariot::presentation::SessionProjection projection(session.input(), present.scope);

    paced.begin(projection.begin());
    std::uint64_t seen = 0;
    std::uint64_t sinceShown = 0;
    auto show = [&] {
        const auto view = session.view();
        auto events = session.events(seen);
        if (!events.empty()) seen = events.back().sequence;
        // Effects first: their events set the badges of the snapshot.
        for (const auto& effect : projection.effects(events, view)) paced.effect(effect);
        paced.present(projection.snapshot(view));
        sinceShown = 0;
    };
    show();
    while (running(session)) {
        if (session.status() == SessionStatus::waiting_for_input) {
            std::cerr << "present: the race waits for a player decision\n";
            if (sinceShown > 0) show(); // the stream ends on the state it stopped in
            paced.end(chariot::presentation::SessionProjection::end(session.status()));
            return 1;
        }
        session.advance(1);
        if (++sinceShown >= present.every || !running(session)) show();
    }
    paced.end(chariot::presentation::SessionProjection::end(session.status()));
    if (const auto& error = jsonl.error()) {
        std::cerr << "present: " << chariot::presentation_jsonl::toString(error->code) << ": " << error->message << '\n';
        const bool readerLeft = error->code == chariot::presentation_jsonl::StreamErrorCode::writeFailed;
        if (!(readerLeft && readerMayLeave)) return 1;
    }
    if (session.status() != SessionStatus::completed) {
        std::cerr << "race did not complete: status " << toString(session.status()) << '\n';
        return 1;
    }
    return 0;
}

std::optional<RunOptions> parseOptions(const std::vector<std::string_view>& args, std::size_t from, bool allowInputs,
                                       Mode mode = Mode::run, bool series = false) {
    const bool interactive = mode == Mode::play;
    RunOptions options;
    for (std::size_t i = from; i < args.size(); i += 2) {
        if (i + 1 >= args.size()) return std::nullopt;
        const auto value = std::string(args[i + 1]);
        if (args[i] == "--out") options.out = value;
        else if (args[i] == "--events") options.events = value;
        else if (allowInputs && args[i] == "--rules") options.rules = value;
        else if (allowInputs && args[i] == "--script") options.script = value;
        else if (allowInputs && args[i] == "--catalog") options.catalog = value;
        else if (allowInputs && args[i] == "--commands") options.commands = value;
        else if (allowInputs && args[i] == "--trace") options.trace = value;
        else if (allowInputs && args[i] == "--journal") options.journal = value;
        else if (allowInputs && args[i] == "--injuries") options.injuries = value;
        else if (allowInputs && args[i] == "--record") options.record = value;
        else if (allowInputs && args[i] == "--checkpoint") options.checkpoint = value;
        else if (allowInputs && args[i] == "--seeds") options.seeds = value;
        else if (allowInputs && args[i] == "--stop-at") {
            options.stopAt = parseUnsigned(value);
            if (!options.stopAt) return std::nullopt;
        }
        else if (allowInputs && args[i] == "--policy") options.policy = value;
        else return std::nullopt;
    }
    if (options.policy != "scripted" && options.policy != "utility" && options.policy != "greedy") return std::nullopt;
    if (options.script && options.policy != "scripted") return std::nullopt;
    if (interactive && options.commands) return std::nullopt;
    if (interactive && (options.stopAt || options.record || options.checkpoint)) return std::nullopt;
    if (mode == Mode::run && options.stopAt.has_value() != options.checkpoint.has_value()) return std::nullopt;
    if (mode == Mode::resume && (!options.checkpoint || options.stopAt)) return std::nullopt;
    if (options.stopAt && options.record) return std::nullopt;
    if (options.record && options.policy != "utility" && options.policy != "greedy") return std::nullopt;
    if (series != options.seeds.has_value()) return std::nullopt;
    if (series && (options.commands || options.record || options.checkpoint || options.trace || options.journal || options.events))
        return std::nullopt;
    return options;
}
// H4 (ADR-0026): a roster with its relations file, if one is given: the
// file's relationships replace the roster's own.
std::optional<chariot::roster::Roster> loadRoster(const std::string& path, const std::optional<std::string>& relations) {
    auto pool = load<chariot::roster::Roster>(path, json::parseRoster);
    if (!pool || !relations) return pool;
    auto list = load<std::vector<chariot::race::Relationship>>(*relations, json::parseRelations);
    if (!list) return std::nullopt;
    pool->relationships = std::move(*list);
    return pool;
}
// A roster's problems on stderr; with a relations file, its relationships'
// problems name that file (they are the file's, not the roster file's).
void printRosterIssues(const std::vector<chariot::roster::RosterIssue>& issues,
                       const std::optional<std::string>& relations) {
    for (const auto& issue : issues) {
        if (relations && issue.field.rfind("relationships", 0) == 0) std::cerr << *relations << ": ";
        std::cerr << chariot::roster::toString(issue.code) << " at " << issue.field << ": " << issue.message << '\n';
    }
}
} // namespace

// stdout of serve carries only race-session/1 lines, so its usage goes to stderr.
int serveUsage() {
    std::cerr << "Usage: race-cli serve <roster.json> [--relations F] [--rules R] [--policy utility|greedy] [--catalog C]\n"
                 "                      [--injuries I] [--step ticks] [--scope player|public|debug]\n";
    return 2;
}

int main(int argc, char* argv[]) {
#if !defined(_WIN32)
    // A reader that closes the pipe must not kill the host: writes then fail
    // and the JSONL presenter stops showing (ADR-0005: output only).
    std::signal(SIGPIPE, SIG_IGN);
#endif
    const std::vector<std::string_view> args(argv + 1, argv + argc);
    if (args.empty() || (args.size() == 1 && args[0] == "--help")) {
        help();
        return 0;
    }
    if (args.size() == 1 && args[0] == "validate-demo") {
        const auto input = fixtures::demoInput();
        const auto result = validateInput(input);
        if (printIssues(result.issues) != 0) return 1;
        std::cout << "P0 fixture valid: " << input.raceId << ", crews=" << input.crews.size()
                  << ", actors=" << input.characters.size() << "\n";
        return 0;
    }
    if (args.size() == 2 && args[0] == "validate") {
        const auto input = load<RaceInput>(std::string(args[1]), json::parseRaceInput);
        if (!input) return 1;
        if (printIssues(validateInput(*input).issues) != 0) return 1;
        std::cout << "input valid: " << input->raceId << ", schema " << input->schemaVersion
                  << ", crews=" << input->crews.size() << "\n";
        return 0;
    }
    if ((args.size() == 2 || (args.size() == 4 && args[2] == "--relations")) && args[0] == "roster") {
        const auto relations = args.size() == 4 ? std::optional<std::string>(args[3]) : std::nullopt;
        const auto pool = loadRoster(std::string(args[1]), relations);
        if (!pool) return 1;
        const auto issues = chariot::roster::validateRoster(*pool);
        printRosterIssues(issues, relations);
        if (!issues.empty()) return 1;
        std::cout << "roster valid: " << pool->rosterId << ", drivers=" << pool->drivers.size()
                  << ", horses=" << pool->horses.size() << ", chariots=" << pool->chariots.size() << "\n";
        for (const auto& t : pool->tracks)
            std::cout << "track " << t.track.trackId << " (" << t.name << "), laps " << t.track.laps
                      << ", sections " << t.track.sections.size() << "\n";
        for (const auto& r : pool->raceTypes)
            std::cout << "race type " << r.raceTypeId << " (" << r.name << "), horses "
                      << static_cast<unsigned>(r.category) << "\n";
        return 0;
    }
    if (args.size() >= 3 && args.size() % 2 == 1 && args[0] == "build") {
        std::optional<std::string> outPath, relations;
        for (std::size_t i = 3; i < args.size(); i += 2) {
            if (args[i] == "--out" && !outPath) outPath = std::string(args[i + 1]);
            else if (args[i] == "--relations" && !relations) relations = std::string(args[i + 1]);
            else { help(); return 2; }
        }
        const auto pool = loadRoster(std::string(args[1]), relations);
        const auto setup = load<chariot::roster::RaceSetup>(std::string(args[2]), json::parseRaceSetup);
        if (!pool || !setup) return 1;
        auto issues = chariot::roster::validateRoster(*pool);
        printRosterIssues(issues, relations);
        if (issues.empty()) {
            auto built = chariot::roster::buildRaceInput(*pool, *setup);
            issues = std::move(built.issues);
            if (built.ok()) {
                const auto text = json::writeRaceInput(*built.input);
                if (outPath) {
                    if (!writeFile(*outPath, text)) {
                        std::cerr << "cannot write " << *outPath << '\n';
                        return 1;
                    }
                } else {
                    std::cout << text;
                }
                return 0;
            }
            printRosterIssues(issues, std::nullopt);  // The setup's own.
        }
        return 1;
    }
    if (!args.empty() && args[0] == "run-demo") {
        const auto options = parseOptions(args, 1, false);
        if (!options) { help(); return 2; }
        return runRace(fixtures::laneDemoInput(), Ruleset{}, *options, Mode::run);
    }
    if (args.size() == 1 && args[0] == "catalog") {
        std::cout << json::writeActionCatalog(starterCatalog());
        return 0;
    }
    if (args.size() == 1 && args[0] == "injuries") {
        std::cout << json::writeInjuryCatalog(starterInjuries());
        return 0;
    }
    if (args.size() == 2 && args[0] == "replay") return runReplayRecord(std::string(args[1]));
    if (args.size() >= 2 && (args[0] == "run" || args[0] == "play" || args[0] == "resume" || args[0] == "batch")) {
        const Mode mode = args[0] == "play" ? Mode::play : args[0] == "resume" ? Mode::resume : Mode::run;
        const bool series = args[0] == "batch";
        const auto options = parseOptions(args, 2, true, mode, series);
        if (!options) { help(); return 2; }
        auto input = load<RaceInput>(std::string(args[1]), json::parseRaceInput);
        if (!input) return 1;
        Ruleset rules;
        if (options->rules) {
            auto loaded = load<Ruleset>(*options->rules, json::parseRuleset);
            if (!loaded) return 1;
            rules = std::move(*loaded);
        }
        if (series) return runSeries(std::move(*input), std::move(rules), *options);
        return runRace(std::move(*input), std::move(rules), *options, mode);
    }
    if (args.size() >= 2 && args[0] == "present") {
        // --pace, --every and --scope belong to present; the rest are run's inputs.
        PresentOptions present;
        std::vector<std::string_view> rest{args[0], args[1]};
        for (std::size_t i = 2; i < args.size(); i += 2) {
            if (i + 1 >= args.size()) { help(); return 2; }
            const auto value = args[i + 1];
            if (args[i] == "--pace") {
                if (!parsePace(value, present.pace)) { help(); return 2; }
            } else if (args[i] == "--every") {
                const auto every = parseUnsigned(value);
                if (!every || *every == 0) { help(); return 2; }
                present.every = *every;
            } else if (args[i] == "--scope") {
                if (value == "public") present.scope = chariot::presentation::Scope::public_view;
                else if (value == "debug") present.scope = chariot::presentation::Scope::debug;
                else { help(); return 2; }
            } else {
                rest.push_back(args[i]);
                rest.push_back(value);
            }
        }
        const auto options = parseOptions(rest, 2, true);
        if (!options || options->commands || options->record || options->checkpoint || options->trace ||
            options->journal || options->events) {
            help();
            return 2;
        }
        auto input = load<RaceInput>(std::string(args[1]), json::parseRaceInput);
        if (!input) return 1;
        Ruleset rules;
        if (options->rules) {
            auto loaded = load<Ruleset>(*options->rules, json::parseRuleset);
            if (!loaded) return 1;
            rules = std::move(*loaded);
        }
        return presentRace(std::move(*input), std::move(rules), *options, present);
    }
    if (args.size() >= 2 && args[0] == "serve") {
        // --step and --scope belong to serve; --rules, --policy, --catalog and
        // --injuries are run's inputs. The policy defaults to utility here.
        std::uint64_t stepTicks = 10;
        // Player by default: the window sees the player's own hidden values,
        // never the rivals' (owner, 22.12).
        auto scope = chariot::presentation::Scope::player;
        std::vector<std::string_view> rest{args[0], args[1]};
        bool policyGiven = false;
        std::optional<std::string> relations;
        for (std::size_t i = 2; i < args.size(); i += 2) {
            if (i + 1 >= args.size()) return serveUsage();
            const auto value = args[i + 1];
            if (args[i] == "--step") {
                const auto step = parseUnsigned(value);
                if (!step || *step == 0) { return serveUsage(); }
                stepTicks = *step;
            } else if (args[i] == "--relations" && !relations) {
                relations = std::string(value);
            } else if (args[i] == "--scope") {
                if (value == "public") scope = chariot::presentation::Scope::public_view;
                else if (value == "player") scope = chariot::presentation::Scope::player;
                else if (value == "debug") scope = chariot::presentation::Scope::debug;
                else { return serveUsage(); }
            } else if (args[i] == "--rules" || args[i] == "--policy" || args[i] == "--catalog" || args[i] == "--injuries") {
                policyGiven = policyGiven || args[i] == "--policy";
                rest.push_back(args[i]);
                rest.push_back(value);
            } else {
                return serveUsage();
            }
        }
        if (!policyGiven) {
            rest.push_back("--policy");
            rest.push_back("utility");
        }
        auto options = parseOptions(rest, 2, true);
        // No --script here, so the scripted policy would run without a plan.
        if (!options || options->policy == "scripted") return serveUsage();
        auto pool = loadRoster(std::string(args[1]), relations);
        if (!pool) return 1;
        if (const auto issues = chariot::roster::validateRoster(*pool); !issues.empty()) {
            printRosterIssues(issues, relations);
            return 1;
        }
        race_cli::GameHostOptions host;
        if (options->rules) {
            auto loaded = load<Ruleset>(*options->rules, json::parseRuleset);
            if (!loaded) return 1;
            host.rules = std::move(*loaded);
        }
        // Load the catalogues once: every race of the session shares them.
        auto ports = buildPorts(*options, RaceInput{});
        if (!ports) return 1;
        host.stepTicks = stepTicks;
        host.scope = scope;
        host.ports = [shared = *ports](const RaceInput&) { return std::optional<SessionPorts>(shared); };
        race_cli::GameHost game(std::move(*pool), std::move(host), std::cout);
        return game.run(std::cin);
    }
    if (!args.empty() && args[0] == "present-demo") {
        std::optional<std::string> outPath;
        double pace = 0;
        for (std::size_t i = 1; i < args.size(); i += 2) {
            const std::string_view option = args[i];
            if (i + 1 >= args.size() || (option != "--out" && option != "--pace") ||
                (option == "--pace" && !parsePace(args[i + 1], pace))) {
                std::cerr << "Usage: race-cli present-demo [--out <file.jsonl>] [--pace <speed>]\n";
                return 2;
            }
            if (option == "--out") outPath = std::string(args[i + 1]);
        }
        if (!outPath) return presentDemo(std::cout, pace, stdoutIsPipe());
        // Binary mode keeps LF line ends on every platform.
        std::ofstream file(*outPath, std::ios::binary | std::ios::trunc);
        if (!file) {
            std::cerr << "present-demo: cannot open " << *outPath << '\n';
            return 1;
        }
        return presentDemo(file, pace, false);
    }
    std::cerr << "Unknown command or missing arguments. See race-cli --help.\n";
    return 2;
}

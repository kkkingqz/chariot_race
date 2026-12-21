#include "chariot/race/session.hpp"
#include "chariot/race/validate.hpp"
#include "chariot/race_json/race_json.hpp"
#include "chariot/race_policies/scripted.hpp"
#include "chariot/race_policies/utility.hpp"
#include "demo_input.hpp"
#include "lanes_input.hpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace chariot::race;

void help() {
    std::cout << "race-cli 0.5.0 - chariot race host (P5: aggression, failures, injuries, DNF)\n"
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
              << "  race-cli run-demo [--out outcome.json] [--events events.jsonl]\n"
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
        std::cout << text;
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

// Replays a command journal; without one, player crews cannot be answered.
int runBatch(RaceSession& session, const std::vector<PlayerCommand>& commands, const RunOptions& options) {
    std::size_t next = 0;
    while (running(session)) {
        if (session.status() == SessionStatus::waiting_for_input) {
            const auto tick = session.currentTick();
            bool answered = false;
            for (; next < commands.size() && commands[next].tick == tick; ++next) {
                // A journal lists a tick's signals before its answers (signals
                // take effect when the tick starts).
                if (commands[next].kind == CommandKind::signal) {
                    std::cerr << "signal for " << commands[next].crewId << " at tick " << tick
                              << " comes after that tick's answers\n";
                    return 1;
                }
                if (!report(session.submit(commands[next]), commands[next])) return 1;
                answered = true;
            }
            if (!answered || session.status() == SessionStatus::waiting_for_input) {
                for (const auto& p : session.pendingDecisions())
                    std::cerr << "no command for " << p.crewId << " at tick " << p.tick << '\n';
                return 1;
            }
            continue;
        }
        // Signals of this tick go in before it starts; actions wait for their pause.
        while (next < commands.size() && commands[next].tick < session.currentTick()) {
            std::cerr << "command for tick " << commands[next].tick << " came too late\n";
            return 1;
        }
        while (next < commands.size() && commands[next].tick == session.currentTick() &&
               commands[next].kind == CommandKind::signal) {
            if (!report(session.submit(commands[next]), commands[next])) return 1;
            ++next;
        }
        session.advance(1);
    }
    if (next < commands.size()) std::cerr << "warning: " << commands.size() - next << " commands were not used\n";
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

int runRace(RaceInput input, Ruleset rules, const RunOptions& options, bool interactive) {
    policies::ScriptedPlan plan;
    if (options.script) {
        auto loaded = load<policies::ScriptedPlan>(*options.script, json::parseScriptedPlan);
        if (!loaded) return 1;
        plan = std::move(*loaded);
        if (const auto planIssues = policies::validateScriptedPlan(plan, input); !planIssues.empty())
            return printIssues(planIssues);
    }
    SessionPorts ports;
    ports.policy = makePolicy(options.policy, std::move(plan));
    if (options.catalog) {
        auto loaded = load<ActionCatalog>(*options.catalog, json::parseActionCatalog);
        if (!loaded) return 1;
        ports.catalog = std::make_shared<const ActionCatalog>(std::move(*loaded));
    }
    if (options.injuries) {
        auto loaded = load<InjuryCatalog>(*options.injuries, json::parseInjuryCatalog);
        if (!loaded) return 1;
        ports.injuries = std::make_shared<const InjuryCatalog>(std::move(*loaded));
    }
    ports.options.trace = options.trace.has_value();
    std::vector<PlayerCommand> commands;
    if (options.commands) {
        auto loaded = load<std::vector<PlayerCommand>>(*options.commands, json::parseCommands);
        if (!loaded) return 1;
        commands = std::move(*loaded);
    }
    auto created = RaceSession::create(std::move(input), std::move(rules), std::move(ports));
    if (!created.session) return printIssues(created.issues);
    return interactive ? runInteractive(*created.session, options) : runBatch(*created.session, commands, options);
}

std::optional<RunOptions> parseOptions(const std::vector<std::string_view>& args, std::size_t from, bool allowInputs,
                                       bool interactive = false) {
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
        else if (allowInputs && args[i] == "--policy") options.policy = value;
        else return std::nullopt;
    }
    if (options.policy != "scripted" && options.policy != "utility" && options.policy != "greedy") return std::nullopt;
    if (options.script && options.policy != "scripted") return std::nullopt;
    if (interactive && options.commands) return std::nullopt;
    return options;
}
} // namespace

int main(int argc, char* argv[]) {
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
    if (!args.empty() && args[0] == "run-demo") {
        const auto options = parseOptions(args, 1, false);
        if (!options) { help(); return 2; }
        return runRace(fixtures::laneDemoInput(), Ruleset{}, *options, false);
    }
    if (args.size() == 1 && args[0] == "catalog") {
        std::cout << json::writeActionCatalog(starterCatalog());
        return 0;
    }
    if (args.size() == 1 && args[0] == "injuries") {
        std::cout << json::writeInjuryCatalog(starterInjuries());
        return 0;
    }
    if (args.size() >= 2 && (args[0] == "run" || args[0] == "play")) {
        const auto options = parseOptions(args, 2, true, args[0] == "play");
        if (!options) { help(); return 2; }
        auto input = load<RaceInput>(std::string(args[1]), json::parseRaceInput);
        if (!input) return 1;
        Ruleset rules;
        if (options->rules) {
            auto loaded = load<Ruleset>(*options->rules, json::parseRuleset);
            if (!loaded) return 1;
            rules = std::move(*loaded);
        }
        return runRace(std::move(*input), std::move(rules), *options, args[0] == "play");
    }
    std::cerr << "Unknown command or missing arguments. See race-cli --help.\n";
    return 2;
}

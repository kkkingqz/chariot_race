#include "chariot/race/session.hpp"
#include "chariot/race/validate.hpp"
#include "chariot/race_json/race_json.hpp"
#include "chariot/race_policies/scripted.hpp"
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
    std::cout << "race-cli 0.3.0 - chariot race host (P2: lanes, lane changes, incidents; scripted plans)\n"
              << "Usage:\n"
              << "  race-cli --help\n"
              << "  race-cli validate-demo\n"
              << "  race-cli validate <input.json>\n"
              << "  race-cli run <input.json> [--rules rules.json] [--script script.json]\n"
              << "               [--out outcome.json] [--events events.jsonl]\n"
              << "  race-cli run-demo [--out outcome.json] [--events events.jsonl]\n"
              << "Outcome goes to stdout unless --out is given; diagnostics go to stderr.\n"
              << "Exit codes: 0 completed, 1 invalid input or race fault, 2 usage error.\n";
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
    std::optional<std::string> rules, script, out, events;
};

int runRace(RaceInput input, Ruleset rules, policies::ScriptedPlan plan, const RunOptions& options) {
    if (const auto planIssues = policies::validateScriptedPlan(plan, input); !planIssues.empty())
        return printIssues(planIssues);
    auto created = RaceSession::create(std::move(input), std::move(rules),
                                       std::make_shared<policies::ScriptedPolicy>(std::move(plan)));
    if (!created.session) return printIssues(created.issues);
    auto& session = *created.session;
    session.advance(session.input().maxTicks);
    if (options.events) {
        std::string lines;
        for (const auto& event : session.events()) lines += json::writeEventLine(event) + "\n";
        if (!writeFile(*options.events, lines)) {
            std::cerr << "cannot write " << *options.events << '\n';
            return 1;
        }
    }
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

std::optional<RunOptions> parseOptions(const std::vector<std::string_view>& args, std::size_t from, bool allowInputs) {
    RunOptions options;
    for (std::size_t i = from; i < args.size(); i += 2) {
        if (i + 1 >= args.size()) return std::nullopt;
        const auto value = std::string(args[i + 1]);
        if (args[i] == "--out") options.out = value;
        else if (args[i] == "--events") options.events = value;
        else if (allowInputs && args[i] == "--rules") options.rules = value;
        else if (allowInputs && args[i] == "--script") options.script = value;
        else return std::nullopt;
    }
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
        return runRace(fixtures::laneDemoInput(), Ruleset{}, policies::ScriptedPlan{}, *options);
    }
    if (args.size() >= 2 && args[0] == "run") {
        const auto options = parseOptions(args, 2, true);
        if (!options) { help(); return 2; }
        auto input = load<RaceInput>(std::string(args[1]), json::parseRaceInput);
        if (!input) return 1;
        Ruleset rules;
        if (options->rules) {
            auto loaded = load<Ruleset>(*options->rules, json::parseRuleset);
            if (!loaded) return 1;
            rules = std::move(*loaded);
        }
        policies::ScriptedPlan plan;
        if (options->script) {
            auto loaded = load<policies::ScriptedPlan>(*options->script, json::parseScriptedPlan);
            if (!loaded) return 1;
            plan = std::move(*loaded);
        }
        return runRace(std::move(*input), std::move(rules), std::move(plan), *options);
    }
    std::cerr << "Unknown command or missing arguments. See race-cli --help.\n";
    return 2;
}

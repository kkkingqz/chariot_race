// G3 tests (ADR-0020): race-session/1 through the game host in memory —
// hello, start, steps that show every tick and stop at a player decision,
// actions and signals, refusals, the end of a race, a new race replacing
// one in progress, the end of input, and the command codec.

#include "game_host.hpp"

#include "chariot/presentation/presentation.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race_json/race_json.hpp"
#include "chariot/race_policies/utility.hpp"
#include "chariot/race_roster/roster.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace chariot;
using nlohmann::json;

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

std::string readFixture(const std::string& name) {
    std::ifstream file(std::string(CHARIOT_SOURCE_DIR) + "/fixtures/" + name, std::ios::binary);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

// The default roster with its relations file (H4), as the game reads it.
roster::Roster defaultRoster() {
    auto out = race::json::parseRoster(readFixture("roster/default_roster.json5")).value.value_or(roster::Roster{});
    out.relationships = race::json::parseRelations(readFixture("roster/default_relations.json5"))
                            .value.value_or(std::vector<race::Relationship>{});
    return out;
}
roster::RaceSetup defaultSetup() { return race::json::parseRaceSetup(readFixture("roster/default_setup.json5")).value.value_or(roster::RaceSetup{}); }

race::Ruleset baselineRules() {
    return race::json::parseRuleset(readFixture("rules/baseline.json")).value.value_or(race::Ruleset{});
}

race_cli::GameHostOptions hostOptions(presentation::Scope scope = presentation::Scope::player) {
    race_cli::GameHostOptions options;
    options.scope = scope;
    options.rules = baselineRules();
    options.ports = [](const race::RaceInput&) {
        race::SessionPorts ports;
        ports.policy = std::make_shared<race::policies::UtilityPolicy>();
        return std::optional<race::SessionPorts>(ports);
    };
    return options;
}

std::string startLine(const roster::RaceSetup& setup) {
    race::json::SessionCommand command;
    command.kind = race::json::SessionCommandKind::start;
    command.setup = setup;
    return race::json::writeSessionCommand(command);
}

// The host with its output; read() returns the lines written since the last read.
struct Harness {
    explicit Harness(presentation::Scope scope = presentation::Scope::player) : host(defaultRoster(), hostOptions(scope), out) {}
    std::ostringstream out;
    race_cli::GameHost host;
    std::size_t readFrom = 0;

    std::vector<json> read() {
        const auto text = out.str();
        std::vector<json> lines;
        std::istringstream in(text.substr(readFrom));
        readFrom = text.size();
        std::string line;
        while (std::getline(in, line)) lines.push_back(json::parse(line));
        return lines;
    }
    std::vector<json> send(const std::string& line) {
        host.handle(line);
        return read();
    }
};

std::size_t count(const std::vector<json>& lines, std::string_view kind) {
    return static_cast<std::size_t>(std::count_if(lines.begin(), lines.end(), [&](const json& l) { return l["kind"] == kind; }));
}

const json* find(const std::vector<json>& lines, std::string_view kind) {
    for (const auto& l : lines)
        if (l["kind"] == kind) return &l;
    return nullptr;
}

std::string bestAction(const json& decision) {
    std::string best;
    double utility = -1e300;
    for (const auto& o : decision["options"])
        if (o["available"].get<bool>() && o["utility"].get<double>() > utility) {
            utility = o["utility"].get<double>();
            best = o["actionId"].get<std::string>();
        }
    return best;
}

void helloAndStart() {
    Harness h;
    h.host.hello();
    auto lines = h.read();
    check(lines.size() == 1 && lines[0]["kind"] == "session.hello", "hello is one line");
    check(lines[0]["protocol"] == "race-session" && lines[0]["schemaVersion"] == 1 && lines[0]["stepTicks"] == 10,
          "hello names the protocol and the default step");
    // Public scope: names and choices only, no hidden values.
    const auto& view = lines[0]["roster"];
    check(lines[0]["rosterView"] == "public" && view["rosterId"] == "roster.default" && view["drivers"].size() == 8 &&
              view["horses"].size() == 24 && view["chariots"].empty() && view["componentTypes"].size() == 9 &&
              view["tracks"].size() == 2 && view["raceTypes"].size() == 3,
          "the public roster lists drivers, horses, chariot parts, tracks and race types");
    check(view["componentTypes"][0]["name"] == "Лёгкий каркас" && view["componentTypes"][0].contains("parameters"),
          "equipment is public with its names and parameters (H2)");
    // H3 (ADR-0025): the pre-start window shows and edits every character,
    // so characters come with their values and the skill and trait lists.
    check(view["drivers"][0]["characterId"] == "driver.cassius" && view["drivers"][0]["name"] == "Кассий" &&
              view["drivers"][0]["attributes"]["temperament"].is_number() &&
              view["drivers"][0]["worldview"]["others"] == "kind" && view["skills"].size() == 23 &&
              view["traits"].size() == 5,
          "characters come with their values, the skill and trait lists too");
    check(view["relationships"].size() == 9 && view["relationships"][6]["fromId"] == "horse.ventus",
          "relationships come too, horses' as well (H4)");
    check(view["tracks"][0].contains("sections"), "tracks are public with their sections");

    Harness debug(presentation::Scope::debug);
    debug.host.hello();
    const auto full = debug.read();
    const auto roster = race::json::parseRoster(full[0]["roster"].dump());
    check(full[0]["rosterView"] == "full" && roster.ok() && roster.value->rosterId == "roster.default" &&
              roster.value->drivers.size() == 8 && roster.value->tracks.size() == 2,
          "in debug scope the hello carries the whole roster, which reads back as a roster");
    if (roster.ok()) check(roster::validateRoster(*roster.value).empty(), "the roster in hello is valid");

    lines = h.send(R"({"cmd":"step","ticks":5})");
    check(lines.size() == 1 && lines[0]["kind"] == "session.rejected" && lines[0]["reason"] == "no_race",
          "step before start is refused");
    lines = h.send(R"({"cmd":"action","crewId":"crew.cassius","value":"accelerate"})");
    check(lines.size() == 1 && lines[0]["reason"] == "no_race" && lines[0]["cmd"] == "action", "action before start is refused");

    lines = h.send(startLine(defaultSetup()));
    check(lines.size() >= 4, "start writes started, begin, a snapshot and paused");
    if (lines.size() >= 4) {
        check(lines[0]["kind"] == "session.started" && lines[0]["raceId"] == "race.default.biga" &&
                  lines[0]["playerCrews"] == json::array({"crew.cassius"}) && lines[0]["tickDurationUs"] == 100000,
              "started names the race and the player crews");
        check(lines[1]["kind"] == "begin" && lines[1]["protocol"] == "race-presentation", "then the race's stream begins");
        check(lines[1]["scope"] == "player", "in player scope by default");
        bool own = false, rivals = false;
        for (const auto& crew : lines[2]["crews"]) {
            if (crew["crewId"] == "crew.cassius") own = crew.contains("debug") && crew["debug"].contains("driver.stamina");
            else rivals = rivals || crew.contains("debug");
        }
        check(own, "the player's own crew carries its hidden values (stamina...)");
        check(!rivals, "rivals carry none");
        check(lines[2]["kind"] == "snapshot" && lines[2]["tick"] == 0, "with a snapshot of the start");
        check(lines.back()["kind"] == "session.paused" && lines.back()["tick"] == 0 && lines.back()["reason"] == "step",
              "then the host waits at tick 0");
    }
}

void stepsAndDecisions() {
    Harness h;
    h.send(startLine(defaultSetup()));
    // The first tick asks the player at once (the start decision).
    auto lines = h.send(R"({"cmd":"step","ticks":10})");
    // A copy: lines is reused below.
    const auto* found = find(lines, "session.decision");
    const std::optional<json> decision = found ? std::optional<json>(*found) : std::nullopt;
    check(decision && (*decision)["crewId"] == "crew.cassius" && !(*decision)["options"].empty(),
          "a step stops at the player's decision");
    check(lines.back()["kind"] == "session.paused" && lines.back()["reason"] == "decision", "and says why it stopped");
    if (decision) {
        for (const auto& o : (*decision)["options"])
            check(!o.contains("probability") && o.contains("actionId") && o.contains("available"),
                  "an option carries the action, whether it is open and its utility");
    }
    check(h.host.session() && h.host.session()->status() == race::SessionStatus::waiting_for_input, "the race waits");

    lines = h.send(R"({"cmd":"step","ticks":10})");
    check(lines.size() == 1 && lines[0]["reason"] == "decision_pending", "no step while the decision waits");
    lines = h.send(R"({"cmd":"action","crewId":"crew.cassius","value":"fly"})");
    check(lines.size() == 1 && lines[0]["kind"] == "session.rejected" && lines[0]["reason"] == "unknown_action",
          "an unknown action is refused with the race's reason");
    lines = h.send(R"({"cmd":"action","crewId":"crew.marcus","value":"accelerate"})");
    check(lines.size() == 1 && lines[0]["reason"] == "no_decision_pending", "another crew's action is refused");
    lines = h.send(R"({"cmd":"signal","crewId":"crew.cassius","value":"sing"})");
    check(lines.size() == 1 && lines[0]["reason"] == "unknown_signal", "an unknown signal is refused");
    if (decision) {
        lines = h.send(R"({"cmd":"action","crewId":"crew.cassius","value":")" + bestAction(*decision) + R"("})");
        check(lines.size() == 1 && lines[0]["kind"] == "session.accepted" && lines[0]["cmd"] == "action", "the answer is accepted");
    }
    lines = h.send(R"({"cmd":"signal","crewId":"crew.cassius","value":"push"})");
    check(lines.size() == 1 && lines[0]["kind"] == "session.accepted" && lines[0]["cmd"] == "signal", "a signal is accepted");

    // Steps until a full step runs without a decision: N ticks, N snapshots.
    bool fullStep = false;
    for (int guard = 0; guard < 200 && !fullStep; ++guard) {
        const auto before = h.host.session()->currentTick();
        lines = h.send(R"({"cmd":"step","ticks":7})");
        if (lines.back()["reason"] == "decision") {
            const auto* d = find(lines, "session.decision");
            if (d) h.send(R"({"cmd":"action","crewId":"crew.cassius","value":")" + bestAction(*d) + R"("})");
            continue;
        }
        if (lines.back()["reason"] != "step") break;
        fullStep = true;
        check(h.host.session()->currentTick() == before + 7, "a step runs its ticks");
        check(count(lines, "snapshot") == 7, "and shows a snapshot after each one");
        check(lines.back()["tick"] == before + 7, "paused says the tick reached");
        std::uint64_t last = before;
        bool rising = true;
        for (const auto& l : lines)
            if (l["kind"] == "snapshot") {
                rising = rising && l["tick"].get<std::uint64_t>() == last + 1;
                last = l["tick"].get<std::uint64_t>();
            }
        check(rising, "snapshots come tick by tick");
    }
    check(fullStep, "some step runs without a decision");
}

// Plays the default race to the end, always taking the best-rated action.
void raceToTheEnd() {
    Harness h;
    h.send(startLine(defaultSetup()));
    std::vector<json> lines;
    int decisions = 0;
    for (int guard = 0; guard < 2000; ++guard) {
        lines = h.send(R"({"cmd":"step","ticks":25})");
        const auto reason = lines.back()["reason"];
        if (reason == "decision") {
            ++decisions;
            for (const auto& l : lines)
                if (l["kind"] == "session.decision")
                    h.send(R"({"cmd":"action","crewId":")" + l["crewId"].get<std::string>() + R"(","value":")" +
                           bestAction(l) + R"("})");
            continue;
        }
        if (reason != "step") break;
    }
    check(decisions > 0, "the player decided during the race");
    check(lines.back()["kind"] == "session.paused" && lines.back()["reason"] == "completed", "the race completes");
    const auto end = std::find_if(lines.begin(), lines.end(), [](const json& l) { return l["kind"] == "end"; });
    const auto outcome = std::find_if(lines.begin(), lines.end(), [](const json& l) { return l["kind"] == "session.outcome"; });
    check(end != lines.end() && (*end)["reason"] == "completed", "its stream ends as completed");
    check(outcome != lines.end() && end < outcome, "then the outcome follows");
    if (outcome != lines.end()) {
        check((*outcome)["outcome"]["kind"] == "race-outcome" && (*outcome)["outcome"]["result"] == "finished",
              "the outcome is the race's outcome document");
        const auto& doc = (*outcome)["outcome"];
        check(doc["classification"].size() == 6, "the whole classification is public");
        bool ownOnly = doc["actors"].size() == 3 && doc["equipment"].size() == 1 &&
                       doc["equipment"][0]["crewId"] == "crew.cassius";
        for (const auto& actor : doc["actors"]) {
            const auto id = actor["characterId"].get<std::string>();
            ownOnly = ownOnly && (id == "driver.cassius" || id == "horse.ventus" || id == "horse.aquila");
        }
        check(ownOnly, "the outcome keeps final Stamina and equipment of the player's crew only");
    }

    // The same race run directly, with the same answers, ends the same way:
    // showing every tick does not change the race.
    const auto built = roster::buildRaceInput(defaultRoster(), defaultSetup());
    race::SessionPorts ports;
    ports.policy = std::make_shared<race::policies::UtilityPolicy>();
    auto direct = race::RaceSession::create(*built.input, baselineRules(), ports);
    const auto& journal = h.host.session()->commandJournal();
    std::size_t next = 0;
    while (direct.session && direct.session->status() != race::SessionStatus::completed &&
           direct.session->status() != race::SessionStatus::faulted) {
        direct.session->advance(1000000);
        while (direct.session->status() == race::SessionStatus::waiting_for_input && next < journal.size()) {
            auto command = journal[next++];
            (void)direct.session->submit(command);
        }
        if (direct.session->status() == race::SessionStatus::waiting_for_input) break;
    }
    check(direct.session && direct.session->digest() == h.host.session()->digest(), "the host's race matches a direct run");

    lines = h.send(R"({"cmd":"step","ticks":1})");
    check(lines.size() == 1 && lines[0]["reason"] == "no_race", "no step after the race ended");
    // A new race after the end.
    lines = h.send(startLine(defaultSetup()));
    check(find(lines, "session.started") && find(lines, "begin") && count(lines, "end") == 0, "a new race starts after the end");
}

void refusalsAndRestart() {
    Harness h;
    auto lines = h.send("not json");
    check(lines.size() == 1 && lines[0]["kind"] == "session.rejected" && lines[0]["reason"] == "invalid_command" &&
              !lines[0]["issues"].empty(),
          "a line that is not JSON is refused");
    lines = h.send(R"({"cmd":"step","ticks":0})");
    check(lines[0]["cmd"] == "step" && lines[0]["issues"].size() == 1, "a refused known command is named, one issue per fault");
    lines = h.send(R"({"cmd":5})");
    check(lines[0]["cmd"] == "unknown" && lines[0]["issues"].size() == 1, "a cmd that is not a string is one issue");
    for (const auto* bad : {R"({"cmd":"step"})", R"({"cmd":"step","ticks":0})", R"({"cmd":"step","ticks":-3})",
                            R"({"cmd":"step","ticks":3,"extra":1})", R"({"cmd":"start"})", R"({"cmd":"action","crewId":"x"})",
                            R"({"cmd":"jump"})", R"({"ticks":3})", R"([1,2])"}) {
        lines = h.send(bad);
        check(lines.size() == 1 && lines[0]["reason"] == "invalid_command", std::string("refused: ") + bad);
    }
    auto setup = defaultSetup();
    setup.trackId = "track.nowhere";
    lines = h.send(startLine(setup));
    check(lines.size() == 1 && lines[0]["reason"] == "invalid_setup" && !lines[0]["issues"].empty(),
          "a setup the roster cannot build is refused with its problems");
    check(h.host.session() == nullptr, "and starts nothing");

    lines = h.send(startLine(defaultSetup()));
    check(find(lines, "session.started") != nullptr, "a good setup still starts after a refusal");
    h.send(R"({"cmd":"step","ticks":3})");
    // A second start replaces the race in progress: its stream ends first.
    auto other = defaultSetup();
    other.raceId = "race.second";
    other.trackId = "track.small_oval";
    other.crews.resize(3);
    lines = h.send(startLine(other));
    check(!lines.empty() && lines[0]["kind"] == "end" && lines[0]["reason"] == "aborted", "the race in progress ends as aborted");
    const auto* started = find(lines, "session.started");
    check(started && (*started)["raceId"] == "race.second", "then the new race starts");

    lines = h.send(R"({"cmd":"quit"})");
    check(lines.size() == 2 && lines[0]["kind"] == "end" && lines[1]["kind"] == "session.accepted", "quit ends the open race");
}

// Public scope: no hidden values at all, not even the player's.
void publicScope() {
    Harness h(presentation::Scope::public_view);
    const auto lines = h.send(startLine(defaultSetup()));
    const auto* begin = find(lines, "begin");
    check(begin && (*begin)["scope"] == "public", "serve --scope public says so");
    bool none = true;
    for (const auto& l : lines)
        if (l["kind"] == "snapshot")
            for (const auto& crew : l["crews"]) none = none && !crew.contains("debug");
    check(none, "public scope frames carry no hidden values");
}

// A race that runs out of ticks faults: its stream ends as faulted, no outcome.
void faultedRace() {
    Harness h;
    auto setup = defaultSetup();
    setup.maxTicks = 5;
    h.send(startLine(setup));
    std::vector<json> lines;
    for (int guard = 0; guard < 50; ++guard) {
        lines = h.send(R"({"cmd":"step","ticks":10})");
        if (lines.back()["reason"] != "decision") break;
        for (const auto& l : lines)
            if (l["kind"] == "session.decision")
                h.send(R"({"cmd":"action","crewId":")" + l["crewId"].get<std::string>() + R"(","value":")" + bestAction(l) + R"("})");
    }
    check(lines.back()["kind"] == "session.paused" && lines.back()["reason"] == "faulted", "a race out of ticks faults");
    const auto* end = find(lines, "end");
    check(end && (*end)["reason"] == "faulted", "its stream ends as faulted");
    check(find(lines, "session.outcome") == nullptr, "a faulted race has no outcome");
    lines = h.send(R"({"cmd":"step","ticks":1})");
    check(lines.size() == 1 && lines[0]["reason"] == "no_race", "no step after a fault");
}

// Several player crews: each waits with its own decision; a signal can come
// while they wait; the step resumes once all have answered.
void severalPlayers() {
    Harness h;
    auto setup = defaultSetup();
    for (std::size_t i = 0; i < 3; ++i) setup.crews[i].controlMode = race::ControlMode::player_driver;
    auto lines = h.send(startLine(setup));
    const auto* started = find(lines, "session.started");
    check(started && (*started)["playerCrews"].size() == 3, "three player crews");
    std::vector<json> decisions;
    for (int guard = 0; guard < 200 && decisions.size() < 2; ++guard) {
        lines = h.send(R"({"cmd":"step","ticks":10})");
        decisions.clear();
        for (const auto& l : lines)
            if (l["kind"] == "session.decision") decisions.push_back(l);
        if (decisions.size() >= 2) break;
        for (const auto& d : decisions)
            h.send(R"({"cmd":"action","crewId":")" + d["crewId"].get<std::string>() + R"(","value":")" + bestAction(d) + R"("})");
    }
    check(decisions.size() >= 2, "several crews wait at once, one decision line each");
    if (decisions.size() < 2) return;
    const auto first = decisions[0]["crewId"].get<std::string>();
    const auto second = decisions[1]["crewId"].get<std::string>();
    lines = h.send(R"({"cmd":"action","crewId":")" + first + R"(","value":")" + bestAction(decisions[0]) + R"("})");
    check(lines.size() == 1 && lines[0]["kind"] == "session.accepted", "the first crew answers");
    lines = h.send(R"({"cmd":"action","crewId":")" + first + R"(","value":")" + bestAction(decisions[0]) + R"("})");
    check(lines.size() == 1 && lines[0]["reason"] == "already_answered", "a crew answers once");
    lines = h.send(R"({"cmd":"step","ticks":1})");
    check(lines.size() == 1 && lines[0]["reason"] == "decision_pending", "the step waits for the other crews");
    lines = h.send(R"({"cmd":"signal","crewId":")" + second + R"(","value":"careful"})");
    check(lines.size() == 1 && lines[0]["kind"] == "session.accepted", "a signal is taken while decisions wait");
    for (std::size_t i = 1; i < decisions.size(); ++i)
        h.send(R"({"cmd":"action","crewId":")" + decisions[i]["crewId"].get<std::string>() + R"(","value":")" +
               bestAction(decisions[i]) + R"("})");
    check(h.host.session()->status() == race::SessionStatus::running, "once all have answered the race goes on");
    lines = h.send(R"({"cmd":"step","ticks":1})");
    check(lines.back()["kind"] == "session.paused", "and the next step runs");
}

void runLoop() {
    std::ostringstream out;
    race_cli::GameHost host(defaultRoster(), hostOptions(), out);
    std::istringstream in(startLine(defaultSetup()) + "\n\n   \n" + R"({"cmd":"step","ticks":1})" + "\n");
    check(host.run(in) == 0, "run returns 0");
    std::vector<json> lines;
    std::istringstream text(out.str());
    std::string line;
    while (std::getline(text, line)) lines.push_back(json::parse(line));
    check(!lines.empty() && lines.front()["kind"] == "session.hello", "run says hello first");
    check(!lines.empty() && lines.back()["kind"] == "end" && lines.back()["reason"] == "aborted",
          "the end of input ends the open race as aborted");
    check(count(lines, "session.rejected") == 0, "blank lines are skipped");

    std::ostringstream quitOut;
    race_cli::GameHost quitter(defaultRoster(), hostOptions(), quitOut);
    std::istringstream quitIn(std::string(R"({"cmd":"quit"})") + "\n" + startLine(defaultSetup()) + "\n");
    check(quitter.run(quitIn) == 0 && quitter.session() == nullptr, "nothing is read after quit");
}

void codec() {
    race::json::SessionCommand step;
    step.kind = race::json::SessionCommandKind::step;
    step.ticks = 12;
    const auto stepBack = race::json::parseSessionCommand(race::json::writeSessionCommand(step));
    check(stepBack.ok() && stepBack.value->kind == race::json::SessionCommandKind::step && stepBack.value->ticks == 12,
          "step round trip");
    race::json::SessionCommand signal;
    signal.kind = race::json::SessionCommandKind::signal;
    signal.crewId = "crew.cassius";
    signal.value = "hold";
    const auto signalBack = race::json::parseSessionCommand(race::json::writeSessionCommand(signal));
    check(signalBack.ok() && signalBack.value->crewId == "crew.cassius" && signalBack.value->value == "hold",
          "signal round trip");
    const auto startBack = race::json::parseSessionCommand(startLine(defaultSetup()));
    check(startBack.ok() && startBack.value->setup && startBack.value->setup->crews.size() == 6 &&
              startBack.value->setup->crews[0].controlMode == race::ControlMode::player_driver,
          "start round trip keeps the setup");
    const auto bad = race::json::parseSessionCommand(R"({"cmd":"start","setup":{"kind":"race-setup","crews":[{"crewId":""}]}})");
    check(!bad.ok() && std::any_of(bad.issues.begin(), bad.issues.end(),
                                   [](const race::json::ParseIssue& i) { return i.path.rfind("/setup", 0) == 0; }),
          "setup problems carry /setup paths");
    check(race::json::writeSessionCommand(step).find('\n') == std::string::npos, "a command is one line");
    const auto rosterLine = race::json::writeRoster(defaultRoster(), true);
    check(rosterLine.find('\n') == std::string::npos, "a roster can be one line");
    const auto rosterBack = race::json::parseRoster(race::json::writeRoster(defaultRoster()));
    check(rosterBack.ok() && race::json::writeRoster(*rosterBack.value) == race::json::writeRoster(defaultRoster()),
          "roster round trip");
}

} // namespace

int main() {
    helloAndStart();
    stepsAndDecisions();
    raceToTheEnd();
    refusalsAndRestart();
    faultedRace();
    publicScope();
    severalPlayers();
    runLoop();
    codec();
    std::cout << checkCount - failures << '/' << checkCount << " game host checks passed\n";
    return failures == 0 ? 0 : 1;
}

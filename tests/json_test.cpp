// JSON adapter: fixture files equal the typed fixtures, strict field checks,
// ruleset and script parsing, canonical outcome and event writers.

#include "chariot/race/replay.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race/validate.hpp"
#include "chariot/race_policies/utility.hpp"
#include "chariot/race_json/race_json.hpp"
#include "demo_input.hpp"
#include "lanes_input.hpp"

#include <fstream>
#include <memory>
#include <iostream>
#include <sstream>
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
std::string readFixture(const std::string& relative) {
    std::ifstream file(std::string(CHARIOT_SOURCE_DIR) + "/fixtures/" + relative, std::ios::binary);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}
template<class T>
bool rejectsAt(const json::Parsed<T>& parsed, std::string_view path) {
    for (const auto& issue : parsed.issues)
        if (issue.path == path) return !parsed.value.has_value();
    return false;
}

// P6 formats: checkpoint, replay record, batch summary, ruleset writer.
void p6Formats() {
    auto ports = [] {
        SessionPorts p;
        p.policy = std::make_shared<policies::UtilityPolicy>(policies::UtilitySettings{1.0});
        return p;
    };
    auto input = fixtures::decisionsDemoInput();
    input.crews[0].controlMode = ControlMode::player_driver;
    auto session = std::move(RaceSession::create(input, {}, ports()).session);
    std::vector<PlayerCommand> commands;
    while (session && session->currentTick() < 150) {
        if (session->status() == SessionStatus::waiting_for_input) {
            for (const auto& pd : session->pendingDecisions())
                session->submit({0, pd.crewId, CommandKind::action, "hold_pace"});
            continue;
        }
        if (!session->inTick() && session->currentTick() == 40) session->submit({0, "crew.2", CommandKind::signal, "push"});
        session->advance(1);
    }
    check(session != nullptr, "P6 session created");
    if (!session) return;
    const auto cp = session->checkpoint();
    const auto text = json::writeCheckpoint(cp);
    const auto parsed = json::parseCheckpoint(text);
    check(parsed.ok() && json::writeCheckpoint(*parsed.value) == text, "checkpoint round trip is stable");
    if (parsed.ok()) {
        auto resumed = RaceSession::resume(input, {}, ports(), *parsed.value);
        check(resumed.session && resumed.session->digest() == session->digest(), "parsed checkpoint resumes the race");
    }
    auto tampered = text;
    tampered.replace(tampered.find("\"tick\""), 6, "\"tock\"");
    check(!json::parseCheckpoint(tampered).ok(), "unknown checkpoint field rejected");
    auto wrongKind = text;
    wrongKind.replace(wrongKind.find("race-checkpoint"), 15, "race-replay-xx");
    check(!json::parseCheckpoint(wrongKind).ok(), "wrong checkpoint kind rejected");

    json::ReplayRecord record;
    record.input = input;
    record.policy = "utility";
    record.policyId = session->policy().policyId();
    record.settingsId = session->settingsId();
    record.catalog = session->catalog();
    record.injuries = session->injuryCatalog();
    record.commands = cp.journal;
    record.digest = cp.digest;
    const auto recordText = json::writeReplayRecord(record);
    const auto again = json::parseReplayRecord(recordText);
    check(again.ok() && json::writeReplayRecord(*again.value) == recordText, "replay record round trip is stable");
    if (again.ok()) {
        check(fingerprint(again.value->input) == fingerprint(input) &&
                  fingerprint(again.value->catalog) == fingerprint(record.catalog) &&
                  fingerprint(again.value->injuries) == fingerprint(record.injuries) && again.value->digest == cp.digest,
              "replay record keeps fingerprints and digest");
    }
    auto emptyPolicy = recordText;
    emptyPolicy.replace(emptyPolicy.find("\"policy\": \"utility\""), 19, "\"policy\": \"\"");
    check(!json::parseReplayRecord(emptyPolicy).ok(), "empty policy rejected");
    auto emptyKind = text;
    emptyKind.replace(emptyKind.find("\"race-checkpoint\""), 17, "\"\"");
    check(!json::parseCheckpoint(emptyKind).ok(), "empty kind rejected");
    auto actionPending = cp;
    actionPending.pendingSignals.push_back({cp.tick + 1, "crew.1", CommandKind::action, "hold_pace"});
    check(!json::parseCheckpoint(json::writeCheckpoint(actionPending)).ok(), "an action among pending signals rejected");
    check(again.ok() && again.value->settingsId == session->settingsId() && !again.value->settingsId.empty(),
          "replay record keeps the settings ID");
    auto badDigest = recordText;
    const auto at = badDigest.find("\"digest\": \"") + 11;
    badDigest.replace(at, 1, "g");
    check(!json::parseReplayRecord(badDigest).ok(), "non-hex digest rejected");

    Ruleset rules;
    rules.maxSpeedMps = 21.5;
    const auto rulesText = json::writeRuleset(rules);
    const auto rulesBack = json::parseRuleset(rulesText);
    check(rulesBack.ok() && fingerprint(*rulesBack.value) == fingerprint(rules), "ruleset writer round trips");

    BatchRequest request{fixtures::decisionsDemoInput(), {}, {1, 2}, ports};
    const auto races = runBatch(request);
    const auto summary = json::writeBatchSummary(summarize(races), races);
    check(summary.find("\"kind\": \"race-batch\"") != std::string::npos && summary.find("\"races\": 2") != std::string::npos &&
              summary.find("\"winners\"") != std::string::npos,
          "batch summary written");
}
} // namespace

// JSON5 (owner, 2026-12-22): the JSON5 fixture is the same race; JSON5
// syntax is rewritten to strict JSON, every other rule stays.
void json5() {
    const auto five = json::parseRaceInput(readFixture("lanes/oval_v4.json5"));
    const auto plain = json::parseRaceInput(readFixture("lanes/oval_v4.json"));
    check(five.ok() && plain.ok() && json::writeRaceInput(*five.value) == json::writeRaceInput(*plain.value),
          "the JSON5 fixture equals the JSON one");
    auto rules = [](std::string_view text) { return json::parseRuleset(text); };
    const auto base = readFixture("rules/baseline.json");
    const auto ok = json::parseRuleset(base);
    check(ok.ok(), "baseline ruleset parses");
    auto same = [&](std::string text) {
        const auto r = rules(text);
        return r.ok() && json::writeRuleset(*r.value) == json::writeRuleset(*ok.value);
    };
    // Rewrite the baseline as JSON5 in several ways.
    std::string unquoted = base;
    for (std::size_t at = unquoted.find("\"rulesetId\":"); at != std::string::npos; at = std::string::npos)
        unquoted.replace(at, 12, "rulesetId:");
    check(same(unquoted), "unquoted key");
    std::string single = base;
    const auto id = single.find("\"baseline\"");
    single.replace(id, 10, "'baseline'");
    check(same(single), "single-quoted string");
    std::string trailing = base;
    trailing.insert(trailing.rfind('}'), ",");
    trailing.insert(trailing.find(']'), ",");
    check(same("// comment\n" + trailing + "/* end */"), "trailing commas and comments");
    std::string escaped = base;
    escaped.replace(escaped.find("\"baseline\""), 10, "'base\\x6cine'");
    check(same(escaped), "\\x escape in a string");
    std::string continued = base;
    continued.replace(continued.find("\"baseline\""), 10, "\"base\\\nline\"");
    check(same(continued), "line continuation in a string");
    std::string version = base;
    const auto v = version.find("\"rulesetVersion\": 1");
    if (v != std::string::npos) {
        version.replace(v, 19, "rulesetVersion: 0x1");
        check(same(version), "hex number");
    }
    auto refused = [&](std::string text, std::string_view what) {
        const auto r = rules(text);
        check(!r.ok() && !r.issues.empty(), what);
    };
    std::string inf = base;
    inf.replace(inf.find("\"rulesetVersion\": 1"), 19, "\"rulesetVersion\": Infinity");
    refused(inf, "Infinity refused");
    std::string nan = base;
    nan.replace(nan.find("\"rulesetVersion\": 1"), 19, "\"rulesetVersion\": NaN");
    refused(nan, "NaN refused");
    refused("{ /* never closed ", "unclosed comment refused");
    refused("{ \"rulesetId\": 'line\nbreak' }", "raw line break in a string refused");
    refused("{ rulesetId: bareword }", "unknown bare word refused");
    std::string duplicate = base;
    duplicate.insert(1, "rulesetId: 'x',");
    refused(duplicate, "a duplicate key is still refused when one is unquoted");
    // A number must not run into the next token (review of ADR-0017).
    auto braking = [&](std::string value) {
        std::string text = base;
        text.replace(text.find("\"brakingMps2\": 5.0"), 18, "\"brakingMps2\": " + value);
        return text;
    };
    refused(braking("2+3"), "2+3 refused, not read as 23");
    refused(braking("1e0+3"), "1e0+3 refused, not read as 1e03");
    refused(braking("0x4.5"), "0x4.5 refused, not read as 40.5");
    refused(braking("5.0.1"), "5.0.1 refused");
    refused(braking("5x"), "a letter after a number refused");
    check(same(braking("+5.")), "+5. reads as 5.0");
    check(same(braking(".5e1")), ".5e1 reads as 5.0");
    check(same(braking("5.0 /* tail */")), "a comment right after a number");
    // A trailing comma needs a value before it.
    std::string emptyArray = base;
    emptyArray.replace(emptyArray.find("[5.0, 5.5, 6.0]"), 15, "[,]");
    refused(emptyArray, "[,] refused");
    std::string emptyObject = base;
    emptyObject.insert(emptyObject.find('{') + 1, ",");
    refused(emptyObject, "{, ...} refused");
    // Escaped control characters and Unicode spaces.
    std::string tabbed = base;
    tabbed.replace(tabbed.find("\"baseline\""), 10, "\"base\\\tline\"");
    const auto tab = rules(tabbed);
    check(tab.ok() && tab.value->rulesetId == "base\tline", "a backslash before a raw tab keeps the tab");
    std::string ideographic = base;
    ideographic.insert(1, "\xE3\x80\x80\xE2\x80\x83");
    check(same(ideographic), "U+3000 and U+2003 are whitespace");
    std::string separator = base;
    separator.replace(separator.find("\"baseline\""), 10, "\"base\xE2\x80\xA8line\"");
    const auto sep = rules(separator);
    check(sep.ok() && sep.value->rulesetId == "base\xE2\x80\xA8line", "a raw U+2028 is allowed in a string");
}

int main() {
    const auto lanes = json::parseRaceInput(readFixture("lanes/oval_v2.json"));
    check(lanes.ok(), "lane fixture parses");
    if (lanes.ok()) {
        check(json::writeRaceInput(*lanes.value) == json::writeRaceInput(fixtures::laneDemoInput()),
              "lane fixture file equals typed fixture");
        check(validateInput(*lanes.value).ok(), "lane fixture validates");
        const auto again = json::parseRaceInput(json::writeRaceInput(*lanes.value));
        check(again.ok() && json::writeRaceInput(*again.value) == json::writeRaceInput(*lanes.value), "round trip is stable");
    }
    const auto actors = json::parseRaceInput(readFixture("lanes/oval_v3.json"));
    check(actors.ok(), "schema 3 fixture parses");
    if (actors.ok()) {
        check(json::writeRaceInput(*actors.value) == json::writeRaceInput(fixtures::actorsDemoInput()),
              "schema 3 fixture file equals typed fixture");
        check(validateInput(*actors.value).ok(), "schema 3 fixture validates");
        const auto again = json::parseRaceInput(json::writeRaceInput(*actors.value));
        check(again.ok() && json::writeRaceInput(*again.value) == json::writeRaceInput(*actors.value),
              "schema 3 round trip is stable");
    }
    auto badAttribute = readFixture("lanes/oval_v3.json");
    badAttribute.replace(badAttribute.find("\"agility\""), 9, "\"agilty\"");
    check(rejectsAt(json::parseRaceInput(badAttribute), "/characters/0/attributes/agilty"), "unknown attribute rejected");
    auto early = readFixture("lanes/oval_v2.json");
    early.replace(early.find("\"maxStamina\": 100.0"), 19, "\"maxStamina\": 100.0, \"attributes\": {\"strength\": 3}");
    check(rejectsAt(json::parseRaceInput(early), "/characters/0/attributes"), "schema 3 fields rejected in a schema 2 file");
    auto earlyTypes = readFixture("lanes/oval_v2.json");
    earlyTypes.replace(earlyTypes.find("\"characters\""), 12, "\"componentTypes\": [], \"characters\"");
    check(rejectsAt(json::parseRaceInput(earlyTypes), "/componentTypes"), "component types rejected in a schema 2 file");
    auto badKind = readFixture("lanes/oval_v3.json");
    badKind.replace(badKind.find("\"running_gear\""), 14, "\"wheels\"");
    check(!json::parseRaceInput(badKind).ok(), "unknown component kind rejected");
    auto badParameter = readFixture("lanes/oval_v3.json");
    badParameter.replace(badParameter.find("\"massKg\": 130.0"), 15, "\"massKg\": \"x\"");
    check(!json::parseRaceInput(badParameter).ok(), "non-numeric component parameter rejected");
    const auto p0 = json::parseRaceInput(readFixture("minimal_race_input.json"));
    check(p0.ok() && json::writeRaceInput(*p0.value) == json::writeRaceInput(fixtures::demoInput()),
          "P0 JSON example equals the P0 typed fixture");

    check(rejectsAt(json::parseRaceInput("{\"schemaVersion\":2,"), "/"), "malformed JSON rejected");
    auto text = readFixture("lanes/oval_v2.json");
    const auto typo = text.replace(text.find("\"startRow\""), 10, "\"startRaw\"");
    check(rejectsAt(json::parseRaceInput(typo), "/crews/0/startRaw"), "unknown field rejected with path");
    auto kind = readFixture("lanes/oval_v2.json");
    kind.replace(kind.find("\"turn\""), 6, "\"bend\"");
    check(rejectsAt(json::parseRaceInput(kind), "/track/sections/1/kind"), "unknown section kind rejected");
    auto negative = readFixture("lanes/oval_v2.json");
    negative.replace(negative.find("\"startLane\": 1"), 14, "\"startLane\": -1");
    check(rejectsAt(json::parseRaceInput(negative), "/crews/1/startLane"), "negative integer rejected");
    check(json::parseRaceInput("// comment\n" + readFixture("lanes/oval_v2.json")).ok(), "comments allowed");

    const auto overflow = json::parseRaceInput(readFixture("../tests/data/overflow_number.json"));
    check(!overflow.value && !overflow.issues.empty(), "number overflow is a parse error, not a crash");
    check(rejectsAt(json::parseRaceInput(R"({"schemaVersion":1,"seed":1,"seed":99})"), "/"), "duplicate key rejected");
    check(rejectsAt(json::parseScriptedPlan(R"({"crews":{"a":{"defaultSpeedMps":1},"a":{"defaultSpeedMps":2}}})"), "/"),
          "duplicate nested key rejected");

    const auto rules = json::parseRuleset(readFixture("rules/baseline.json"));
    check(rules.ok(), "baseline ruleset parses");
    if (rules.ok()) {
        const Ruleset defaults;
        const auto& r = *rules.value;
        check(r.maxSpeedMps == defaults.maxSpeedMps && r.horseTopSpeedMps == defaults.horseTopSpeedMps && r.accelerationMps2 == defaults.accelerationMps2 &&
              r.brakingMps2 == defaults.brakingMps2 && r.cornerLateralAccelMps2 == defaults.cornerLateralAccelMps2 &&
              r.crewLengthMeters == defaults.crewLengthMeters && r.startRowGapMeters == defaults.startRowGapMeters &&
              r.followGapMeters == defaults.followGapMeters && r.finishTieUs == defaults.finishTieUs &&
              r.laneChangeDurationUs == defaults.laneChangeDurationUs &&
              r.decisionRetryUs == defaults.decisionRetryUs && r.minContactSeverityMps == defaults.minContactSeverityMps && r.wreckLengthMeters == defaults.wreckLengthMeters && r.obstacleLookaheadMeters == defaults.obstacleLookaheadMeters, "baseline file equals Ruleset defaults");
    }
    check(rejectsAt(json::parseRuleset("{\"rulesetId\":\"x\",\"rulesetVersion\":1,\"crewLengthMeters\":[1,2]}"),
                    "/crewLengthMeters"), "crew lengths need three values");
    check(rejectsAt(json::parseRuleset(R"({"rulesetId":"x","rulesetVersion":1})"), "/maxSpeedMps"),
          "every ruleset number is required");
    check(rejectsAt(json::parseScriptedPlan(R"({"crews":{"crew.1":{"defaultSpeedMps":-3}}})"), "/crews/crew.1/defaultSpeedMps"),
          "negative pace rejected");
    RaceEvent odd;
    odd.type = EventType::started;
    odd.crewId = std::string("bad\xff");
    check(!json::writeEventLine(odd).empty(), "writer survives invalid UTF-8 in IDs");

    const auto script = json::parseScriptedPlan(readFixture("lanes/oval_script.json"));
    check(script.ok() && script.value->crews.size() == 6 &&
          script.value->crews.at("crew.3").sectionSpeedMps.at("straight.back") == 17.0, "script parses");

    RaceOutcome outcome;
    outcome.raceId = "r";
    outcome.digest = 0x0123456789abcdefULL;
    outcome.classification.push_back({"crew.a", CrewStatus::finished, DnfReason::none, 1u, 1500000});
    outcome.classification.push_back({"crew.b", CrewStatus::dnf, DnfReason::wreck, std::nullopt, std::nullopt});
    const auto written = json::writeOutcome(outcome);
    check(written.find("\"digest\": \"0123456789abcdef\"") != std::string::npos, "digest written as 16 hex digits");
    check(written.find("\"place\": null") != std::string::npos, "DNF has no place");
    check(written.find("\"dnfReason\": \"wreck\"") != std::string::npos, "DNF reason written");
    RaceEvent event;
    event.sequence = 3;
    event.tick = 12;
    event.timeUs = 1234567;
    event.type = EventType::section_entered;
    event.crewId = "crew.a";
    event.sectionId = "turn.north";
    event.lap = 0;
    check(json::writeEventLine(event) ==
          "{\"sequence\":3,\"tick\":12,\"timeUs\":1234567,\"type\":\"section_entered\",\"crewId\":\"crew.a\",\"sectionId\":\"turn.north\",\"lap\":0}",
          "event line format");

    // P4: schema 4, catalogue, commands, trace.
    const auto decisions = json::parseRaceInput(readFixture("lanes/oval_v4.json"));
    check(decisions.ok(), "schema 4 fixture parses");
    if (decisions.ok()) {
        check(json::writeRaceInput(*decisions.value) == json::writeRaceInput(fixtures::decisionsDemoInput()),
              "schema 4 fixture file equals typed fixture");
        check(validateInput(*decisions.value).ok(), "schema 4 fixture validates");
        check(decisions.value->relationships.size() == 10 && decisions.value->crews[4].plan.risk == 2, "plans and relationships read");
    }
    // G1: schema 5 section surfaces (ADR-0018).
    const auto surfaces = json::parseRaceInput(readFixture("lanes/oval_v5.json"));
    check(surfaces.ok(), "schema 5 fixture parses");
    if (surfaces.ok()) {
        check(json::writeRaceInput(*surfaces.value) == json::writeRaceInput(fixtures::surfacesDemoInput()),
              "schema 5 fixture file equals typed fixture");
        check(validateInput(*surfaces.value).ok(), "schema 5 fixture validates");
        const auto& sections = surfaces.value->track.sections;
        check(sections[2].roughness == 0.6 && sections[3].obstacles.size() == 1 &&
                  sections[3].obstacles[0].lanes == std::vector<std::uint32_t>{0, 1} &&
                  sections[3].obstacles[0].atFraction == 0.5,
              "roughness and obstacles read");
    }
    auto earlyRough = readFixture("lanes/oval_v4.json");
    earlyRough.replace(earlyRough.find("\"laneCount\": 4\n      },"), 14, "\"laneCount\": 4, \"roughness\": 0.5");
    check(rejectsAt(json::parseRaceInput(earlyRough), "/track/sections/0/roughness"), "roughness rejected in a schema 4 file");
    auto badLane = readFixture("lanes/oval_v5.json");
    badLane.replace(badLane.find("\"lanes\": ["), 10, "\"lanes\": [-1, ");
    check(rejectsAt(json::parseRaceInput(badLane), "/track/sections/3/obstacles/0/lanes/0"), "negative obstacle lane rejected");
    auto earlyPlan = readFixture("lanes/oval_v3.json");
    earlyPlan.replace(earlyPlan.find("\"controlMode\""), 13, "\"plan\": {\"pace\": 0.9}, \"controlMode\"");
    check(rejectsAt(json::parseRaceInput(earlyPlan), "/crews/0/plan"), "plan rejected in a schema 3 file");
    auto earlyRel = readFixture("lanes/oval_v3.json");
    earlyRel.replace(earlyRel.find("\"characters\""), 12, "\"relationships\": [], \"characters\"");
    check(rejectsAt(json::parseRaceInput(earlyRel), "/relationships"), "relationships rejected in a schema 3 file");
    auto badRisk = readFixture("lanes/oval_v4.json");
    badRisk.replace(badRisk.find("\"risk\": -2"), 11, "\"risk\": 1.5");
    check(rejectsAt(json::parseRaceInput(badRisk), "/crews/0/plan/risk"), "non-integer risk rejected");

    const auto catalog = json::parseActionCatalog(readFixture("catalog/starter.json"));
    check(catalog.ok(), "starter catalogue file parses");
    if (catalog.ok())
        check(json::writeActionCatalog(*catalog.value) == json::writeActionCatalog(starterCatalog()),
              "starter catalogue file equals the built-in catalogue");
    auto badCatalog = readFixture("catalog/starter.json");
    badCatalog.replace(badCatalog.find("\"weight\": 2"), 11, "\"weight\": 7");
    check(!json::parseActionCatalog(badCatalog).ok(), "catalogue weight out of range rejected");
    auto badEffect = readFixture("catalog/starter.json");
    badEffect.replace(badEffect.find("\"pace_share\""), 12, "\"pace_sharp\"");
    check(!json::parseActionCatalog(badEffect).ok(), "unknown effect rejected");
    auto badRequirement = readFixture("catalog/starter.json");
    badRequirement.replace(badRequirement.find("\"not_changing_lane\""), 19, "\"not_changing\"");
    check(!json::parseActionCatalog(badRequirement).ok(), "unknown requirement rejected");

    const auto commands = json::parseCommands(readFixture("lanes/oval_v4_player_journal.jsonl"));
    check(commands.ok() && !commands.value->empty() && commands.value->front().kind == CommandKind::action,
          "command journal parses");
    if (commands.ok()) {
        std::string again;
        for (const auto& c : *commands.value) again += json::writeCommandLine(c) + "\n";
        check(again == readFixture("lanes/oval_v4_player_journal.jsonl"), "command journal round trip");
    }
    check(!json::parseCommands("{\"tick\":5,\"crewId\":\"a\",\"kind\":\"action\",\"value\":\"x\"}\n"
                               "{\"tick\":4,\"crewId\":\"a\",\"kind\":\"action\",\"value\":\"x\"}").ok(),
          "commands out of tick order rejected");
    check(rejectsAt(json::parseCommandLine(R"({"crewId":"a","kind":"order","value":"x"})"), "/kind"), "unknown command kind rejected");
    DecisionTrace trace;
    trace.tick = 3;
    trace.crewId = "crew.a";
    trace.actorId = "driver.a";
    trace.chosen = "hold_pace";
    trace.alternatives.push_back({"hold_pace", true, std::nullopt, 1.5, 1.0, {{"plan.pace", 0.5, 0.5}}});
    const auto traceLine = json::writeTraceLine(trace);
    check(traceLine.find("\"chosen\":\"hold_pace\"") != std::string::npos &&
          traceLine.find("\"source\":\"plan.pace\"") != std::string::npos, "trace line format");
    PendingDecision pending{"crew.a", 3, {{"block", false, Requirement::rivalBehindClose, 0.0, 0.0, {}}}};
    check(json::writePendingLine(pending).find("\"failed\":\"rival_behind_close\"") != std::string::npos, "pending line names the failed requirement");
    RaceEvent decided;
    decided.type = EventType::decision_taken;
    decided.crewId = "crew.a";
    decided.reason = "accelerate";
    decided.actorId = "driver.a";
    check(json::writeEventLine(decided).find("\"actorId\":\"driver.a\"") != std::string::npos, "decision event carries the actor");

    // P5: injury catalogue and outcome facts.
    const auto injuries = json::parseInjuryCatalog(readFixture("catalog/injuries.json"));
    check(injuries.ok() && json::writeInjuryCatalog(*injuries.value) == json::writeInjuryCatalog(starterInjuries()),
          "injury catalogue file equals the built-in catalogue");
    auto badInjury = readFixture("catalog/injuries.json");
    badInjury.replace(badInjury.find("\"severity\": 1"), 13, "\"severity\": 7");
    check(!json::parseInjuryCatalog(badInjury).ok(), "injury severity out of range rejected");
    auto badRole = readFixture("catalog/injuries.json");
    badRole.replace(badRole.find("\"horse\""), 7, "\"mule\"");
    check(!json::parseInjuryCatalog(badRole).ok(), "unknown injury role rejected");
    RaceOutcome harmed;
    harmed.raceId = "r";
    harmed.classification.push_back({"crew.a", CrewStatus::incapacitated, DnfReason::death, std::nullopt, std::nullopt});
    harmed.actors.push_back({"driver.a", 50.0, true, true});
    harmed.injuries.push_back({"driver.a", "crew.a", "fracture", 4, 7, 120});
    harmed.deaths.push_back({"driver.a", "crew.a", 7, 120});
    harmed.equipment.push_back({"crew.a", 0.5, 1.0, 1.0, ComponentKind::running_gear});
    const auto harmedText = json::writeOutcome(harmed);
    check(harmedText.find("\"dnfReason\": \"death\"") != std::string::npos &&
          harmedText.find("\"injuryId\": \"fracture\"") != std::string::npos &&
          harmedText.find("\"failed\": \"running_gear\"") != std::string::npos &&
          harmedText.find("\"dead\": true") != std::string::npos, "outcome writes P5 facts");

    p6Formats();
    json5();
    std::cout << checkCount - failures << '/' << checkCount << " JSON adapter checks passed\n";
    return failures == 0 ? 0 : 1;
}

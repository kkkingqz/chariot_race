// JSON adapter: fixture files equal the typed fixtures, strict field checks,
// ruleset and script parsing, canonical outcome and event writers.

#include "chariot/race/validate.hpp"
#include "chariot/race_json/race_json.hpp"
#include "demo_input.hpp"
#include "lanes_input.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

using namespace chariot::race;

namespace {
int failures = 0;
int checks = 0;
void check(bool condition, std::string_view scenario) {
    ++checks;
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
} // namespace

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

    std::cout << checks - failures << '/' << checks << " JSON adapter checks passed\n";
    return failures == 0 ? 0 : 1;
}

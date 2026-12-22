#include "chariot/presentation/presentation.hpp"
#include "chariot/presentation_jsonl/jsonl_presenter.hpp"
#include "demo_input.hpp"
#include "presentation/scripted_demo.hpp"

#include <clocale>
#include <algorithm>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace chariot::presentation;
using chariot::presentation_jsonl::JsonlPresenter;
using chariot::presentation_jsonl::StreamErrorCode;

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

bool has(const std::vector<FrameIssue>& issues, FrameIssueCode code) {
    return std::any_of(issues.begin(), issues.end(), [code](const auto& issue) { return issue.code == code; });
}

PresentationBegin demoBegin() {
    return makeBegin(chariot::race::fixtures::demoInput(chariot::race::Category::two));
}

PresentationSnapshot validSnapshot(const PresentationBegin& begin, std::uint64_t revision = 1) {
    PresentationSnapshot frame{revision, revision, SessionStatus::running, {}};
    for (const auto& crew : begin.crews)
        frame.crews.push_back({crew.crewId, 1, begin.track.sections.front().sectionId, 1.5, 0.75, 12.0,
                               CrewState::racing, std::nullopt, {}, std::nullopt, std::nullopt, std::nullopt, {}});
    return frame;
}

template<class Mutate>
void snapshotRejected(std::string_view scenario, FrameIssueCode expected, Mutate mutate) {
    const auto begin = demoBegin();
    auto frame = validSnapshot(begin);
    mutate(frame);
    check(has(validateSnapshot(begin, frame), expected), scenario);
}

template<class Mutate>
void beginRejected(std::string_view scenario, FrameIssueCode expected, Mutate mutate) {
    auto frame = demoBegin();
    mutate(frame);
    check(has(validateBegin(frame), expected), scenario);
}

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) out.push_back(line);
    return out;
}

std::size_t count(const std::string& text, std::string_view needle) {
    std::size_t n = 0;
    for (auto pos = text.find(needle); pos != std::string::npos; pos = text.find(needle, pos + 1)) ++n;
    return n;
}

void builderAndValidation() {
    const auto begin = demoBegin();
    check(validateBegin(begin).empty(), "makeBegin of valid input passes validateBegin");
    check(begin.crews.size() == 2 && begin.crews[0].crewId == "crew.1", "makeBegin keeps crews");
    check(begin.crews[0].horseIds.size() == 2, "makeBegin keeps horses");

    auto reversed = chariot::race::fixtures::demoInput();
    std::reverse(reversed.crews.begin(), reversed.crews.end());
    const auto sorted = makeBegin(reversed);
    check(sorted.crews.front().crewId == "crew.1" && validateBegin(sorted).empty(), "makeBegin orders crews by crewId");

    beginRejected("unsupported schema", FrameIssueCode::unsupportedSchema, [](auto& f) { f.schemaVersion = 2; });
    beginRejected("empty race ID", FrameIssueCode::missingId, [](auto& f) { f.raceId.clear(); });
    beginRejected("zero tick", FrameIssueCode::invalidClock, [](auto& f) { f.tickDurationUs = 0; });
    beginRejected("no sections", FrameIssueCode::invalidTrack, [](auto& f) { f.track.sections.clear(); });
    beginRejected("duplicate section", FrameIssueCode::duplicateId,
                  [](auto& f) { f.track.sections[1].sectionId = f.track.sections[0].sectionId; });
    beginRejected("unordered crews", FrameIssueCode::unorderedCrews,
                  [](auto& f) { std::swap(f.crews[0], f.crews[1]); });
    beginRejected("five horses", FrameIssueCode::crewMismatch,
                  [](auto& f) { f.crews[0].horseIds.assign(5, "horse.x"); });
    beginRejected("duplicate horse", FrameIssueCode::duplicateId,
                  [](auto& f) { f.crews[0].horseIds[1] = f.crews[0].horseIds[0]; });
    beginRejected("start lane outside the first section", FrameIssueCode::crewMismatch,
                  [](auto& f) { f.crews[0].startLane = f.track.sections.front().laneCount; });

    check(validateSnapshot(begin, validSnapshot(begin)).empty(), "valid snapshot");
    snapshotRejected("missing crew", FrameIssueCode::crewMismatch, [](auto& f) { f.crews.pop_back(); });
    snapshotRejected("crew order", FrameIssueCode::crewMismatch, [](auto& f) { std::swap(f.crews[0], f.crews[1]); });
    snapshotRejected("unknown section", FrameIssueCode::unknownSection, [](auto& f) { f.crews[0].sectionId = "nowhere"; });
    snapshotRejected("NaN progress", FrameIssueCode::invalidNumber,
                     [](auto& f) { f.crews[0].progressMeters = std::numeric_limits<double>::quiet_NaN(); });
    snapshotRejected("infinite lateral", FrameIssueCode::invalidNumber,
                     [](auto& f) { f.crews[0].lateralMeters = std::numeric_limits<double>::infinity(); });
    snapshotRejected("negative speed", FrameIssueCode::invalidNumber, [](auto& f) { f.crews[0].speedMps = -1; });
    snapshotRejected("lap zero", FrameIssueCode::invalidNumber, [](auto& f) { f.crews[0].lap = 0; });
    snapshotRejected("lap past the last", FrameIssueCode::invalidNumber, [](auto& f) { f.crews[0].lap = 3; });
    snapshotRejected("place zero", FrameIssueCode::invalidNumber, [](auto& f) { f.crews[0].place = 0u; });
    snapshotRejected("duplicate badge", FrameIssueCode::duplicateId,
                     [](auto& f) { f.crews[0].badges = {"injury", "injury"}; });
    snapshotRejected("revision above 2^53-1", FrameIssueCode::integerTooLarge,
                     [](auto& f) { f.revision = max_exact_integer + 1; });

    check(validateEffect(begin, {1, "contact", 3, {"crew.1", "crew.2"}, std::nullopt}).empty(), "valid effect");
    check(has(validateEffect(begin, {1, "contact", 3, {"crew.9"}, std::nullopt}), FrameIssueCode::unknownCrew),
          "effect with unknown crew");
    check(has(validateEffect(begin, {1, "contact", 3, {}, StableId{"nowhere"}}), FrameIssueCode::unknownSection),
          "effect with unknown section");
    check(has(validateEffect(begin, {1, "", 3, {}, std::nullopt}), FrameIssueCode::missingId), "effect without ID");
}

void serialisation() {
    using chariot::presentation_jsonl::formatDecimal;
    using chariot::presentation_jsonl::quote;
    check(formatDecimal(12.0) == "12", "integer decimal");
    check(formatDecimal(1.2) == "1.2", "short decimal");
    check(formatDecimal(1234.5678) == "1234.568", "rounded to 0.001");
    check(formatDecimal(-1.25) == "-1.25", "negative decimal");
    check(formatDecimal(-0.0004) == "0", "negative zero collapses");
    check(formatDecimal(0.05) == "0.05", "leading zeros of the fraction kept");
    check(formatDecimal(418.6685) == "418.668", "rounded from the exact binary value");
    check(formatDecimal(1e17) == "100000000000000000", "huge values print whole");
    // A host may switch the C locale to one with a decimal comma.
    bool localeTried = false;
    for (const char* name : {"de_DE.UTF-8", "ru_RU.UTF-8", "fr_FR.UTF-8", "de_DE", "German"}) {
        if (std::setlocale(LC_NUMERIC, name) == nullptr) continue;
        check(formatDecimal(1.5) == "1.5", std::string("decimal point under locale ") + name);
        check(formatDecimal(-1234.5678) == "-1234.568", std::string("negative value under locale ") + name);
        std::setlocale(LC_NUMERIC, "C");
        localeTried = true;
        break;
    }
    if (!localeTried)
        std::cout << "note: no comma-decimal locale installed; locale check skipped\n";
    check(quote("a\"b\\c\n\x01") == "\"a\\\"b\\\\c\\n\\u0001\"", "string escaping");
    check(quote("Колесница") == "\"Колесница\"", "UTF-8 passes through");

    const auto begin = demoBegin();
    std::ostringstream out;
    JsonlPresenter presenter(out);
    presenter.begin(begin);
    presenter.present(validSnapshot(begin, 4));
    presenter.effect({7, "contact", 4, {"crew.1", "crew.2"}, StableId{"turn.a"}});
    presenter.end({EndReason::completed});
    check(presenter.ok(), "small stream writes without error");
    const auto written = lines(out.str());
    check(written.size() == 4, "one line per frame");
    check(written.size() == 4 && written[0].rfind(R"({"kind":"begin","protocol":"race-presentation","schemaVersion":1,"raceId":"demo.race","scope":"public","tickDurationUs":100000,"track":{"trackId":"demo.track","laps":2,"sections":[{"sectionId":"straight.a","kind":"straight","lengthMeters":100,"laneCount":2},)", 0) == 0,
          "begin line layout");
    check(written.size() == 4 && written[1] == R"({"kind":"snapshot","revision":4,"tick":4,"status":"running","crews":[{"crewId":"crew.1","lap":1,"sectionId":"straight.a","progressMeters":1.5,"lateralMeters":0.75,"speedMps":12,"state":"racing","badges":[]},{"crewId":"crew.2","lap":1,"sectionId":"straight.a","progressMeters":1.5,"lateralMeters":0.75,"speedMps":12,"state":"racing","badges":[]}]})",
          "snapshot line layout");
    check(written.size() == 4 && written[2] == R"({"kind":"effect","sequence":7,"effectId":"contact","tick":4,"subjects":["crew.1","crew.2"],"sectionId":"turn.a"})",
          "effect line layout");
    check(written.size() == 4 && written[3] == R"({"kind":"end","reason":"completed"})", "end line layout");
    check(out.str().find('\r') == std::string::npos, "LF line ends only");
}

void streamOrder() {
    const auto begin = demoBegin();
    auto expectError = [](std::string_view scenario, StreamErrorCode code, auto play, std::size_t lineCount) {
        std::ostringstream out;
        JsonlPresenter presenter(out);
        play(presenter);
        check(presenter.error() && presenter.error()->code == code, scenario);
        check(lines(out.str()).size() == lineCount, std::string(scenario) + ": output stops at the error");
    };
    expectError("snapshot before begin", StreamErrorCode::invalidOrder,
                [&](auto& p) { p.present(validSnapshot(begin)); }, 0);
    expectError("second begin", StreamErrorCode::invalidOrder,
                [&](auto& p) { p.begin(begin); p.begin(begin); }, 1);
    expectError("stale revision", StreamErrorCode::staleRevision, [&](auto& p) {
        p.begin(begin);
        p.present(validSnapshot(begin, 5));
        p.present(validSnapshot(begin, 5));
        p.end({EndReason::completed});
    }, 2);
    expectError("stale sequence", StreamErrorCode::staleSequence, [&](auto& p) {
        p.begin(begin);
        p.effect({2, "pass_completed", 1, {"crew.2", "crew.1"}, std::nullopt});
        p.effect({1, "contact", 1, {}, std::nullopt});
    }, 2);
    expectError("invalid snapshot", StreamErrorCode::invalidFrame, [&](auto& p) {
        p.begin(begin);
        auto frame = validSnapshot(begin);
        frame.crews.pop_back();
        p.present(frame);
    }, 1);
    expectError("invalid begin", StreamErrorCode::invalidFrame, [&](auto& p) {
        auto frame = begin;
        frame.raceId.clear();
        p.begin(frame);
    }, 0);
    expectError("tick going back", StreamErrorCode::invalidOrder, [&](auto& p) {
        p.begin(begin);
        p.present(validSnapshot(begin, 5));
        auto back = validSnapshot(begin, 6);
        back.tick = 4;
        p.present(back);
    }, 2);
    expectError("frame after end", StreamErrorCode::invalidOrder, [&](auto& p) {
        p.begin(begin);
        p.end({EndReason::stopped});
        p.present(validSnapshot(begin));
    }, 2);
}

void pacing() {
    check(pacingDelayMicroseconds(10, 15, 100'000, 1.0) == 500'000, "five ticks of 100 ms at real time");
    check(pacingDelayMicroseconds(10, 15, 100'000, 4.0) == 125'000, "four times faster");
    check(pacingDelayMicroseconds(10, 15, 100'000, 0.0) == 0, "speed 0 means at once");
    check(pacingDelayMicroseconds(15, 15, 100'000, 1.0) == 0, "same tick waits nothing");
    check(pacingDelayMicroseconds(15, 10, 100'000, 1.0) == 0, "earlier tick waits nothing");
}

void scriptedDemo() {
    NullPresenter null;
    fixtures::playScriptedDemo(null);  // Must run with a presenter that shows nothing.

    std::ostringstream out;
    JsonlPresenter presenter(out);
    fixtures::playScriptedDemo(presenter);
    check(presenter.ok(), "scripted demo is a valid stream");
    const auto text = out.str();
    const auto written = lines(text);
    check(!written.empty() && written.front().rfind(R"({"kind":"begin")", 0) == 0, "demo starts with begin");
    check(!written.empty() && written.back() == R"({"kind":"end","reason":"completed"})", "demo ends with end");
    check(count(text, R"("effectId":"pass_completed")") == 1, "demo has one pass");
    check(count(text, R"("effectId":"finish_crossed")") == 2, "demo has two finishes");
    check(text.find(R"({"crewId":"crew.2","lap":2,"sectionId":"turn.b","progressMeters":640,"lateralMeters":0,"speedMps":0,"state":"finished","place":1)") != std::string::npos,
          "crew.2 wins after moving inward");

    std::ostringstream again;
    JsonlPresenter second(again);
    fixtures::playScriptedDemo(second);
    check(again.str() == text, "scripted demo is reproducible");
}
}

int main() {
    builderAndValidation();
    serialisation();
    streamOrder();
    pacing();
    scriptedDemo();
    std::cout << "presentation checks: " << checkCount << ", failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}

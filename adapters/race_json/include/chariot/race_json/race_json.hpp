#pragma once

// File adapter (CONTENT.md): JSON text <-> typed race data. Uses
// nlohmann/json internally; the race core never sees JSON. Comments in input
// files are allowed. Unknown fields are errors, so typos do not pass silently.

#include "chariot/race/contracts.hpp"
#include "chariot/race/rules.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race_policies/scripted.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chariot::race::json {

struct ParseIssue {
    std::string path;     // JSON pointer-like path, e.g. /crews/1/startLane
    std::string message;
};

template<class T>
struct Parsed {
    std::optional<T> value;
    std::vector<ParseIssue> issues;
    [[nodiscard]] bool ok() const noexcept { return value.has_value() && issues.empty(); }
};

[[nodiscard]] Parsed<RaceInput> parseRaceInput(std::string_view text);
[[nodiscard]] Parsed<Ruleset> parseRuleset(std::string_view text);
[[nodiscard]] Parsed<policies::ScriptedPlan> parseScriptedPlan(std::string_view text);

// Canonical writers (stable key order, two-space indent for documents).
[[nodiscard]] std::string writeRaceInput(const RaceInput& input);
[[nodiscard]] std::string writeOutcome(const RaceOutcome& outcome);
[[nodiscard]] std::string writeEventLine(const RaceEvent& event);  // One JSONL line, no newline.

} // namespace chariot::race::json

#pragma once

// File adapter (CONTENT.md): JSON text <-> typed race data. Uses
// nlohmann/json internally; the race core never sees JSON. Comments in input
// files are allowed. Unknown fields are errors, so typos do not pass silently.

#include "chariot/race/actions.hpp"
#include "chariot/race/contracts.hpp"
#include "chariot/race/replay.hpp"
#include "chariot/race/rules.hpp"
#include "chariot/race/session.hpp"
#include "chariot/race_policies/scripted.hpp"
#include "chariot/race_roster/roster.hpp"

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
// P4 (ADR-0013): an action catalogue document (kind "race-action-catalog",
// schema 1), checked by validateCatalog after parsing; one command per JSONL
// line ({"tick", "crewId", "kind": action|signal, "value"}).
[[nodiscard]] Parsed<ActionCatalog> parseActionCatalog(std::string_view text);
// P5 (ADR-0014): an injury catalogue document (kind "race-injury-catalog",
// schema 1), checked by validateInjuryCatalog after parsing.
[[nodiscard]] Parsed<InjuryCatalog> parseInjuryCatalog(std::string_view text);

// P6 (ADR-0015). A checkpoint document (kind "race-checkpoint") and a
// self-contained replay record (kind "race-replay": input, ruleset, policy
// name and ID, catalogues, command journal, expected digest). Digests and
// fingerprints are 16 hex digits.
[[nodiscard]] Parsed<Checkpoint> parseCheckpoint(std::string_view text);
[[nodiscard]] std::string writeCheckpoint(const Checkpoint& checkpoint);
struct ReplayRecord {
    RaceInput input;
    Ruleset rules;
    std::string policy;                    // utility or greedy.
    std::string policyId;
    std::string settingsId;                // RaceSession::settingsId().
    ActionCatalog catalog;
    InjuryCatalog injuries;
    std::vector<PlayerCommand> commands;
    std::uint64_t digest{};
};
[[nodiscard]] Parsed<ReplayRecord> parseReplayRecord(std::string_view text);
[[nodiscard]] std::string writeReplayRecord(const ReplayRecord& record);
[[nodiscard]] std::string writeBatchSummary(const BatchSummary& summary, const std::vector<BatchRace>& races);
[[nodiscard]] std::string writeRuleset(const Ruleset& rules);
[[nodiscard]] Parsed<PlayerCommand> parseCommandLine(std::string_view line);
// Every nonblank line of a JSONL text; paths carry the line number.
[[nodiscard]] Parsed<std::vector<PlayerCommand>> parseCommands(std::string_view text);

// Canonical writers (stable key order, two-space indent for documents).
[[nodiscard]] std::string writeRaceInput(const RaceInput& input);
[[nodiscard]] std::string writeOutcome(const RaceOutcome& outcome);
[[nodiscard]] std::string writeEventLine(const RaceEvent& event);  // One JSONL line, no newline.
[[nodiscard]] std::string writeActionCatalog(const ActionCatalog& catalog);
[[nodiscard]] std::string writeInjuryCatalog(const InjuryCatalog& catalog);
[[nodiscard]] std::string writeCommandLine(const PlayerCommand& command);   // No newline.
[[nodiscard]] std::string writeTraceLine(const DecisionTrace& trace);       // No newline.
// A pending decision for an interactive host (race-cli play), no newline.
[[nodiscard]] std::string writePendingLine(const PendingDecision& pending);

// G2 (ADR-0019): a roster (kind "race-roster", schema 1) and a race setup
// (kind "race-setup", schema 1). Checked by roster::validateRoster and
// roster::buildRaceInput after parsing.
[[nodiscard]] Parsed<roster::Roster> parseRoster(std::string_view text);
[[nodiscard]] Parsed<roster::RaceSetup> parseRaceSetup(std::string_view text);
[[nodiscard]] std::string writeRaceSetup(const roster::RaceSetup& setup);

} // namespace chariot::race::json

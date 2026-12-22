#pragma once

// P6 (ADR-0015): fingerprints, journal replay and batch runs over seeds.
// Pure functions of the core; files belong to the JSON adapter.

#include "chariot/race/session.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace chariot::race {

// FNV-1a over the canonical fields, in a fixed order. Equal values give equal
// fingerprints within one build profile (ADR-0009).
[[nodiscard]] std::uint64_t fingerprint(const RaceInput& input);
[[nodiscard]] std::uint64_t fingerprint(const Ruleset& rules);
[[nodiscard]] std::uint64_t fingerprint(const ActionCatalog& catalog);
[[nodiscard]] std::uint64_t fingerprint(const InjuryCatalog& catalog);

struct ReplayResult {
    bool ok{};                         // Every command accepted and used; stopped where asked.
    std::uint64_t digest{};
    std::optional<std::size_t> rejectedAt;  // Index of the first rejected command.
    SubmitResult rejection;
    std::size_t unused{};              // Commands never reached.
    std::optional<StableId> missingAnswer;  // A crew whose pending decision had no command.
};

// Feeds a journal in tick order to a fresh session: signals before their tick
// starts, answers in the pause of their tick. Without a stop it runs to the
// end of the race. With a stop it rests at that tick: before it starts
// (inTick false) or in its pause after the answers journalled for it
// (inTick true).
struct ReplayStop {
    std::uint64_t tick{};
    bool inTick{};
};
[[nodiscard]] ReplayResult replayJournal(RaceSession& session, const std::vector<PlayerCommand>& journal,
                                         std::optional<ReplayStop> stop = std::nullopt);

// Batch: the same race over many seeds, no player crews (invalid_batch).
struct BatchRequest {
    RaceInput input;
    Ruleset rules;
    std::vector<std::uint64_t> seeds;
    std::function<SessionPorts()> ports;   // Fresh ports per race (ports are shared_ptr, may be shared).
};
struct BatchRace {
    std::uint64_t seed{};
    SessionStatus status{SessionStatus::ready};
    FaultReason fault{FaultReason::none};
    std::uint64_t digest{};
    std::optional<RaceOutcome> outcome;
    std::vector<ValidationIssue> issues;   // Nonempty: the race was not run.
};
struct CrewSummary {
    StableId crewId;
    std::uint32_t starts{};
    std::uint32_t wins{};                  // Place 1 (shared places count).
    std::uint32_t podiums{};               // Places 1..3.
    std::uint32_t finishes{};
    std::map<std::string, std::uint32_t> dnf;  // By DnfReason name.
    double meanPlace{};                    // Over finishes.
    double meanFinishSeconds{};            // Over finishes.
};
struct BatchSummary {
    std::uint32_t races{};
    std::uint32_t completed{};
    std::uint32_t faulted{};
    std::uint32_t invalid{};
    std::uint32_t injuries{};
    std::uint32_t deaths{};
    std::vector<CrewSummary> crews;        // By crewId.
};
[[nodiscard]] std::vector<BatchRace> runBatch(const BatchRequest& request);
[[nodiscard]] BatchSummary summarize(const std::vector<BatchRace>& races);

} // namespace chariot::race

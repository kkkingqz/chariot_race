#pragma once

#include "chariot/race/contracts.hpp"
#include "chariot/race/validate.hpp"

#include <array>
#include <cstdint>

namespace chariot::race {

// Every tunable number of the race model, named with units (ADR-0007..0010).
// Decisions and chances are not here: they are race checks (checks.hpp).
// Values below are the "baseline" ruleset: test hypotheses, not history.
struct Ruleset {
    StableId rulesetId{"baseline"};
    std::uint32_t rulesetVersion{1};
    double maxSpeedMps{18.0};               // Hard guard on any crew speed.
    double accelerationMps2{2.5};           // Speeding up toward the target.
    double brakingMps2{5.0};                // Slowing down toward the target.
    double cornerLateralAccelMps2{6.0};     // Corner limit v = sqrt(a * R).
    std::array<double, 3> crewLengthMeters{5.0, 5.5, 6.0};  // 1, 2, 4 horses.
    double startRowGapMeters{2.0};          // Free space between start rows.
    double followGapMeters{0.5};            // Minimum gap behind a crew in lane.
    std::uint32_t finishTieUs{1000};        // Finish times closer than this share a place.
    std::uint32_t laneChangeDurationUs{1'500'000};  // A change occupies both lanes this long.
    double laneChangeFailSpeedFactor{0.9};          // Speed kept after a failed attempt.
    std::uint32_t decisionRetryUs{500'000};         // New decision after a failed or finished change.
    // Contacts and their physical consequences. Whether a contact happens, or
    // costs control, is a race check (ADR-0010), not a ruleset number.
    double sideContactSeverityMps{3.0};             // Severity added to |dv| for a side contact.
    double minContactSeverityMps{0.5};              // A rear touch below this is no contact.
    double contactSpeedFactorHitter{0.85};          // Speed kept by the crew that ran in.
    double contactSpeedFactorHit{0.92};             // Speed kept by the crew that was hit.
    double controlLossSpeedFactor{0.5};             // Out of control: speed falls toward this share.
    double wreckLengthMeters{10.0};                 // Debris left on the lanes until the end.
    double obstacleLookaheadMeters{40.0};           // A crew reacts to debris this far ahead.
};

[[nodiscard]] double crewLength(const Ruleset& rules, Category category) noexcept;

// Shape and range checks of the ruleset (positive finite numbers).
[[nodiscard]] ValidationResult validateRuleset(const Ruleset& rules);

} // namespace chariot::race

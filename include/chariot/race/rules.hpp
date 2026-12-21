#pragma once

#include "chariot/race/contracts.hpp"
#include "chariot/race/validate.hpp"

#include <array>
#include <cstdint>

namespace chariot::race {

// Every tunable number of the race model, named with units (ADR-0007..0010).
// Decisions and chances are race checks (checks.hpp); behaviour formulas and
// their settings are in formulas.hpp. Only physical constants are here.
// Values below are the "baseline" ruleset: test hypotheses, not history.
struct Ruleset {
    StableId rulesetId{"baseline"};
    std::uint32_t rulesetVersion{1};
    double maxSpeedMps{18.0};               // Hard guard on any crew speed and intent.
    double horseTopSpeedMps{15.5};          // Top speed of an average fresh horse (formula base, below the guard).
    double accelerationMps2{2.5};           // Acceleration of an average fresh horse (formula base).
    double brakingMps2{5.0};                // Slowing down toward the target.
    double cornerLateralAccelMps2{6.0};     // Corner limit v = sqrt(a * R).
    std::array<double, 3> crewLengthMeters{5.0, 5.5, 6.0};  // 1, 2, 4 horses.
    double startRowGapMeters{2.0};          // Free space between start rows.
    double followGapMeters{0.5};            // Minimum gap behind a crew in lane.
    std::uint32_t finishTieUs{1000};        // Finish times closer than this share a place.
    std::uint32_t laneChangeDurationUs{1'500'000};  // A change occupies both lanes this long.
    std::uint32_t decisionRetryUs{500'000};         // New decision after a failed or finished change.
    // Contacts. Whether a contact happens or costs control is a race check
    // (ADR-0010); how much it costs is a formula (ADR-0011).
    double minContactSeverityMps{0.5};              // A rear touch below this is no contact.
    double wreckLengthMeters{10.0};                 // Debris left on the lanes until the end.
    double obstacleLookaheadMeters{40.0};           // A crew reacts to debris this far ahead.
};

[[nodiscard]] double crewLength(const Ruleset& rules, Category category) noexcept;

// Shape and range checks of the ruleset (positive finite numbers).
[[nodiscard]] ValidationResult validateRuleset(const Ruleset& rules);

} // namespace chariot::race

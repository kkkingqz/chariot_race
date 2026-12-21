#pragma once

// Behaviour formulas on the track (ADR-0011).
//
// Where the race needs a number that describes behaviour (how much speed a
// contact costs, how fast a crew out of control slows down), the session asks
// a named formula through IRaceFormulas. Each formula has an input struct with
// its facts and a comment on what it describes.
//
// BaselineFormulas gives simple behaviour chosen for now, tunable through
// FormulaSettings. Tuning the formulas (shape, coefficients, which actor
// parameters they read) is a separate later stage, like the decision rules
// behind the race checks (ADR-0010). Physical constants of the model (braking
// rate, lengths, durations) stay in the Ruleset.

#include "chariot/race/checks.hpp"

#include <cstdint>
#include <string_view>

namespace chariot::race {

// ContactSeverity: how hard a contact is, in m/s, from the speeds involved.
// It feeds the ControlLoss and ControlRecovery checks and the event.
struct ContactSeverityInput {
    ContactKind kind{ContactKind::side};
    double hitterSpeedMps{};       // For a rear contact: the speed left at the leader's rear.
    double hitSpeedMps{};          // Zero for debris.
    bool hitIsDebris{};
    bool fromSide{};               // A change or a slide into the lane, not a catch-up from behind.
};

// ContactSpeed: the speed a crew keeps right after a contact.
struct ContactSpeedInput {
    ContactKind kind{ContactKind::side};
    bool ranIn{};                  // This crew is the one that ran into the other.
    double speedMps{};
    double severityMps{};
};

// ControlLossSpeed: the speed a crew out of control falls toward, at a moment
// of its loss of control. The crew brakes toward it at the ruleset rate.
struct ControlLossSpeedInput {
    double speedAtLossMps{};
    std::int64_t elapsedUs{};      // Since control was lost.
    std::int64_t durationUs{};     // Of the whole loss of control.
    double speedMps{};             // Now.
};

// LaneChangeSetbackSpeed: the speed a crew keeps when a lane change does not
// work out: a failed attempt, a back-off, braking to tuck in, a lost merge.
struct LaneChangeSetbackInput {
    std::string_view reason;       // failed, no_room, braked, lost_merge.
    double speedMps{};
};

// The port. Implementations must be pure functions of their input (replay).
class IRaceFormulas {
public:
    virtual ~IRaceFormulas() = default;
    [[nodiscard]] virtual double contactSeverity(const ContactSeverityInput& input) const = 0;
    [[nodiscard]] virtual double contactSpeed(const ContactSpeedInput& input) const = 0;
    [[nodiscard]] virtual double controlLossSpeed(const ControlLossSpeedInput& input) const = 0;
    [[nodiscard]] virtual double laneChangeSetbackSpeed(const LaneChangeSetbackInput& input) const = 0;
};

// Settings of the baseline formulas: placeholders, not game balance.
struct FormulaSettings {
    double sideContactTermMps{3.0};        // Added to the relative speed of a side, merge or obstacle-side contact.
    double contactKeepRanIn{0.85};         // Share of speed kept by the crew that ran in.
    double contactKeepHit{0.92};           // Share of speed kept by the crew that was hit.
    double controlLossKeep{0.5};           // Out of control: falls toward this share of the speed at the loss.
    double laneChangeSetbackKeep{0.9};     // Share of speed kept when a lane change does not work out.
};

// Baseline formulas:
// - severity: rear and obstacle from behind = speed difference; side, merge and
//   obstacle from the side = speed difference + side term;
// - contact speed: a fixed share, smaller for the crew that ran in;
// - out of control: toward a fixed share of the speed at the loss;
// - lane change setback: a fixed share.
class BaselineFormulas final : public IRaceFormulas {
public:
    BaselineFormulas() = default;
    explicit BaselineFormulas(FormulaSettings settings) : settings_(settings) {}
    [[nodiscard]] const FormulaSettings& settings() const noexcept { return settings_; }

    [[nodiscard]] double contactSeverity(const ContactSeverityInput& input) const override;
    [[nodiscard]] double contactSpeed(const ContactSpeedInput& input) const override;
    [[nodiscard]] double controlLossSpeed(const ControlLossSpeedInput& input) const override;
    [[nodiscard]] double laneChangeSetbackSpeed(const LaneChangeSetbackInput& input) const override;

private:
    FormulaSettings settings_;
};

} // namespace chariot::race

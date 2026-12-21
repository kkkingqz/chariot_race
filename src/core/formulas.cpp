#include "chariot/race/formulas.hpp"

#include <algorithm>
#include <cmath>

namespace chariot::race {

double BaselineFormulas::contactSeverity(const ContactSeverityInput& input) const {
    const double other = input.hitIsDebris ? 0.0 : input.hitSpeedMps;
    if (!input.fromSide) return std::max(0.0, input.hitterSpeedMps - other);
    return std::abs(input.hitterSpeedMps - other) + settings_.sideContactTermMps;
}

double BaselineFormulas::contactSpeed(const ContactSpeedInput& input) const {
    return input.speedMps * (input.ranIn ? settings_.contactKeepRanIn : settings_.contactKeepHit);
}

double BaselineFormulas::controlLossSpeed(const ControlLossSpeedInput& input) const {
    return input.speedAtLossMps * settings_.controlLossKeep;
}

double BaselineFormulas::laneChangeSetbackSpeed(const LaneChangeSetbackInput& input) const {
    return input.speedMps * settings_.laneChangeSetbackKeep;
}

} // namespace chariot::race

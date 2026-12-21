#include "chariot/race/rules.hpp"

#include <cmath>
#include <string>
#include <utility>

namespace chariot::race {

double crewLength(const Ruleset& rules, Category category) noexcept {
    switch (category) {
        case Category::one: return rules.crewLengthMeters[0];
        case Category::two: return rules.crewLengthMeters[1];
        case Category::four: return rules.crewLengthMeters[2];
    }
    return rules.crewLengthMeters[0];
}

ValidationResult validateRuleset(const Ruleset& rules) {
    ValidationResult result;
    auto add = [&](std::string field, std::string message) {
        result.issues.push_back({IssueCode::invalidRuleset, std::move(field), std::move(message)});
    };
    auto positive = [&](double value, const char* field) {
        if (!std::isfinite(value) || value <= 0.0) add(field, "must be finite and positive");
    };
    if (rules.rulesetId.empty())
        result.issues.push_back({IssueCode::missingId, "rulesetId", "stable ID must be nonempty"});
    if (rules.rulesetVersion == 0) add("rulesetVersion", "must be positive");
    positive(rules.maxSpeedMps, "maxSpeedMps");
    positive(rules.accelerationMps2, "accelerationMps2");
    positive(rules.brakingMps2, "brakingMps2");
    positive(rules.cornerLateralAccelMps2, "cornerLateralAccelMps2");
    positive(rules.crewLengthMeters[0], "crewLengthMeters[0]");
    positive(rules.crewLengthMeters[1], "crewLengthMeters[1]");
    positive(rules.crewLengthMeters[2], "crewLengthMeters[2]");
    if (!std::isfinite(rules.startRowGapMeters) || rules.startRowGapMeters < 0.0)
        add("startRowGapMeters", "must be finite and nonnegative");
    if (!std::isfinite(rules.followGapMeters) || rules.followGapMeters < 0.0)
        add("followGapMeters", "must be finite and nonnegative");
    if (rules.laneChangeDurationUs == 0) add("laneChangeDurationUs", "must be positive");
    if (rules.finishTieUs == 0) add("finishTieUs", "must be at least 1 microsecond");
    if (!std::isfinite(rules.laneChangeFailSpeedFactor) || rules.laneChangeFailSpeedFactor < 0.0 ||
        rules.laneChangeFailSpeedFactor > 1.0)
        add("laneChangeFailSpeedFactor", "must be within 0..1");
    if (rules.decisionRetryUs == 0) add("decisionRetryUs", "must be positive");
    auto share = [&](double v, const char* field) {
        if (!std::isfinite(v) || v < 0.0 || v > 1.0) add(field, "must be within 0..1");
    };
    auto nonnegative = [&](double v, const char* field) {
        if (!std::isfinite(v) || v < 0.0) add(field, "must be finite and nonnegative");
    };
    nonnegative(rules.sideContactSeverityMps, "sideContactSeverityMps");
    nonnegative(rules.minContactSeverityMps, "minContactSeverityMps");
    share(rules.contactSpeedFactorHitter, "contactSpeedFactorHitter");
    share(rules.contactSpeedFactorHit, "contactSpeedFactorHit");
    share(rules.controlLossSpeedFactor, "controlLossSpeedFactor");
    positive(rules.wreckLengthMeters, "wreckLengthMeters");
    nonnegative(rules.obstacleLookaheadMeters, "obstacleLookaheadMeters");
    return result;
}

} // namespace chariot::race

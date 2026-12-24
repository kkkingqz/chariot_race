#include "chariot/race/checks.hpp"
#include "chariot/race/injuries.hpp"
#include "chariot/race/random.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <string>

namespace chariot::race {

namespace {
// Settings ID text: every field by name, doubles by their bits.
void put(std::string& out, std::string_view name, double value) {
    out += name;
    out += '=';
    out += std::to_string(std::bit_cast<std::uint64_t>(value));
    out += ';';
}
void put(std::string& out, std::string_view name, std::int64_t value) {
    out += name;
    out += '=';
    out += std::to_string(value);
    out += ';';
}
template<class E>
void putEnum(std::string& out, std::string_view name, E value) {
    put(out, name, static_cast<std::int64_t>(value));
}
std::string hex16(std::uint64_t v) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string s(16, '0');
    for (int i = 15; i >= 0; --i, v >>= 4) s[static_cast<std::size_t>(i)] = digits[v & 15];
    return s;
}
} // namespace

std::string StubRaceChecks::checksId() const {
    std::string text;
    const auto& s = settings_;
    put(text, "laneChangeSucceeds", static_cast<std::int64_t>(s.laneChangeSucceeds));
    putEnum(text, "forcedSideEntry", s.forcedSideEntry);
    put(text, "mergeNoticed", static_cast<std::int64_t>(s.mergeNoticed));
    putEnum(text, "mergeChoice", s.mergeChoice);
    put(text, "mergePullbackContact", static_cast<std::int64_t>(s.mergePullbackContact));
    put(text, "narrowingReactsInTime", static_cast<std::int64_t>(s.narrowingReactsInTime));
    put(text, "obstacleNoticed", static_cast<std::int64_t>(s.obstacleNoticed));
    put(text, "slideContact", static_cast<std::int64_t>(s.slideContact));
    put(text, "controlLossFromSeverityMps", s.controlLossFromSeverityMps);
    put(text, "controlLossUs", s.controlLossUs);
    put(text, "wreckFromSeverityMps", s.wreckFromSeverityMps);
    put(text, "aggressionLands", static_cast<std::int64_t>(s.aggressionLands));
    put(text, "componentFailsAtCondition", s.componentFailsAtCondition);
    put(text, "injuryFromRisk", s.injuryFromRisk);
    put(text, "fatalFromScore", s.fatalFromScore);
    put(text, "horseInitiativeFear", s.horseInitiativeFear);
    put(text, "horseInitiativeExcitement", s.horseInitiativeExcitement);
    put(text, "horseInitiativeGapUs", s.horseInitiativeGapUs);
    put(text, "raceStoppageStillUs", s.raceStoppageStillUs);
    put(text, "roughLossFromShockMps", s.roughLossFromShockMps);
    put(text, "trackObstacleNoticed", static_cast<std::int64_t>(s.trackObstacleNoticed));
    put(text, "obstacleClearMarginMps", s.obstacleClearMarginMps);
    put(text, "fallBehindMinLeadMeters", s.fallBehindMinLeadMeters);
    return "stub/1 " + hex16(stableHash(text));
}


LaneChangeAttemptAnswer StubRaceChecks::laneChangeAttempt(const LaneChangeAttemptCheck&) const {
    return {settings_.laneChangeSucceeds};
}

ForcedSideEntryAnswer StubRaceChecks::forcedSideEntry(const ForcedSideEntryCheck&) const {
    return {settings_.forcedSideEntry};
}

MergeNoticeAnswer StubRaceChecks::mergeNotice(const MergeNoticeCheck&) const {
    return {settings_.mergeNoticed};
}

MergeChoiceAnswer StubRaceChecks::mergeChoice(const MergeChoiceCheck& check) const {
    return {check.noticed ? settings_.mergeChoice : MergeAction::keepGoing};
}

MergeCrewActionAnswer StubRaceChecks::mergeCrewAction(const MergeCrewActionCheck& check) const {
    return {check.driver};
}

MergeContestAnswer StubRaceChecks::mergeContest(const MergeContestCheck& check) const {
    if (check.firstLeadMeters > 0.0) return {MergeWinner::first};
    if (check.firstLeadMeters < 0.0) return {MergeWinner::second};
    if (check.first.speedMps != check.second.speedMps)
        return {check.first.speedMps > check.second.speedMps ? MergeWinner::first : MergeWinner::second};
    return {MergeWinner::first};
}

MergePullbackAnswer StubRaceChecks::mergePullback(const MergePullbackCheck&) const {
    return {settings_.mergePullbackContact};
}

NarrowingApproachAnswer StubRaceChecks::narrowingApproach(const NarrowingApproachCheck&) const {
    return {settings_.narrowingReactsInTime};
}

ObstacleNoticeAnswer StubRaceChecks::obstacleNotice(const ObstacleNoticeCheck&) const {
    return {settings_.obstacleNoticed};
}

SlideContactAnswer StubRaceChecks::slideContact(const SlideContactCheck&) const {
    return {settings_.slideContact};
}

ControlLossAnswer StubRaceChecks::controlLoss(const ControlLossCheck& check) const {
    if (check.severityMps < settings_.controlLossFromSeverityMps) return {};
    ControlLoss loss;
    loss.durationUs = settings_.controlLossUs;
    if (check.outerLaneOpen) loss.drift = DriftSide::outer;
    else if (check.innerLaneOpen) loss.drift = DriftSide::inner;
    return {loss};
}

ControlRecoveryAnswer StubRaceChecks::controlRecovery(const ControlRecoveryCheck& check) const {
    return {check.severityMps >= settings_.wreckFromSeverityMps ? ControlRecoveryOutcome::wreck
                                                               : ControlRecoveryOutcome::regain};
}

RegainLaneAnswer StubRaceChecks::regainLane(const RegainLaneCheck& check) const {
    if (check.slideLaneFree || !check.ownLaneFree) return {RegainLane::slideLane};
    return {RegainLane::ownLane};
}

RegainBlockedAnswer StubRaceChecks::regainBlocked(const RegainBlockedCheck& check) const {
    if (check.leadMeters >= settings_.fallBehindMinLeadMeters) return {RegainBlocked::fallBehind};
    return {RegainBlocked::contact};
}

AggressionAnswer StubRaceChecks::aggression(const AggressionCheck&) const {
    return {settings_.aggressionLands};
}

ComponentFailureAnswer StubRaceChecks::componentFailure(const ComponentFailureCheck& check) const {
    return {check.condition <= settings_.componentFailsAtCondition};
}

InjuryAnswer StubRaceChecks::injury(const InjuryCheck& check) const {
    if (!check.catalog || !(check.risk >= settings_.injuryFromRisk)) return {};
    const InjuryDefinition* worst = nullptr;
    for (const auto& d : check.catalog->injuries) {
        if (std::find(d.roles.begin(), d.roles.end(), check.role) == d.roles.end() || check.risk < d.minRisk) continue;
        if (!worst || d.severity > worst->severity) worst = &d;
    }
    if (!worst) return {};
    return {worst->injuryId};
}

FatalOutcomeAnswer StubRaceChecks::fatalOutcome(const FatalOutcomeCheck& check) const {
    return {check.score >= settings_.fatalFromScore};
}

RaceStoppageAnswer StubRaceChecks::raceStoppage(const RaceStoppageCheck& check) const {
    return {check.wrecks > 0 && check.stillUs >= settings_.raceStoppageStillUs};
}

HorseInitiativeAnswer StubRaceChecks::horseInitiative(const HorseInitiativeCheck& check) const {
    if (check.sinceLastDecisionUs < settings_.horseInitiativeGapUs) return {false};
    return {check.fear >= settings_.horseInitiativeFear || check.excitement >= settings_.horseInitiativeExcitement};
}

RoughGroundAnswer StubRaceChecks::roughGround(const RoughGroundCheck& check) const {
    if (!(check.shockMps >= settings_.roughLossFromShockMps)) return {};
    ControlLoss loss;
    loss.durationUs = settings_.controlLossUs;
    if (check.outerLaneOpen) loss.drift = DriftSide::outer;
    else if (check.innerLaneOpen) loss.drift = DriftSide::inner;
    return {loss};
}

TrackObstacleNoticeAnswer StubRaceChecks::trackObstacleNotice(const TrackObstacleNoticeCheck&) const {
    return {settings_.trackObstacleNoticed};
}

ObstacleCrossingAnswer StubRaceChecks::obstacleCrossing(const ObstacleCrossingCheck& check) const {
    const bool clear = check.noticed && check.speedMps <= check.approachSpeedMps + settings_.obstacleClearMarginMps;
    return {clear ? ObstacleCrossingOutcome::clear : ObstacleCrossingOutcome::hit};
}

} // namespace chariot::race

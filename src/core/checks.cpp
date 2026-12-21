#include "chariot/race/checks.hpp"
#include "chariot/race/injuries.hpp"

#include <algorithm>

namespace chariot::race {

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

} // namespace chariot::race

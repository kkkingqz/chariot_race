#include "chariot/presentation/presentation.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <utility>

namespace chariot::presentation {
namespace {

void add(std::vector<FrameIssue>& issues, FrameIssueCode code, std::string field, std::string message) {
    issues.push_back({code, std::move(field), std::move(message)});
}

bool knownKind(race::SectionKind kind) {
    switch (kind) {
    case race::SectionKind::straight:
    case race::SectionKind::turn:
    case race::SectionKind::rough:
    case race::SectionKind::obstacle:
    case race::SectionKind::narrow:
        return true;
    }
    return false;
}

bool knownControl(race::ControlMode mode) {
    switch (mode) {
    case race::ControlMode::automatic:
    case race::ControlMode::player_driver:
    case race::ControlMode::owner_observed:
        return true;
    }
    return false;
}

bool knownStatus(SessionStatus value) {
    switch (value) {
    case SessionStatus::ready:
    case SessionStatus::running:
    case SessionStatus::waiting_for_input:
    case SessionStatus::completed:
    case SessionStatus::faulted:
    case SessionStatus::aborted:
        return true;
    }
    return false;
}

bool knownState(CrewState value) {
    switch (value) {
    case CrewState::racing:
    case CrewState::finished:
    case CrewState::dnf:
    case CrewState::withdrawn:
    case CrewState::incapacitated:
        return true;
    }
    return false;
}

void checkInteger(std::vector<FrameIssue>& issues, std::uint64_t value, const std::string& field) {
    if (value > max_exact_integer)
        add(issues, FrameIssueCode::integerTooLarge, field, "exceeds 2^53 - 1");
}

bool hasSection(const race::TrackDefinition& track, const StableId& id) {
    return std::any_of(track.sections.begin(), track.sections.end(),
                       [&id](const auto& section) { return section.sectionId == id; });
}

bool hasCrew(const PresentationBegin& begin, const StableId& id) {
    return std::any_of(begin.crews.begin(), begin.crews.end(),
                       [&id](const auto& crew) { return crew.crewId == id; });
}

} // namespace

std::string_view toString(FrameIssueCode code) noexcept {
    switch (code) {
    case FrameIssueCode::unsupportedSchema: return "unsupported_schema";
    case FrameIssueCode::missingId: return "missing_id";
    case FrameIssueCode::invalidTrack: return "invalid_track";
    case FrameIssueCode::invalidClock: return "invalid_clock";
    case FrameIssueCode::invalidNumber: return "invalid_number";
    case FrameIssueCode::integerTooLarge: return "integer_too_large";
    case FrameIssueCode::duplicateId: return "duplicate_id";
    case FrameIssueCode::unorderedCrews: return "unordered_crews";
    case FrameIssueCode::crewMismatch: return "crew_mismatch";
    case FrameIssueCode::unknownSection: return "unknown_section";
    case FrameIssueCode::unknownCrew: return "unknown_crew";
    case FrameIssueCode::invalidEnum: return "invalid_enum";
    }
    return "unknown";
}

bool hiddenValuesShown(const PresentationBegin& begin, const StableId& crewId) noexcept {
    if (begin.scope == Scope::debug) return true;
    if (begin.scope != Scope::player) return false;
    return std::any_of(begin.crews.begin(), begin.crews.end(), [&](const CrewBegin& c) {
        return c.crewId == crewId && c.controlMode == race::ControlMode::player_driver;
    });
}

std::string_view toString(Scope value) noexcept {
    switch (value) {
        case Scope::debug: return "debug";
        case Scope::player: return "player";
        case Scope::public_view: break;
    }
    return "public";
}

std::string_view toString(SessionStatus value) noexcept {
    switch (value) {
    case SessionStatus::ready: return "ready";
    case SessionStatus::running: return "running";
    case SessionStatus::waiting_for_input: return "waiting_for_input";
    case SessionStatus::completed: return "completed";
    case SessionStatus::faulted: return "faulted";
    case SessionStatus::aborted: return "aborted";
    }
    return "unknown";
}

std::string_view toString(CrewState value) noexcept {
    switch (value) {
    case CrewState::racing: return "racing";
    case CrewState::finished: return "finished";
    case CrewState::dnf: return "dnf";
    case CrewState::withdrawn: return "withdrawn";
    case CrewState::incapacitated: return "incapacitated";
    }
    return "unknown";
}

std::string_view toString(EndReason value) noexcept {
    switch (value) {
    case EndReason::completed: return "completed";
    case EndReason::faulted: return "faulted";
    case EndReason::aborted: return "aborted";
    case EndReason::stopped: return "stopped";
    }
    return "unknown";
}

std::string_view toString(race::SectionKind value) noexcept {
    switch (value) {
    case race::SectionKind::straight: return "straight";
    case race::SectionKind::turn: return "turn";
    case race::SectionKind::rough: return "rough";
    case race::SectionKind::obstacle: return "obstacle";
    case race::SectionKind::narrow: return "narrow";
    }
    return "unknown";
}

std::string_view toString(race::ControlMode value) noexcept {
    switch (value) {
    case race::ControlMode::automatic: return "automatic";
    case race::ControlMode::player_driver: return "player_driver";
    case race::ControlMode::owner_observed: return "owner_observed";
    }
    return "unknown";
}

std::uint64_t pacingDelayMicroseconds(std::uint64_t previousTick, std::uint64_t tick,
                                      std::uint32_t tickDurationUs, double speed) noexcept {
    if (!(speed > 0) || !std::isfinite(speed) || tick <= previousTick) return 0;
    const double micros = static_cast<double>(tick - previousTick) * tickDurationUs / speed;
    return micros >= 1e15 ? 1'000'000'000'000'000ULL : static_cast<std::uint64_t>(micros);
}

PresentationBegin makeBegin(const race::RaceInput& input, Scope scope) {
    PresentationBegin frame;
    frame.raceId = input.raceId;
    frame.scope = scope;
    frame.tickDurationUs = input.tickDurationUs;
    frame.track = input.track;
    for (const auto& crew : input.crews)
        frame.crews.push_back({crew.crewId, crew.driverId, crew.horseIds, crew.startLane, crew.controlMode});
    std::sort(frame.crews.begin(), frame.crews.end(),
              [](const auto& a, const auto& b) { return a.crewId < b.crewId; });
    return frame;
}

std::vector<FrameIssue> validateBegin(const PresentationBegin& frame) {
    std::vector<FrameIssue> issues;
    if (frame.schemaVersion != protocol_schema_version)
        add(issues, FrameIssueCode::unsupportedSchema, "schemaVersion", "only version 1 is supported");
    if (frame.raceId.empty())
        add(issues, FrameIssueCode::missingId, "raceId", "must not be empty");
    if (frame.scope != Scope::public_view && frame.scope != Scope::debug && frame.scope != Scope::player)
        add(issues, FrameIssueCode::invalidEnum, "scope", "unknown scope");
    if (frame.tickDurationUs == 0 || frame.tickDurationUs > 1'000'000)
        add(issues, FrameIssueCode::invalidClock, "tickDurationUs", "must be 1..1000000");
    if (frame.track.trackId.empty())
        add(issues, FrameIssueCode::missingId, "track.trackId", "must not be empty");
    if (frame.track.laps == 0)
        add(issues, FrameIssueCode::invalidTrack, "track.laps", "must be positive");
    if (frame.track.sections.empty())
        add(issues, FrameIssueCode::invalidTrack, "track.sections", "needs at least one section");
    if (frame.track.laneCount > 32)
        add(issues, FrameIssueCode::invalidTrack, "track.laneCount", "must be 0 (not given) or 1..32");
    std::set<StableId> sections;
    std::set<StableId> obstacles;
    for (std::size_t i = 0; i < frame.track.sections.size(); ++i) {
        const auto& section = frame.track.sections[i];
        const auto field = "track.sections[" + std::to_string(i) + "]";
        if (section.sectionId.empty())
            add(issues, FrameIssueCode::missingId, field + ".sectionId", "must not be empty");
        else if (!sections.insert(section.sectionId).second)
            add(issues, FrameIssueCode::duplicateId, field + ".sectionId", "duplicate section");
        if (!knownKind(section.kind))
            add(issues, FrameIssueCode::invalidEnum, field + ".kind", "unknown section kind");
        if (!std::isfinite(section.lengthMeters) || section.lengthMeters <= 0)
            add(issues, FrameIssueCode::invalidTrack, field + ".lengthMeters", "must be finite and positive");
        if (section.laneCount == 0 || section.laneCount > 32)
            add(issues, FrameIssueCode::invalidTrack, field + ".laneCount", "must be 1..32");
        else if (frame.track.laneCount > 0 && section.laneCount > frame.track.laneCount)
            add(issues, FrameIssueCode::invalidTrack, field + ".laneCount", "must not exceed track.laneCount");
        if (!std::isfinite(section.innerRadiusMeters) || section.innerRadiusMeters < 0)
            add(issues, FrameIssueCode::invalidTrack, field + ".innerRadiusMeters", "must be finite and non-negative");
        if (!std::isfinite(section.laneSpacingMeters) || section.laneSpacingMeters < 0)
            add(issues, FrameIssueCode::invalidTrack, field + ".laneSpacingMeters", "must be finite and non-negative");
        // Section surfaces (ADR-0018).
        if (!std::isfinite(section.roughness) || section.roughness < 0 || section.roughness > 1)
            add(issues, FrameIssueCode::invalidTrack, field + ".roughness", "must be 0..1");
        for (std::size_t k = 0; k < section.obstacles.size(); ++k) {
            const auto& o = section.obstacles[k];
            const auto at = field + ".obstacles[" + std::to_string(k) + "]";
            if (o.obstacleId.empty())
                add(issues, FrameIssueCode::missingId, at + ".obstacleId", "must not be empty");
            else if (!obstacles.insert(o.obstacleId).second)
                add(issues, FrameIssueCode::duplicateId, at + ".obstacleId", "duplicate obstacle");
            if (!std::isfinite(o.atFraction) || o.atFraction < 0 || o.atFraction > 1)
                add(issues, FrameIssueCode::invalidTrack, at + ".atFraction", "must be 0..1");
            if (o.lanes.empty())
                add(issues, FrameIssueCode::invalidTrack, at + ".lanes", "needs at least one lane");
            std::set<std::uint32_t> seen;
            for (const auto lane : o.lanes)
                if (lane >= section.laneCount || !seen.insert(lane).second)
                    add(issues, FrameIssueCode::invalidTrack, at + ".lanes", "open lanes of the section, no repeats");
        }
    }
    if (frame.crews.empty())
        add(issues, FrameIssueCode::crewMismatch, "crews", "needs at least one crew");
    for (std::size_t i = 0; i < frame.crews.size(); ++i) {
        const auto& crew = frame.crews[i];
        const auto field = "crews[" + std::to_string(i) + "]";
        if (crew.crewId.empty() || crew.driverId.empty())
            add(issues, FrameIssueCode::missingId, field, "crewId and driverId must not be empty");
        if (crew.horseIds.empty() || crew.horseIds.size() > 4)
            add(issues, FrameIssueCode::crewMismatch, field + ".horseIds", "must hold 1..4 horses");
        std::set<StableId> horses;
        for (const auto& horse : crew.horseIds) {
            if (horse.empty())
                add(issues, FrameIssueCode::missingId, field + ".horseIds", "horse id must not be empty");
            else if (!horses.insert(horse).second)
                add(issues, FrameIssueCode::duplicateId, field + ".horseIds", "duplicate horse");
        }
        const auto lanes = frame.track.laneCount > 0 ? frame.track.laneCount
                           : frame.track.sections.empty() ? 0u : frame.track.sections.front().laneCount;
        if (crew.startLane >= lanes)
            add(issues, FrameIssueCode::crewMismatch, field + ".startLane", "must be less than the lanes of the track");
        if (!knownControl(crew.controlMode))
            add(issues, FrameIssueCode::invalidEnum, field + ".controlMode", "unknown control mode");
        if (i > 0 && !(frame.crews[i - 1].crewId < crew.crewId))
            add(issues, FrameIssueCode::unorderedCrews, field + ".crewId", "crews must be strictly ordered by crewId");
    }
    return issues;
}

std::vector<FrameIssue> validateSnapshot(const PresentationBegin& begin, const PresentationSnapshot& frame) {
    std::vector<FrameIssue> issues;
    checkInteger(issues, frame.revision, "revision");
    checkInteger(issues, frame.tick, "tick");
    if (!knownStatus(frame.status))
        add(issues, FrameIssueCode::invalidEnum, "status", "unknown session status");
    if (frame.crews.size() != begin.crews.size())
        add(issues, FrameIssueCode::crewMismatch, "crews", "must list every crew of begin exactly once");
    for (std::size_t i = 0; i < frame.crews.size(); ++i) {
        const auto& crew = frame.crews[i];
        const auto field = "crews[" + std::to_string(i) + "]";
        if (i < begin.crews.size() && crew.crewId != begin.crews[i].crewId)
            add(issues, FrameIssueCode::crewMismatch, field + ".crewId", "must match begin crew order");
        if (crew.lap == 0)
            add(issues, FrameIssueCode::invalidNumber, field + ".lap", "laps start at 1");
        else if (crew.lap > begin.track.laps)
            add(issues, FrameIssueCode::invalidNumber, field + ".lap", "must not exceed track.laps");
        if (!hasSection(begin.track, crew.sectionId))
            add(issues, FrameIssueCode::unknownSection, field + ".sectionId", "section not in track");
        if (!std::isfinite(crew.progressMeters))
            add(issues, FrameIssueCode::invalidNumber, field + ".progressMeters", "must be finite");
        const auto lanes = begin.track.laneCount > 0 ? begin.track.laneCount : 32u;
        if (crew.lane && *crew.lane >= lanes)
            add(issues, FrameIssueCode::invalidNumber, field + ".lane", "must be less than track.laneCount");
        if (crew.targetLane && *crew.targetLane >= lanes)
            add(issues, FrameIssueCode::invalidNumber, field + ".targetLane", "must be less than track.laneCount");
        if (crew.targetLane && !crew.lane)
            add(issues, FrameIssueCode::invalidNumber, field + ".targetLane", "needs lane");
        if (crew.laneChange && (!crew.targetLane || !std::isfinite(*crew.laneChange) || *crew.laneChange < 0 || *crew.laneChange > 1))
            add(issues, FrameIssueCode::invalidNumber, field + ".laneChange", "needs targetLane and must be 0..1");
        if (!crew.debug.empty() && !hiddenValuesShown(begin, crew.crewId))
            add(issues, FrameIssueCode::invalidEnum, field + ".debug",
                begin.scope == Scope::player ? "hidden values only for player crews in player scope"
                                             : "debug values only in debug scope");
        std::set<std::string> keys;
        for (const auto& value : crew.debug) {
            if (value.key.empty())
                add(issues, FrameIssueCode::missingId, field + ".debug", "debug key must not be empty");
            else if (!keys.insert(value.key).second)
                add(issues, FrameIssueCode::duplicateId, field + ".debug." + value.key, "duplicate debug key");
            if (const auto* number = std::get_if<double>(&value.value); number && !std::isfinite(*number))
                add(issues, FrameIssueCode::invalidNumber, field + ".debug." + value.key, "must be finite");
        }
        if (!std::isfinite(crew.lateralMeters))
            add(issues, FrameIssueCode::invalidNumber, field + ".lateralMeters", "must be finite");
        if (!std::isfinite(crew.speedMps) || crew.speedMps < 0)
            add(issues, FrameIssueCode::invalidNumber, field + ".speedMps", "must be finite and non-negative");
        if (!knownState(crew.state))
            add(issues, FrameIssueCode::invalidEnum, field + ".state", "unknown crew state");
        if (crew.place && *crew.place == 0)
            add(issues, FrameIssueCode::invalidNumber, field + ".place", "places start at 1");
        std::set<StableId> badges;
        for (const auto& badge : crew.badges) {
            if (badge.empty())
                add(issues, FrameIssueCode::missingId, field + ".badges", "badge must not be empty");
            else if (!badges.insert(badge).second)
                add(issues, FrameIssueCode::duplicateId, field + ".badges", "duplicate badge");
        }
    }
    return issues;
}

double lateralSpacing(const race::TrackDefinition& track) noexcept {
    for (const auto& section : track.sections)
        if (section.kind == race::SectionKind::turn && section.laneSpacingMeters > 0) return section.laneSpacingMeters;
    return 1.5;
}

std::vector<FrameIssue> validateEnd(const PresentationEnd& frame) {
    std::vector<FrameIssue> issues;
    if (toString(frame.reason) == "unknown")
        add(issues, FrameIssueCode::invalidEnum, "reason", "unknown end reason");
    return issues;
}

std::vector<FrameIssue> validateEffect(const PresentationBegin& begin, const PresentationEffect& frame) {
    std::vector<FrameIssue> issues;
    checkInteger(issues, frame.sequence, "sequence");
    checkInteger(issues, frame.tick, "tick");
    if (frame.effectId.empty())
        add(issues, FrameIssueCode::missingId, "effectId", "must not be empty");
    for (std::size_t i = 0; i < frame.subjects.size(); ++i) {
        if (!hasCrew(begin, frame.subjects[i]))
            add(issues, FrameIssueCode::unknownCrew, "subjects[" + std::to_string(i) + "]", "crew not in begin");
    }
    if (frame.sectionId && !hasSection(begin.track, *frame.sectionId))
        add(issues, FrameIssueCode::unknownSection, "sectionId", "section not in track");
    return issues;
}

} // namespace chariot::presentation

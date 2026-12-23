#include "chariot/presentation/session_projection.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace chariot::presentation {
namespace {

SessionStatus statusOf(race::SessionStatus status) noexcept {
    switch (status) {
    case race::SessionStatus::ready: return SessionStatus::ready;
    case race::SessionStatus::running: return SessionStatus::running;
    case race::SessionStatus::waiting_for_input: return SessionStatus::waiting_for_input;
    case race::SessionStatus::completed: return SessionStatus::completed;
    case race::SessionStatus::faulted: return SessionStatus::faulted;
    case race::SessionStatus::aborted: return SessionStatus::aborted;
    }
    return SessionStatus::faulted;
}

CrewState stateOf(race::CrewStatus status) noexcept {
    switch (status) {
    case race::CrewStatus::racing: return CrewState::racing;
    case race::CrewStatus::finished: return CrewState::finished;
    case race::CrewStatus::dnf: return CrewState::dnf;
    case race::CrewStatus::withdrawn: return CrewState::withdrawn;
    case race::CrewStatus::incapacitated: return CrewState::incapacitated;
    }
    return CrewState::dnf;
}

template<class Marks>
bool showMark(Marks& marks, const StableId& crew, std::int64_t nowUs) {
    const auto at = marks.find(crew);
    if (at == marks.end()) return false;
    const bool show = nowUs - at->second.atUs <= SessionProjection::badge_window_us || !at->second.shown;
    if (show) at->second.shown = true;
    return show;
}


void addDebug(std::vector<DebugValue>& out, const race::CrewView& crew) {
    auto number = [&](std::string key, double value) {
        if (std::isfinite(value)) out.push_back({std::move(key), value});
    };
    auto flag = [&](std::string key, bool value) { out.push_back({std::move(key), value}); };
    number("sectionFraction", crew.sectionFraction);
    flag("blocked", crew.blocked);
    flag("controlLost", crew.controlLost);
    flag("wreck", crew.wreck);
    flag("panic", crew.panic);
    if (crew.driftLane) number("driftLane", *crew.driftLane);
    number("topSpeedMps", crew.topSpeedMps);
    number("accelerationMps2", crew.accelerationMps2);
    number("handling", crew.handling);
    number("coordination", crew.coordination);
    number("controlFocus", crew.controlFocus);
    if (!crew.actionId.empty()) out.push_back({"action", crew.actionId});
    if (crew.signal) out.push_back({"signal", *crew.signal});
    flag("driverExhausted", crew.driverExhausted);
    flag("riderless", crew.riderless);
    number("frameCondition", crew.frameCondition);
    number("runningGearCondition", crew.runningGearCondition);
    number("harnessCondition", crew.harnessCondition);
    // Driver first, then horses (CrewView order).
    for (std::size_t i = 0; i < crew.actors.size(); ++i) {
        const auto& actor = crew.actors[i];
        const std::string who = i == 0 ? "driver" : "horse" + std::to_string(i);
        if (actor.maxStamina > 0) number(who + ".stamina", actor.stamina / actor.maxStamina);
        number(who + ".fear", actor.states.fear);
        number(who + ".willToWin", actor.states.willToWin);
    }
}

} // namespace

SessionProjection::SessionProjection(const race::RaceInput& input, Scope scope)
    : begin_(makeBegin(input, scope)), spacing_(lateralSpacing(input.track)) {}

PresentationSnapshot SessionProjection::snapshot(const race::RaceView& view) {
    PresentationSnapshot frame;
    frame.revision = ++revision_;
    frame.tick = view.tick;
    frame.status = statusOf(view.status);
    const auto laps = static_cast<std::int64_t>(begin_.track.laps);
    for (const auto& c : view.crews) {
        CrewPresentation crew;
        crew.crewId = c.crewId;
        // The core counts completed laps (-1 on the grid behind the line);
        // the protocol shows the lap being run, 1..laps.
        crew.lap = static_cast<std::uint32_t>(std::clamp<std::int64_t>(std::int64_t{c.lap} + 1, 1, laps));
        crew.sectionId = c.sectionId;
        crew.progressMeters = c.progressMeters;
        double lane = c.lane;
        if (c.targetLane) {
            lane += (static_cast<double>(*c.targetLane) - c.lane) * std::clamp(c.laneChangeProgress, 0.0, 1.0);
        } else if (c.controlLost && c.driftLane) {
            // Sliding: the core keeps it on both lanes until it settles; drawn
            // between them (the core gives no slide progress).
            lane += (static_cast<double>(*c.driftLane) - c.lane) * 0.5;
        }
        crew.lateralMeters = lane * spacing_;
        crew.speedMps = std::max(0.0, c.speedMps);
        crew.state = stateOf(c.status);
        crew.place = c.place;
        crew.lane = c.lane;
        crew.targetLane = c.targetLane;
        if (c.targetLane) crew.laneChange = std::clamp(c.laneChangeProgress, 0.0, 1.0);
        // Badges in a fixed order.
        if (showMark(contact_, c.crewId, view.timeUs)) crew.badges.push_back("contact");
        if (std::any_of(c.actors.begin(), c.actors.end(), [](const auto& a) { return !a.injuries.empty(); }))
            crew.badges.push_back("injury");
        if (showMark(refusal_, c.crewId, view.timeUs)) crew.badges.push_back("refused");
        if (c.driverExhausted) crew.badges.push_back("exhausted");
        if (std::min({c.frameCondition, c.runningGearCondition, c.harnessCondition}) < component_damage_below)
            crew.badges.push_back("component_damage");
        if (hiddenValuesShown(begin_, c.crewId)) addDebug(crew.debug, c);
        frame.crews.push_back(std::move(crew));
    }
    return frame;
}

std::vector<PresentationEffect> SessionProjection::effects(const std::vector<race::RaceEvent>& events,
                                                           const race::RaceView& view) {
    using race::EventType;
    std::vector<PresentationEffect> out;
    auto emit = [&](std::string id, std::uint64_t tick, std::vector<StableId> subjects) {
        out.push_back({++sequence_, std::move(id), tick, std::move(subjects), std::nullopt});
    };
    auto pair = [](const race::RaceEvent& e) {
        std::vector<StableId> subjects{e.crewId};
        if (!e.otherCrewId.empty() && e.otherCrewId != e.crewId) subjects.push_back(e.otherCrewId);
        return subjects;
    };
    for (const auto& e : events) {
        switch (e.type) {
        case EventType::started: emit("started", e.tick, {}); break;
        case EventType::finish_crossed: emit("finish_crossed", e.tick, {e.crewId}); break;
        case EventType::completed: {
            std::vector<std::pair<std::uint32_t, StableId>> placed;
            for (const auto& crew : view.crews)
                if (crew.place) placed.emplace_back(*crew.place, crew.crewId);
            std::sort(placed.begin(), placed.end());
            std::vector<StableId> subjects;
            for (auto& p : placed) subjects.push_back(std::move(p.second));
            emit("completed", e.tick, std::move(subjects));
            break;
        }
        case EventType::contact:
            for (const auto& crew : pair(e)) contact_[crew] = {e.timeUs, false};
            emit("contact", e.tick, pair(e));
            break;
        case EventType::horse_refused:
            refusal_[e.crewId] = {e.timeUs, false};
            emit("horse_refused", e.tick, {e.crewId});
            break;
        case EventType::component_failed: emit("component_failure", e.tick, {e.crewId}); break;
        case EventType::injury_sustained: emit("injury_sustained", e.tick, {e.crewId}); break;
        case EventType::crew_withdrawn: emit("crew_withdrawn", e.tick, {e.crewId}); break;
        case EventType::lane_change_started:
        case EventType::lane_change_completed:
        case EventType::lane_change_failed:
        case EventType::control_lost:
        case EventType::control_regained:
        case EventType::crew_wrecked:
        case EventType::aggression:
        case EventType::dodged:
        case EventType::crew_riderless:
        case EventType::crew_left_track:
        case EventType::obstacle_cleared:
            emit(std::string(race::toString(e.type)), e.tick, pair(e));
            break;
        case EventType::section_entered:
        case EventType::lap_completed:
        case EventType::faulted:
        case EventType::race_stopped:
        case EventType::decision_taken:
        case EventType::horse_panicked:
        case EventType::actor_incapacitated:
        case EventType::actor_died:
        case EventType::horse_initiative:
            break;  // Shown by the snapshot (state, lap) or not meant for the eye.
        }
    }
    // Overtakes, derived for the eye only (the core has no such fact): for
    // each pair of racing crews past the start line, the lead changes once the
    // other crew is pass_margin_m ahead; the crew that took it passed.
    std::vector<const race::CrewView*> racing;
    for (const auto& crew : view.crews)
        if (crew.status == race::CrewStatus::racing && crew.lap >= 0) racing.push_back(&crew);
    for (std::size_t i = 0; i < racing.size(); ++i) {
        for (std::size_t j = i + 1; j < racing.size(); ++j) {
            const auto& a = *racing[i];
            const auto& b = *racing[j];
            const double gap = a.progressMeters - b.progressMeters;  // > 0: a ahead.
            const auto key = std::make_pair(a.crewId, b.crewId);
            const auto known = leads_.find(key);
            if (known == leads_.end()) {
                leads_[key] = gap >= 0;
                continue;
            }
            if (known->second && gap <= -pass_margin_m) {
                known->second = false;
                emit("pass_completed", view.tick, {b.crewId, a.crewId});
            } else if (!known->second && gap >= pass_margin_m) {
                known->second = true;
                emit("pass_completed", view.tick, {a.crewId, b.crewId});
            }
        }
    }
    return out;
}

PresentationEnd SessionProjection::end(race::SessionStatus status) noexcept {
    switch (status) {
    case race::SessionStatus::completed: return {EndReason::completed};
    case race::SessionStatus::faulted: return {EndReason::faulted};
    case race::SessionStatus::aborted: return {EndReason::aborted};
    default: return {EndReason::stopped};
    }
}

} // namespace chariot::presentation

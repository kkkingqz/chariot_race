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

bool recent(const std::map<StableId, std::int64_t>& last, const StableId& crew, std::int64_t nowUs) {
    const auto at = last.find(crew);
    return at != last.end() && nowUs - at->second <= SessionProjection::badge_window_us;
}

// Crews in race order: finished by place, then racing crews by progress.
// Crews out of the race have no place in it and are left out.
std::vector<StableId> raceOrder(const race::RaceView& view) {
    std::vector<const race::CrewView*> crews;
    for (const auto& crew : view.crews)
        if (crew.status == race::CrewStatus::racing || crew.status == race::CrewStatus::finished) crews.push_back(&crew);
    std::stable_sort(crews.begin(), crews.end(), [](const race::CrewView* a, const race::CrewView* b) {
        const bool af = a->status == race::CrewStatus::finished, bf = b->status == race::CrewStatus::finished;
        if (af != bf) return af;
        if (af) return a->finishTimeUs.value_or(0) < b->finishTimeUs.value_or(0);
        return a->progressMeters > b->progressMeters;
    });
    std::vector<StableId> order;
    for (const auto* crew : crews) order.push_back(crew->crewId);
    return order;
}

const race::CrewView* find(const race::RaceView& view, const StableId& crew) {
    for (const auto& c : view.crews)
        if (c.crewId == crew) return &c;
    return nullptr;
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
        if (c.targetLane) lane += (static_cast<double>(*c.targetLane) - c.lane) * std::clamp(c.laneChangeProgress, 0.0, 1.0);
        crew.lateralMeters = lane * spacing_;
        crew.speedMps = std::max(0.0, c.speedMps);
        crew.state = stateOf(c.status);
        crew.place = c.place;
        crew.lane = c.lane;
        crew.targetLane = c.targetLane;
        if (c.targetLane) crew.laneChange = std::clamp(c.laneChangeProgress, 0.0, 1.0);
        // Badges in a fixed order.
        if (recent(lastContactUs_, c.crewId, view.timeUs)) crew.badges.push_back("contact");
        if (std::any_of(c.actors.begin(), c.actors.end(), [](const auto& a) { return !a.injuries.empty(); }))
            crew.badges.push_back("injury");
        if (recent(lastRefusalUs_, c.crewId, view.timeUs)) crew.badges.push_back("refused");
        if (c.driverExhausted) crew.badges.push_back("exhausted");
        if (std::min({c.frameCondition, c.runningGearCondition, c.harnessCondition}) < 0.5)
            crew.badges.push_back("component_damage");
        if (begin_.scope == Scope::debug) addDebug(crew.debug, c);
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
            for (const auto& crew : pair(e)) lastContactUs_[crew] = e.timeUs;
            emit("contact", e.tick, pair(e));
            break;
        case EventType::horse_refused:
            lastRefusalUs_[e.crewId] = e.timeUs;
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
            emit(std::string(race::toString(e.type)), e.tick, pair(e));
            break;
        case EventType::section_entered:
        case EventType::lap_completed:
        case EventType::faulted:
        case EventType::decision_taken:
        case EventType::horse_panicked:
        case EventType::actor_incapacitated:
        case EventType::actor_died:
            break;  // Shown by the snapshot (state, lap) or not meant for the eye.
        }
    }
    // Overtakes: a racing crew that was behind another and is now ahead of it,
    // both past the start line. Derived for the eye only; the core has no such fact.
    auto order = raceOrder(view);
    if (lastOrder_) {
        auto rank = [](const std::vector<StableId>& list, const StableId& id) -> std::optional<std::size_t> {
            const auto at = std::find(list.begin(), list.end(), id);
            if (at == list.end()) return std::nullopt;
            return static_cast<std::size_t>(at - list.begin());
        };
        for (std::size_t i = 0; i < order.size(); ++i) {
            const auto* passer = find(view, order[i]);
            if (!passer || passer->status != race::CrewStatus::racing || passer->lap < 0) continue;
            for (std::size_t j = i + 1; j < order.size(); ++j) {
                const auto* passed = find(view, order[j]);
                if (!passed || passed->status != race::CrewStatus::racing || passed->lap < 0) continue;
                const auto before = rank(*lastOrder_, order[i]), after = rank(*lastOrder_, order[j]);
                if (before && after && *before > *after) emit("pass_completed", view.tick, {order[i], order[j]});
            }
        }
    }
    lastOrder_ = std::move(order);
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

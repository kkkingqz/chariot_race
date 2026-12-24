#include "chariot/race/session.hpp"

#include "chariot/race/kinematics.hpp"
#include "chariot/race/random.hpp"
#include "chariot/race/replay.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace chariot::race {
namespace {

class Digest {
public:
    void add(std::uint64_t value) noexcept {
        for (int i = 0; i < 8; ++i) {
            hash_ ^= (value >> (8 * i)) & 0xffu;
            hash_ *= 0x100000001b3ULL;
        }
    }
    void add(double value) noexcept { add(std::bit_cast<std::uint64_t>(value)); }
    void add(const std::string& text) noexcept {
        add(static_cast<std::uint64_t>(text.size()));
        for (const char c : text) {
            hash_ ^= static_cast<unsigned char>(c);
            hash_ *= 0x100000001b3ULL;
        }
    }
    [[nodiscard]] std::uint64_t value() const noexcept { return hash_; }

private:
    std::uint64_t hash_{0xcbf29ce484222325ULL};
};

int eventRank(EventType type) {
    switch (type) {
        case EventType::started: return 0;
        case EventType::section_entered: return 1;
        case EventType::lap_completed: return 2;
        case EventType::finish_crossed: return 3;
        case EventType::completed: return 4;
        case EventType::lane_change_failed: return 2;
        case EventType::lane_change_started: return 2;
        case EventType::lane_change_completed: return 2;
        case EventType::contact: return 2;
        case EventType::control_lost: return 2;
        case EventType::control_regained: return 2;
        case EventType::crew_wrecked: return 2;
        case EventType::decision_taken: return 2;
        case EventType::horse_refused: return 2;
        case EventType::horse_panicked: return 2;
        case EventType::aggression: return 2;
        case EventType::component_failed: return 2;
        case EventType::injury_sustained: return 2;
        case EventType::actor_incapacitated: return 2;
        case EventType::actor_died: return 2;
        case EventType::crew_withdrawn: return 2;
        case EventType::dodged: return 2;
        case EventType::horse_initiative: return 2;
        case EventType::crew_riderless: return 2;
        case EventType::crew_left_track: return 2;
        case EventType::race_stopped: return 3;
        case EventType::obstacle_cleared: return 2;
        case EventType::faulted: return 5;
    }
    return 6;
}

const char* contactName(ContactKind kind) {
    switch (kind) {
        case ContactKind::side: return "side";
        case ContactKind::rear: return "rear";
        case ContactKind::merge: return "merge";
        case ContactKind::obstacle: return "obstacle";
    }
    return "unknown";
}

// A formula's speed after a setback or contact: never higher than before,
// never negative; a non-finite answer keeps the speed.
double safeSpeed(double answer, double before) {
    return std::isfinite(answer) ? std::clamp(answer, 0.0, before) : before;
}

double positiveModulo(double value, double modulus) {
    double r = std::fmod(value, modulus);
    if (r < 0.0) r += modulus;
    return r;
}

} // namespace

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
std::string_view toString(CrewStatus value) noexcept {
    switch (value) {
        case CrewStatus::racing: return "racing";
        case CrewStatus::finished: return "finished";
        case CrewStatus::dnf: return "dnf";
        case CrewStatus::withdrawn: return "withdrawn";
        case CrewStatus::incapacitated: return "incapacitated";
    }
    return "unknown";
}
std::string_view toString(EventType value) noexcept {
    switch (value) {
        case EventType::started: return "started";
        case EventType::section_entered: return "section_entered";
        case EventType::lap_completed: return "lap_completed";
        case EventType::finish_crossed: return "finish_crossed";
        case EventType::completed: return "completed";
        case EventType::faulted: return "faulted";
        case EventType::lane_change_started: return "lane_change_started";
        case EventType::lane_change_completed: return "lane_change_completed";
        case EventType::lane_change_failed: return "lane_change_failed";
        case EventType::contact: return "contact";
        case EventType::control_lost: return "control_lost";
        case EventType::control_regained: return "control_regained";
        case EventType::crew_wrecked: return "crew_wrecked";
        case EventType::decision_taken: return "decision_taken";
        case EventType::horse_refused: return "horse_refused";
        case EventType::horse_panicked: return "horse_panicked";
        case EventType::aggression: return "aggression";
        case EventType::component_failed: return "component_failed";
        case EventType::injury_sustained: return "injury_sustained";
        case EventType::actor_incapacitated: return "actor_incapacitated";
        case EventType::actor_died: return "actor_died";
        case EventType::crew_withdrawn: return "crew_withdrawn";
        case EventType::dodged: return "dodged";
        case EventType::horse_initiative: return "horse_initiative";
        case EventType::crew_riderless: return "crew_riderless";
        case EventType::crew_left_track: return "crew_left_track";
        case EventType::race_stopped: return "race_stopped";
        case EventType::obstacle_cleared: return "obstacle_cleared";
    }
    return "unknown";
}
std::string_view toString(CommandKind value) noexcept {
    return value == CommandKind::action ? "action" : "signal";
}
std::string_view toString(CommandRejection value) noexcept {
    switch (value) {
        case CommandRejection::none: return "none";
        case CommandRejection::sessionOver: return "session_over";
        case CommandRejection::unknownCrew: return "unknown_crew";
        case CommandRejection::crewNotRacing: return "crew_not_racing";
        case CommandRejection::notWaiting: return "not_waiting";
        case CommandRejection::noDecisionPending: return "no_decision_pending";
        case CommandRejection::alreadyAnswered: return "already_answered";
        case CommandRejection::unknownAction: return "unknown_action";
        case CommandRejection::horseAction: return "horse_action";
        case CommandRejection::actionUnavailable: return "action_unavailable";
        case CommandRejection::unknownSignal: return "unknown_signal";
    }
    return "unknown";
}
std::string_view toString(DnfReason value) noexcept {
    switch (value) {
        case DnfReason::none: return "none";
        case DnfReason::wreck: return "wreck";
        case DnfReason::componentFailure: return "component_failure";
        case DnfReason::injury: return "injury";
        case DnfReason::death: return "death";
        case DnfReason::withdrawn: return "withdrawn";
        case DnfReason::raceStopped: return "race_stopped";
    }
    return "unknown";
}

std::string_view toString(FaultReason value) noexcept {
    switch (value) {
        case FaultReason::none: return "none";
        case FaultReason::tickGuard: return "tick_guard";
    }
    return "unknown";
}

RaceSession::RaceSession(RaceInput input, Ruleset rules, SessionPorts ports)
    : input_(std::move(input)), rules_(std::move(rules)), policy_(std::move(ports.policy)),
      checks_(ports.checks ? std::move(ports.checks) : std::make_shared<const StubRaceChecks>()),
      formulas_(ports.formulas ? std::move(ports.formulas) : std::make_shared<const BaselineFormulas>()),
      track_(input_),
      catalog_(ports.catalog ? std::move(ports.catalog)
                             : std::shared_ptr<const ActionCatalog>(std::shared_ptr<const ActionCatalog>{}, &starterCatalog())),
      options_(ports.options),
      injuryCatalog_(ports.injuries ? std::move(ports.injuries)
                                    : std::shared_ptr<const InjuryCatalog>(std::shared_ptr<const InjuryCatalog>{}, &starterInjuries())) {
    // Fixed obstacles of the track (ADR-0018), in track order; they point into input_.
    for (std::size_t s = 0; s < input_.track.sections.size(); ++s)
        for (const auto& o : input_.track.sections[s].obstacles) obstacles_.push_back({&o, s});
}

CreateResult RaceSession::create(RaceInput input, Ruleset rules,
                                 std::shared_ptr<const ICrewPolicy> policy,
                                 std::shared_ptr<const IRaceChecks> checks) {
    SessionPorts ports;
    ports.policy = std::move(policy);
    ports.checks = std::move(checks);
    return create(std::move(input), std::move(rules), std::move(ports));
}

CreateResult RaceSession::create(RaceInput input, Ruleset rules, SessionPorts ports) {
    auto& policy = ports.policy;
    CreateResult result;
    auto inputIssues = validateInput(input).issues;
    auto ruleIssues = validateRuleset(rules).issues;
    result.issues = std::move(inputIssues);
    result.issues.insert(result.issues.end(), ruleIssues.begin(), ruleIssues.end());
    if (!policy)
        result.issues.push_back({IssueCode::invalidPolicy, "policy", "a crew policy is required"});
    // The engine runs exactly the ruleset the input names (no silent substitution).
    if (rules.rulesetId != input.rulesetId || rules.rulesetVersion != input.rulesetVersion)
        result.issues.push_back({IssueCode::rulesetMismatch, "rulesetId",
                                 "input names " + input.rulesetId + " v" + std::to_string(input.rulesetVersion) +
                                 " but the ruleset is " + rules.rulesetId + " v" + std::to_string(rules.rulesetVersion)});
    if (ports.catalog) {
        auto catalogIssues = validateCatalog(*ports.catalog);
        result.issues.insert(result.issues.end(), catalogIssues.begin(), catalogIssues.end());
    }
    if (ports.injuries) {
        auto injuryIssues = validateInjuryCatalog(*ports.injuries);
        result.issues.insert(result.issues.end(), injuryIssues.begin(), injuryIssues.end());
    }
    if (!(std::isfinite(ports.options.horseTemperature)))
        result.issues.push_back({IssueCode::invalidPolicy, "options.horseTemperature", "must be finite"});
    if (!result.issues.empty()) return result;

    std::unique_ptr<RaceSession> session(new RaceSession(std::move(input), std::move(rules), std::move(ports)));
    // Actors and equipment (P3): every character as a formula profile; component
    // types from schema 3, or baseline equipment before it.
    for (const auto& character : session->input_.characters) {
        Actor actor;
        actor.characterId = character.characterId;
        actor.profile.role = character.role;
        actor.profile.attributes = character.attributes;
        actor.profile.skills = character.skills;
        actor.profile.traits = character.traits;
        actor.profile.stamina = character.currentStamina;
        actor.profile.maxStamina = character.maxStamina;
        actor.states = session->formulas_->raceStateStart({&actor.profile});
        for (double* v : {&actor.states.fear, &actor.states.willToWin, &actor.states.excitement, &actor.states.pain})
            *v = std::isfinite(*v) ? std::clamp(*v, 0.0, 100.0) : 0.0;
        session->actors_.push_back(std::move(actor));
    }
    std::sort(session->actors_.begin(), session->actors_.end(),
              [](const Actor& a, const Actor& b) { return a.characterId < b.characterId; });
    auto actorIndex = [&](const StableId& id) {
        const auto it = std::lower_bound(session->actors_.begin(), session->actors_.end(), id,
                                         [](const Actor& a, const StableId& key) { return a.characterId < key; });
        return static_cast<std::size_t>(it - session->actors_.begin());
    };
    auto component = [&](const StableId& typeId, ComponentKind kind) {
        ComponentProfile profile;
        profile.kind = kind;
        for (const auto& type : session->input_.componentTypes)
            if (type.typeId == typeId) profile.parameters = type.parameters;
        return profile;
    };
    const double length = crewLength(session->rules_, session->input_.category);
    const auto& track = session->track_;
    std::vector<std::size_t> order(session->input_.crews.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return session->input_.crews[a].crewId < session->input_.crews[b].crewId;
    });
    for (const auto index : order) {
        const auto& entry = session->input_.crews[index];
        Crew crew;
        crew.crewId = entry.crewId;
        crew.category = session->input_.category;
        crew.driver = actorIndex(entry.driverId);
        for (const auto& horse : entry.horseIds) crew.horses.push_back(actorIndex(horse));
        crew.frame = component(entry.frameTypeId, ComponentKind::frame);
        crew.runningGear = component(entry.runningGearTypeId, ComponentKind::running_gear);
        crew.harness = component(entry.harnessTypeId, ComponentKind::harness);
        crew.lane = entry.startLane;
        crew.length = length;
        crew.player = entry.controlMode == ControlMode::player_driver;
        crew.plan = entry.plan;
        const double behind = entry.startRow * (length + session->rules_.startRowGapMeters);
        const std::string field = "crews[" + std::to_string(index) + "]";
        if (behind > 0.0) {
            const double lap = track.lapLength(crew.lane);
            const double position = lap - behind;
            // The deepest row needs room behind the front row's rear, wrapping the lap.
            if (position < length + session->rules_.followGapMeters) {
                result.issues.push_back({IssueCode::invalidStartRow, field + ".startRow",
                                         "start row does not fit on the lap"});
                continue;
            }
            std::size_t s = track.sectionCount() - 1;
            while (s > 0 && track.laneSectionStart(s, crew.lane) > position) --s;
            crew.section = s;
            crew.fraction = (position - track.laneSectionStart(s, crew.lane)) / track.laneLength(s, crew.lane);
            crew.lap = -1;
            if (!track.laneOpen(s, crew.lane))
                result.issues.push_back({IssueCode::invalidStartRow, field + ".startRow",
                                         "start slot is on a lane closed in that section"});
        }
        session->crews_.push_back(std::move(crew));
    }
    if (!result.issues.empty()) return result;
    for (const auto& r : session->input_.relationships)
        session->relations_[{r.fromId, r.toId}] = {static_cast<double>(r.affection), static_cast<double>(r.trust),
                                                    static_cast<double>(r.respect)};
    session->refreshCapabilities();  // The view shows capability before the first tick.
    result.session = std::move(session);
    return result;
}

bool RaceSession::occupies(const Crew& crew, std::uint32_t lane) const noexcept {
    return crew.lane == lane || (crew.toLane && *crew.toLane == lane) || (crew.driftLane && *crew.driftLane == lane);
}

namespace {
// Present on the track for others: racing, or lying there as debris.
template<class C>
bool onTrack(const C& crew) { return crew.status == CrewStatus::racing || crew.wreck; }
} // namespace

double RaceSession::changeProgress(const Crew& crew) const noexcept {
    if (!crew.toLane) return 0.0;
    return std::clamp(static_cast<double>(crew.changeElapsedUs) / rules_.laneChangeDurationUs, 0.0, 1.0);
}

// Path length of a section for this crew: its lane, or while changing lanes
// a blend of both lanes by the progress of the change.
double RaceSession::effectiveLength(const Crew& crew, std::size_t section) const {
    const double from = track_.laneLength(section, crew.lane);
    if (!crew.toLane) return from;
    const double p = changeProgress(crew);
    return (1.0 - p) * from + p * track_.laneLength(section, *crew.toLane);
}

double RaceSession::positionOn(const Crew& crew, std::uint32_t lane) const {
    return track_.laneSectionStart(crew.section, lane) + crew.fraction * track_.laneLength(crew.section, lane);
}

double RaceSession::lanePosition(const Crew& crew) const { return positionOn(crew, crew.lane); }

// Room on the target lane for the whole change, judged from the snapshot:
// the gap to the crew ahead and behind must hold for the change duration.
bool RaceSession::hasRoom(const Crew& crew, std::uint32_t target) const {
    const double lap = track_.lapLength(target);
    const double seconds = rules_.laneChangeDurationUs / 1e6;
    const double self = positionOn(crew, target);
    for (const auto& other : crews_) {
        if (&other == &crew || !onTrack(other) || !occupies(other, target)) continue;
        const double them = positionOn(other, target);
        const double ahead = positiveModulo(them - self, lap);   // Their front ahead of ours.
        const double behind = positiveModulo(self - them, lap);  // Our front ahead of theirs.
        if (ahead <= behind) {
            const double closing = std::max(0.0, crew.speed - other.speed) * seconds;
            if (ahead < other.length + rules_.followGapMeters + closing) return false;
        } else {
            const double closing = std::max(0.0, other.speed - crew.speed) * seconds;
            if (behind < crew.length + rules_.followGapMeters + closing) return false;
        }
    }
    return true;
}

bool RaceSession::sawDebris(const Crew& crew, const Crew& wreck) const {
    const auto it = debrisSeen_.find({crew.crewId, wreck.crewId});
    return it != debrisSeen_.end() && it->second;
}

// Debris the crew has seen ahead on a lane within the lookahead: distance from
// the crew's front to the debris' rear.
std::optional<double> RaceSession::obstacleAheadOn(const Crew& crew, std::uint32_t lane) const {
    std::optional<double> nearest;
    const double lap = track_.lapLength(lane);
    const double self = positionOn(crew, lane);
    for (const auto& other : crews_) {
        if (!other.wreck || !occupies(other, lane) || !sawDebris(crew, other)) continue;
        const double ahead = positiveModulo(positionOn(other, lane) - self, lap);
        if (ahead > lap / 2.0) continue;
        const double gap = std::max(0.0, ahead - other.length);
        if (gap >= distanceToFinish(crew)) continue;  // Beyond the finish line on the last lap.
        if (gap <= rules_.obstacleLookaheadMeters && (!nearest || gap < *nearest)) nearest = gap;
    }
    return nearest;
}

std::optional<double> RaceSession::obstacleAhead(const Crew& crew) const { return obstacleAheadOn(crew, crew.lane); }

// Check point ObstacleNotice (ADR-0010): each racing crew is asked once about
// each wreck that comes within the lookahead on any lane. crewId order.
void RaceSession::noticeDebris(std::int64_t t0Us) {
    for (const auto& crew : crews_) {
        if (crew.status != CrewStatus::racing) continue;
        for (const auto& wreck : crews_) {
            if (!wreck.wreck || debrisSeen_.count({crew.crewId, wreck.crewId}) != 0) continue;
            // The crew's own lane first, then the others inward to outward.
            for (std::uint32_t k = 0; k <= track_.laneCount(); ++k) {
                const std::uint32_t lane = k == 0 ? crew.lane : k - 1;
                if ((k > 0 && lane == crew.lane) || !occupies(wreck, lane)) continue;
                const double lap = track_.lapLength(lane);
                const double ahead = positiveModulo(positionOn(wreck, lane) - positionOn(crew, lane), lap);
                if (ahead > lap / 2.0) continue;
                const double gap = std::max(0.0, ahead - wreck.length);
                if (gap > rules_.obstacleLookaheadMeters || gap >= distanceToFinish(crew)) continue;
                ObstacleNoticeCheck check;
                check.frame = frame(t0Us, 0);
                check.crew = checkCrew(crew);
                check.wreck = checkCrew(wreck);
                check.lane = lane;
                check.distanceMeters = gap;
                debrisSeen_[{crew.crewId, wreck.crewId}] = checks_->obstacleNotice(check).noticed;
                break;
            }
        }
    }
}

// ---- Fixed obstacles of the track (ADR-0018) ----------------------------------

std::int32_t RaceSession::occurrenceLap(const Crew& crew, std::size_t section, double atFraction) const {
    const bool ahead = section > crew.section || (section == crew.section && atFraction >= crew.fraction);
    return ahead ? crew.lap : crew.lap + 1;
}

bool RaceSession::sawObstacle(const Crew& crew, const StableId& obstacleId, std::int32_t lap) const {
    const auto it = obstacleSeen_.find({crew.crewId, obstacleId, lap});
    return it != obstacleSeen_.end() && it->second;
}

std::optional<double> RaceSession::trackObstacleAheadOn(const Crew& crew, std::uint32_t lane) const {
    std::optional<double> nearest;
    const double lap = track_.lapLength(lane);
    const double self = positionOn(crew, lane);
    for (const auto& f : obstacles_) {
        const auto& o = *f.obstacle;
        if (std::find(o.lanes.begin(), o.lanes.end(), lane) == o.lanes.end()) continue;
        const std::int32_t when = occurrenceLap(crew, f.section, o.atFraction);
        if (when >= static_cast<std::int32_t>(input_.track.laps) || !sawObstacle(crew, o.obstacleId, when)) continue;
        const double at = track_.laneSectionStart(f.section, lane) + o.atFraction * track_.laneLength(f.section, lane);
        const double gap = positiveModulo(at - self, lap);
        if (gap > lap / 2.0 || gap > rules_.obstacleLookaheadMeters) continue;
        if (!nearest || gap < *nearest) nearest = gap;
    }
    return nearest;
}

std::optional<double> RaceSession::hazardAhead(const Crew& crew) const {
    auto debris = obstacleAhead(crew);
    const auto fixed = trackObstacleAheadOn(crew, crew.lane);
    if (fixed && (!debris || *fixed < *debris)) debris = fixed;
    return debris;
}

// Check point TrackObstacleNotice (ADR-0018): each racing crew is asked once per
// obstacle and lap when it comes within the lookahead on any lane it lies on
// (the crew's own lane first, then inward to outward). crewId order.
void RaceSession::noticeObstacles(std::int64_t t0Us) {
    if (obstacles_.empty()) return;
    for (const auto& crew : crews_) {
        if (crew.status != CrewStatus::racing) continue;
        for (const auto& f : obstacles_) {
            const auto& o = *f.obstacle;
            const std::int32_t when = occurrenceLap(crew, f.section, o.atFraction);
            if (when >= static_cast<std::int32_t>(input_.track.laps) ||
                obstacleSeen_.count({crew.crewId, o.obstacleId, when}) != 0) continue;
            for (std::uint32_t k = 0; k <= track_.laneCount(); ++k) {
                const std::uint32_t lane = k == 0 ? crew.lane : k - 1;
                if ((k > 0 && lane == crew.lane) || std::find(o.lanes.begin(), o.lanes.end(), lane) == o.lanes.end()) continue;
                const double lap = track_.lapLength(lane);
                const double at = track_.laneSectionStart(f.section, lane) + o.atFraction * track_.laneLength(f.section, lane);
                const double gap = positiveModulo(at - positionOn(crew, lane), lap);
                if (gap > lap / 2.0 || gap > rules_.obstacleLookaheadMeters) continue;
                TrackObstacleNoticeCheck check;
                check.frame = frame(t0Us, 0);
                check.crew = checkCrew(crew);
                check.obstacleId = o.obstacleId;
                check.lane = lane;
                check.distanceMeters = gap;
                obstacleSeen_[{crew.crewId, o.obstacleId, when}] = checks_->trackObstacleNotice(check).noticed;
                break;
            }
        }
    }
}

bool RaceSession::reactsToNarrowing(const Crew& crew, std::int64_t sectionKey) const {
    const auto it = narrowingReact_.find({crew.crewId, sectionKey});
    return it == narrowingReact_.end() || it->second;
}

// Check point NarrowingApproach (ADR-0010): asked when the first section ahead
// that closes the crew's lane comes within braking range. crewId order.
void RaceSession::noticeNarrowings(std::int64_t t0Us) {
    const double dt = input_.tickDurationUs / 1e6;
    const std::size_t count = track_.sectionCount();
    for (const auto& crew : crews_) {
        if (crew.status != CrewStatus::racing) continue;
        const bool lastLap = crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps);
        double distance = (1.0 - crew.fraction) * effectiveLength(crew, crew.section);
        std::int32_t lap = crew.lap;
        for (std::size_t k = 1; k <= count; ++k) {
            const std::size_t next = (crew.section + k) % count;
            if (next == 0) {
                if (lastLap) break;
                ++lap;
            }
            const bool closes = !track_.laneOpen(next, crew.lane) || (crew.toLane && !track_.laneOpen(next, *crew.toLane));
            if (closes) {
                const double range = crew.speed * crew.speed / (2.0 * rules_.brakingMps2) +
                                     2.0 * crew.speed * dt + rules_.followGapMeters;
                const std::int64_t key = static_cast<std::int64_t>(lap) * static_cast<std::int64_t>(count) +
                                         static_cast<std::int64_t>(next);
                if (distance <= range && narrowingReact_.count({crew.crewId, key}) == 0) {
                    NarrowingApproachCheck check;
                    check.frame = frame(t0Us, 0);
                    check.crew = checkCrew(crew);
                    check.narrowingSectionIndex = next;
                    check.distanceMeters = distance;
                    narrowingReact_[{crew.crewId, key}] = checks_->narrowingApproach(check).reactsInTime;
                }
                break;
            }
            distance += effectiveLength(crew, next);
        }
    }
}

// The crew's lane (or the lane it is moving into) is closed in the next section.
bool RaceSession::closedAhead(const Crew& crew) const {
    const std::size_t next = (crew.section + 1) % track_.sectionCount();
    if (next == 0 && crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps)) return false;
    if (!track_.laneOpen(next, crew.lane)) return true;
    return crew.toLane && !track_.laneOpen(next, *crew.toLane);
}

void RaceSession::abortChange(Crew& crew, const char* reason, bool setback, std::int64_t atUs) {
    if (!crew.toLane) return;
    RaceEvent failed;
    failed.type = EventType::lane_change_failed;
    failed.timeUs = atUs;
    failed.crewId = crew.crewId;
    failed.lap = crew.lap;
    failed.lane = crew.toLane;
    failed.reason = reason;
    emit(failed);
    crew.toLane.reset();
    crew.changeElapsedUs = 0;
    if (setback) crew.speed = safeSpeed(formulas_->laneChangeSetbackSpeed({reason, crew.speed}), crew.speed);
    const auto retryTicks = std::max<std::uint64_t>(1, (rules_.decisionRetryUs + input_.tickDurationUs - 1) /
                                                         input_.tickDurationUs);
    crew.retryAtTick = tick_ + retryTicks;
}

bool RaceSession::stillTouching(const TouchMap& map, std::size_t a, std::size_t b, std::uint32_t lane) const {
    const auto& x = crews_[a];
    const auto& y = crews_[b];
    const bool xFirst = x.crewId < y.crewId;
    const auto it = map.find(xFirst ? TouchKey{x.crewId, y.crewId, lane} : TouchKey{y.crewId, x.crewId, lane});
    if (it == map.end()) return false;
    const auto now = xFirst ? std::pair{x.manoeuvres, y.manoeuvres} : std::pair{y.manoeuvres, x.manoeuvres};
    return it->second == now;
}

void RaceSession::markTouching(TouchMap& map, std::size_t a, std::size_t b, std::uint32_t lane) const {
    const auto& x = crews_[a];
    const auto& y = crews_[b];
    if (x.crewId < y.crewId) map[{x.crewId, y.crewId, lane}] = {x.manoeuvres, y.manoeuvres};
    else map[{y.crewId, x.crewId, lane}] = {y.manoeuvres, x.manoeuvres};
}

// Distance along the crew's path to the finish line on its last lap; infinite otherwise.
double RaceSession::distanceToFinish(const Crew& crew) const {
    if (crew.lap + 1 < static_cast<std::int32_t>(input_.track.laps)) return std::numeric_limits<double>::infinity();
    double toLine = (1.0 - crew.fraction) * effectiveLength(crew, crew.section);
    for (std::size_t s = crew.section + 1; s < track_.sectionCount(); ++s) toLine += effectiveLength(crew, s);
    return std::max(0.0, toLine);
}

CheckFrame RaceSession::frame(std::int64_t atUs, std::uint64_t incident) const {
    return {input_.seed, tick_, atUs, incident};
}

CheckCrew RaceSession::checkCrew(const Crew& crew) const {
    CheckCrew view;
    view.crewId = crew.crewId;
    view.category = crew.category;
    view.lane = crew.lane;
    view.targetLane = crew.toLane;
    view.speedMps = crew.speed;
    view.sectionIndex = crew.section;
    view.sectionKind = input_.track.sections[crew.section].kind;
    view.driverExhausted = crew.driverExhausted;
    view.riderless = crew.riderless;
    return view;
}

void RaceSession::contact(std::size_t hitter, std::size_t hit, ContactKind kind, double severity, std::int64_t atUs,
                          std::uint64_t incident) {
    auto& a = crews_[hitter];
    auto& b = crews_[hit];
    if (incident == 0) incident = ++incidents_;
    RaceEvent event;
    event.type = EventType::contact;
    event.timeUs = atUs;
    event.crewId = a.crewId;
    event.otherCrewId = b.crewId;
    event.lap = a.lap;
    event.reason = contactName(kind);
    event.incidentId = incident;
    event.severityMps = severity;
    emit(event);
    a.tickSeverity = std::max(a.tickSeverity, severity);
    b.tickSeverity = std::max(b.tickSeverity, severity);
    // Injuries and component failures are resolved at the end of the tick.
    if (!a.wreck) harm_.push_back({hitter, false, InjuryCause::contact, severity, a.speed, 3.0, incident});
    if (!b.wreck) harm_.push_back({hit, false, InjuryCause::contact, severity, b.speed, 3.0, incident});
    if (!a.wreck) wearComponents(a, kind, true, severity);
    if (!b.wreck) wearComponents(b, kind, false, severity);
    if (a.status == CrewStatus::racing)
        a.speed = safeSpeed(formulas_->contactSpeed({kind, true, a.speed, severity}), a.speed);
    if (b.status == CrewStatus::racing)
        b.speed = safeSpeed(formulas_->contactSpeed({kind, false, b.speed, severity}), b.speed);
    maybeLoseControl(hitter, hit, kind, true, severity, incident, atUs);
    maybeLoseControl(hit, hitter, kind, false, severity, incident, atUs);
}

// A crew hits a fixed obstacle of the track (ADR-0018): the same consequences
// as a contact (speed, injuries, wear, perhaps a loss of control) with no
// other crew.
void RaceSession::obstacleContact(std::size_t index, const StableId& obstacleId, std::size_t section, double severity,
                                  std::int64_t atUs) {
    auto& a = crews_[index];
    const std::uint64_t incident = ++incidents_;
    RaceEvent event;
    event.type = EventType::contact;
    event.timeUs = atUs;
    event.crewId = a.crewId;
    event.lap = a.lap;
    event.reason = contactName(ContactKind::obstacle);
    event.incidentId = incident;
    event.severityMps = severity;
    event.obstacleId = obstacleId;
    emit(event);
    a.tickSeverity = std::max(a.tickSeverity, severity);
    harm_.push_back({index, false, InjuryCause::contact, severity, a.speed, 3.0, incident});
    wearComponents(a, ContactKind::obstacle, true, severity);
    // A crew that crossed the finish line later in the same tick keeps its
    // speed and control; the contact, injuries and wear still count.
    if (a.status != CrewStatus::racing) return;
    a.speed = safeSpeed(formulas_->contactSpeed({ContactKind::obstacle, true, a.speed, severity}), a.speed);
    if (a.controlLostUntilUs >= 0) return;
    ControlLossCheck check;
    check.frame = frame(atUs, incident);
    check.crew = checkCrew(a);
    check.obstacleId = obstacleId;
    check.kind = ContactKind::obstacle;
    check.crewRanIn = true;
    check.severityMps = severity;
    check.innerLaneOpen = a.lane > 0 && track_.laneOpen(section, a.lane - 1);
    check.outerLaneOpen = track_.laneOpen(section, a.lane + 1);
    const auto answer = checks_->controlLoss(check);
    if (answer.loss) applyControlLoss(index, *answer.loss, check.innerLaneOpen, check.outerLaneOpen, severity, incident, atUs, nullptr);
}

// Check point ControlLoss (ADR-0010): the answer says whether, for how long and
// to which side; the session only applies it.
void RaceSession::maybeLoseControl(std::size_t index, std::size_t other, ContactKind kind, bool ranIn,
                                   double severity, std::uint64_t incident, std::int64_t atUs) {
    auto& crew = crews_[index];
    if (crew.status != CrewStatus::racing || crew.controlLostUntilUs >= 0) return;
    ControlLossCheck check;
    check.frame = frame(atUs, incident);
    check.crew = checkCrew(crew);
    check.other = checkCrew(crews_[other]);
    check.kind = kind;
    check.crewRanIn = ranIn;
    check.severityMps = severity;
    check.innerLaneOpen = crew.lane > 0 && track_.laneOpen(crew.section, crew.lane - 1);
    check.outerLaneOpen = track_.laneOpen(crew.section, crew.lane + 1);
    const auto answer = checks_->controlLoss(check);
    if (!answer.loss) return;
    applyControlLoss(index, *answer.loss, check.innerLaneOpen, check.outerLaneOpen, severity, incident, atUs, nullptr);
}

void RaceSession::applyControlLoss(std::size_t index, const ControlLoss& loss, bool innerOpen, bool outerOpen,
                                   double severity, std::uint64_t incident, std::int64_t atUs, const char* reason) {
    auto& crew = crews_[index];
    // No longer than the race can still run (guards the time arithmetic).
    const std::int64_t guardUs = static_cast<std::int64_t>(input_.maxTicks) * input_.tickDurationUs;
    const std::int64_t duration = std::clamp<std::int64_t>(loss.durationUs, 1, std::max<std::int64_t>(1, guardUs));
    if (crew.toLane) abortChange(crew, reason ? reason : "contact", false, atUs);
    if (loss.drift == DriftSide::inner && innerOpen) crew.driftLane = crew.lane - 1;
    if (loss.drift == DriftSide::outer && outerOpen) crew.driftLane = crew.lane + 1;
    if (crew.driftLane) ++crew.manoeuvres;
    crew.controlSpeedAtLoss = crew.speed;
    crew.controlLostUntilUs = atUs + duration;
    crew.waitingForLane = false;
    crew.fallingBehind.reset();
    crew.regainContacted.reset();
    crew.controlLostAtUs = atUs;
    crew.controlIncident = incident;
    crew.controlSeverity = severity;
    RaceEvent event;
    event.type = EventType::control_lost;
    event.timeUs = atUs;
    event.crewId = crew.crewId;
    event.lap = crew.lap;
    event.lane = crew.driftLane;
    event.incidentId = incident;
    if (reason) event.reason = reason;
    emit(event);
}

void RaceSession::wreckCrew(std::size_t index, const char* reason, std::uint64_t incident, std::int64_t atUs,
                            CrewStatus status, DnfReason dnf, bool harm, double severity) {
    auto& crew = crews_[index];
    if (harm) harm_.push_back({index, false, InjuryCause::wreck, severity, crew.speed, 3.0, incident});
    crew.status = status;
    // A riderless crew was already out by its driver's injury or death; a
    // death always wins.
    crew.dnfReason = !crew.riderless || dnf == DnfReason::death ? dnf : crew.riderlessDnf;
    crew.riderless = false;
    crew.pendingAggression.reset();
    crew.wreck = true;
    crew.speed = 0.0;
    crew.toLane.reset();
    crew.changeElapsedUs = 0;
    crew.controlLostUntilUs = -1;
    crew.waitingForLane = false;
    crew.fallingBehind.reset();
    crew.regainContacted.reset();
    crew.length = std::max(crew.length, rules_.wreckLengthMeters);
    RaceEvent event;
    event.type = EventType::crew_wrecked;
    event.timeUs = atUs;
    event.crewId = crew.crewId;
    event.lap = crew.lap;
    event.lane = crew.driftLane;
    event.reason = reason;
    event.incidentId = incident;
    emit(event);
    // Racing crews inside the new debris footprint run into it.
    for (std::size_t j = 0; j < crews_.size(); ++j) {
        auto& other = crews_[j];
        if (j == index || other.status != CrewStatus::racing) continue;
        for (std::uint32_t lane = 0; lane < track_.laneCount(); ++lane) {
            if (!occupies(crew, lane) || !occupies(other, lane)) continue;
            const double lap = track_.lapLength(lane);
            const double ahead = positiveModulo(positionOn(crew, lane) - positionOn(other, lane), lap);
            if (ahead >= crew.length || stillTouching(touching_, j, index, lane)) continue;
            markTouching(sideTouching_, j, index, lane);
            ContactSeverityInput hard;
            hard.kind = ContactKind::obstacle;
            hard.hitterSpeedMps = other.speed;
            hard.hitIsDebris = true;
            contact(j, index, ContactKind::obstacle, std::max(0.0, formulas_->contactSeverity(hard)), atUs);
            break;
        }
    }
}

// Two crews changing into the same lane with overlapping slots (owner's
// mechanic, 2026-12-21). Every step is a check point (ADR-0010): each actor of
// each crew notices or not and chooses; the crew's action combines driver and
// horses; if both keep going, a contest gives the lane to one of them and the
// loser pulls back, cleanly or with a contact.
void RaceSession::resolveMerge(std::size_t ia, std::size_t ib, std::int64_t t0Us) {
    auto& a = crews_[ia];
    auto& b = crews_[ib];
    const std::uint32_t lane = *a.toLane;
    const double lap = track_.lapLength(lane);
    const double d = positiveModulo(positionOn(a, lane) - positionOn(b, lane), lap);
    const double leadA = d <= lap / 2.0 ? d : d - lap;  // > 0: a is ahead.
    const std::uint64_t incident = ++incidents_;
    const CheckFrame at = frame(t0Us, incident);
    const CheckCrew viewA = checkCrew(a);
    const CheckCrew viewB = checkCrew(b);
    auto crewAction = [&](const CheckCrew& self, const CheckCrew& rival, double lead) {
        MergeAction choices[2]{};
        const CrewActor actors[2]{CrewActor::driver, CrewActor::horses};
        for (int k = 0; k < 2; ++k) {
            const bool noticed = checks_->mergeNotice({at, actors[k], self, rival, lead}).noticed;
            choices[k] = checks_->mergeChoice({at, actors[k], self, rival, noticed, lead}).action;
        }
        const auto action = checks_->mergeCrewAction({at, self, rival, choices[0], choices[1]}).action;
        // An answer outside the enum counts as yielding (no overlap left behind).
        return action == MergeAction::keepGoing || action == MergeAction::brake ? action : MergeAction::yield;
    };
    const auto ca = crewAction(viewA, viewB, leadA);
    const auto cb = crewAction(viewB, viewA, -leadA);
    auto apply = [&](Crew& crew, MergeAction action) {
        if (action == MergeAction::yield) abortChange(crew, "yielded", false, t0Us);
        else if (action == MergeAction::brake) abortChange(crew, "braked", true, t0Us);
    };
    apply(a, ca);
    apply(b, cb);
    if (ca != MergeAction::keepGoing || cb != MergeAction::keepGoing) return;
    // crews_ is sorted by crewId and ia < ib, so a is "first".
    const bool aWins = checks_->mergeContest({at, viewA, viewB, leadA}).winner == MergeWinner::first;
    const std::size_t loser = aWins ? ib : ia;
    const std::size_t winner = aWins ? ia : ib;
    if (checks_->mergePullback({at, checkCrew(crews_[loser]), checkCrew(crews_[winner])}).contact) {
        ContactSeverityInput hard;
        hard.kind = ContactKind::merge;
        hard.hitterSpeedMps = crews_[loser].speed;
        hard.hitSpeedMps = crews_[winner].speed;
        hard.fromSide = true;
        const double severity = std::max(0.0, formulas_->contactSeverity(hard));
        abortChange(crews_[loser], "contact", false, t0Us);
        contact(loser, winner, ContactKind::merge, severity, t0Us, incident);
    } else {
        abortChange(crews_[loser], "lost_merge", true, t0Us);
    }
}

// Overlaps created by lane changes and slides, found in the committed state at
// the start of the tick. Pairs go lane by lane, then by crew IDs.
void RaceSession::resolveSideContacts(std::int64_t t0Us) {
    std::set<std::pair<StableId, StableId>> contactedNow;  // Pairs met (and resolved) this tick.
    for (std::uint32_t lane = 0; lane < track_.laneCount(); ++lane) {
        const double lap = track_.lapLength(lane);
        for (std::size_t i = 0; i < crews_.size(); ++i) {
            for (std::size_t j = i + 1; j < crews_.size(); ++j) {
                auto& a = crews_[i];
                auto& b = crews_[j];
                if (!onTrack(a) || !onTrack(b) || !occupies(a, lane) || !occupies(b, lane)) continue;
                if (a.wreck && b.wreck) continue;
                const double d = positiveModulo(positionOn(a, lane) - positionOn(b, lane), lap);
                const bool aAhead = d <= lap / 2.0;
                const double gap = aAhead ? d : lap - d;
                const double rearLength = aAhead ? a.length : b.length;  // The one in front.
                if (gap >= rearLength) continue;  // No overlap along the lane.
                const bool aChanges = a.toLane && *a.toLane == lane;
                const bool bChanges = b.toLane && *b.toLane == lane;
                const bool aSlides = a.driftLane && *a.driftLane == lane;
                const bool bSlides = b.driftLane && *b.driftLane == lane;
                if (!aChanges && !bChanges && !aSlides && !bSlides) continue;  // Same-lane order: following rules.
                // Once per pair per tick, and not again while still scraping from
                // an earlier contact with no new manoeuvre since.
                if (stillTouching(sideTouching_, i, j, lane)) continue;
                const bool scraping = stillTouching(touching_, i, j, lane);
                markTouching(sideTouching_, i, j, lane);
                if (scraping) continue;
                // One contact per pair per tick: met again in another lane, a crew
                // still changing into this one gives up without a second contact.
                if (contactedNow.count(std::minmax(a.crewId, b.crewId)) != 0) {
                    if (aChanges) abortChange(a, "contact", false, t0Us);
                    if (bChanges) abortChange(b, "contact", false, t0Us);
                    markTouching(sideTouching_, i, j, lane);
                    continue;
                }
                contactedNow.insert(std::minmax(a.crewId, b.crewId));
                if (aChanges && bChanges && !a.wreck && !b.wreck) {
                    resolveMerge(i, j, t0Us);
                    markTouching(sideTouching_, i, j, lane);
                    continue;
                }
                // The intruder runs into the other crew (a slide always hits).
                // Debris never intrudes: the racing crew runs into it.
                bool aIntrudes = aSlides || (aChanges && !bSlides);
                if (a.wreck) aIntrudes = false;
                if (b.wreck) aIntrudes = true;
                const std::size_t hitter = aIntrudes ? i : j;
                const std::size_t hit = aIntrudes ? j : i;
                auto& intruder = crews_[hitter];
                const bool debris = crews_[hit].wreck;
                const bool changing = intruder.toLane && *intruder.toLane == lane;
                const ContactKind kind = debris ? ContactKind::obstacle : ContactKind::side;
                ContactSeverityInput hard;
                hard.kind = kind;
                hard.hitterSpeedMps = intruder.speed;
                hard.hitSpeedMps = crews_[hit].speed;
                hard.hitIsDebris = debris;
                hard.fromSide = true;
                const double severity = std::max(0.0, formulas_->contactSeverity(hard));
                if (!changing) {
                    // A slide into a racing crew alongside: the SlideContact check
                    // point (it may get out of the way). Into debris, or debris
                    // around a crew: always a contact.
                    const bool sliding = intruder.driftLane && *intruder.driftLane == lane;
                    bool touches = true;
                    if (sliding && !debris) {
                        SlideContactCheck check;
                        check.frame = frame(t0Us, intruder.controlIncident);
                        check.sliding = checkCrew(intruder);
                        check.other = checkCrew(crews_[hit]);
                        check.lane = lane;
                        touches = checks_->slideContact(check).contact;
                    }
                    // A slide's contact belongs to the loss of control that caused it.
                    if (touches) {
                        // ADR-0029: the slide's contact counts as its one contact
                        // with that crew when it later regains into its lane.
                        if (sliding) intruder.regainContacted = hit;
                        contact(hitter, hit, kind, severity, t0Us, sliding ? intruder.controlIncident : 0);
                    }
                    else if (sliding && crews_[hit].status == CrewStatus::racing && crews_[hit].controlLostUntilUs < 0) {
                        // The crew alongside got out of the way: it pays with speed
                        // (DodgeSpeed formula) and the driver's effort (none when riderless).
                        auto& dodger = crews_[hit];
                        DodgeSpeedInput dodge{dodger.speed, severity, dodger.capability.handling};
                        dodger.speed = safeSpeed(formulas_->dodgeSpeed(dodge), dodger.speed);
                        if (!dodger.riderless) ++dodger.tickManoeuvres;
                        RaceEvent event;
                        event.type = EventType::dodged;
                        event.timeUs = t0Us;
                        event.crewId = dodger.crewId;
                        event.otherCrewId = intruder.crewId;
                        event.lap = dodger.lap;
                        event.lane = dodger.lane;
                        event.incidentId = intruder.controlIncident;
                        emit(event);
                    }
                    markTouching(sideTouching_, i, j, lane);
                    continue;
                }
                // Debris cannot be avoided this way; a racing crew alongside is
                // the ForcedSideEntry check point.
                const std::uint64_t incident = ++incidents_;
                bool touches = debris;
                if (!debris) {
                    ForcedSideEntryCheck check;
                    check.frame = frame(t0Us, incident);
                    check.intruder = checkCrew(intruder);
                    check.other = checkCrew(crews_[hit]);
                    check.mode = intruder.changeMode;
                    touches = checks_->forcedSideEntry(check).outcome != ForcedSideEntryOutcome::backOff;
                }
                if (touches) {
                    abortChange(intruder, "contact", false, t0Us);
                    contact(hitter, hit, kind, severity, t0Us, incident);
                } else {
                    abortChange(intruder, "no_room", true, t0Us);
                }
                markTouching(sideTouching_, i, j, lane);
            }
        }
    }
}

void RaceSession::startLaneChanges(std::int64_t t0Us) {
    // All checks read the state at the start of the tick; starts are applied after.
    struct Start { std::size_t index; std::uint32_t target; LaneChangeMode mode; };
    std::vector<Start> starts;
    const auto retryTicks = std::max<std::uint64_t>(1, (rules_.decisionRetryUs + input_.tickDurationUs - 1) /
                                                         input_.tickDurationUs);
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        auto& crew = crews_[i];
        if (!crew.pendingChange) continue;
        const auto request = *crew.pendingChange;
        crew.pendingChange.reset();
        if (crew.status != CrewStatus::racing || crew.toLane || crew.controlLostUntilUs >= 0) continue;
        RaceEvent failed;
        failed.type = EventType::lane_change_failed;
        failed.timeUs = t0Us;
        failed.crewId = crew.crewId;
        failed.lap = crew.lap;
        const std::int64_t wanted = static_cast<std::int64_t>(crew.lane) + request.direction;
        auto fail = [&](const char* reason) {
            failed.reason = reason;
            emit(failed);
            crew.retryAtTick = tick_ + retryTicks;
        };
        if (request.direction == 0 || request.direction < -1 || request.direction > 1 || wanted < 0 ||
            wanted >= static_cast<std::int64_t>(track_.laneCount())) {
            fail("no_lane");
            continue;
        }
        const auto target = static_cast<std::uint32_t>(wanted);
        failed.lane = target;
        if (!track_.laneOpen(crew.section, target)) {
            fail("lane_closed");
            continue;
        }
        // The target lane closes in the next section before the change can be done,
        // while the crew's own lane stays open there.
        {
            const std::size_t next = (crew.section + 1) % track_.sectionCount();
            const bool finishing = next == 0 && crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps);
            const double toEnd = (1.0 - crew.fraction) * track_.laneLength(crew.section, crew.lane);
            const double needed = std::max(crew.speed, 1.0) * rules_.laneChangeDurationUs / 1e6;
            if (!finishing && !track_.laneOpen(next, target) && track_.laneOpen(next, crew.lane) && toEnd < needed) {
                fail("lane_closing");
                continue;
            }
        }
        if (request.mode == LaneChangeMode::careful && !hasRoom(crew, target)) {
            fail("no_room");
            continue;
        }
        LaneChangeAttemptCheck check;
        check.frame = frame(t0Us, 0);
        check.crew = checkCrew(crew);
        check.targetLane = target;
        check.mode = request.mode;
        check.onTurn = track_.turnRadius(crew.section, crew.lane) > 0.0;
        check.attempt = static_cast<std::uint32_t>(crew.changeAttempts++);
        ++crew.tickManoeuvres;  // The driver makes the attempt (driver Stamina).
        if (!checks_->laneChangeAttempt(check).succeeds) {
            crew.speed = safeSpeed(formulas_->laneChangeSetbackSpeed({"failed", crew.speed}), crew.speed);
            fail("failed");
            continue;
        }
        starts.push_back({i, target, request.mode});
    }
    for (const auto& start : starts) {
        auto& crew = crews_[start.index];
        crew.toLane = start.target;
        crew.changeMode = start.mode;
        crew.changeElapsedUs = 0;
        ++crew.manoeuvres;
        RaceEvent event;
        event.type = EventType::lane_change_started;
        event.timeUs = t0Us;
        event.crewId = crew.crewId;
        event.lap = crew.lap;
        event.lane = start.target;
        emit(event);
    }
}

// How far b's front is ahead of a's front on a lane (negative: behind, the
// nearer way round the lap), and how much of the two overlap along it.
std::pair<double, double> RaceSession::leadAndOverlap(const Crew& a, const Crew& b, std::uint32_t lane) const {
    const double lap = track_.lapLength(lane);
    double lead = positiveModulo(positionOn(b, lane) - positionOn(a, lane), lap);
    if (lead > lap / 2.0) lead -= lap;
    const double overlap = lead >= 0.0 ? std::max(0.0, b.length - lead) : std::max(0.0, a.length + lead);
    return {lead, overlap};
}

double RaceSession::targetSpeed(const Crew& crew, bool* heldBack) const {
    if (heldBack) *heldBack = false;
    const double dt = input_.tickDurationUs / 1e6;
    if (crew.controlLostUntilUs >= 0) {
        ControlLossSpeedInput loss;
        loss.speedAtLossMps = crew.controlSpeedAtLoss;
        loss.elapsedUs = tick_ * input_.tickDurationUs - crew.controlLostAtUs;
        loss.durationUs = crew.controlLostUntilUs - crew.controlLostAtUs;
        loss.speedMps = crew.speed;
        double target = formulas_->controlLossSpeed(loss);
        if (crew.fallingBehind) {
            // ADR-0029: braking to fall in behind the crew in the lane.
            const auto& other = crews_[*crew.fallingBehind];
            FallBehindSpeedInput behind;
            behind.speedMps = crew.speed;
            behind.otherSpeedMps = other.wreck ? 0.0 : other.speed;
            if (crew.driftLane) behind.overlapMeters = leadAndOverlap(crew, other, *crew.driftLane).second;
            const double slower = formulas_->fallBehindSpeed(behind);
            if (std::isfinite(slower)) target = std::min(target, slower);
        }
        return std::isfinite(target) ? std::clamp(target, 0.0, crew.speed) : 0.0;
    }
    if (crew.riderless) {
        RiderlessRunInput run;
        run.speedAtLossMps = crew.riderlessSpeedAtLoss;
        run.crewTopSpeedMps = crew.capability.topSpeedMps;
        for (const auto h : crew.horses) run.horseFear += actors_[h].states.fear;
        if (!crew.horses.empty()) run.horseFear /= static_cast<double>(crew.horses.size());
        run.elapsedSeconds = static_cast<double>(static_cast<std::int64_t>(tick_) * input_.tickDurationUs - crew.riderlessSinceUs) / 1e6;
        const double target = formulas_->riderlessRun(run).targetSpeedMps;
        return std::isfinite(target) ? std::clamp(target, 0.0, std::min(rules_.maxSpeedMps, crew.capability.topSpeedMps)) : 0.0;
    }
    // While changing lanes the stricter corner limit of the two lanes applies.
    auto limitOn = [&](std::size_t section) {
        auto corner = [&](std::uint32_t lane) {
            const double radius = track_.turnRadius(section, lane);
            CornerSpeedInput input;
            input.radiusMeters = radius > 0.0 ? radius : std::numeric_limits<double>::infinity();
            input.lateralAccelMps2 = rules_.cornerLateralAccelMps2;
            input.handling = crew.capability.handling;
            const double v = formulas_->cornerSpeed(input);
            return std::isnan(v) ? 0.0 : std::max(0.0, v);
        };
        double limit = corner(crew.lane);
        if (crew.toLane) limit = std::min(limit, corner(*crew.toLane));
        // Rough ground (ADR-0018): its own limit, braked for in advance like a corner.
        const auto& s = track_.section(section);
        if (s.kind == SectionKind::rough && s.roughness > 0.0) {
            RoughSpeedInput rough;
            rough.roughness = s.roughness;
            rough.baseSpeedMps = rules_.horseTopSpeedMps;
            rough.handling = crew.capability.handling;
            const double r = formulas_->roughSpeed(rough);
            limit = std::min(limit, std::isnan(r) ? 0.0 : std::max(0.0, r));
        }
        return limit;
    };
    auto closes = [&](std::size_t section) {
        return !track_.laneOpen(section, crew.lane) || (crew.toLane && !track_.laneOpen(section, *crew.toLane));
    };
    double v = std::min({crew.intentSpeed, rules_.maxSpeedMps, crew.capability.topSpeedMps});
    v = std::min(v, limitOn(crew.section));
    double distance = (1.0 - crew.fraction) * effectiveLength(crew, crew.section);
    const double horizon = rules_.maxSpeedMps * rules_.maxSpeedMps / (2.0 * rules_.brakingMps2) +
                           rules_.maxSpeedMps * dt;
    const std::size_t count = track_.sectionCount();
    const bool lastLap = crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps);
    std::int32_t lap = crew.lap;
    for (std::size_t k = 1; k <= count && distance <= horizon; ++k) {
        const std::size_t next = (crew.section + k) % count;
        if (next == 0) {
            if (lastLap) break;  // Nothing after the finish line matters.
            ++lap;
        }
        // A lane that closes ahead: stop before it and wait for a gap (owner,
        // 2026-12-21), unless the NarrowingApproach check said the driver did
        // not react in time.
        const std::int64_t key = static_cast<std::int64_t>(lap) * static_cast<std::int64_t>(count) +
                                 static_cast<std::int64_t>(next);
        if (closes(next) && !reactsToNarrowing(crew, key)) break;
        const double limit = closes(next) ? 0.0 : limitOn(next);
        if (std::isfinite(limit)) {
            const double usable = std::max(0.0, distance - crew.speed * dt - rules_.followGapMeters);
            v = std::min(v, std::sqrt(limit * limit + 2.0 * rules_.brakingMps2 * usable));
        }
        if (closes(next)) break;
        distance += effectiveLength(crew, next);
    }
    // Debris it has seen on a lane it occupies: stop before it.
    auto brakeFor = [&](std::uint32_t lane) {
        if (const auto gap = obstacleAheadOn(crew, lane)) {
            const double usable = std::max(0.0, *gap - crew.speed * dt - rules_.followGapMeters);
            v = std::min(v, std::sqrt(2.0 * rules_.brakingMps2 * usable));
        }
    };
    brakeFor(crew.lane);
    if (crew.toLane) brakeFor(*crew.toLane);
    // A fixed obstacle it noticed on a lane it occupies (ADR-0018): reach it no
    // faster than the ObstacleApproachSpeed formula says.
    auto approachFor = [&](std::uint32_t lane) {
        if (const auto gap = trackObstacleAheadOn(crew, lane)) {
            ObstacleApproachSpeedInput in;
            in.handling = crew.capability.handling;
            in.category = crew.category;
            const double a = formulas_->obstacleApproachSpeed(in);
            const double approach = std::isnan(a) ? 0.0 : std::max(0.0, a);
            const double usable = std::max(0.0, *gap - crew.speed * dt);
            v = std::min(v, std::sqrt(approach * approach + 2.0 * rules_.brakingMps2 * usable));
        }
    };
    approachFor(crew.lane);
    if (crew.toLane) approachFor(*crew.toLane);
    // A slower racing crew ahead on a lane it occupies: keep the gap, braking
    // in time to its speed (not side by side, not beyond the finish line).
    auto follow = [&](std::uint32_t lane) {
        const double lap = track_.lapLength(lane);
        const double self = positionOn(crew, lane);
        const double toLine = distanceToFinish(crew);
        for (const auto& other : crews_) {
            if (&other == &crew || other.status != CrewStatus::racing || !occupies(other, lane)) continue;
            const double ahead = positiveModulo(positionOn(other, lane) - self, lap);
            if (ahead > lap / 2.0 || ahead < other.length) continue;
            const double gap = ahead - other.length;
            if (gap >= toLine || gap > horizon) continue;
            const double usable = std::max(0.0, gap - rules_.followGapMeters - std::max(0.0, crew.speed - other.speed) * dt);
            v = std::min(v, std::sqrt(other.speed * other.speed + 2.0 * rules_.brakingMps2 * usable));
        }
    };
    const double free = v;
    follow(crew.lane);
    if (crew.toLane) follow(*crew.toLane);
    if (heldBack) *heldBack = v < free - 1e-9;
    return std::max(0.0, v);
}

void RaceSession::emit(RaceEvent event) {
    event.sequence = events_.size() + 1;
    event.tick = tick_;
    events_.push_back(std::move(event));
}

void RaceSession::emit(EventType type, std::int64_t timeUs, const StableId& crewId,
                       const StableId& sectionId, std::int32_t lap) {
    RaceEvent event;
    event.timeUs = timeUs;
    event.type = type;
    event.crewId = crewId;
    event.sectionId = sectionId;
    event.lap = lap;
    emit(std::move(event));
}

StepResult RaceSession::advance(std::uint64_t maxTicks) {
    StepResult result;
    while (result.ticksAdvanced < maxTicks &&
           (status_ == SessionStatus::ready || status_ == SessionStatus::running)) {
        if (!tick()) break;
        ++result.ticksAdvanced;
    }
    result.status = status_;
    return result;
}

bool RaceSession::tick() {
    const std::int64_t dtUs = input_.tickDurationUs;
    const double dt = dtUs / 1e6;
    const std::int64_t t0Us = static_cast<std::int64_t>(tick_) * dtUs;
    if (!midTick_) {
        if (status_ == SessionStatus::ready) {
            status_ = SessionStatus::running;
            emit(EventType::started, 0, {}, {}, 0);
            for (const auto& crew : crews_)  // Front row stands in section 0 at the start.
                if (crew.lap == 0)
                    emit(EventType::section_entered, 0, crew.crewId, track_.section(crew.section).sectionId, 0);
        }
        // Owner signals accepted before this tick. Journalled here, when they
        // take effect: a signal for a crew that stopped racing meanwhile, or
        // for a race that ended, never takes effect and is not journalled, so
        // the journal replays exactly.
        for (auto& command : signalQueue_) {
            for (auto& crew : crews_) {
                if (crew.crewId != command.crewId || crew.status != CrewStatus::racing) continue;
                command.tick = tick_;
                journalAdd(command);
                if (command.value == "withdraw") {  // Leaves the track, no debris.
                    crew.status = CrewStatus::withdrawn;
                    // Horses without a driver taken off by the owner: the crew
                    // was already out by the driver's injury or death.
                    crew.dnfReason = crew.riderless ? crew.riderlessDnf : DnfReason::withdrawn;
                    crew.riderless = false;
                    crew.speed = 0.0;
                    crew.toLane.reset();
                    crew.driftLane.reset();
                    crew.controlLostUntilUs = -1;
                    crew.waitingForLane = false;
                    crew.fallingBehind.reset();
                    crew.regainContacted.reset();
                    crew.pendingChange.reset();
                    crew.pendingAggression.reset();
                    RaceEvent event;
                    event.type = EventType::crew_withdrawn;
                    event.timeUs = t0Us;
                    event.crewId = crew.crewId;
                    event.lap = crew.lap;
                    event.reason = "owner";
                    emit(event);
                    continue;
                }
                if (command.value == "none") crew.signal.reset();
                else crew.signal = command.value;
                crew.decisionDue = true;
            }
        }
        signalQueue_.clear();
        for (auto& crew : crews_) {
            crew.tickSeverity = 0.0;
            crew.tickManoeuvres = 0;
        }

        refreshCapabilities();

        // Stage 1: overlaps left by lane changes and slides in the committed state.
        sideTouching_.clear();
        resolveSideContacts(t0Us);

        noticeNarrowings(t0Us);
        noticeDebris(t0Us);
        noticeObstacles(t0Us);
        midTick_ = true;
    }

    // Stage 2: decisions from the common snapshot (crewId order). A player
    // crew's due decision stops the tick here until its answer arrives.
    if (!decide(t0Us)) {
        status_ = SessionStatus::waiting_for_input;
        return false;
    }
    midTick_ = false;

    // Stage 3: lane change attempts, judged from the same snapshot; then
    // presses and strikes against the crew alongside (P5).
    startLaneChanges(t0Us);
    resolveAggression(t0Us);

    // Stage 4: proposed motion of every crew, no state changed yet.
    struct Plan {
        double target{};
        TickMotion motion;
        double distance{};
        double endSpeed{};
        double leaderMove{};  // How far this crew really moves, as seen by its follower.
        bool capped{};
        bool heldBack{};      // Slowed for a slower crew ahead.
    };
    std::vector<Plan> plans(crews_.size());
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        const auto& crew = crews_[i];
        if (crew.status != CrewStatus::racing) continue;
        auto& plan = plans[i];
        plan.target = targetSpeed(crew, &plan.heldBack);
        plan.motion = integrateTick(crew.speed, plan.target, crew.capability.accelerationMps2, rules_.brakingMps2, dt);
        plan.distance = plan.motion.distanceMeters;
        plan.endSpeed = plan.motion.endSpeedMps;
        plan.leaderMove = plan.distance;
        if (crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps)) {
            // A finishing crew stops on the line; followers see that real move.
            double toLine = (1.0 - crew.fraction) * effectiveLength(crew, crew.section);
            for (std::size_t s = crew.section + 1; s < track_.sectionCount(); ++s) toLine += effectiveLength(crew, s);
            plan.leaderMove = std::min(plan.distance, std::max(0.0, toLine));
        }
    }

    // Stage 5: a crew may not run into what is ahead in any lane it occupies
    // (a changing or sliding crew occupies two; debris stays put). Order is by
    // position on the lane circle, starting at the entity with the most room.
    // Caps only shrink moves, so passes repeat until nothing changes. A crew
    // that cannot stop in the room left even at full braking makes rear contact.
    std::map<std::uint32_t, std::vector<std::size_t>> byLane;
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        if (!onTrack(crews_[i])) continue;
        for (std::uint32_t lane = 0; lane < track_.laneCount(); ++lane)
            if (occupies(crews_[i], lane)) byLane[lane].push_back(i);
    }
    struct Rear { std::size_t follower; std::size_t leader; double impactSpeed; std::uint32_t lane; };
    std::vector<Rear> rears;
    bool changed = true;
    for (std::size_t pass = 0; changed && pass <= 2 * crews_.size() + 2; ++pass) {
        changed = false;
        for (auto& [lane, members] : byLane) {
            if (members.size() < 2) continue;
            const double lapLength = track_.lapLength(lane);
            std::vector<double> position(crews_.size());
            for (const auto i : members) position[i] = positionOn(crews_[i], lane);
            std::sort(members.begin(), members.end(), [&](std::size_t a, std::size_t b) {
                if (position[a] != position[b]) return position[a] < position[b];
                return crews_[a].crewId < crews_[b].crewId;
            });
            const std::size_t n = members.size();
            auto gapAhead = [&](std::size_t k) {
                const auto self = members[k];
                const auto leader = members[(k + 1) % n];
                const double gap = positiveModulo(position[leader] - position[self], lapLength);
                return gap == 0.0 ? lapLength : gap;
            };
            std::size_t head = 0;
            for (std::size_t k = 1; k < n; ++k) {
                const double a = gapAhead(k), b = gapAhead(head);
                if (a > b || (a == b && crews_[members[k]].crewId < crews_[members[head]].crewId)) head = k;
            }
            auto moving = [&](const Crew& c) {
                return (c.toLane && *c.toLane == lane) || (c.driftLane && *c.driftLane == lane);
            };
            for (std::size_t step = 0; step < n; ++step) {
                const std::size_t k = (head + n - step) % n;
                const auto self = members[k];
                if (crews_[self].status != CrewStatus::racing) continue;  // Debris does not move.
                // The first entity ahead that holds this crew back. One overlapping
                // it because either is moving into this lane is a side contact
                // (stage 1), not following: look past it to the next one.
                std::size_t m = 1;
                for (; m < n; ++m) {
                    const auto ahead = members[(k + m) % n];
                    const double gap = positiveModulo(position[ahead] - position[self], lapLength);
                    if (gap < crews_[ahead].length && !crews_[ahead].wreck && (moving(crews_[self]) || moving(crews_[ahead])))
                        continue;
                    break;
                }
                if (m >= n) continue;
                const auto leader = members[(k + m) % n];
                const double gapToLeader = [&] {
                    const double gap = positiveModulo(position[leader] - position[self], lapLength);
                    return gap == 0.0 ? lapLength : gap;
                }();
                // Leaders up to the head were already planned in this pass; beyond it
                // (round the lap) they count as standing still.
                const bool planned = m <= (head + n - k) % n;
                // Debris beyond the finish line does not hold a crew on its last lap.
                if (crews_[leader].wreck && gapToLeader - crews_[leader].length >= distanceToFinish(crews_[self])) continue;
                const double leaderMove = planned ? plans[leader].leaderMove : 0.0;
                const double room = gapToLeader + leaderMove - crews_[leader].length - rules_.followGapMeters;
                auto& plan = plans[self];
                if (room < plan.distance) {
                    const double leaderSpeed = crews_[leader].status == CrewStatus::racing
                                                   ? (planned ? plans[leader].endSpeed : crews_[leader].speed)
                                                   : 0.0;
                    // Contact only when even full braking cannot keep clear of the
                    // leader's real move (a finishing leader runs on past the line).
                    const double realMove = planned ? plans[leader].distance : 0.0;
                    const double physicalRoom = gapToLeader + realMove - crews_[leader].length;
                    // Braking at most at the ruleset rate, it cannot get down to the
                    // leader's speed within the room left: contact.
                    const double v0 = crews_[self].speed;
                    const double stopping = std::max(0.0, v0 * v0 - leaderSpeed * leaderSpeed) / (2.0 * rules_.brakingMps2);
                    if (v0 > leaderSpeed && physicalRoom < stopping - 1e-9 &&
                        std::none_of(rears.begin(), rears.end(), [&](const Rear& r) {
                            return r.follower == self && r.leader == leader; }))
                        rears.push_back({self, leader, std::sqrt(std::max(0.0, crews_[self].speed * crews_[self].speed -
                                                                               2.0 * rules_.brakingMps2 * std::max(0.0, physicalRoom))), lane});
                    plan.distance = std::max(0.0, room);
                    plan.leaderMove = std::min(plan.leaderMove, plan.distance);
                    plan.endSpeed = std::min(plan.endSpeed, leaderSpeed);
                    plan.capped = true;
                    changed = true;
                }
            }
        }
    }

    // Stage 6: apply motion, crossings and finish; facts collected then ordered.
    std::vector<RaceEvent> facts;
    std::vector<std::size_t> narrowWrecks;
    // ADR-0018: fixed obstacles reached and rough sections entered this tick.
    struct Crossing {
        std::size_t crew;
        const TrackObstacle* obstacle;
        std::size_t section;
        std::uint32_t lane;
        std::int32_t lap;
        std::int64_t atUs;
        double speedMps;   // At the crossing.
    };
    std::vector<Crossing> crossings;
    struct RoughEntry { std::size_t crew; std::size_t section; double speedMps; };
    std::vector<RoughEntry> roughEntries;
    auto fact = [&](EventType type, std::int64_t timeUs, const StableId& crewId,
                    const StableId& sectionId, std::int32_t lap) {
        RaceEvent event;
        event.type = type;
        event.timeUs = timeUs;
        event.crewId = crewId;
        event.sectionId = sectionId;
        event.lap = lap;
        facts.push_back(std::move(event));
    };
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        auto& crew = crews_[i];
        if (crew.status != CrewStatus::racing) continue;
        const auto& plan = plans[i];
        auto crossingUs = [&](double covered) {
            double seconds = dt;
            if (plan.capped) {
                seconds = plan.distance > 0.0 ? dt * std::min(1.0, covered / plan.distance) : dt;
            } else if (const auto t = timeToCover(crew.speed, plan.target, crew.capability.accelerationMps2,
                                                  rules_.brakingMps2, dt, covered)) {
                seconds = *t;
            }
            return t0Us + static_cast<std::int64_t>(std::llround(std::clamp(seconds, 0.0, dt) * 1e6));
        };
        double remaining = plan.distance;
        double covered = 0.0;
        bool stopped = false;  // Finished or wrecked at a narrowing within this tick.
        // Speed at a moment of this tick: exact on the planned profile; a move
        // capped behind a crew ahead is taken as linear in time.
        auto speedAtUs = [&](std::int64_t atUs) {
            const double seconds = std::clamp(static_cast<double>(atUs - t0Us) / 1e6, 0.0, dt);
            if (plan.capped) return crew.speed + (plan.endSpeed - crew.speed) * (dt > 0.0 ? seconds / dt : 1.0);
            return integrateTick(crew.speed, plan.target, crew.capability.accelerationMps2, rules_.brakingMps2, seconds).endSpeedMps;
        };
        // Fixed obstacles of this section between two fractions on a lane the
        // crew occupies (ADR-0018): [from, to) inside the section, [from, 1]
        // when the crew leaves it (an obstacle at 1 lies on the section's end).
        auto crossObstacles = [&](double from, double to, double length, bool leaving) {
            for (const auto& o : track_.section(crew.section).obstacles) {
                if (o.atFraction < from || (leaving ? o.atFraction > to : o.atFraction >= to)) continue;
                std::optional<std::uint32_t> on;
                for (const auto lane : {std::optional<std::uint32_t>(crew.lane), crew.toLane, crew.driftLane}) {
                    if (lane && std::find(o.lanes.begin(), o.lanes.end(), *lane) != o.lanes.end()) { on = lane; break; }
                }
                if (!on) continue;
                const auto atUs = crossingUs(covered + (o.atFraction - from) * length);
                crossings.push_back({i, &o, crew.section, *on, crew.lap, atUs, speedAtUs(atUs)});
            }
        };
        while (remaining > 0.0) {
            const double length = effectiveLength(crew, crew.section);
            const double toEnd = (1.0 - crew.fraction) * length;
            if (remaining < toEnd) {
                const double to = std::min(crew.fraction + remaining / length, std::nextafter(1.0, 0.0));
                crossObstacles(crew.fraction, to, length, false);
                crew.fraction = to;
                break;
            }
            const std::size_t next = (crew.section + 1) % track_.sectionCount();
            const bool finishing = next == 0 && crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps);
            if (!finishing && (!track_.laneOpen(next, crew.lane) || (crew.toLane && !track_.laneOpen(next, *crew.toLane)) ||
                               (crew.driftLane && !track_.laneOpen(next, *crew.driftLane)))) {
                // Did not get out of a closing lane in time (owner, 2026-12-21): wreck at the narrowing.
                crew.fraction = std::nextafter(1.0, 0.0);
                covered += toEnd;
                stopped = true;
                narrowWrecks.push_back(i);
                break;
            }
            crossObstacles(crew.fraction, 1.0, length, true);
            covered += toEnd;
            remaining -= toEnd;
            const auto atUs = crossingUs(covered);
            crew.fraction = 0.0;
            crew.section = next;
            if (crew.section == 0) {
                crew.lap += 1;
                if (crew.lap >= 1) fact(EventType::lap_completed, atUs, crew.crewId, {}, crew.lap);
                if (crew.lap >= static_cast<std::int32_t>(input_.track.laps) && crew.riderless) {
                    // Horses without a driver do not finish: they leave the track here.
                    leaveTrack(crew, atUs, &facts);
                    remaining = 0.0;
                    stopped = true;
                    break;
                }
                if (crew.lap >= static_cast<std::int32_t>(input_.track.laps)) {
                    crew.status = CrewStatus::finished;
                    crew.finishTimeUs = atUs;
                    fact(EventType::finish_crossed, atUs, crew.crewId, {}, crew.lap);
                    remaining = 0.0;
                    stopped = true;
                    break;
                }
            }
            crew.decisionDue = true;
            fact(EventType::section_entered, atUs, crew.crewId, track_.section(crew.section).sectionId, crew.lap);
            if (track_.section(crew.section).kind == SectionKind::rough && track_.section(crew.section).roughness > 0.0)
                roughEntries.push_back({i, crew.section, speedAtUs(atUs)});
        }
        // Stamina for the distance actually run (not past the line or the narrowing).
        if (stopped && plan.distance > 0.0)
            spendStamina(crew, crew.speed, plan.endSpeed, covered, dt * std::min(1.0, covered / plan.distance));
        else
            spendStamina(crew, crew.speed, plan.endSpeed, plan.distance, dt);
        crew.speed = crew.status == CrewStatus::racing ? plan.endSpeed : 0.0;
        crew.wasBlocked = crew.blocked;
        crew.blocked = plan.capped || plan.heldBack;
        if (crew.toLane) {
            const std::int64_t before = crew.changeElapsedUs;
            crew.changeElapsedUs += dtUs;
            if (crew.status != CrewStatus::racing) {
                crew.toLane.reset();
                crew.changeElapsedUs = 0;
            } else if (crew.changeElapsedUs >= static_cast<std::int64_t>(rules_.laneChangeDurationUs)) {
                RaceEvent done;
                done.type = EventType::lane_change_completed;
                done.timeUs = t0Us + (static_cast<std::int64_t>(rules_.laneChangeDurationUs) - before);
                done.crewId = crew.crewId;
                done.lap = crew.lap;
                done.lane = crew.toLane;
                facts.push_back(std::move(done));
                crew.lane = *crew.toLane;
                crew.toLane.reset();
                crew.changeElapsedUs = 0;
                crew.decisionDue = true;
            }
        }
        if (crew.status != CrewStatus::racing) {
            // A change or a loss of control in progress ends at the finish line.
            crew.driftLane.reset();
            crew.controlLostUntilUs = -1;
            crew.waitingForLane = false;
            crew.fallingBehind.reset();
            crew.regainContacted.reset();
        }
    }
    std::stable_sort(facts.begin(), facts.end(), [](const RaceEvent& a, const RaceEvent& b) {
        if (a.timeUs != b.timeUs) return a.timeUs < b.timeUs;
        if (a.crewId != b.crewId) return a.crewId < b.crewId;
        return eventRank(a.type) < eventRank(b.type);
    });
    for (auto& f : facts) emit(std::move(f));

    // Stage 7: consequences at the end of the tick, in crewId order.
    const std::int64_t t1Us = t0Us + dtUs;
    std::sort(rears.begin(), rears.end(), [&](const Rear& a, const Rear& b) {
        if (crews_[a.follower].crewId != crews_[b.follower].crewId) return crews_[a.follower].crewId < crews_[b.follower].crewId;
        return crews_[a.leader].crewId < crews_[b.leader].crewId;
    });
    TouchMap touching;
    for (const auto& r : rears) {
        if (crews_[r.follower].status != CrewStatus::racing) continue;
        const auto& leaderCrew = crews_[r.leader];
        // A crew that left the track (riderless at the line) is no longer there.
        if (leaderCrew.status != CrewStatus::racing && leaderCrew.status != CrewStatus::finished && !leaderCrew.wreck) continue;
        const bool debris = crews_[r.leader].wreck;
        const double leaderSpeed = debris ? 0.0 : plans[r.leader].motion.endSpeedMps;
        // From the speed left at the leader's rear even under full braking.
        ContactSeverityInput hard;
        hard.kind = debris ? ContactKind::obstacle : ContactKind::rear;
        hard.hitterSpeedMps = r.impactSpeed;
        hard.hitSpeedMps = leaderSpeed;
        hard.hitIsDebris = debris;
        const double severity = std::max(0.0, formulas_->contactSeverity(hard));
        const bool scraping = stillTouching(touching_, r.follower, r.leader, r.lane);
        if (severity >= rules_.minContactSeverityMps && !scraping)
            contact(r.follower, r.leader, debris ? ContactKind::obstacle : ContactKind::rear, severity, t1Us);
        markTouching(touching, r.follower, r.leader, r.lane);
    }
    for (const auto i : narrowWrecks) {
        if (crews_[i].status == CrewStatus::racing) wreckCrew(i, "narrow", ++incidents_, t1Us, CrewStatus::dnf, DnfReason::wreck, true, 0.0);
    }
    // Section surfaces (ADR-0018), crewId order then time: obstacles reached
    // (ObstacleCrossing), then rough sections entered (RoughGround). Asked at
    // the end of the tick, like the other consequences; a crew that crossed an
    // obstacle and then the finish line in the same tick is still asked (its
    // speed and control no longer change).
    std::stable_sort(crossings.begin(), crossings.end(), [](const Crossing& a, const Crossing& b) {
        if (a.crew != b.crew) return a.crew < b.crew;
        return a.atUs < b.atUs;
    });
    for (const auto& c : crossings) {
        auto& crew = crews_[c.crew];
        if (crew.wreck) continue;  // Wrecked later in the tick (a narrowing): nothing more happens to it.
        const bool racing = crew.status == CrewStatus::racing;
        ObstacleApproachSpeedInput approach;
        approach.handling = crew.capability.handling;
        approach.category = crew.category;
        ObstacleCrossingCheck check;
        check.frame = frame(t1Us, 0);
        check.crew = checkCrew(crew);
        check.obstacleId = c.obstacle->obstacleId;
        check.lane = c.lane;
        check.noticed = sawObstacle(crew, c.obstacle->obstacleId, c.lap);
        check.speedMps = c.speedMps;
        check.approachSpeedMps = std::max(0.0, formulas_->obstacleApproachSpeed(approach));
        if (checks_->obstacleCrossing(check).outcome == ObstacleCrossingOutcome::clear) {
            if (racing)
                crew.speed = safeSpeed(formulas_->obstacleClearSpeed({crew.speed, crew.capability.handling}), crew.speed);
            RaceEvent event;
            event.type = EventType::obstacle_cleared;
            event.timeUs = t1Us;
            event.crewId = crew.crewId;
            event.lap = c.lap;
            event.lane = c.lane;
            event.obstacleId = c.obstacle->obstacleId;
            emit(event);
        } else {
            ObstacleImpactInput impact;
            impact.speedMps = c.speedMps;
            impact.approachSpeedMps = check.approachSpeedMps;
            const double severity = formulas_->obstacleImpact(impact);
            obstacleContact(c.crew, c.obstacle->obstacleId, c.section, std::isfinite(severity) ? std::max(0.0, severity) : 0.0,
                            t1Us);
        }
    }
    for (const auto& r : roughEntries) {
        auto& crew = crews_[r.crew];
        if (crew.status != CrewStatus::racing || crew.controlLostUntilUs >= 0 || crew.riderless) continue;
        const auto& section = track_.section(r.section);
        RoughSpeedInput limitIn;
        limitIn.roughness = section.roughness;
        limitIn.baseSpeedMps = rules_.horseTopSpeedMps;
        limitIn.handling = crew.capability.handling;
        RoughShockInput shockIn;
        shockIn.roughness = section.roughness;
        shockIn.speedMps = r.speedMps;
        shockIn.speedLimitMps = formulas_->roughSpeed(limitIn);
        shockIn.handling = crew.capability.handling;
        RoughGroundCheck check;
        check.frame = frame(t1Us, 0);
        check.crew = checkCrew(crew);
        check.roughness = section.roughness;
        check.speedLimitMps = shockIn.speedLimitMps;
        const double shock = formulas_->roughShock(shockIn);
        check.shockMps = std::isfinite(shock) ? std::max(0.0, shock) : 0.0;
        check.innerLaneOpen = crew.lane > 0 && track_.laneOpen(r.section, crew.lane - 1);
        check.outerLaneOpen = track_.laneOpen(r.section, crew.lane + 1);
        const auto answer = checks_->roughGround(check);
        if (answer.loss)
            applyControlLoss(r.crew, *answer.loss, check.innerLaneOpen, check.outerLaneOpen, check.shockMps, ++incidents_,
                             t1Us, "rough");
    }
    // Loss of control that has run its time: ControlRecovery for each, then
    // RegainLane. Crews regaining in the same tick are judged where they will
    // settle (their slide lane until they choose), so that two crews leaving a
    // lane and entering another do not block each other, and no two settle on
    // one slot.
    std::vector<std::size_t> regaining;
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        auto& crew = crews_[i];
        if (crew.status != CrewStatus::racing || crew.controlLostUntilUs < 0 || crew.controlLostUntilUs > t1Us) continue;
        // Recovered already, only waiting for a slot (ADR-0029): no second roll.
        if (crew.waitingForLane) {
            regaining.push_back(i);
            continue;
        }
        ControlRecoveryCheck check;
        check.frame = frame(t1Us, crew.controlIncident);
        check.crew = checkCrew(crew);
        check.severityMps = crew.controlSeverity;
        check.lostForUs = t1Us - crew.controlLostAtUs;
        if (checks_->controlRecovery(check).outcome == ControlRecoveryOutcome::wreck)
            wreckCrew(i, "control", crew.controlIncident, t1Us, CrewStatus::dnf, DnfReason::wreck, true, crew.controlSeverity);
        else
            regaining.push_back(i);
    }
    std::vector<std::optional<std::uint32_t>> settle(crews_.size());  // Lane a regaining crew will occupy alone.
    for (const auto i : regaining)
        if (crews_[i].status == CrewStatus::racing) settle[i] = crews_[i].driftLane.value_or(crews_[i].lane);
    // The first crew (lowest index) whose slot on the lane overlaps this
    // crew's; none when the lane is free for it.
    auto blockerOn = [&](std::size_t i, std::uint32_t lane) -> std::optional<std::size_t> {
        const auto& crew = crews_[i];
        const double lap = track_.lapLength(lane);
        const double self = positionOn(crew, lane);
        for (std::size_t j = 0; j < crews_.size(); ++j) {
            const auto& other = crews_[j];
            if (j == i || !onTrack(other)) continue;
            const bool there = settle[j]                                    ? *settle[j] == lane
                               : other.waitingForLane && other.driftLane ? *other.driftLane == lane
                                                                         : occupies(other, lane);
            if (!there) continue;
            const double ahead = positiveModulo(positionOn(other, lane) - self, lap);
            if (ahead <= lap / 2.0 ? ahead < other.length : lap - ahead < crew.length) return j;
        }
        return std::nullopt;
    };
    auto freeFor = [&](std::size_t i, std::uint32_t lane) { return !blockerOn(i, lane).has_value(); };
    std::vector<bool> toOwn(crews_.size(), false);
    for (const auto i : regaining) {  // Choices from the same picture.
        auto& crew = crews_[i];
        if (crew.status != CrewStatus::racing || !crew.driftLane) continue;
        RegainLaneCheck where;
        where.frame = frame(t1Us, crew.controlIncident);
        where.crew = checkCrew(crew);
        where.slideLane = *crew.driftLane;
        where.ownLane = crew.lane;
        settle[i].reset();
        where.slideLaneFree = freeFor(i, *crew.driftLane);
        where.ownLaneFree = freeFor(i, crew.lane);
        settle[i] = *crew.driftLane;
        toOwn[i] = checks_->regainLane(where).lane == RegainLane::ownLane;
    }
    for (const auto i : regaining) {
        // A crew already waiting for a slot stays where it slid until it
        // actually settles, so every crew sees it in the same place.
        if (crews_[i].driftLane && !crews_[i].waitingForLane) settle[i] = toOwn[i] ? crews_[i].lane : *crews_[i].driftLane;
    }
    for (const auto i : regaining) {  // Commit in crewId order, each into a free slot only.
        auto& crew = crews_[i];
        if (crew.status != CrewStatus::racing) continue;
        if (crew.driftLane) {
            const std::uint32_t lane = toOwn[i] ? crew.lane : *crew.driftLane;
            settle[i].reset();
            std::uint32_t target = lane;
            if (const auto blocker = blockerOn(i, lane)) {
                // Taken (owner, 2026-12-24, ADR-0029): with room to brake the
                // crew falls in behind the crew there, too close it is a
                // contact. Until a slot is clear the crew holds only the lane
                // it slid into.
                const std::size_t j = *blocker;
                auto& other = crews_[j];
                crew.waitingForLane = true;
                const auto [lead, overlap] = leadAndOverlap(crew, other, lane);
                // One contact per pair and slide: the slide's own, or one either
                // of the two made on regaining.
                const bool touched = crew.regainContacted == j || other.regainContacted == i;
                if (!touched && crew.fallingBehind != j) {
                    RegainBlockedCheck blocked;
                    blocked.frame = frame(t1Us, crew.controlIncident);
                    blocked.crew = checkCrew(crew);
                    blocked.other = checkCrew(other);
                    blocked.lane = lane;
                    blocked.leadMeters = lead;
                    blocked.overlapMeters = overlap;
                    blocked.speedMps = crew.speed;
                    blocked.otherSpeedMps = other.wreck ? 0.0 : other.speed;
                    blocked.otherIsDebris = other.wreck;
                    if (checks_->regainBlocked(blocked).outcome == RegainBlocked::contact) {
                        ContactSeverityInput hard;
                        hard.kind = other.wreck ? ContactKind::obstacle : ContactKind::side;
                        hard.hitterSpeedMps = crew.speed;
                        hard.hitSpeedMps = blocked.otherSpeedMps;
                        hard.hitIsDebris = other.wreck;
                        hard.fromSide = true;
                        const double severity = std::max(0.0, formulas_->contactSeverity(hard));
                        crew.regainContacted = j;
                        crew.fallingBehind.reset();
                        contact(i, j, hard.kind, severity, t1Us, crew.controlIncident);
                    }
                }
                if (crew.status != CrewStatus::racing) continue;
                const std::uint32_t otherLane = toOwn[i] ? *crew.driftLane : crew.lane;
                if (other.wreck) {
                    // Debris: nothing to fall in behind (the crew already
                    // overlaps it). It settles in its other lane when that is
                    // free, else it looks again later.
                    crew.fallingBehind.reset();
                    if (otherLane == lane || !freeFor(i, otherLane)) {
                        crew.controlLostUntilUs = t1Us + std::max<std::int64_t>(rules_.decisionRetryUs, input_.tickDurationUs);
                        continue;
                    }
                    target = otherLane;
                } else {
                    // Only the crew behind brakes (ties: the later crew); the
                    // crew ahead runs on and settles once it is clear ahead.
                    // Both look again next tick.
                    const bool behind = lead > 0.0 || (lead == 0.0 && i > j);
                    if (behind && other.fallingBehind != i) crew.fallingBehind = j;
                    else crew.fallingBehind.reset();
                    crew.controlLostUntilUs = t1Us + input_.tickDurationUs;
                    continue;
                }
            }
            crew.lane = target;
            ++crew.manoeuvres;
            settle[i] = target;
        }
        crew.controlLostUntilUs = -1;
        crew.waitingForLane = false;
        crew.fallingBehind.reset();
        crew.regainContacted.reset();
        crew.driftLane.reset();
        crew.decisionDue = !crew.riderless;  // Horses without a driver make no decisions.
        RaceEvent event;
        event.type = EventType::control_regained;
        event.timeUs = t1Us;
        event.crewId = crew.crewId;
        event.lap = crew.lap;
        event.lane = crew.lane;
        event.incidentId = crew.controlIncident;
        emit(event);
    }

    // Injuries and component failures of this tick (P5). Before the touch maps
    // are merged: a wreck made here marks the crews inside its footprint, so
    // that overlap is not counted again next tick.
    resolveHarm(t1Us);
    runRiderless(t1Us);

    for (const auto& [key, counters] : sideTouching_) touching.emplace(key, counters);
    touching_ = std::move(touching);

    // Stage 7b: race states (RaceStateUpdate formula).
    updateRaceStates();

    const bool anyRacing = std::any_of(crews_.begin(), crews_.end(),
                                       [](const Crew& c) { return c.status == CrewStatus::racing; });
    if (!anyRacing || maybeStopRace(t1Us)) {
        // Owner, 2026-12-22: when every crew crashed or went out and nobody
        // finished, the race is not finished either: stopped by a crash.
        const bool anyFinished = std::any_of(crews_.begin(), crews_.end(),
                                             [](const Crew& c) { return c.status == CrewStatus::finished; });
        if (!anyRacing && !anyFinished) {
            result_ = RaceResult::stoppedByCrash;
            RaceEvent event;
            event.type = EventType::race_stopped;
            event.timeUs = t1Us;
            event.reason = "all_out";
            emit(event);
        }
        classify();
        status_ = SessionStatus::completed;
        emit(EventType::completed, t1Us, {}, {}, 0);
    } else if (tick_ + 1 >= input_.maxTicks) {
        status_ = SessionStatus::faulted;
        fault_ = FaultReason::tickGuard;
        emit(EventType::faulted, t1Us, {}, {}, 0);
    }
    tick_ += 1;
    return true;
}

double RaceSession::progressOf(const Crew& crew) const {
    return crew.lap * track_.referenceLapLength() + track_.referenceSectionStart(crew.section) +
           crew.fraction * track_.referenceLength(crew.section);
}

double RaceSession::leadingShare(const Crew& crew) const {
    // 1 for the crew furthest along (finished crews count as ahead), 0 for the last.
    std::size_t ahead = 0, others = 0;
    const double mine = progressOf(crew);
    for (const auto& other : crews_) {
        if (&other == &crew || (other.status != CrewStatus::racing && other.status != CrewStatus::finished)) continue;
        ++others;
        if (other.status == CrewStatus::finished || progressOf(other) > mine) ++ahead;
    }
    return others == 0 ? 1.0 : 1.0 - static_cast<double>(ahead) / static_cast<double>(others);
}

RaceSession::Neighbours RaceSession::neighbours(const Crew& crew) const {
    Neighbours out;
    const double lap = track_.lapLength(crew.lane);
    const double self = positionOn(crew, crew.lane);
    for (std::size_t j = 0; j < crews_.size(); ++j) {
        const auto& other = crews_[j];
        if (&other == &crew || other.status != CrewStatus::racing || !occupies(other, crew.lane)) continue;
        const double d = positiveModulo(positionOn(other, crew.lane) - self, lap);
        if (d <= lap / 2.0) {
            const double gap = std::max(0.0, d - other.length);
            if (!out.aheadGap || gap < *out.aheadGap) { out.aheadGap = gap; out.ahead = j; }
        } else {
            const double gap = std::max(0.0, lap - d - crew.length);
            if (!out.behindGap || gap < *out.behindGap) { out.behindGap = gap; out.behind = j; }
        }
    }
    return out;
}

namespace {
constexpr double rivalRangeMeters = 40.0;   // Closeness 1 when touching, 0 at this gap.
constexpr double rivalCloseMeters = 15.0;   // rival_ahead_close / rival_behind_close.
double closeness(const std::optional<double>& gap) {
    return gap ? std::clamp(1.0 - *gap / rivalRangeMeters, 0.0, 1.0) : 0.0;
}
} // namespace

DecisionSituation RaceSession::situationFor(const Crew& crew, std::size_t actorIndex, const DecisionContext& context,
                                            bool risky) const {
    const auto& actor = actors_[actorIndex];
    DecisionSituation out;
    out.actor = actor.profile.role;
    out.attributes = actor.profile.attributes;
    out.skills = &actor.profile.skills;
    out.traits = &actor.profile.traits;
    out.raceStates = {actor.states.fear, actor.states.willToWin, actor.states.excitement, actor.states.pain};
    const auto near = neighbours(crew);
    double stamina = 1.0;
    for (const auto h : crew.horses) {
        const auto& p = actors_[h].profile;
        stamina = std::min(stamina, p.maxStamina > 0.0 ? p.stamina / p.maxStamina : 0.0);
    }
    const double laps = std::max(1.0, static_cast<double>(input_.track.laps));
    const bool hazard = context.obstacleAheadMeters.has_value() || closedAhead(crew);
    const auto lanes = track_.laneCount();
    out.situation = {
        {"blocked", crew.blocked ? 1.0 : 0.0},
        {"rival_ahead", closeness(near.aheadGap)},
        {"rival_behind", closeness(near.behindGap)},
        {"hazard_ahead", hazard ? 1.0 : 0.0},
        {"last_lap", crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps) ? 1.0 : 0.0},
        {"on_turn", track_.section(crew.section).kind == SectionKind::turn ? 1.0 : 0.0},
        {"inner_lane", lanes > 1 ? 1.0 - static_cast<double>(crew.lane) / static_cast<double>(lanes - 1) : 1.0},
        {"leading", leadingShare(crew)},
        {"progress", std::clamp(progressOf(crew) / (laps * track_.referenceLapLength()), 0.0, 1.0)},
        {"stamina", std::clamp(stamina, 0.0, 1.0)},
        {"speed", crew.capability.topSpeedMps > 0.0 ? std::clamp(crew.speed / crew.capability.topSpeedMps, 0.0, 1.0) : 0.0},
        {"risky", risky ? 1.0 : 0.0},
        {"rival_beside", 0.0},
    };
    const auto beside = rivalBeside(crew);
    if (beside && !crew.toLane) out.situation["rival_beside"] = 1.0;
    // Relationship toward the driver of the close rival ahead, else behind.
    const std::optional<std::size_t> rival = near.ahead && near.aheadGap && *near.aheadGap <= rivalCloseMeters
                                                 ? near.ahead
                                                 : (near.behind && near.behindGap && *near.behindGap <= rivalCloseMeters
                                                        ? near.behind : std::nullopt);
    // The crew alongside, the target of aggression, comes first.
    const std::optional<std::size_t> target = beside ? std::optional<std::size_t>(beside->first) : rival;
    if (target) {
        const auto it = relations_.find({actor.characterId, actors_[crews_[*target].driver].characterId});
        if (it != relations_.end()) out.relation = it->second;
    }
    out.planPace = crew.plan.pace;
    out.planRisk = crew.plan.risk;
    if (actor.profile.role == ActorRole::driver) out.signal = crew.signal;
    auto& holds = out.holds;
    auto open = [&](std::int64_t lane) {
        return lane >= 0 && lane < static_cast<std::int64_t>(lanes) &&
               !context.lanesBlockedAhead[static_cast<std::size_t>(lane)];
    };
    holds[static_cast<std::size_t>(Requirement::notChangingLane)] = !crew.toLane;
    holds[static_cast<std::size_t>(Requirement::laneInsideOpen)] = open(static_cast<std::int64_t>(crew.lane) - 1);
    holds[static_cast<std::size_t>(Requirement::laneOutsideOpen)] = open(static_cast<std::int64_t>(crew.lane) + 1);
    holds[static_cast<std::size_t>(Requirement::rivalAheadClose)] = near.aheadGap && *near.aheadGap <= rivalCloseMeters;
    holds[static_cast<std::size_t>(Requirement::rivalBehindClose)] = near.behindGap && *near.behindGap <= rivalCloseMeters;
    holds[static_cast<std::size_t>(Requirement::hazardAhead)] = hazard;
    holds[static_cast<std::size_t>(Requirement::riskySignal)] = risky;
    holds[static_cast<std::size_t>(Requirement::rivalBeside)] = beside.has_value() && !crew.toLane;
    return out;
}

DecisionContext RaceSession::contextFor(std::size_t index, const std::optional<double>& obstacle) const {
    const auto& crew = crews_[index];
    DecisionContext context;
    context.crewId = crew.crewId;
    context.tick = tick_;
    context.lap = crew.lap;
    context.sectionIndex = crew.section;
    context.sectionId = track_.section(crew.section).sectionId;
    context.sectionKind = track_.section(crew.section).kind;
    context.lane = crew.lane;
    context.laneCount = track_.laneCount();
    context.changingLane = crew.toLane.has_value();
    context.speedMps = crew.speed;
    context.blocked = crew.blocked;
    context.obstacleAheadMeters = obstacle;
    const std::size_t next = (crew.section + 1) % track_.sectionCount();
    context.nextSectionOpenLanes = track_.section(next).laneCount;
    if (next == 0 && crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps))
        context.nextSectionOpenLanes = track_.laneCount();
    context.distanceToSectionEndMeters = (1.0 - crew.fraction) * effectiveLength(crew, crew.section);
    context.lanesBlockedAhead.assign(track_.laneCount(), false);
    for (std::uint32_t lane = 0; lane < track_.laneCount(); ++lane) {
        if (!track_.laneOpen(crew.section, lane) || !track_.laneOpen(next, lane)) {
            context.lanesBlockedAhead[lane] = true;
            continue;
        }
        for (const auto& other : crews_) {
            if (!other.wreck || !occupies(other, lane) || !sawDebris(crew, other)) continue;
            const double lap = track_.lapLength(lane);
            const double ahead = positiveModulo(positionOn(other, lane) - positionOn(crew, lane), lap);
            if (ahead <= lap / 2.0 && ahead - other.length <= rules_.obstacleLookaheadMeters)
                context.lanesBlockedAhead[lane] = true;
        }
        if (trackObstacleAheadOn(crew, lane)) context.lanesBlockedAhead[lane] = true;  // ADR-0018.
    }
    context.topSpeedMps = crew.capability.topSpeedMps;
    context.catalog = catalog_.get();
    context.driver = situationFor(crew, crew.driver, context, false);
    // Keyed by the crew's decision count, not the tick, so that a finer
    // timestep does not reshuffle the draws.
    auto stream = makeStream(input_.seed, RngDomain::decision, crew.crewId, crew.decisions);
    context.randomKey = (static_cast<std::uint64_t>(stream.nextU32()) << 32) | stream.nextU32();
    context.wantTrace = options_.trace;
    if (const auto beside = rivalBeside(crew); beside && !crew.toLane) context.rivalBesideSide = beside->second;
    return context;
}

bool RaceSession::decide(std::int64_t t0Us) {
    const std::int64_t dtUs = input_.tickDurationUs;
    const auto retryTicks = std::max<std::uint64_t>(1, (rules_.decisionRetryUs + dtUs - 1) / dtUs);
    // Due at section entry, after a change ends, on a signal, and on rare
    // situations: newly blocked, debris ahead, or a lane closing ahead. This
    // pass changes nothing that a second pass (after a wait) would see differently.
    struct Due {
        std::size_t index{};
        bool situation{};
        DecisionContext context;
    };
    std::vector<Due> due;
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        auto& crew = crews_[i];
        if (crew.status != CrewStatus::racing || crew.controlLostUntilUs >= 0 || crew.riderless) continue;
        if (crew.retryAtTick && tick_ >= *crew.retryAtTick) {
            crew.decisionDue = true;
            crew.retryAtTick.reset();
        }
        const auto obstacle = hazardAhead(crew);
        const bool situation = !crew.retryAtTick && ((crew.blocked && !crew.wasBlocked) ||
                               (!crew.toLane && (obstacle.has_value() || closedAhead(crew))));
        if (!crew.decisionDue && !situation) continue;
        auto context = contextFor(i, obstacle);
        due.push_back({i, situation, std::move(context)});
    }

    pending_.clear();
    for (const auto& d : due) {
        const auto& crew = crews_[d.index];
        if (crew.player && answers_.count(crew.crewId) == 0)
            pending_.push_back({crew.crewId, tick_, evaluateAll(*catalog_, ActorRole::driver, d.context.driver)});
    }
    if (!pending_.empty()) return false;

    for (auto& d : due) {
        auto& crew = crews_[d.index];
        const auto& context = d.context;
        CrewIntent intent;
        bool byCommand = false;
        if (crew.player) {
            const auto* action = findAction(*catalog_, answers_.at(crew.crewId), ActorRole::driver);
            intent = intentFromAction(*action, context);
            if (options_.trace) intent.alternatives = evaluateAll(*catalog_, ActorRole::driver, context.driver);
            byCommand = true;
        } else {
            intent = policy_->decide(context);
        }
        const double wanted = std::isfinite(intent.targetSpeedMps) ? std::clamp(intent.targetSpeedMps, 0.0, rules_.maxSpeedMps) : 0.0;
        if (crew.toLane) intent.laneChange.reset();
        if (intent.aggression && (!context.rivalBesideSide || intent.aggression->side != *context.rivalBesideSide ||
                                  (intent.aggression->act == AggressionAct::cut &&
                                   (!intent.laneChange || intent.laneChange->direction != intent.aggression->side ||
                                    intent.laneChange->mode != LaneChangeMode::forced))))
            intent.aggression.reset();  // Only against the crew alongside, and a cut only with its change.
        const bool risky = (intent.laneChange && intent.laneChange->mode == LaneChangeMode::forced) ||
                           intent.aggression.has_value();
        if (!intent.actionId.empty()) {
            RaceEvent event;
            event.type = EventType::decision_taken;
            event.timeUs = t0Us;
            event.crewId = crew.crewId;
            event.lap = crew.lap;
            event.lane = crew.lane;
            event.reason = intent.actionId;
            event.actorId = actors_[crew.driver].characterId;
            emit(event);
            actors_[crew.driver].lastAction = intent.actionId;
        }
        if (options_.trace)
            traces_.push_back({tick_, crew.crewId, actors_[crew.driver].characterId, ActorRole::driver,
                               std::move(intent.alternatives), intent.actionId, byCommand});

        // Horses answer the driver's intent (horse actions of the catalogue),
        // then CrewDynamics says what the crew actually does.
        crew.driverTargetSpeed = wanted;
        CrewDynamicsInput dynamics;
        dynamics.driverTargetSpeedMps = wanted;
        dynamics.crewTopSpeedMps = crew.capability.topSpeedMps;
        dynamics.coordination = crew.capability.coordination;
        dynamics.riskyChange = risky;
        for (const auto h : crew.horses) {
            auto& horse = actors_[h];
            const auto situation = situationFor(crew, h, context, risky);
            auto evals = evaluateAll(*catalog_, ActorRole::horse, situation);
            auto stream = makeStream(input_.seed, RngDomain::horse, horse.characterId, crew.decisions);
            const auto pick = softmaxChoose(evals, options_.horseTemperature, stream.nextUnit());
            HorseReaction reaction;
            if (pick < evals.size()) {
                horse.lastAction = evals[pick].actionId;
                if (const auto* action = findAction(*catalog_, horse.lastAction, ActorRole::horse))
                    for (const auto& e : action->effects) {
                        if (e.kind == EffectKind::horsePace) reaction.pace = e.value;
                        if (e.kind == EffectKind::horseRefuseRisky) reaction.refuseRisky = true;
                        if (e.kind == EffectKind::horsePanic) reaction.panic = true;
                    }
                if (options_.trace)
                    traces_.push_back({tick_, crew.crewId, horse.characterId, ActorRole::horse, std::move(evals),
                                       horse.lastAction, false});
            }
            horse.reaction = reaction;
            horse.lastDecisionUs = t0Us;
            dynamics.horses.push_back(reaction);
        }
        const auto outcome = formulas_->crewDynamics(dynamics);
        crew.intentSpeed = std::isfinite(outcome.targetSpeedMps) ? std::clamp(outcome.targetSpeedMps, 0.0, rules_.maxSpeedMps) : wanted;
        if (outcome.laneChangeRefused && intent.laneChange) {
            RaceEvent event;
            event.type = EventType::horse_refused;
            event.timeUs = t0Us;
            event.crewId = crew.crewId;
            event.lap = crew.lap;
            event.lane = crew.lane;
            event.reason = intent.laneChange->direction < 0 ? "inward" : "outward";
            emit(event);
            intent.laneChange.reset();
        }
        if (outcome.panic && !crew.panic) {
            RaceEvent event;
            event.type = EventType::horse_panicked;
            event.timeUs = t0Us;
            event.crewId = crew.crewId;
            event.lap = crew.lap;
            event.lane = crew.lane;
            emit(event);
        }
        crew.panic = outcome.panic;
        if (crew.panic && intent.laneChange && intent.laneChange->mode == LaneChangeMode::careful) intent.laneChange.reset();
        crew.actionId = intent.actionId;
        crew.controlFocus = std::isfinite(intent.controlFocus) ? std::clamp(intent.controlFocus, 0.0, 1.0) : 0.0;
        if (intent.laneChange && !crew.toLane) crew.pendingChange = intent.laneChange;
        crew.pendingAggression.reset();
        if (intent.aggression && intent.aggression->act == AggressionAct::cut) {
            if (intent.laneChange) {  // The horses may have refused the change.
                const auto target = rivalBeside(crew);
                RaceEvent event;
                event.type = EventType::aggression;
                event.timeUs = t0Us;
                event.crewId = crew.crewId;
                event.otherCrewId = target ? crews_[target->first].crewId : StableId{};
                event.lap = crew.lap;
                event.lane = static_cast<std::uint32_t>(static_cast<std::int64_t>(crew.lane) + intent.aggression->side);
                event.reason = "cut";
                event.actorId = actors_[crew.driver].characterId;
                emit(event);
            }
        } else if (intent.aggression) {
            crew.pendingAggression = intent.aggression;
        }
        if (!crew.decisionDue && d.situation && !intent.laneChange) crew.retryAtTick = tick_ + retryTicks;
        crew.decisionDue = false;
        ++crew.decisions;
    }
    answers_.clear();
    std::vector<bool> decided(crews_.size(), false);
    for (const auto& d : due) decided[d.index] = true;
    horseInitiatives(t0Us, decided);
    return true;
}

void RaceSession::horseInitiatives(std::int64_t t0Us, const std::vector<bool>& decided) {
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        auto& crew = crews_[i];
        if (decided[i] || crew.status != CrewStatus::racing || crew.riderless || crew.controlLostUntilUs >= 0) continue;
        std::optional<DecisionContext> context;
        const auto near = neighbours(crew);
        bool any = false;
        for (const auto h : crew.horses) {
            auto& horse = actors_[h];
            if (horse.incapacitated) continue;
            HorseInitiativeCheck check;
            check.frame = frame(t0Us, 0);
            check.crew = checkCrew(crew);
            check.horseId = horse.characterId;
            check.fear = horse.states.fear;
            check.excitement = horse.states.excitement;
            check.pain = horse.states.pain;
            check.staminaShare = horse.profile.maxStamina > 0.0 ? horse.profile.stamina / horse.profile.maxStamina : 0.0;
            check.rivalCloseness = std::max(closeness(near.aheadGap), closeness(near.behindGap));
            check.hazardNear = hazardAhead(crew).has_value() || closedAhead(crew);
            check.sinceLastDecisionUs = horse.lastDecisionUs ? t0Us - *horse.lastDecisionUs : std::numeric_limits<std::int64_t>::max();
            if (!checks_->horseInitiative(check).decides) continue;
            if (!context) context = contextFor(i, hazardAhead(crew));
            auto evals = evaluateAll(*catalog_, ActorRole::horse, situationFor(crew, h, *context, false));
            auto stream = makeStream(input_.seed, RngDomain::horseInitiative, horse.characterId, horse.ownDecisions);
            const auto pick = softmaxChoose(evals, options_.horseTemperature, stream.nextUnit());
            ++horse.ownDecisions;
            horse.lastDecisionUs = t0Us;
            if (pick >= evals.size()) continue;
            HorseReaction reaction;
            horse.lastAction = evals[pick].actionId;
            if (const auto* action = findAction(*catalog_, horse.lastAction, ActorRole::horse))
                for (const auto& e : action->effects) {
                    if (e.kind == EffectKind::horsePace) reaction.pace = e.value;
                    if (e.kind == EffectKind::horseRefuseRisky) reaction.refuseRisky = true;
                    if (e.kind == EffectKind::horsePanic) reaction.panic = true;
                }
            horse.reaction = reaction;
            RaceEvent event;
            event.type = EventType::horse_initiative;
            event.timeUs = t0Us;
            event.crewId = crew.crewId;
            event.lap = crew.lap;
            event.lane = crew.lane;
            event.reason = horse.lastAction;
            event.actorId = horse.characterId;
            emit(event);
            if (options_.trace)
                traces_.push_back({tick_, crew.crewId, horse.characterId, ActorRole::horse, std::move(evals), horse.lastAction, false});
            any = true;
        }
        if (!any) continue;
        // The horses' new reactions against the driver's last intent; no lane
        // change is started or refused here.
        CrewDynamicsInput dynamics;
        dynamics.driverTargetSpeedMps = crew.driverTargetSpeed;
        dynamics.crewTopSpeedMps = crew.capability.topSpeedMps;
        dynamics.coordination = crew.capability.coordination;
        for (const auto h : crew.horses) dynamics.horses.push_back(actors_[h].reaction);
        const auto outcome = formulas_->crewDynamics(dynamics);
        if (std::isfinite(outcome.targetSpeedMps)) crew.intentSpeed = std::clamp(outcome.targetSpeedMps, 0.0, rules_.maxSpeedMps);
        if (outcome.panic && !crew.panic) {
            RaceEvent event;
            event.type = EventType::horse_panicked;
            event.timeUs = t0Us;
            event.crewId = crew.crewId;
            event.lap = crew.lap;
            event.lane = crew.lane;
            emit(event);
        }
        crew.panic = outcome.panic;
    }
}

std::optional<std::pair<std::size_t, std::int32_t>> RaceSession::rivalBeside(const Crew& crew) const {
    // The nearest racing crew whose body overlaps this crew's along a
    // neighbour lane (inner side first on a tie, then crewId).
    std::optional<std::pair<std::size_t, std::int32_t>> best;
    double bestOffset = 0.0;
    for (const int side : {-1, 1}) {
        const auto laneSigned = static_cast<std::int64_t>(crew.lane) + side;
        if (laneSigned < 0 || laneSigned >= static_cast<std::int64_t>(track_.laneCount())) continue;
        const auto lane = static_cast<std::uint32_t>(laneSigned);
        const double lap = track_.lapLength(lane);
        const double self = positionOn(crew, lane);
        for (std::size_t j = 0; j < crews_.size(); ++j) {
            const auto& other = crews_[j];
            if (&other == &crew || other.status != CrewStatus::racing || !occupies(other, lane)) continue;
            const double d = positiveModulo(positionOn(other, lane) - self, lap);
            const bool overlaps = d < other.length || lap - d < crew.length;
            if (!overlaps) continue;
            const double offset = std::min(d, lap - d);
            if (!best || offset < bestOffset) {
                best = std::make_pair(j, static_cast<std::int32_t>(side));
                bestOffset = offset;
            }
        }
    }
    return best;
}

void RaceSession::resolveAggression(std::int64_t t0Us) {
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        auto& crew = crews_[i];
        if (!crew.pendingAggression) continue;
        const auto act = *crew.pendingAggression;
        crew.pendingAggression.reset();
        if (crew.status != CrewStatus::racing || crew.controlLostUntilUs >= 0) continue;
        const auto beside = rivalBeside(crew);
        if (!beside || beside->second != act.side) continue;  // The target is no longer alongside.
        const auto j = beside->first;
        auto& target = crews_[j];
        AggressionCheck check;
        const auto incident = ++incidents_;
        check.frame = frame(t0Us, incident);
        check.attacker = checkCrew(crew);
        check.target = checkCrew(target);
        check.kind = act.act == AggressionAct::press ? AggressionKind::press : AggressionKind::strike;
        ++crew.tickManoeuvres;
        const bool lands = checks_->aggression(check).lands;
        RaceEvent event;
        event.type = EventType::aggression;
        event.timeUs = t0Us;
        event.crewId = crew.crewId;
        event.otherCrewId = target.crewId;
        event.lap = crew.lap;
        event.lane = static_cast<std::uint32_t>(static_cast<std::int64_t>(crew.lane) + act.side);
        event.incidentId = incident;
        event.actorId = actors_[crew.driver].characterId;
        event.reason = act.act == AggressionAct::press ? (lands ? "press" : "press_avoided")
                                                       : (lands ? "strike" : "strike_avoided");
        emit(event);
        if (!lands) continue;
        if (act.act == AggressionAct::press) {
            ContactSeverityInput in;
            in.kind = ContactKind::side;
            in.hitterSpeedMps = crew.speed;
            in.hitSpeedMps = target.speed;
            in.fromSide = true;
            const double answer = formulas_->contactSeverity(in);
            const double severity = std::isfinite(answer) ? std::max(0.0, answer) : 0.0;
            contact(i, j, ContactKind::side, severity, t0Us, incident);
        } else {
            const double strength = static_cast<double>(actors_[crew.driver].profile.attributes.strength);
            auto hit = [&](std::size_t a) {
                auto& actor = actors_[a];
                auto next = formulas_->strikeImpact({&actor.profile, actor.states, strength});
                for (double* v : {&next.fear, &next.willToWin, &next.excitement, &next.pain})
                    *v = std::isfinite(*v) ? std::clamp(*v, 0.0, 100.0) : 0.0;
                actor.states = next;
            };
            hit(target.driver);
            for (const auto h : target.horses) hit(h);
            harm_.push_back({j, true, InjuryCause::strike, 0.0, target.speed, strength, incident});
        }
    }
}

void RaceSession::resolveHarm(std::int64_t atUs) {
    // In the order the harm happened; failures and injuries may add more
    // (a broken component wrecks the crew, which harms its actors).
    for (std::size_t k = 0; k < harm_.size(); ++k) {
        const Harm harm = harm_[k];
        auto& crew = crews_[harm.crew];
        if (harm.cause == InjuryCause::contact && crew.status == CrewStatus::racing && !crew.failedComponent) {
            const std::pair<ComponentProfile*, const char*> parts[] = {
                {&crew.frame, "frame"}, {&crew.runningGear, "running_gear"}, {&crew.harness, "harness"}};
            for (const auto& [part, name] : parts) {
                ComponentFailureCheck check;
                check.frame = frame(atUs, harm.incident);
                check.crew = checkCrew(crew);
                check.component = part->kind;
                check.condition = part->condition;
                if (!checks_->componentFailure(check).fails) continue;
                crew.failedComponent = part->kind;
                RaceEvent event;
                event.type = EventType::component_failed;
                event.timeUs = atUs;
                event.crewId = crew.crewId;
                event.lap = crew.lap;
                event.reason = name;
                event.incidentId = harm.incident;
                emit(event);
                wreckCrew(harm.crew, "component", harm.incident, atUs, CrewStatus::dnf, DnfReason::componentFailure, true,
                          harm.severity);
                break;
            }
        }
        if (harm.driverOnly) {
            injure(harm.crew, crew.driver, harm, atUs);
        } else {
            injure(harm.crew, crew.driver, harm, atUs);
            for (const auto h : crew.horses) injure(harm.crew, h, harm, atUs);
        }
    }
    harm_.clear();
}

void RaceSession::injure(std::size_t crewIndex, std::size_t actorIndex, const Harm& harm, std::int64_t atUs) {
    auto& crew = crews_[crewIndex];
    auto& actor = actors_[actorIndex];
    // A crew that finished or withdrew this tick is out of harm's way.
    if (actor.dead || crew.status == CrewStatus::finished || crew.status == CrewStatus::withdrawn) return;
    if (crew.status != CrewStatus::racing && !crew.wreck) return;  // Left the track riderless.
    // NaN counts as no risk; an infinite answer as the largest one.
    auto sane = [](double v) { return std::isnan(v) ? 0.0 : std::clamp(v, 0.0, 1e6); };
    InjuryRiskInput risk;
    risk.actor = &actor.profile;
    risk.cause = harm.cause;
    risk.severityMps = harm.severity;
    risk.speedMps = harm.speed;
    risk.attackerStrength = harm.attackerStrength;
    const double r = formulas_->injuryRisk(risk);
    InjuryCheck check;
    check.frame = frame(atUs, harm.incident);
    check.crew = checkCrew(crew);
    check.actorId = actor.characterId;
    check.role = actor.profile.role;
    check.cause = harm.cause;
    check.risk = sane(r);
    check.catalog = injuryCatalog_.get();
    const auto answer = checks_->injury(check);
    if (!answer.injuryId) return;
    const auto* injury = findInjury(*injuryCatalog_, *answer.injuryId);
    if (!injury || std::find(injury->roles.begin(), injury->roles.end(), actor.profile.role) == injury->roles.end())
        return;  // Not an injury this actor can take: ignored.
    actor.injuries.push_back({injury->injuryId, injury->severity});
    // Injuries compound, but a crew that is not incapacitated keeps moving.
    constexpr double injuryFloor = 0.2;
    actor.speedFactor = std::max(injuryFloor, actor.speedFactor * injury->speedFactor);
    actor.handlingFactor = std::max(injuryFloor, actor.handlingFactor * injury->handlingFactor);
    actor.states.pain = std::clamp(actor.states.pain + injury->pain, 0.0, 100.0);
    injuryFacts_.push_back({actor.characterId, crew.crewId, injury->injuryId, injury->severity, harm.incident, tick_});
    RaceEvent event;
    event.type = EventType::injury_sustained;
    event.timeUs = atUs;
    event.crewId = crew.crewId;
    event.lap = crew.lap;
    event.reason = injury->injuryId;
    event.incidentId = harm.incident;
    event.actorId = actor.characterId;
    emit(event);
    // Death by the chain of factors (FatalityRisk formula, FatalOutcome check).
    FatalityRiskInput chain;
    chain.actor = &actor.profile;
    chain.injuries = static_cast<std::uint32_t>(actor.injuries.size());
    for (const auto& [id, severity] : actor.injuries) chain.worstSeverity = std::max(chain.worstSeverity, severity);
    chain.wreck = crew.wreck;
    chain.speedMps = harm.speed;
    chain.pain = actor.states.pain;
    FatalOutcomeCheck fatal;
    fatal.frame = check.frame;
    fatal.crew = check.crew;
    fatal.actorId = actor.characterId;
    fatal.role = actor.profile.role;
    const double score = formulas_->fatalityRisk(chain);
    fatal.score = sane(score);
    const bool dies = checks_->fatalOutcome(fatal).fatal;
    if (dies) {
        actor.dead = true;
        actor.incapacitated = true;
        deathFacts_.push_back({actor.characterId, crew.crewId, harm.incident, tick_});
        event.type = EventType::actor_died;
        event.reason.clear();
        emit(event);
    } else if (injury->incapacitates && !actor.incapacitated) {
        actor.incapacitated = true;
        event.type = EventType::actor_incapacitated;
        event.reason = injury->injuryId;
        emit(event);
    } else {
        return;
    }
    // Without the driver the horses run on for a while and leave the track
    // (owner, 2026-12-22); without a horse the crew stops where it is, as debris.
    const bool horsesRun = std::none_of(crew.horses.begin(), crew.horses.end(),
                                        [&](std::size_t h) { return actors_[h].incapacitated; });
    if (crew.status == CrewStatus::racing && actorIndex == crew.driver && horsesRun) {
        if (!crew.riderless) becomeRiderless(crew, dies, atUs);
        else if (dies) crew.riderlessDnf = DnfReason::death;
    } else if (crew.status == CrewStatus::racing) {
        wreckCrew(crewIndex, "injury", harm.incident, atUs, CrewStatus::incapacitated,
                  dies ? DnfReason::death : crew.riderless ? crew.riderlessDnf : DnfReason::injury, false);
    } else if (dies && (crew.status == CrewStatus::dnf || crew.status == CrewStatus::incapacitated)) {
        crew.dnfReason = DnfReason::death;
    }
}

bool RaceSession::maybeStopRace(std::int64_t atUs) {
    std::uint32_t racing = 0, riderless = 0, outOfControl = 0, wrecks = 0;
    bool still = true;
    for (const auto& crew : crews_) {
        if (crew.wreck) ++wrecks;
        if (crew.status != CrewStatus::racing) continue;
        ++racing;
        if (crew.riderless) ++riderless;
        if (crew.controlLostUntilUs >= 0) ++outOfControl;
        // Out of control counts as standing when the crew does not move: it
        // may wait for a lane debris keeps taken (H1 review of generated
        // tracks: such a crew waited for ever and the race hit the tick guard).
        still = still && crew.speed == 0.0 && !crew.toLane;
    }
    if (!still || racing == 0) {
        stillSinceUs_.reset();
        return false;
    }
    if (!stillSinceUs_) stillSinceUs_ = atUs;
    RaceStoppageCheck check;
    check.frame = frame(atUs, 0);
    check.stillUs = atUs - *stillSinceUs_;
    check.racingCrews = racing;
    check.riderlessCrews = riderless;
    check.outOfControlCrews = outOfControl;
    check.wrecks = wrecks;
    if (!checks_->raceStoppage(check).stop) return false;
    for (auto& crew : crews_) {
        if (crew.status != CrewStatus::racing) continue;
        crew.status = CrewStatus::dnf;
        crew.dnfReason = crew.riderless ? crew.riderlessDnf : DnfReason::raceStopped;
        crew.riderless = false;
        crew.speed = 0.0;
        crew.pendingChange.reset();
        crew.pendingAggression.reset();
    }
    result_ = RaceResult::stoppedByCrash;
    RaceEvent event;
    event.type = EventType::race_stopped;
    event.timeUs = atUs;
    event.reason = "crash";
    emit(event);
    return true;
}

void RaceSession::becomeRiderless(Crew& crew, bool died, std::int64_t atUs) {
    crew.riderless = true;
    crew.riderlessSinceUs = atUs;
    crew.riderlessSpeedAtLoss = crew.speed;
    crew.riderlessDnf = died ? DnfReason::death : DnfReason::injury;
    crew.pendingChange.reset();
    crew.pendingAggression.reset();
    crew.retryAtTick.reset();
    crew.decisionDue = false;
    crew.controlFocus = 0.0;
    RaceEvent event;
    event.type = EventType::crew_riderless;
    event.timeUs = atUs;
    event.crewId = crew.crewId;
    event.lap = crew.lap;
    event.lane = crew.lane;
    event.reason = died ? "death" : "injury";
    event.actorId = actors_[crew.driver].characterId;
    emit(event);
}

void RaceSession::runRiderless(std::int64_t atUs) {
    for (auto& crew : crews_) {
        if (crew.status != CrewStatus::racing || !crew.riderless) continue;
        RiderlessRunInput run;
        run.speedAtLossMps = crew.riderlessSpeedAtLoss;
        run.crewTopSpeedMps = crew.capability.topSpeedMps;
        for (const auto h : crew.horses) run.horseFear += actors_[h].states.fear;
        if (!crew.horses.empty()) run.horseFear /= static_cast<double>(crew.horses.size());
        run.elapsedSeconds = static_cast<double>(atUs - crew.riderlessSinceUs) / 1e6;
        if (formulas_->riderlessRun(run).leaveTrack) leaveTrack(crew, atUs);
    }
}

void RaceSession::leaveTrack(Crew& crew, std::int64_t atUs, std::vector<RaceEvent>* facts) {
    crew.status = CrewStatus::incapacitated;
    crew.dnfReason = crew.riderlessDnf;
    crew.speed = 0.0;
    crew.toLane.reset();
    crew.changeElapsedUs = 0;
    crew.driftLane.reset();
    crew.controlLostUntilUs = -1;
    crew.waitingForLane = false;
    crew.fallingBehind.reset();
    crew.regainContacted.reset();
    crew.pendingChange.reset();
    crew.pendingAggression.reset();
    RaceEvent event;
    event.type = EventType::crew_left_track;
    event.timeUs = atUs;
    event.crewId = crew.crewId;
    event.lap = crew.lap;
    event.lane = crew.lane;
    event.reason = "riderless";
    if (facts) facts->push_back(std::move(event));
    else emit(std::move(event));
}

void RaceSession::updateRaceStates() {
    const double seconds = input_.tickDurationUs / 1e6;
    for (auto& crew : crews_) {
        if (crew.status != CrewStatus::racing) continue;
        const auto near = neighbours(crew);
        RaceStateUpdateInput in;
        in.seconds = seconds;
        in.contactSeverityMps = crew.tickSeverity;
        in.outOfControl = crew.controlLostUntilUs >= 0;
        in.hazardNear = hazardAhead(crew).has_value() || closedAhead(crew);
        in.rivalCloseness = std::max(closeness(near.aheadGap), closeness(near.behindGap));
        in.leading = leadingShare(crew);
        in.lastLap = crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps);
        auto update = [&](std::size_t index) {
            auto& actor = actors_[index];
            in.actor = &actor.profile;
            in.current = actor.states;
            in.staminaShare = actor.profile.maxStamina > 0.0 ? actor.profile.stamina / actor.profile.maxStamina : 0.0;
            auto next = formulas_->raceStateUpdate(in);
            for (double* v : {&next.fear, &next.willToWin, &next.excitement, &next.pain})
                *v = std::isfinite(*v) ? std::clamp(*v, 0.0, 100.0) : 0.0;
            actor.states = next;
        };
        update(crew.driver);
        for (const auto h : crew.horses) update(h);
    }
}

Checkpoint RaceSession::checkpoint() const {
    Checkpoint cp;
    cp.raceId = input_.raceId;
    cp.inputFingerprint = fingerprint(input_);
    cp.rulesFingerprint = fingerprint(rules_);
    cp.catalogFingerprint = fingerprint(*catalog_);
    cp.injuriesFingerprint = fingerprint(*injuryCatalog_);
    cp.policyId = policy_->policyId();
    cp.settingsId = settingsId();
    cp.tick = tick_;
    cp.inTick = midTick_;
    cp.journal = journal_;
    cp.pendingSignals = signalQueue_;
    cp.digest = digest();
    cp.pendingDigest = pendingDigest();
    return cp;
}

std::string RaceSession::settingsId() const {
    return "checks=" + checks_->checksId() + ";formulas=" + formulas_->formulasId() + ";horseTemperature=" +
           std::to_string(std::bit_cast<std::uint64_t>(options_.horseTemperature));
}

// The race digest leaves out what waits to take effect: the answers given in
// a paused tick and the accepted signals. A checkpoint carries them here.
std::uint64_t RaceSession::pendingDigest() const {
    std::string text = midTick_ ? "in;" : "between;";
    for (const auto& [crewId, action] : answers_) text += "a:" + std::to_string(crewId.size()) + ':' + crewId + action + ';';
    for (const auto& c : signalQueue_)
        text += "s:" + std::to_string(c.tick) + ':' + std::to_string(c.crewId.size()) + ':' + c.crewId + c.value + ';';
    return stableHash(text);
}

CreateResult RaceSession::resume(RaceInput input, Ruleset rules, SessionPorts ports, const Checkpoint& cp) {
    auto created = create(std::move(input), std::move(rules), std::move(ports));
    if (!created.session) return created;
    auto& s = *created.session;
    auto mismatch = [&](const char* field, std::string message) {
        created.issues.push_back({IssueCode::checkpointMismatch, field, std::move(message)});
    };
    if (cp.schemaVersion != checkpoint_schema_version) mismatch("schemaVersion", "unsupported checkpoint schema");
    if (cp.raceId != s.input_.raceId) mismatch("raceId", "another race");
    if (cp.inputFingerprint != fingerprint(s.input_)) mismatch("inputFingerprint", "the input differs");
    if (cp.rulesFingerprint != fingerprint(s.rules_)) mismatch("rulesFingerprint", "the ruleset differs");
    if (cp.catalogFingerprint != fingerprint(*s.catalog_)) mismatch("catalogFingerprint", "the action catalogue differs");
    if (cp.injuriesFingerprint != fingerprint(*s.injuryCatalog_)) mismatch("injuriesFingerprint", "the injury catalogue differs");
    if (cp.policyId != s.policy_->policyId()) mismatch("policyId", "the policy differs");
    if (cp.settingsId != s.settingsId()) mismatch("settingsId", "the checks, formulas or session options differ");
    if (created.issues.empty()) {
        const auto replay = replayJournal(s, cp.journal, ReplayStop{cp.tick, cp.inTick});
        if (!replay.ok || replay.unused != 0)
            mismatch("journal", "the journal does not bring the race back to the checkpoint");
    }
    if (created.issues.empty()) {
        // Restored as they were accepted: a signal for a crew that stopped
        // racing since then is dropped at the next tick start, as in the
        // uninterrupted race, so it is not submitted again here.
        const auto due = cp.inTick ? cp.tick + 1 : cp.tick;
        for (const auto& signal : cp.pendingSignals) {
            const bool known = std::any_of(s.crews_.begin(), s.crews_.end(),
                                           [&](const Crew& c) { return c.crewId == signal.crewId; });
            const bool valid = signal.value == "push" || signal.value == "hold" || signal.value == "careful" ||
                               signal.value == "none" || signal.value == "withdraw";
            if (signal.kind != CommandKind::signal || !known || !valid || signal.tick != due) {
                mismatch("pendingSignals", "not a pending signal of this race at this tick");
                break;
            }
            s.signalQueue_.push_back(signal);
        }
    }
    if (created.issues.empty() && s.digest() != cp.digest)
        mismatch("digest", "the re-run state differs (another build profile, formulas or checks?)");
    if (created.issues.empty() && s.pendingDigest() != cp.pendingDigest)
        mismatch("pendingDigest", "the answers or signals waiting at the checkpoint differ");
    if (!created.issues.empty()) created.session.reset();
    return created;
}

void RaceSession::journalAdd(PlayerCommand command) {
    // Kept in tick order (stable): a signal sent while waiting at tick t applies
    // at t + 1 and goes after the answers of tick t that follow it.
    const auto at = std::upper_bound(journal_.begin(), journal_.end(), command.tick,
                                     [](std::uint64_t tick, const PlayerCommand& c) { return tick < c.tick; });
    journal_.insert(at, std::move(command));
}

SubmitResult RaceSession::submit(PlayerCommand command) {
    auto reject = [](CommandRejection why, std::string message) {
        return SubmitResult{false, why, std::move(message)};
    };
    if (status_ == SessionStatus::completed || status_ == SessionStatus::faulted || status_ == SessionStatus::aborted)
        return reject(CommandRejection::sessionOver, "the race is over");
    const auto crew = std::find_if(crews_.begin(), crews_.end(), [&](const Crew& c) { return c.crewId == command.crewId; });
    if (crew == crews_.end()) return reject(CommandRejection::unknownCrew, "no crew " + command.crewId);
    if (crew->status != CrewStatus::racing) return reject(CommandRejection::crewNotRacing, "the crew is not racing");
    if (command.kind == CommandKind::action && midTick_ && answers_.count(command.crewId))
        return reject(CommandRejection::alreadyAnswered, "this decision is answered");
    if (command.kind == CommandKind::signal) {
        if (command.value != "push" && command.value != "hold" && command.value != "careful" && command.value != "none" &&
            command.value != "withdraw")
            return reject(CommandRejection::unknownSignal, "signals are push, hold, careful, none, withdraw");
        // Applies from the next tick that starts: this one if none is in progress.
        command.tick = midTick_ ? tick_ + 1 : tick_;
        signalQueue_.push_back(std::move(command));
        return {true, CommandRejection::none, {}};
    }
    if (status_ != SessionStatus::waiting_for_input) return reject(CommandRejection::notWaiting, "no decision is pending");
    const auto pending = std::find_if(pending_.begin(), pending_.end(),
                                      [&](const PendingDecision& p) { return p.crewId == command.crewId; });
    if (pending == pending_.end()) return reject(CommandRejection::noDecisionPending, "this crew has no pending decision");
    if (answers_.count(command.crewId)) return reject(CommandRejection::alreadyAnswered, "this decision is answered");
    const auto* action = findAction(*catalog_, command.value);
    if (!action) return reject(CommandRejection::unknownAction, "no action " + command.value + " in the catalogue");
    if (action->actor != ActorRole::driver) return reject(CommandRejection::horseAction, "horses choose their own actions");
    for (const auto& option : pending->options)
        if (option.actionId == command.value && !option.available)
            return reject(CommandRejection::actionUnavailable,
                          "requirement does not hold: " + std::string(option.failed ? toString(*option.failed) : "unknown"));
    answers_[command.crewId] = command.value;
    command.tick = tick_;
    journalAdd(std::move(command));
    const bool all = std::all_of(pending_.begin(), pending_.end(),
                                 [&](const PendingDecision& p) { return answers_.count(p.crewId) != 0; });
    if (all) status_ = SessionStatus::running;
    return {true, CommandRejection::none, {}};
}

// CrewCapability (P3) from the actors' state at the start of the tick.
void RaceSession::refreshCapabilities() {
    for (auto& crew : crews_) {
        if (crew.status != CrewStatus::racing) continue;
        auto& input = capabilityInput_;
        input.horses.clear();
        input.horseProfiles.clear();
        input.category = crew.category;
        for (const auto h : crew.horses) {
            HorseCapabilityInput horse;
            horse.horse = &actors_[h].profile;
            horse.baseTopSpeedMps = rules_.horseTopSpeedMps;
            horse.baseAccelerationMps2 = rules_.accelerationMps2;
            auto capability = formulas_->horseCapability(horse);
            capability.topSpeedMps *= actors_[h].speedFactor;          // Injuries (P5).
            capability.accelerationMps2 *= actors_[h].speedFactor;
            input.horses.push_back(capability);
            input.horseProfiles.push_back(&actors_[h].profile);
        }
        input.driver = &actors_[crew.driver].profile;
        input.frame = &crew.frame;
        input.runningGear = &crew.runningGear;
        input.harness = &crew.harness;
        auto capability = formulas_->crewCapability(input);
        // A spent driver: a serious penalty to everything (ExhaustionPenalty).
        const auto& driver = actors_[crew.driver].profile;
        // Without a driver (riderless) there is no driver to tire.
        const double driverShare = crew.riderless ? 1.0 : driver.maxStamina > 0.0 ? driver.stamina / driver.maxStamina : 0.0;
        const auto penalty = formulas_->exhaustionPenalty({driverShare});
        auto factor = [](double f) { return std::isfinite(f) ? std::clamp(f, 0.0, 1.0) : 1.0; };
        capability.topSpeedMps *= factor(penalty.topSpeedFactor);
        capability.accelerationMps2 *= factor(penalty.accelerationFactor);
        capability.handling *= factor(penalty.handlingFactor);
        capability.coordination *= factor(penalty.coordinationFactor);
        crew.driverExhausted = driverShare <= 0.0;
        // Safe ranges: speed within the hard guard, a small positive acceleration
        // so that a crew can always move off, handling positive.
        auto finite = [](double v, double fallback) { return std::isfinite(v) ? v : fallback; };
        // A non-finite answer keeps the last good value.
        const auto& last = crew.capability;
        capability.topSpeedMps = std::clamp(finite(capability.topSpeedMps, last.topSpeedMps), 0.0, rules_.maxSpeedMps);
        capability.accelerationMps2 = std::clamp(finite(capability.accelerationMps2, last.accelerationMps2), 0.1, rules_.brakingMps2 * 4.0);
        // Control focus multiplies the formula's handling; the fallback for a
        // non-finite answer is the last unfocused value, so focus never compounds.
        double injured = actors_[crew.driver].handlingFactor;
        for (const auto h : crew.horses) injured *= actors_[h].handlingFactor;
        crew.unfocusedHandling = std::clamp(finite(capability.handling * injured, crew.unfocusedHandling), 0.05, 4.0);
        capability.handling = std::clamp(crew.unfocusedHandling * (1.0 + crew.controlFocus), 0.05, 4.0);
        capability.coordination = std::clamp(finite(capability.coordination, last.coordination), 0.0, 1.0);
        crew.capability = capability;
    }
}

// StaminaUse (P3): from the actual motion of the tick, for the driver and each horse.
void RaceSession::spendStamina(Crew& crew, double startSpeed, double endSpeed, double distance, double seconds) {
    for (std::size_t m = crew.riderless ? 1 : 0; m <= crew.horses.size(); ++m) {  // No driver at the reins when riderless.
        auto& profile = actors_[m == 0 ? crew.driver : crew.horses[m - 1]].profile;
        StaminaUseInput input;
        input.actor = &profile;
        input.startSpeedMps = startSpeed;
        input.endSpeedMps = endSpeed;
        input.distanceMeters = distance;
        input.seconds = seconds;
        input.crewTopSpeedMps = crew.capability.topSpeedMps;
        input.horsesInCrew = static_cast<std::uint32_t>(crew.horses.size());
        if (m == 0) {
            input.manoeuvres = crew.tickManoeuvres;
            input.outOfControl = crew.controlLostUntilUs >= 0;
        }
        const double used = formulas_->staminaUse(input);
        if (std::isfinite(used)) profile.stamina = std::clamp(profile.stamina - std::max(0.0, used), 0.0, profile.maxStamina);
    }
}

// ComponentWear (P3): each component of a crew in a contact.
void RaceSession::wearComponents(Crew& crew, ContactKind kind, bool ranIn, double severity) {
    for (auto* component : {&crew.frame, &crew.runningGear, &crew.harness}) {
        ComponentWearInput input;
        input.component = component;
        input.contact = kind;
        input.ranIn = ranIn;
        input.severityMps = severity;
        const double next = formulas_->componentWear(input);
        if (std::isfinite(next)) component->condition = std::clamp(next, 0.0, component->condition);
    }
}

void RaceSession::classify() {
    std::vector<Crew*> finished;
    for (auto& crew : crews_)
        if (crew.status == CrewStatus::finished) finished.push_back(&crew);
    std::sort(finished.begin(), finished.end(), [](const Crew* a, const Crew* b) {
        if (*a->finishTimeUs != *b->finishTimeUs) return *a->finishTimeUs < *b->finishTimeUs;
        return a->crewId < b->crewId;
    });
    std::int64_t groupTime = 0;
    std::uint32_t groupPlace = 0;
    for (std::size_t i = 0; i < finished.size(); ++i) {
        const auto time = *finished[i]->finishTimeUs;
        if (i == 0 || time - groupTime >= static_cast<std::int64_t>(rules_.finishTieUs)) {
            groupTime = time;
            groupPlace = static_cast<std::uint32_t>(i + 1);
        }
        finished[i]->place = groupPlace;
    }
}

RaceView RaceSession::view() const {
    RaceView view;
    view.tick = tick_;
    view.timeUs = static_cast<std::int64_t>(tick_) * input_.tickDurationUs;
    view.status = status_;
    for (const auto& crew : crews_) {
        CrewView c;
        c.crewId = crew.crewId;
        c.status = crew.status;
        c.lap = crew.lap;
        c.sectionIndex = crew.section;
        c.sectionId = track_.section(crew.section).sectionId;
        c.sectionFraction = crew.fraction;
        c.lane = crew.lane;
        c.targetLane = crew.toLane;
        c.laneChangeProgress = changeProgress(crew);
        c.driftLane = crew.driftLane;
        c.controlLost = crew.controlLostUntilUs >= 0;
        c.wreck = crew.wreck;
        c.speedMps = crew.speed;
        c.progressMeters = progressOf(crew);
        c.blocked = crew.blocked;
        c.finishTimeUs = crew.finishTimeUs;
        c.place = crew.place;
        c.topSpeedMps = crew.capability.topSpeedMps;
        c.accelerationMps2 = crew.capability.accelerationMps2;
        c.handling = crew.capability.handling;
        c.coordination = crew.capability.coordination;
        auto actorView = [&](std::size_t index) {
            const auto& a = actors_[index];
            ActorView v{a.characterId, a.profile.role, a.profile.stamina, a.profile.maxStamina, a.states, a.lastAction, {}, a.incapacitated, a.dead};
            for (const auto& [id, severity] : a.injuries) v.injuries.push_back(id);
            return v;
        };
        c.actors.push_back(actorView(crew.driver));
        for (const auto h : crew.horses) c.actors.push_back(actorView(h));
        c.frameCondition = crew.frame.condition;
        c.runningGearCondition = crew.runningGear.condition;
        c.harnessCondition = crew.harness.condition;
        c.player = crew.player;
        c.actionId = crew.actionId;
        c.signal = crew.signal;
        c.panic = crew.panic;
        c.controlFocus = crew.controlFocus;
        c.driverExhausted = crew.driverExhausted;
        c.riderless = crew.riderless;
        view.crews.push_back(std::move(c));
    }
    return view;
}

std::vector<RaceEvent> RaceSession::events(std::uint64_t afterSequence) const {
    if (afterSequence >= events_.size()) return {};
    return {events_.begin() + static_cast<std::ptrdiff_t>(afterSequence), events_.end()};
}

std::uint64_t RaceSession::digest() const {
    Digest d;
    d.add(static_cast<std::uint64_t>(tick_));
    d.add(static_cast<std::uint64_t>(status_));
    d.add(static_cast<std::uint64_t>(fault_));
    d.add(static_cast<std::uint64_t>(result_));
    d.add(static_cast<std::uint64_t>(stillSinceUs_.value_or(-1)));
    for (const auto& crew : crews_) {
        d.add(crew.crewId);
        d.add(static_cast<std::uint64_t>(static_cast<std::int64_t>(crew.lap)));
        d.add(static_cast<std::uint64_t>(crew.section));
        d.add(crew.fraction);
        d.add(static_cast<std::uint64_t>(crew.lane));
        d.add(crew.speed);
        d.add(static_cast<std::uint64_t>(crew.status));
        d.add(static_cast<std::uint64_t>(crew.finishTimeUs.value_or(-1)));
        d.add(static_cast<std::uint64_t>(crew.place.value_or(0)));
        d.add(static_cast<std::uint64_t>(crew.toLane.value_or(0xffffffffu)));
        d.add(static_cast<std::uint64_t>(crew.changeElapsedUs));
        d.add(static_cast<std::uint64_t>(crew.changeAttempts));
        d.add(static_cast<std::uint64_t>(crew.driftLane.value_or(0xffffffffu)));
        d.add(static_cast<std::uint64_t>(crew.controlLostUntilUs));
        // ADR-0029 state, only when set (older digests stay the same).
        if (crew.waitingForLane || crew.fallingBehind || crew.regainContacted) {
            d.add(static_cast<std::uint64_t>(crew.waitingForLane));
            d.add(static_cast<std::uint64_t>(crew.fallingBehind.value_or(0xffffffffu)));
            d.add(static_cast<std::uint64_t>(crew.regainContacted.value_or(0xffffffffu)));
        }
        d.add(static_cast<std::uint64_t>(crew.wreck));
        d.add(static_cast<std::uint64_t>(crew.dnfReason));
        d.add(crew.length);
        d.add(static_cast<std::uint64_t>(crew.changeMode));
        d.add(crew.controlSeverity);
        d.add(static_cast<std::uint64_t>(crew.controlLostAtUs));
        d.add(crew.controlSpeedAtLoss);
        d.add(crew.manoeuvres);
        d.add(static_cast<std::uint64_t>(crew.controlIncident));
        d.add(crew.intentSpeed);
        d.add(static_cast<std::uint64_t>(crew.retryAtTick.value_or(~0ULL)));
        d.add(static_cast<std::uint64_t>(crew.decisionDue));
        d.add(static_cast<std::uint64_t>(crew.blocked));
        d.add(static_cast<std::uint64_t>(crew.wasBlocked));
        d.add(crew.frame.condition);
        d.add(crew.runningGear.condition);
        d.add(crew.harness.condition);
        d.add(crew.capability.topSpeedMps);
        d.add(crew.capability.accelerationMps2);
        d.add(crew.capability.handling);
        d.add(crew.actionId);
        d.add(crew.decisions);
        d.add(static_cast<std::uint64_t>(crew.driverExhausted));
        d.add(static_cast<std::uint64_t>(crew.failedComponent ? static_cast<int>(*crew.failedComponent) + 1 : 0));
        d.add(crew.controlFocus);
        d.add(crew.signal.value_or("-"));
        d.add(static_cast<std::uint64_t>(crew.panic));
        d.add(crew.driverTargetSpeed);
        d.add(static_cast<std::uint64_t>(crew.riderless));
        d.add(static_cast<std::uint64_t>(crew.riderlessSinceUs));
        d.add(crew.riderlessSpeedAtLoss);
        d.add(static_cast<std::uint64_t>(crew.riderlessDnf));
    }
    for (const auto& actor : actors_) {
        d.add(actor.characterId);
        d.add(actor.profile.stamina);
        d.add(actor.states.fear);
        d.add(actor.states.willToWin);
        d.add(actor.states.excitement);
        d.add(actor.states.pain);
        d.add(actor.lastAction);
        d.add(static_cast<std::uint64_t>(actor.injuries.size()));
        for (const auto& [id, severity] : actor.injuries) d.add(id);
        d.add(actor.speedFactor);
        d.add(actor.handlingFactor);
        d.add(static_cast<std::uint64_t>(actor.incapacitated));
        d.add(static_cast<std::uint64_t>(actor.dead));
        d.add(actor.reaction.pace);
        d.add(static_cast<std::uint64_t>(actor.reaction.refuseRisky));
        d.add(static_cast<std::uint64_t>(actor.reaction.panic));
        d.add(actor.ownDecisions);
        d.add(static_cast<std::uint64_t>(actor.lastDecisionUs.value_or(-1)));
    }
    d.add(static_cast<std::uint64_t>(events_.size()));
    for (const auto& e : events_) {
        d.add(static_cast<std::uint64_t>(e.type));
        d.add(static_cast<std::uint64_t>(e.timeUs));
        d.add(e.crewId);
        d.add(e.sectionId);
        d.add(static_cast<std::uint64_t>(static_cast<std::int64_t>(e.lap)));
        d.add(static_cast<std::uint64_t>(e.lane.value_or(0xffffffffu)));
        d.add(e.reason);
        d.add(e.otherCrewId);
        d.add(static_cast<std::uint64_t>(e.incidentId));
        d.add(e.severityMps);
        d.add(e.actorId);
        if (!e.obstacleId.empty()) d.add(e.obstacleId);  // ADR-0018; absent from older races.
    }
    d.add(static_cast<std::uint64_t>(incidents_));
    for (const auto& [key, counters] : touching_) {
        d.add(std::get<0>(key));
        d.add(std::get<1>(key));
        d.add(static_cast<std::uint64_t>(std::get<2>(key)));
        d.add(counters.first);
        d.add(counters.second);
    }
    for (const auto& [key, reacts] : narrowingReact_) {
        d.add(key.first);
        d.add(static_cast<std::uint64_t>(key.second));
        d.add(static_cast<std::uint64_t>(reacts));
    }
    for (const auto& [key, seen] : debrisSeen_) {
        d.add(key.first);
        d.add(key.second);
        d.add(static_cast<std::uint64_t>(seen));
    }
    for (const auto& [key, seen] : obstacleSeen_) {  // ADR-0018; empty in older races.
        d.add(std::get<0>(key));
        d.add(std::get<1>(key));
        d.add(static_cast<std::uint64_t>(static_cast<std::int64_t>(std::get<2>(key))));
        d.add(static_cast<std::uint64_t>(seen));
    }
    return d.value();
}

std::optional<RaceOutcome> RaceSession::outcome() const {
    if (status_ != SessionStatus::completed) return std::nullopt;
    RaceOutcome out;
    out.raceId = input_.raceId;
    out.inputRulesetId = input_.rulesetId;
    out.inputRulesetVersion = input_.rulesetVersion;
    out.rulesetId = rules_.rulesetId;
    out.rulesetVersion = rules_.rulesetVersion;
    out.seed = input_.seed;
    out.ticks = tick_;
    out.digest = digest();
    out.result = result_;
    for (const auto& crew : crews_)
        out.classification.push_back({crew.crewId, crew.status, crew.dnfReason, crew.place, crew.finishTimeUs});
    std::sort(out.classification.begin(), out.classification.end(),
              [](const ClassificationEntry& a, const ClassificationEntry& b) {
                  const auto pa = a.place.value_or(std::numeric_limits<std::uint32_t>::max());
                  const auto pb = b.place.value_or(std::numeric_limits<std::uint32_t>::max());
                  if (pa != pb) return pa < pb;
                  return a.crewId < b.crewId;
              });
    for (const auto& actor : actors_)
        out.actors.push_back({actor.characterId, actor.profile.stamina, actor.incapacitated, actor.dead});
    out.injuries = injuryFacts_;
    out.deaths = deathFacts_;
    for (const auto& crew : crews_)
        out.equipment.push_back({crew.crewId, crew.frame.condition, crew.runningGear.condition, crew.harness.condition,
                                 crew.failedComponent});
    std::sort(out.actors.begin(), out.actors.end(),
              [](const ActorFinal& a, const ActorFinal& b) { return a.characterId < b.characterId; });
    return out;
}

} // namespace chariot::race

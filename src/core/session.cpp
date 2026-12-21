#include "chariot/race/session.hpp"

#include "chariot/race/kinematics.hpp"
#include "chariot/race/random.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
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
        case EventType::faulted: return 5;
    }
    return 6;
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

RaceSession::RaceSession(RaceInput input, Ruleset rules, std::shared_ptr<const ICrewPolicy> policy)
    : input_(std::move(input)), rules_(std::move(rules)), policy_(std::move(policy)), track_(input_) {}

CreateResult RaceSession::create(RaceInput input, Ruleset rules,
                                 std::shared_ptr<const ICrewPolicy> policy) {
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
    if (!result.issues.empty()) return result;

    std::unique_ptr<RaceSession> session(new RaceSession(std::move(input), std::move(rules), std::move(policy)));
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
        crew.lane = entry.startLane;
        crew.length = length;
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
    result.session = std::move(session);
    return result;
}

bool RaceSession::occupies(const Crew& crew, std::uint32_t lane) const noexcept {
    return crew.lane == lane || (crew.toLane && *crew.toLane == lane);
}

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
        if (&other == &crew || other.status != CrewStatus::racing || !occupies(other, target)) continue;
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

void RaceSession::startLaneChanges(std::int64_t t0Us) {
    // All checks read the state at the start of the tick; starts are applied after.
    struct Start { std::size_t index; std::uint32_t target; };
    std::vector<Start> starts;
    const auto retryTicks = std::max<std::uint64_t>(1, (rules_.decisionRetryUs + input_.tickDurationUs - 1) /
                                                         input_.tickDurationUs);
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        auto& crew = crews_[i];
        if (!crew.pendingChange || crew.status != CrewStatus::racing || crew.toLane) continue;
        const auto request = *crew.pendingChange;
        crew.pendingChange.reset();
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
        if (request.direction == 0 || wanted < 0 || wanted >= static_cast<std::int64_t>(track_.laneCount())) {
            fail("no_lane");
            continue;
        }
        const auto target = static_cast<std::uint32_t>(wanted);
        failed.lane = target;
        if (!track_.laneOpen(crew.section, target)) {
            fail("lane_closed");
            continue;
        }
        if (request.mode == LaneChangeMode::careful && !hasRoom(crew, target)) {
            fail("no_room");
            continue;
        }
        auto stream = makeStream(input_.seed, RngDomain::laneChange, crew.crewId, crew.changeAttempts++);
        if (stream.nextUnit() >= rules_.laneChangeSuccessChance) {
            crew.speed *= rules_.laneChangeFailSpeedFactor;
            fail("failed");
            continue;
        }
        starts.push_back({i, target});
    }
    for (const auto& start : starts) {
        auto& crew = crews_[start.index];
        crew.toLane = start.target;
        crew.changeElapsedUs = 0;
        RaceEvent event;
        event.type = EventType::lane_change_started;
        event.timeUs = t0Us;
        event.crewId = crew.crewId;
        event.lap = crew.lap;
        event.lane = start.target;
        emit(event);
    }
}

double RaceSession::targetSpeed(const Crew& crew) const {
    const double dt = input_.tickDurationUs / 1e6;
    // While changing lanes the stricter corner limit of the two lanes applies.
    auto limitOn = [&](std::size_t section) {
        double limit = cornerSpeedLimit(track_.turnRadius(section, crew.lane), rules_.cornerLateralAccelMps2);
        if (crew.toLane)
            limit = std::min(limit, cornerSpeedLimit(track_.turnRadius(section, *crew.toLane), rules_.cornerLateralAccelMps2));
        return limit;
    };
    double v = std::min(crew.intentSpeed, rules_.maxSpeedMps);
    v = std::min(v, limitOn(crew.section));
    double distance = (1.0 - crew.fraction) * effectiveLength(crew, crew.section);
    const double horizon = rules_.maxSpeedMps * rules_.maxSpeedMps / (2.0 * rules_.brakingMps2) +
                           rules_.maxSpeedMps * dt;
    const std::size_t count = track_.sectionCount();
    const bool lastLap = crew.lap + 1 >= static_cast<std::int32_t>(input_.track.laps);
    for (std::size_t k = 1; k <= count && distance <= horizon; ++k) {
        const std::size_t next = (crew.section + k) % count;
        if (next == 0 && lastLap) break;  // Nothing after the finish line matters.
        const double limit = limitOn(next);
        if (std::isfinite(limit)) {
            const double usable = std::max(0.0, distance - crew.speed * dt);
            v = std::min(v, std::sqrt(limit * limit + 2.0 * rules_.brakingMps2 * usable));
        }
        distance += effectiveLength(crew, next);
    }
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
        tick();
        ++result.ticksAdvanced;
    }
    result.status = status_;
    return result;
}

void RaceSession::tick() {
    const std::int64_t dtUs = input_.tickDurationUs;
    const double dt = dtUs / 1e6;
    const std::int64_t t0Us = static_cast<std::int64_t>(tick_) * dtUs;
    if (status_ == SessionStatus::ready) {
        status_ = SessionStatus::running;
        emit(EventType::started, 0, {}, {}, 0);
        for (const auto& crew : crews_)  // Front row stands in section 0 at the start.
            if (crew.lap == 0)
                emit(EventType::section_entered, 0, crew.crewId, track_.section(crew.section).sectionId, 0);
    }

    // Stage 2: decisions from the common snapshot (pure policy, crewId order).
    for (auto& crew : crews_) {
        if (crew.status != CrewStatus::racing) continue;
        if (crew.retryAtTick && tick_ >= *crew.retryAtTick) {
            crew.decisionDue = true;
            crew.retryAtTick.reset();
        }
        if (!crew.decisionDue) continue;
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
        const auto intent = policy_->decide(context);
        const double wanted = intent.targetSpeedMps;
        crew.intentSpeed = std::isfinite(wanted) ? std::clamp(wanted, 0.0, rules_.maxSpeedMps) : 0.0;
        if (intent.laneChange && !crew.toLane) crew.pendingChange = intent.laneChange;
        crew.decisionDue = false;
    }

    // Stage 3: lane change attempts, judged from the same snapshot.
    startLaneChanges(t0Us);

    // Stage 4: proposed motion of every crew, no state changed yet.
    struct Plan {
        double target{};
        TickMotion motion;
        double distance{};
        double endSpeed{};
        double leaderMove{};  // How far this crew really moves, as seen by its follower.
        bool capped{};
    };
    std::vector<Plan> plans(crews_.size());
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        const auto& crew = crews_[i];
        if (crew.status != CrewStatus::racing) continue;
        auto& plan = plans[i];
        plan.target = targetSpeed(crew);
        plan.motion = integrateTick(crew.speed, plan.target, rules_.accelerationMps2, rules_.brakingMps2, dt);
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

    // Stage 5: a crew may not run into the crew ahead in any lane it occupies
    // (a changing crew occupies two). Order is by position on the lane circle,
    // starting at the crew with the most room. Caps only shrink moves, so the
    // passes repeat until nothing changes (a cap in one lane can tighten another).
    std::map<std::uint32_t, std::vector<std::size_t>> byLane;
    for (std::size_t i = 0; i < crews_.size(); ++i) {
        if (crews_[i].status != CrewStatus::racing) continue;
        byLane[crews_[i].lane].push_back(i);
        if (crews_[i].toLane) byLane[*crews_[i].toLane].push_back(i);
    }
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
        for (std::size_t step = 0; step < n; ++step) {
            const std::size_t k = (head + n - step) % n;
            const auto self = members[k];
            const auto leader = members[(k + 1) % n];
            const double leaderMove = step == 0 ? 0.0 : plans[leader].leaderMove;
            const double room = gapAhead(k) + leaderMove - crews_[leader].length - rules_.followGapMeters;
            auto& plan = plans[self];
            if (room < plan.distance) {
                plan.distance = std::max(0.0, room);
                plan.leaderMove = std::min(plan.leaderMove, plan.distance);
                plan.endSpeed = std::min(plan.endSpeed, step == 0 ? crews_[leader].speed : plans[leader].endSpeed);
                plan.capped = true;
                changed = true;
            }
        }
    }
    }

    // Stage 6: apply motion, crossings and finish; facts collected then ordered.
    std::vector<RaceEvent> facts;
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
            } else if (const auto t = timeToCover(crew.speed, plan.target, rules_.accelerationMps2,
                                                  rules_.brakingMps2, dt, covered)) {
                seconds = *t;
            }
            return t0Us + static_cast<std::int64_t>(std::llround(std::clamp(seconds, 0.0, dt) * 1e6));
        };
        double remaining = plan.distance;
        double covered = 0.0;
        while (remaining > 0.0) {
            const double length = effectiveLength(crew, crew.section);
            const double toEnd = (1.0 - crew.fraction) * length;
            if (remaining < toEnd) {
                crew.fraction = std::min(crew.fraction + remaining / length, std::nextafter(1.0, 0.0));
                break;
            }
            covered += toEnd;
            remaining -= toEnd;
            const auto atUs = crossingUs(covered);
            crew.fraction = 0.0;
            crew.section += 1;
            if (crew.section == track_.sectionCount()) {
                crew.section = 0;
                crew.lap += 1;
                if (crew.lap >= 1) fact(EventType::lap_completed, atUs, crew.crewId, {}, crew.lap);
                if (crew.lap >= static_cast<std::int32_t>(input_.track.laps)) {
                    crew.status = CrewStatus::finished;
                    crew.finishTimeUs = atUs;
                    fact(EventType::finish_crossed, atUs, crew.crewId, {}, crew.lap);
                    remaining = 0.0;
                    break;
                }
            }
            crew.decisionDue = true;
            fact(EventType::section_entered, atUs, crew.crewId, track_.section(crew.section).sectionId, crew.lap);
        }
        crew.speed = crew.status == CrewStatus::finished ? 0.0 : plan.endSpeed;
        crew.blocked = plan.capped;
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
    }
    std::stable_sort(facts.begin(), facts.end(), [](const RaceEvent& a, const RaceEvent& b) {
        if (a.timeUs != b.timeUs) return a.timeUs < b.timeUs;
        if (a.crewId != b.crewId) return a.crewId < b.crewId;
        return eventRank(a.type) < eventRank(b.type);
    });
    for (auto& f : facts) emit(std::move(f));

    const bool anyRacing = std::any_of(crews_.begin(), crews_.end(),
                                       [](const Crew& c) { return c.status == CrewStatus::racing; });
    if (!anyRacing) {
        classify();
        status_ = SessionStatus::completed;
        emit(EventType::completed, t0Us + dtUs, {}, {}, 0);
    } else if (tick_ + 1 >= input_.maxTicks) {
        status_ = SessionStatus::faulted;
        fault_ = FaultReason::tickGuard;
        emit(EventType::faulted, t0Us + dtUs, {}, {}, 0);
    }
    tick_ += 1;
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
        c.speedMps = crew.speed;
        c.progressMeters = crew.lap * track_.referenceLapLength() + track_.referenceSectionStart(crew.section) +
                           crew.fraction * track_.referenceLength(crew.section);
        c.blocked = crew.blocked;
        c.finishTimeUs = crew.finishTimeUs;
        c.place = crew.place;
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
    for (const auto& crew : crews_)
        out.classification.push_back({crew.crewId, crew.status, crew.place, crew.finishTimeUs});
    std::sort(out.classification.begin(), out.classification.end(),
              [](const ClassificationEntry& a, const ClassificationEntry& b) {
                  const auto pa = a.place.value_or(std::numeric_limits<std::uint32_t>::max());
                  const auto pb = b.place.value_or(std::numeric_limits<std::uint32_t>::max());
                  if (pa != pb) return pa < pb;
                  return a.crewId < b.crewId;
              });
    for (const auto& actor : input_.characters) out.actors.push_back({actor.characterId, actor.currentStamina});
    std::sort(out.actors.begin(), out.actors.end(),
              [](const ActorFinal& a, const ActorFinal& b) { return a.characterId < b.characterId; });
    return out;
}

} // namespace chariot::race

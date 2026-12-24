#include "chariot/race/replay.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <set>
#include <string>
#include <utility>

namespace chariot::race {
namespace {

class Fnv {
public:
    void add(std::uint64_t v) noexcept {
        for (int i = 0; i < 8; ++i) {
            h_ ^= (v >> (8 * i)) & 0xffu;
            h_ *= 0x100000001b3ULL;
        }
    }
    void add(std::int64_t v) noexcept { add(static_cast<std::uint64_t>(v)); }
    void add(double v) noexcept { add(std::bit_cast<std::uint64_t>(v)); }
    void add(bool v) noexcept { add(static_cast<std::uint64_t>(v)); }
    void add(const std::string& s) noexcept {
        add(static_cast<std::uint64_t>(s.size()));
        for (const char c : s) {
            h_ ^= static_cast<unsigned char>(c);
            h_ *= 0x100000001b3ULL;
        }
    }
    template<class E> void addEnum(E e) noexcept { add(static_cast<std::uint64_t>(e)); }
    [[nodiscard]] std::uint64_t value() const noexcept { return h_; }

private:
    std::uint64_t h_{0xcbf29ce484222325ULL};
};

} // namespace

std::uint64_t fingerprint(const RaceInput& in) {
    Fnv f;
    f.add(static_cast<std::uint64_t>(in.schemaVersion));
    f.add(in.raceId);
    f.add(in.rulesetId);
    f.add(static_cast<std::uint64_t>(in.rulesetVersion));
    f.add(in.seed);
    f.add(static_cast<std::uint64_t>(in.tickDurationUs));
    f.add(in.maxTicks);
    f.addEnum(in.category);
    f.add(in.track.trackId);
    f.add(static_cast<std::uint64_t>(in.track.laps));
    f.add(static_cast<std::uint64_t>(in.track.laneCount));
    f.add(static_cast<std::uint64_t>(in.track.sections.size()));
    for (const auto& s : in.track.sections) {
        f.add(s.sectionId);
        f.addEnum(s.kind);
        f.add(s.lengthMeters);
        f.add(static_cast<std::uint64_t>(s.laneCount));
        f.add(s.innerRadiusMeters);
        f.add(s.laneSpacingMeters);
        // Schema 5 (ADR-0018); only when set, so older inputs keep their fingerprint.
        if (s.roughness != 0.0 || !s.obstacles.empty()) {
            f.add(s.roughness);
            f.add(static_cast<std::uint64_t>(s.obstacles.size()));
            for (const auto& o : s.obstacles) {
                f.add(o.obstacleId);
                f.add(o.atFraction);
                f.add(static_cast<std::uint64_t>(o.lanes.size()));
                for (const auto lane : o.lanes) f.add(static_cast<std::uint64_t>(lane));
            }
        }
    }
    f.add(static_cast<std::uint64_t>(in.characters.size()));
    for (const auto& c : in.characters) {
        f.add(c.characterId);
        f.addEnum(c.role);
        f.add(c.currentStamina);
        f.add(c.maxStamina);
        const auto& a = c.attributes;
        for (const auto v : {a.strength, a.agility, a.endurance, a.temperament, a.intelligence, a.pride, a.will})
            f.add(static_cast<std::uint64_t>(v));
        f.add(static_cast<std::uint64_t>(c.skills.size()));
        for (const auto& [skill, level] : c.skills) {
            f.add(skill);
            f.add(static_cast<std::uint64_t>(level));
        }
        f.add(static_cast<std::uint64_t>(c.traits.size()));
        for (const auto& t : c.traits) f.add(t);
        // H3 (ADR-0025); only when set, so older inputs keep their fingerprint.
        if (a.tenderness != 3 || a.charisma != 3 || a.beauty != 3 || !c.worldview.isDefault()) {
            for (const auto v : {a.tenderness, a.charisma, a.beauty}) f.add(static_cast<std::uint64_t>(v));
            f.addEnum(c.worldview.others);
            f.addEnum(c.worldview.rules);
            f.addEnum(c.worldview.emotions);
        }
    }
    f.add(static_cast<std::uint64_t>(in.crews.size()));
    for (const auto& c : in.crews) {
        f.add(c.crewId);
        f.add(c.driverId);
        f.add(static_cast<std::uint64_t>(c.horseIds.size()));
        for (const auto& h : c.horseIds) f.add(h);
        f.add(static_cast<std::uint64_t>(c.startLane));
        f.add(static_cast<std::uint64_t>(c.startRow));
        f.add(c.frameTypeId);
        f.add(c.runningGearTypeId);
        f.add(c.harnessTypeId);
        f.addEnum(c.controlMode);
        f.add(c.plan.pace);
        f.add(static_cast<std::int64_t>(c.plan.risk));
    }
    f.add(static_cast<std::uint64_t>(in.componentTypes.size()));
    for (const auto& t : in.componentTypes) {
        f.add(t.typeId);
        f.addEnum(t.kind);
        f.add(static_cast<std::uint64_t>(t.parameters.size()));
        for (const auto& [name, value] : t.parameters) {
            f.add(name);
            f.add(value);
        }
    }
    f.add(static_cast<std::uint64_t>(in.relationships.size()));
    for (const auto& r : in.relationships) {
        f.add(r.fromId);
        f.add(r.toId);
        f.add(static_cast<std::int64_t>(r.affection));
        f.add(static_cast<std::int64_t>(r.trust));
        f.add(static_cast<std::int64_t>(r.respect));
    }
    return f.value();
}

std::uint64_t fingerprint(const Ruleset& r) {
    Fnv f;
    f.add(r.rulesetId);
    f.add(static_cast<std::uint64_t>(r.rulesetVersion));
    for (const double v : {r.maxSpeedMps, r.horseTopSpeedMps, r.accelerationMps2, r.brakingMps2, r.cornerLateralAccelMps2,
                           r.startRowGapMeters, r.followGapMeters, r.minContactSeverityMps, r.wreckLengthMeters,
                           r.obstacleLookaheadMeters})
        f.add(v);
    f.add(static_cast<std::uint64_t>(r.crewLengthMeters.size()));
    for (const double v : r.crewLengthMeters) f.add(v);
    f.add(static_cast<std::uint64_t>(r.finishTieUs));
    f.add(static_cast<std::uint64_t>(r.laneChangeDurationUs));
    f.add(static_cast<std::uint64_t>(r.decisionRetryUs));
    return f.value();
}

std::uint64_t fingerprint(const ActionCatalog& c) {
    Fnv f;
    f.add(c.catalogId);
    f.add(static_cast<std::uint64_t>(c.version));
    f.add(static_cast<std::uint64_t>(c.actions.size()));
    for (const auto& a : c.actions) {
        f.add(a.actionId);
        f.addEnum(a.actor);
        f.add(a.base);
        f.add(static_cast<std::uint64_t>(a.requirements.size()));
        for (const auto q : a.requirements) f.addEnum(q);
        f.add(static_cast<std::uint64_t>(a.factors.size()));
        for (const auto& x : a.factors) {
            f.addEnum(x.source);
            f.add(x.key);
            f.add(static_cast<std::int64_t>(x.weight));
            f.add(x.primary);
        }
        f.add(static_cast<std::uint64_t>(a.traitBonus.size()));
        for (const auto& [trait, bonus] : a.traitBonus) {
            f.add(trait);
            f.add(bonus);
        }
        f.add(static_cast<std::uint64_t>(a.effects.size()));
        for (const auto& e : a.effects) {
            f.addEnum(e.kind);
            f.add(e.value);
        }
    }
    return f.value();
}

std::uint64_t fingerprint(const InjuryCatalog& c) {
    Fnv f;
    f.add(c.catalogId);
    f.add(static_cast<std::uint64_t>(c.version));
    f.add(static_cast<std::uint64_t>(c.injuries.size()));
    for (const auto& i : c.injuries) {
        f.add(i.injuryId);
        f.add(static_cast<std::uint64_t>(i.severity));
        f.add(i.minRisk);
        f.add(static_cast<std::uint64_t>(i.roles.size()));
        for (const auto r : i.roles) f.addEnum(r);
        f.add(i.speedFactor);
        f.add(i.handlingFactor);
        f.add(i.pain);
        f.add(i.incapacitates);
    }
    return f.value();
}

ReplayResult replayJournal(RaceSession& session, const std::vector<PlayerCommand>& journal, std::optional<ReplayStop> stop) {
    ReplayResult result;
    std::size_t next = 0;
    auto submit = [&](std::size_t index) {
        const auto r = session.submit(journal[index]);
        if (!r.accepted && !result.rejectedAt) {
            result.rejectedAt = index;
            result.rejection = r;
        }
        return r.accepted;
    };
    auto finish = [&](bool ok) {
        result.unused = journal.size() - next;
        result.digest = session.digest();
        result.ok = ok && !result.rejectedAt && !result.missingAnswer && (stop || result.unused == 0);
        return result;
    };
    // Bounded by the race's own tick guard plus one pass per command.
    const std::uint64_t maxTicks = session.input().maxTicks;
    const std::uint64_t extra = journal.size() + 2;
    const std::uint64_t guard = maxTicks > ~std::uint64_t{0} - extra ? ~std::uint64_t{0} - 1 : maxTicks + extra;
    for (std::uint64_t step = 0; step <= guard; ++step) {
        const auto tick = session.currentTick();
        if (stop && tick == stop->tick) {
            if (!stop->inTick && !session.inTick()) return finish(true);
            if (stop->inTick && session.inTick()) {
                while (next < journal.size() && journal[next].tick == tick && journal[next].kind == CommandKind::action)
                    if (!submit(next++)) return finish(false);
                return finish(true);
            }
        }
        if (stop && tick > stop->tick) return finish(false);
        if (session.status() == SessionStatus::waiting_for_input) {
            bool any = false;
            while (next < journal.size() && journal[next].tick == tick && journal[next].kind == CommandKind::action) {
                if (!submit(next++)) return finish(false);
                any = true;
            }
            if (session.status() == SessionStatus::waiting_for_input) {
                result.missingAnswer = session.pendingDecisions().empty() ? StableId{} : session.pendingDecisions().front().crewId;
                return finish(false);
            }
            (void)any;
            continue;
        }
        if (session.status() != SessionStatus::ready && session.status() != SessionStatus::running) return finish(true);
        if (!session.inTick()) {
            if (next < journal.size() && journal[next].tick < tick) return finish(false);  // A command for a past tick.
            while (next < journal.size() && journal[next].tick == tick && journal[next].kind == CommandKind::signal)
                if (!submit(next++)) return finish(false);
        }
        session.advance(1);
    }
    return finish(false);
}

std::vector<BatchRace> runBatch(const BatchRequest& request) {
    std::vector<BatchRace> out;
    const bool players = std::any_of(request.input.crews.begin(), request.input.crews.end(),
                                     [](const CrewEntry& c) { return c.controlMode == ControlMode::player_driver; });
    for (const auto seed : request.seeds) {
        BatchRace race;
        race.seed = seed;
        if (players) {
            race.issues.push_back({IssueCode::invalidBatch, "crews", "a batch cannot answer player crews"});
            out.push_back(std::move(race));
            continue;
        }
        auto input = request.input;
        input.seed = seed;
        auto created = RaceSession::create(std::move(input), request.rules, request.ports ? request.ports() : SessionPorts{});
        if (!created.session) {
            race.issues = std::move(created.issues);
            out.push_back(std::move(race));
            continue;
        }
        auto& s = *created.session;
        while (s.status() == SessionStatus::ready || s.status() == SessionStatus::running) s.advance(s.input().maxTicks);
        race.status = s.status();
        race.fault = s.faultReason();
        race.digest = s.digest();
        race.outcome = s.outcome();
        out.push_back(std::move(race));
    }
    return out;
}

BatchSummary summarize(const std::vector<BatchRace>& races) {
    BatchSummary out;
    std::map<StableId, CrewSummary> crews;
    std::map<StableId, double> placeSum, timeSum;
    for (const auto& r : races) {
        ++out.races;
        if (!r.issues.empty()) { ++out.invalid; continue; }
        if (r.status == SessionStatus::faulted) ++out.faulted;
        if (!r.outcome) continue;
        ++out.completed;
        out.injuries += static_cast<std::uint32_t>(r.outcome->injuries.size());
        out.deaths += static_cast<std::uint32_t>(r.outcome->deaths.size());
        for (const auto& c : r.outcome->classification) {
            auto& s = crews[c.crewId];
            s.crewId = c.crewId;
            ++s.starts;
            if (c.place) {
                ++s.finishes;
                if (*c.place == 1) ++s.wins;
                if (*c.place <= 3) ++s.podiums;
                placeSum[c.crewId] += *c.place;
                timeSum[c.crewId] += c.finishTimeUs ? static_cast<double>(*c.finishTimeUs) / 1e6 : 0.0;
            } else {
                ++s.dnf[std::string(toString(c.dnfReason))];
            }
        }
    }
    for (auto& [id, s] : crews) {
        if (s.finishes > 0) {
            s.meanPlace = placeSum[id] / s.finishes;
            s.meanFinishSeconds = timeSum[id] / s.finishes;
        }
        out.crews.push_back(s);
    }
    return out;
}

} // namespace chariot::race

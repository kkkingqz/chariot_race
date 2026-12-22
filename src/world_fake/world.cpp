#include "chariot/world_fake/world.hpp"

#include <algorithm>
#include <utility>

namespace chariot::world_fake {

std::string_view toString(WorldError error) noexcept {
    switch (error) {
        case WorldError::none: return "none";
        case WorldError::unknownCharacter: return "unknown_character";
        case WorldError::deadCharacter: return "dead_character";
        case WorldError::alreadyReserved: return "already_reserved";
        case WorldError::reservationMissing: return "reservation_missing";
        case WorldError::staleRevision: return "stale_revision";
        case WorldError::invalidResult: return "invalid_result";
        case WorldError::conflict: return "conflict";
        case WorldError::downstreamFailure: return "downstream_failure";
    }
    return "unknown";
}

void FakeWorld::addCharacter(CharacterRecord record) {
    const auto id = record.characterId;
    state_.characters[id] = std::move(record);
}

const CharacterRecord* FakeWorld::character(const StableId& id) const {
    const auto it = state_.characters.find(id);
    return it == state_.characters.end() ? nullptr : &it->second;
}

WorldResult FakeWorld::edit(const StableId& id, double stamina) {
    const auto it = state_.characters.find(id);
    if (it == state_.characters.end()) return {WorldError::unknownCharacter, "no character " + id, false};
    it->second.stamina = std::clamp(stamina, 0.0, it->second.maxStamina);
    ++it->second.revision;
    ++revision_;
    return {};
}

std::optional<StableId> FakeWorld::reservedBy(const StableId& characterId) const {
    const auto it = reservations_.find(characterId);
    if (it == reservations_.end()) return std::nullopt;
    return it->second;
}

std::optional<Snapshot> FakeWorld::snapshot(const RaceDay& day, WorldResult* error) const {
    Snapshot snap;
    auto& in = snap.input;
    in.schemaVersion = race::input_schema_version_decisions;
    in.raceId = day.raceId;
    in.rulesetId = day.rulesetId;
    in.rulesetVersion = day.rulesetVersion;
    in.seed = day.seed;
    in.tickDurationUs = day.tickDurationUs;
    in.maxTicks = day.maxTicks;
    in.category = day.category;
    in.track = day.track;
    in.crews = day.crews;
    in.componentTypes = day.componentTypes;
    in.relationships = day.relationships;
    auto take = [&](const StableId& id) -> bool {
        const auto* c = character(id);
        if (!c) {
            if (error) *error = {WorldError::unknownCharacter, "no character " + id, false};
            return false;
        }
        if (c->dead) {
            if (error) *error = {WorldError::deadCharacter, id + " is dead", false};
            return false;
        }
        race::CharacterSnapshot s;
        s.characterId = c->characterId;
        s.role = c->role;
        s.currentStamina = c->stamina;
        s.maxStamina = c->maxStamina;
        s.attributes = c->attributes;
        s.skills = c->skills;
        s.traits = c->traits;
        in.characters.push_back(std::move(s));
        snap.revisions[id] = c->revision;
        return true;
    };
    for (const auto& crew : day.crews) {
        if (!take(crew.driverId)) return std::nullopt;
        for (const auto& h : crew.horseIds)
            if (!take(h)) return std::nullopt;
    }
    if (error) *error = {};
    return snap;
}

WorldResult FakeWorld::reserve(const Snapshot& snap) {
    for (const auto& [id, rev] : snap.revisions) {
        const auto* c = character(id);
        if (!c) return {WorldError::unknownCharacter, "no character " + id, false};
        if (c->revision != rev) return {WorldError::staleRevision, id + " changed since the snapshot", false};
        const auto by = reservedBy(id);
        if (by && *by != snap.input.raceId) return {WorldError::alreadyReserved, id + " is reserved by " + *by, false};
    }
    for (const auto& [id, rev] : snap.revisions) reservations_[id] = snap.input.raceId;
    return {};
}

WorldResult FakeWorld::abort(const StableId& raceId) {
    bool any = false;
    for (auto it = reservations_.begin(); it != reservations_.end();) {
        if (it->second == raceId) {
            it = reservations_.erase(it);
            any = true;
        } else {
            ++it;
        }
    }
    if (!any) return {WorldError::reservationMissing, "no reservation for " + raceId, false};
    return {};
}

WorldResult FakeWorld::commit(const Snapshot& snap, const race::RaceOutcome& outcome) {
    const auto& raceId = snap.input.raceId;
    // The test hook is spent by this call, whatever it returns.
    const auto failAt = std::exchange(failAt_, std::nullopt);
    // Idempotency first: a repeated delivery of the same result is a no-op.
    if (const auto it = applied_.find(raceId); it != applied_.end()) {
        if (it->second.digest == outcome.digest && outcome.raceId == raceId) return {WorldError::none, {}, true};
        return {WorldError::conflict, "another result was applied for " + raceId, false};
    }
    if (outcome.raceId != raceId || outcome.classification.empty())
        return {WorldError::invalidResult, "not a completed outcome of " + raceId, false};
    for (const auto& [id, rev] : snap.revisions) {
        if (reservedBy(id) != raceId) return {WorldError::reservationMissing, id + " is not reserved for " + raceId, false};
        const auto* c = character(id);
        if (!c || c->revision != rev) return {WorldError::staleRevision, id + " changed since the snapshot", false};
    }
    for (const auto& a : outcome.actors)
        if (snap.revisions.count(a.characterId) == 0)
            return {WorldError::invalidResult, a.characterId + " was not in the snapshot", false};
    for (const auto& i : outcome.injuries)
        if (snap.revisions.count(i.characterId) == 0)
            return {WorldError::invalidResult, i.characterId + " (injury) was not in the snapshot", false};
    for (const auto& d : outcome.deaths)
        if (snap.revisions.count(d.characterId) == 0)
            return {WorldError::invalidResult, d.characterId + " (death) was not in the snapshot", false};

    // Stage every owner's change on a copy; swap only when all succeed.
    State next = state_;
    auto fails = [&](const char* stage) { return failAt && *failAt == stage; };
    for (const auto& a : outcome.actors) {
        auto& c = next.characters.at(a.characterId);
        c.stamina = std::clamp(a.finalStamina, 0.0, c.maxStamina);
        c.dead = c.dead || a.dead;
        ++c.revision;
    }
    for (const auto& i : outcome.injuries) next.characters.at(i.characterId).injuries.push_back(i.injuryId);
    for (const auto& d : outcome.deaths) next.characters.at(d.characterId).dead = true;
    if (fails("characters")) {
        return {WorldError::downstreamFailure, "characters owner failed", false};
    }
    static const std::int64_t points[] = {10, 6, 4, 3, 2, 1};
    for (const auto& entry : outcome.classification) {
        if (!entry.place || *entry.place == 0 || *entry.place > 6) continue;
        const auto crew = std::find_if(snap.input.crews.begin(), snap.input.crews.end(),
                                       [&](const race::CrewEntry& c) { return c.crewId == entry.crewId; });
        if (crew != snap.input.crews.end()) next.rating[crew->driverId] += points[*entry.place - 1];
    }
    if (fails("rating")) {
        return {WorldError::downstreamFailure, "rating owner failed", false};
    }
    next.history.push_back(raceId);
    if (fails("history")) {
        return {WorldError::downstreamFailure, "history owner failed", false};
    }
    state_ = std::move(next);
    ++revision_;
    applied_[raceId] = {raceId, outcome.digest, revision_};
    abort(raceId);
    return {};
}

} // namespace chariot::world_fake

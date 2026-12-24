#include "chariot/race_roster/roster.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace chariot::roster {

using race::Category;
using race::ComponentKind;
using race::ComponentType;
using race::RaceInput;

std::string_view toString(RosterIssueCode code) noexcept {
    switch (code) {
        case RosterIssueCode::unsupportedSchema: return "unsupported_schema";
        case RosterIssueCode::missingId: return "missing_id";
        case RosterIssueCode::duplicateId: return "duplicate_id";
        case RosterIssueCode::unknownComponentType: return "unknown_component_type";
        case RosterIssueCode::wrongComponentKind: return "wrong_component_kind";
        case RosterIssueCode::invalidComponentType: return "invalid_component_type";
        case RosterIssueCode::invalidTrack: return "invalid_track";
        case RosterIssueCode::invalidRaceType: return "invalid_race_type";
        case RosterIssueCode::invalidCharacter: return "invalid_character";
        case RosterIssueCode::invalidRelationship: return "invalid_relationship";
        case RosterIssueCode::unknownRaceType: return "unknown_race_type";
        case RosterIssueCode::unknownTrack: return "unknown_track";
        case RosterIssueCode::unknownDriver: return "unknown_driver";
        case RosterIssueCode::unknownHorse: return "unknown_horse";
        case RosterIssueCode::unknownChariot: return "unknown_chariot";
        case RosterIssueCode::wrongHorseCount: return "wrong_horse_count";
        case RosterIssueCode::usedTwice: return "used_twice";
        case RosterIssueCode::tooManyCrews: return "too_many_crews";
        case RosterIssueCode::invalidStart: return "invalid_start";
        case RosterIssueCode::invalidSetup: return "invalid_setup";
        case RosterIssueCode::invalidInput: return "invalid_input";
    }
    return "unknown_issue";
}

namespace {

std::string indexed(std::string_view name, std::size_t i) {
    return std::string(name) + "[" + std::to_string(i) + "]";
}

const ComponentType* findType(const Roster& roster, const StableId& id) {
    for (const auto& t : roster.componentTypes)
        if (t.typeId == id) return &t;
    return nullptr;
}

template<class T, class Get>
const T* findBy(const std::vector<T>& items, const StableId& id, Get get) {
    for (const auto& item : items)
        if (get(item) == id) return &item;
    return nullptr;
}

const RosterCharacter* findCharacter(const std::vector<RosterCharacter>& list, const StableId& id) {
    return findBy(list, id, [](const RosterCharacter& c) -> const StableId& { return c.character.characterId; });
}

std::uint32_t trackLanes(const race::TrackDefinition& track) {
    if (track.laneCount > 0) return track.laneCount;
    return track.sections.empty() ? 1u : std::max(1u, track.sections.front().laneCount);
}

// Lanes of the start grid: the race checks start lanes against the first
// section's open lanes.
std::uint32_t gridLanes(const race::TrackDefinition& track) {
    return track.sections.empty() ? 1u : std::max(1u, track.sections.front().laneCount);
}

// A one-crew race on this track, used to check the track with the race's own rules.
RaceInput probeInput(const Roster& roster, const race::TrackDefinition& track) {
    RaceInput in;
    in.schemaVersion = race::input_schema_version_sections;
    in.raceId = "roster.probe";
    in.rulesetId = "baseline";
    in.seed = 1;
    in.maxTicks = 1;
    in.track = track;
    if (in.track.laps == 0) in.track.laps = 1;
    in.componentTypes = {{"probe.frame", ComponentKind::frame, {}},
                         {"probe.gear", ComponentKind::running_gear, {}},
                         {"probe.harness", ComponentKind::harness, {}}};
    (void)roster;
    in.characters = {{"probe.driver", race::ActorRole::driver, 1.0, 1.0, {}, {}, {}},
                     {"probe.horse", race::ActorRole::horse, 1.0, 1.0, {}, {}, {}}};
    race::CrewEntry crew;
    crew.crewId = "probe.crew";
    crew.driverId = "probe.driver";
    crew.horseIds = {"probe.horse"};
    crew.frameTypeId = "probe.frame";
    crew.runningGearTypeId = "probe.gear";
    crew.harnessTypeId = "probe.harness";
    in.crews.push_back(std::move(crew));
    return in;
}

// Every character and component type of the roster in one race input with a
// probe track and crew, so that the race's own checks judge them.
RaceInput entityProbe(const Roster& roster) {
    race::TrackDefinition track;
    track.trackId = "probe.track";
    track.laps = 1;
    track.laneCount = 1;
    track.sections = {{"probe.section", race::SectionKind::straight, 100.0, 1, 0.0, 0.0}};
    RaceInput in = probeInput(roster, track);
    for (const auto* list : {&roster.drivers, &roster.horses})
        for (const auto& c : *list) in.characters.push_back(c.character);
    for (const auto& t : roster.componentTypes) in.componentTypes.push_back(t);
    return in;
}

// The race's own track rules, on a one-crew probe race; fields start at `field`.
void trackIssues(const Roster& roster, const race::TrackDefinition& track, const std::string& field,
                 std::vector<RosterIssue>& issues) {
    for (const auto& issue : race::validateInput(probeInput(roster, track)).issues) {
        if (issue.field.rfind("track", 0) != 0) continue;
        issues.push_back({RosterIssueCode::invalidTrack, field + issue.field.substr(5), issue.message});
    }
}

// Skills and traits outside the roster's lists (only when a list is given),
// or not for this role; as (field suffix, message).
std::vector<std::pair<std::string, std::string>> catalogIssues(const Roster& roster, race::ActorRole role,
                                                               const std::map<StableId, std::uint32_t, std::less<>>& skills,
                                                               const std::vector<StableId>& traits) {
    std::vector<std::pair<std::string, std::string>> out;
    auto allowed = [&](const std::vector<CatalogEntry>& list, const StableId& id) {
        for (const auto& e : list)
            if (e.id == id) return std::find(e.roles.begin(), e.roles.end(), role) != e.roles.end();
        return false;
    };
    if (!roster.skills.empty())
        for (const auto& [skill, level] : skills)
            if (!allowed(roster.skills, skill)) out.push_back({".skills." + skill, "not in the roster's skill list for this role"});
    if (!roster.traits.empty())
        for (std::size_t t = 0; t < traits.size(); ++t)
            if (!allowed(roster.traits, traits[t]))
                out.push_back({".traits[" + std::to_string(t) + "]", "not in the roster's trait list for this role"});
    return out;
}

} // namespace

std::vector<RosterIssue> validateRoster(const Roster& roster) {
    std::vector<RosterIssue> issues;
    auto add = [&](RosterIssueCode code, std::string field, std::string message) {
        issues.push_back({code, std::move(field), std::move(message)});
    };
    if (roster.schemaVersion != roster_schema_version)
        add(RosterIssueCode::unsupportedSchema, "schemaVersion", "supported roster schema version is 1");
    if (roster.rosterId.empty()) add(RosterIssueCode::missingId, "rosterId", "stable ID must be nonempty");

    // Characters: unique across drivers and horses, sane Stamina and attributes.
    std::set<StableId> characters;
    auto checkList = [&](const std::vector<RosterCharacter>& list, std::string_view name, race::ActorRole role) {
        for (std::size_t i = 0; i < list.size(); ++i) {
            const auto& c = list[i].character;
            const auto field = indexed(name, i);
            if (c.characterId.empty()) add(RosterIssueCode::missingId, field + ".characterId", "stable ID must be nonempty");
            else if (!characters.insert(c.characterId).second)
                add(RosterIssueCode::duplicateId, field + ".characterId", "character ID is already used");
            if (c.role != role) add(RosterIssueCode::invalidCharacter, field + ".role", "role must match the list");
        }
    };
    checkList(roster.drivers, "drivers", race::ActorRole::driver);
    checkList(roster.horses, "horses", race::ActorRole::horse);
    // Character values and component type parameters: the race's own checks.
    {
        const auto probe = entityProbe(roster);
        const std::size_t firstCharacter = 2;  // After the probe's driver and horse.
        const std::size_t firstType = 3;       // After the probe's three types.
        auto indexOf = [](const std::string& field, std::string_view prefix) -> std::optional<std::size_t> {
            if (field.rfind(prefix, 0) != 0) return std::nullopt;
            const auto close = field.find(']', prefix.size());
            if (close == std::string::npos) return std::nullopt;
            return static_cast<std::size_t>(std::stoul(field.substr(prefix.size(), close - prefix.size())));
        };
        for (const auto& issue : race::validateInput(probe).issues) {
            // IDs are checked above with the roster's own paths.
            const bool idField = issue.field.size() >= 2 && issue.field.compare(issue.field.size() - 2, 2, "Id") == 0;
            if (issue.code == race::IssueCode::characterUnassigned ||
                ((issue.code == race::IssueCode::duplicateId || issue.code == race::IssueCode::missingId) && idField))
                continue;
            if (const auto i = indexOf(issue.field, "characters["); i && *i >= firstCharacter) {
                const auto k = *i - firstCharacter;
                const bool driver = k < roster.drivers.size();
                const auto rest = issue.field.substr(issue.field.find(']') + 1);
                add(RosterIssueCode::invalidCharacter,
                    indexed(driver ? "drivers" : "horses", driver ? k : k - roster.drivers.size()) + rest, issue.message);
            } else if (const auto t = indexOf(issue.field, "componentTypes["); t && *t >= firstType) {
                const auto rest = issue.field.substr(issue.field.find(']') + 1);
                add(RosterIssueCode::invalidComponentType, indexed("componentTypes", *t - firstType) + rest, issue.message);
            }
        }
    }

    std::set<StableId> types;
    for (std::size_t i = 0; i < roster.componentTypes.size(); ++i) {
        const auto& t = roster.componentTypes[i];
        if (t.typeId.empty()) add(RosterIssueCode::missingId, indexed("componentTypes", i) + ".typeId", "stable ID must be nonempty");
        else if (!types.insert(t.typeId).second)
            add(RosterIssueCode::duplicateId, indexed("componentTypes", i) + ".typeId", "component type ID is already used");
    }

    // Without ready chariots crews assemble theirs: every kind must be there.
    if (roster.chariots.empty()) {
        const std::pair<ComponentKind, const char*> kinds[] = {
            {ComponentKind::frame, "frame"}, {ComponentKind::running_gear, "running_gear"}, {ComponentKind::harness, "harness"}};
        for (const auto& [kind, name] : kinds)
            if (std::none_of(roster.componentTypes.begin(), roster.componentTypes.end(),
                             [kind = kind](const race::ComponentType& t) { return t.kind == kind; }))
                add(RosterIssueCode::invalidComponentType, "componentTypes",
                    std::string("a roster without chariots needs a component type of kind ") + name);
    }
    for (const auto& [id, name] : roster.componentNames)
        if (!findType(roster, id)) add(RosterIssueCode::unknownComponentType, "componentTypes", "a name for an unknown type");

    std::set<StableId> chariots;
    for (std::size_t i = 0; i < roster.chariots.size(); ++i) {
        const auto& c = roster.chariots[i];
        const auto field = indexed("chariots", i);
        if (c.chariotId.empty()) add(RosterIssueCode::missingId, field + ".chariotId", "stable ID must be nonempty");
        else if (!chariots.insert(c.chariotId).second)
            add(RosterIssueCode::duplicateId, field + ".chariotId", "chariot ID is already used");
        const std::pair<const StableId*, ComponentKind> parts[] = {{&c.frameTypeId, ComponentKind::frame},
                                                                   {&c.runningGearTypeId, ComponentKind::running_gear},
                                                                   {&c.harnessTypeId, ComponentKind::harness}};
        const char* names[] = {"frameTypeId", "runningGearTypeId", "harnessTypeId"};
        for (std::size_t k = 0; k < 3; ++k) {
            const auto* type = findType(roster, *parts[k].first);
            if (!type) add(RosterIssueCode::unknownComponentType, field + "." + names[k], "unknown component type");
            else if (type->kind != parts[k].second)
                add(RosterIssueCode::wrongComponentKind, field + "." + names[k], "component type of another kind");
        }
    }

    std::set<StableId> tracks;
    for (std::size_t i = 0; i < roster.tracks.size(); ++i) {
        const auto& t = roster.tracks[i];
        const auto field = indexed("tracks", i);
        if (t.track.trackId.empty()) add(RosterIssueCode::missingId, field + ".trackId", "stable ID must be nonempty");
        else if (!tracks.insert(t.track.trackId).second)
            add(RosterIssueCode::duplicateId, field + ".trackId", "track ID is already used");
        trackIssues(roster, t.track, field, issues);
    }
    if (roster.tracks.empty()) add(RosterIssueCode::invalidTrack, "tracks", "a roster needs at least one track");

    std::set<StableId> raceTypes;
    for (std::size_t i = 0; i < roster.raceTypes.size(); ++i) {
        const auto& r = roster.raceTypes[i];
        const auto field = indexed("raceTypes", i);
        if (r.raceTypeId.empty()) add(RosterIssueCode::missingId, field + ".raceTypeId", "stable ID must be nonempty");
        else if (!raceTypes.insert(r.raceTypeId).second)
            add(RosterIssueCode::duplicateId, field + ".raceTypeId", "race type ID is already used");
        if (r.category != Category::one && r.category != Category::two && r.category != Category::four)
            add(RosterIssueCode::invalidRaceType, field + ".category", "category requires 1, 2 or 4 horses");
    }
    if (roster.raceTypes.empty()) add(RosterIssueCode::invalidRaceType, "raceTypes", "a roster needs at least one race type");

    // H3: the skill and trait lists, and characters keep within them.
    for (const auto& [list, name] : {std::pair{&roster.skills, "skills"}, std::pair{&roster.traits, "traits"}}) {
        std::set<StableId> ids;
        for (std::size_t i = 0; i < list->size(); ++i) {
            const auto& e = (*list)[i];
            const auto field = indexed(name, i);
            if (e.id.empty()) add(RosterIssueCode::missingId, field + ".id", "stable ID must be nonempty");
            else if (!ids.insert(e.id).second) add(RosterIssueCode::duplicateId, field + ".id", "listed twice");
            if (e.roles.empty()) add(RosterIssueCode::invalidCharacter, field + ".roles", "say who may have it");
            else if (std::set<race::ActorRole>(e.roles.begin(), e.roles.end()).size() != e.roles.size())
                add(RosterIssueCode::invalidCharacter, field + ".roles", "each role once");
        }
    }
    for (const auto& [list, name] : {std::pair{&roster.drivers, "drivers"}, std::pair{&roster.horses, "horses"}})
        for (std::size_t i = 0; i < list->size(); ++i) {
            const auto& c = (*list)[i].character;
            for (const auto& issue : catalogIssues(roster, c.role, c.skills, c.traits))
                add(RosterIssueCode::invalidCharacter, indexed(name, i) + issue.first, issue.second);
        }

    std::set<std::pair<StableId, StableId>> pairs;
    for (std::size_t i = 0; i < roster.relationships.size(); ++i) {
        const auto& r = roster.relationships[i];
        const auto field = indexed("relationships", i);
        if (characters.count(r.fromId) == 0 || characters.count(r.toId) == 0 || r.fromId == r.toId)
            add(RosterIssueCode::invalidRelationship, field, "relationships join two different characters of the roster");
        for (const auto v : {r.affection, r.trust, r.respect})
            if (v < -3 || v > 3) {
                add(RosterIssueCode::invalidRelationship, field, "values are -3..+3");
                break;
            }
        if (!pairs.insert({r.fromId, r.toId}).second)
            add(RosterIssueCode::duplicateId, field, "at most one relationship per (from, to)");
    }
    return issues;
}

std::uint64_t autoMaxTicks(const race::TrackDefinition& track, std::uint32_t laps, std::uint32_t tickDurationUs) {
    const double lanesOut = static_cast<double>(trackLanes(track)) - 1.0;
    double lap = 0.0;
    for (const auto& s : track.sections) {
        double length = s.lengthMeters;
        if (s.kind == race::SectionKind::turn && s.innerRadiusMeters > 0.0)
            length *= (s.innerRadiusMeters + lanesOut * s.laneSpacingMeters) / s.innerRadiusMeters;
        lap += length;
    }
    const double seconds = lap * std::max(1u, laps) / 3.0;
    const double ticks = 10.0 * seconds * 1e6 / std::max(1u, tickDurationUs);
    if (!std::isfinite(ticks) || ticks > 1e12) return 1'000'000'000'000ULL;
    return std::max<std::uint64_t>(600, static_cast<std::uint64_t>(std::ceil(ticks)));
}

BuildResult buildRaceInput(const Roster& roster, const RaceSetup& setup) {
    BuildResult result;
    auto add = [&](RosterIssueCode code, std::string field, std::string message) {
        result.issues.push_back({code, std::move(field), std::move(message)});
    };
    if (setup.schemaVersion != setup_schema_version)
        add(RosterIssueCode::unsupportedSchema, "schemaVersion", "supported setup schema version is 1");
    if (setup.raceId.empty()) add(RosterIssueCode::missingId, "raceId", "stable ID must be nonempty");
    if (setup.laps && *setup.laps == 0) add(RosterIssueCode::invalidSetup, "laps", "laps must be positive");
    if (roster.schemaVersion != roster_schema_version)
        add(RosterIssueCode::unsupportedSchema, "roster.schemaVersion", "supported roster schema version is 1");
    const auto* type = findBy(roster.raceTypes, setup.raceTypeId, [](const RaceType& r) -> const StableId& { return r.raceTypeId; });
    if (!type) add(RosterIssueCode::unknownRaceType, "raceTypeId", "no such race type in the roster");
    const RosterTrack* track = nullptr;
    if (setup.track) {
        if (!setup.trackId.empty())
            add(RosterIssueCode::invalidSetup, "trackId", "give either trackId or track, not both");
        else if (setup.track->track.trackId.empty())
            add(RosterIssueCode::missingId, "track.trackId", "stable ID must be nonempty");
        else if (findBy(roster.tracks, setup.track->track.trackId,
                        [](const RosterTrack& t) -> const StableId& { return t.track.trackId; }))
            add(RosterIssueCode::duplicateId, "track.trackId", "an own track may not take a roster track's ID");
        else {
            const auto before = result.issues.size();
            trackIssues(roster, setup.track->track, "track", result.issues);
            if (result.issues.size() == before) track = &*setup.track;
        }
    } else {
        track = findBy(roster.tracks, setup.trackId, [](const RosterTrack& t) -> const StableId& { return t.track.trackId; });
        if (!track) add(RosterIssueCode::unknownTrack, "trackId", "no such track in the roster");
    }
    if (setup.crews.empty()) add(RosterIssueCode::invalidSetup, "crews", "a race needs at least one crew");
    if (type && type->maxCrews > 0 && setup.crews.size() > type->maxCrews)
        add(RosterIssueCode::tooManyCrews, "crews", "the race type allows at most " + std::to_string(type->maxCrews) + " crews");
    if (!type || !track) return result;

    RaceInput in;
    in.schemaVersion = race::input_schema_version_sections;
    in.raceId = setup.raceId;
    in.rulesetId = setup.rulesetId;
    in.rulesetVersion = setup.rulesetVersion;
    in.seed = setup.seed;
    in.tickDurationUs = setup.tickDurationUs;
    in.category = type->category;
    in.track = track->track;
    in.track.laps = setup.laps ? *setup.laps : (type->laps > 0 ? type->laps : std::max(1u, track->track.laps));
    in.maxTicks = setup.maxTicks > 0 ? setup.maxTicks : autoMaxTicks(in.track, in.track.laps, in.tickDurationUs);

    // H3: values for this race, by character.
    std::map<StableId, const CharacterOverride*, std::less<>> overrides;
    for (std::size_t i = 0; i < setup.characters.size(); ++i) {
        const auto& o = setup.characters[i];
        const auto field = indexed("characters", i);
        const bool inRace = std::any_of(setup.crews.begin(), setup.crews.end(), [&](const SetupCrew& c) {
            return c.driverId == o.characterId ||
                   std::find(c.horseIds.begin(), c.horseIds.end(), o.characterId) != c.horseIds.end();
        });
        if (o.characterId.empty()) add(RosterIssueCode::missingId, field + ".characterId", "stable ID must be nonempty");
        else if (!findCharacter(roster.drivers, o.characterId) && !findCharacter(roster.horses, o.characterId))
            add(RosterIssueCode::invalidSetup, field + ".characterId", "no such character in the roster");
        else if (!inRace) add(RosterIssueCode::invalidSetup, field + ".characterId", "the character is not in this race");
        else if (!overrides.emplace(o.characterId, &o).second)
            add(RosterIssueCode::duplicateId, field + ".characterId", "values for one character given twice");
        // The values themselves, with the setup's paths: range, catalog, role.
        const auto* found = findCharacter(roster.drivers, o.characterId);
        if (!found) found = findCharacter(roster.horses, o.characterId);
        if (o.attributes) {
            const auto& t = *o.attributes;
            const std::pair<const char*, std::uint32_t> values[] = {
                {"strength", t.strength}, {"agility", t.agility},           {"endurance", t.endurance},
                {"temperament", t.temperament}, {"intelligence", t.intelligence}, {"pride", t.pride},
                {"will", t.will},         {"tenderness", t.tenderness},     {"charisma", t.charisma},
                {"beauty", t.beauty}};
            for (const auto& [name, value] : values)
                if (value < 1 || value > 6)
                    add(RosterIssueCode::invalidCharacter, field + ".attributes." + name, "must be 1..6");
        }
        if (o.skills)
            for (const auto& [skill, level] : *o.skills) {
                if (skill.empty()) add(RosterIssueCode::invalidCharacter, field + ".skills", "skill ID must be nonempty");
                if (level < 1 || level > 6) add(RosterIssueCode::invalidCharacter, field + ".skills." + skill, "must be 1..6");
            }
        if (o.traits) {
            std::set<StableId> seen;
            for (std::size_t t = 0; t < o.traits->size(); ++t) {
                const auto& id = (*o.traits)[t];
                if (id.empty() || !seen.insert(id).second)
                    add(RosterIssueCode::invalidCharacter, field + ".traits[" + std::to_string(t) + "]",
                        "a trait ID, each once");
            }
        }
        if (found) {
            static const std::map<StableId, std::uint32_t, std::less<>> noSkills;
            static const std::vector<StableId> noTraits;
            for (const auto& issue : catalogIssues(roster, found->character.role, o.skills ? *o.skills : noSkills,
                                                   o.traits ? *o.traits : noTraits))
                add(RosterIssueCode::invalidCharacter, field + issue.first, issue.second);
        }
    }
    auto raced = [&](const RosterCharacter& c) {
        auto out = c.character;
        const auto it = overrides.find(out.characterId);
        if (it == overrides.end()) return out;
        const auto& o = *it->second;
        if (o.attributes) out.attributes = *o.attributes;
        if (o.skills) out.skills = *o.skills;
        if (o.traits) out.traits = *o.traits;
        if (o.worldview) out.worldview = *o.worldview;
        return out;
    };

    const auto horsesPerCrew = static_cast<std::size_t>(type->category);
    const std::uint32_t lanes = gridLanes(in.track);
    std::set<StableId> usedCharacters;
    std::set<StableId> usedChariots;
    std::set<StableId> crewIds;
    std::set<StableId> usedTypes;
    std::set<std::pair<std::uint32_t, std::uint32_t>> taken;
    for (const auto& c : setup.crews)
        if (c.startLane && c.startRow) taken.insert({*c.startRow, *c.startLane});
    std::uint32_t nextSlot = 0;  // Grid slots in order: row * lanes + lane.
    for (std::size_t i = 0; i < setup.crews.size(); ++i) {
        const auto& sc = setup.crews[i];
        const auto field = indexed("crews", i);
        race::CrewEntry crew;
        if (sc.crewId.empty()) {
            const std::string_view driverPrefix = "driver.";
            const std::string_view id = sc.driverId;
            crew.crewId = "crew." + std::string(id.rfind(driverPrefix, 0) == 0 && id.size() > driverPrefix.size()
                                                    ? id.substr(driverPrefix.size()) : id);
        } else {
            crew.crewId = sc.crewId;
        }
        if (!crewIds.insert(crew.crewId).second)
            add(RosterIssueCode::duplicateId, field + ".crewId",
                "crew ID " + crew.crewId + (sc.crewId.empty() ? " (made from driverId)" : "") + " is already used");
        const auto* driver = findCharacter(roster.drivers, sc.driverId);
        if (!driver) add(RosterIssueCode::unknownDriver, field + ".driverId", "no such driver in the roster");
        else if (!usedCharacters.insert(sc.driverId).second)
            add(RosterIssueCode::usedTwice, field + ".driverId", "a driver races in one crew only");
        if (sc.horseIds.size() != horsesPerCrew)
            add(RosterIssueCode::wrongHorseCount, field + ".horseIds",
                "the race type needs " + std::to_string(horsesPerCrew) + " horse(s) per crew");
        std::vector<const RosterCharacter*> horses;
        for (std::size_t h = 0; h < sc.horseIds.size(); ++h) {
            const auto* horse = findCharacter(roster.horses, sc.horseIds[h]);
            if (!horse) add(RosterIssueCode::unknownHorse, indexed(field + ".horseIds", h), "no such horse in the roster");
            else if (!usedCharacters.insert(sc.horseIds[h]).second)
                add(RosterIssueCode::usedTwice, indexed(field + ".horseIds", h), "a horse runs in one crew only");
            horses.push_back(horse);
        }
        // A roster chariot, or three parts (H2): component types may serve
        // several crews (GDD §22: a type unlocked for the school, not a thing).
        const bool anyPart = !sc.frameTypeId.empty() || !sc.runningGearTypeId.empty() || !sc.harnessTypeId.empty();
        const Chariot* chariot = nullptr;
        StableId parts[3] = {sc.frameTypeId, sc.runningGearTypeId, sc.harnessTypeId};
        bool partsOk = false;
        if (!sc.chariotId.empty()) {
            if (anyPart) add(RosterIssueCode::invalidSetup, field, "give either chariotId or the three parts, not both");
            chariot = findBy(roster.chariots, sc.chariotId, [](const Chariot& c) -> const StableId& { return c.chariotId; });
            if (!chariot) add(RosterIssueCode::unknownChariot, field + ".chariotId", "no such chariot in the roster");
            else if (!usedChariots.insert(sc.chariotId).second)
                add(RosterIssueCode::usedTwice, field + ".chariotId", "a chariot goes out with one crew only");
        } else {
            partsOk = true;
            if (!anyPart) {
                add(RosterIssueCode::invalidSetup, field, "a crew needs a chariot: chariotId or all three parts");
                partsOk = false;
            }
            const std::pair<ComponentKind, const char*> kinds[] = {
                {ComponentKind::frame, "frameTypeId"}, {ComponentKind::running_gear, "runningGearTypeId"},
                {ComponentKind::harness, "harnessTypeId"}};
            for (std::size_t k = 0; k < 3; ++k) {
                const auto* type = parts[k].empty() ? nullptr : findType(roster, parts[k]);
                if (!anyPart) break;
                if (parts[k].empty()) {
                    add(RosterIssueCode::invalidSetup, field + "." + kinds[k].second,
                        "a crew needs a chariot: chariotId or all three parts");
                    partsOk = false;
                } else if (!type) {
                    add(RosterIssueCode::unknownComponentType, field + "." + kinds[k].second, "unknown component type");
                    partsOk = false;
                } else if (type->kind != kinds[k].first) {
                    add(RosterIssueCode::wrongComponentKind, field + "." + kinds[k].second, "component type of another kind");
                    partsOk = false;
                }
            }
        }
        if (sc.startLane.has_value() != sc.startRow.has_value()) {
            add(RosterIssueCode::invalidStart, field, "give both startLane and startRow, or neither");
        } else if (sc.startLane) {
            if (*sc.startLane >= lanes)
                add(RosterIssueCode::invalidStart, field + ".startLane", "start lane must be an open lane of the first section");
            crew.startLane = *sc.startLane;
            crew.startRow = *sc.startRow;
        } else {
            while (taken.count({nextSlot / lanes, nextSlot % lanes}) != 0) ++nextSlot;
            crew.startRow = nextSlot / lanes;
            crew.startLane = nextSlot % lanes;
            taken.insert({crew.startRow, crew.startLane});
            ++nextSlot;
        }
        crew.driverId = sc.driverId;
        crew.horseIds = sc.horseIds;
        crew.controlMode = sc.controlMode;
        crew.plan = sc.plan;
        if (chariot) {
            parts[0] = chariot->frameTypeId;
            parts[1] = chariot->runningGearTypeId;
            parts[2] = chariot->harnessTypeId;
        }
        if (chariot || partsOk) {
            crew.frameTypeId = parts[0];
            crew.runningGearTypeId = parts[1];
            crew.harnessTypeId = parts[2];
            usedTypes.insert({parts[0], parts[1], parts[2]});
        }
        if (driver) in.characters.push_back(raced(*driver));
        for (const auto* horse : horses)
            if (horse) in.characters.push_back(raced(*horse));
        in.crews.push_back(std::move(crew));
    }
    for (const auto& t : roster.componentTypes)
        if (usedTypes.count(t.typeId) != 0) in.componentTypes.push_back(t);
    // The roster's relationships between those who race, then this race's
    // own pairs (H4): a pair given replaces the roster's, 0 0 0 removes it.
    std::map<std::pair<StableId, StableId>, std::size_t> given;
    for (std::size_t i = 0; i < setup.relationships.size(); ++i) {
        const auto& r = setup.relationships[i];
        const auto field = indexed("relationships", i);
        if (usedCharacters.count(r.fromId) == 0 || usedCharacters.count(r.toId) == 0 || r.fromId == r.toId)
            add(RosterIssueCode::invalidRelationship, field, "a relationship joins two different characters of the race");
        for (const auto& [value, name] : {std::pair{r.affection, ".affection"}, {r.trust, ".trust"}, {r.respect, ".respect"}})
            if (value < -3 || value > 3) add(RosterIssueCode::invalidRelationship, field + name, "must be -3..+3");
        if (!given.emplace(std::pair{r.fromId, r.toId}, i).second)
            add(RosterIssueCode::duplicateId, field, "at most one relationship per (from, to)");
    }
    auto zero = [](const race::Relationship& r) { return r.affection == 0 && r.trust == 0 && r.respect == 0; };
    for (const auto& r : roster.relationships)
        if (usedCharacters.count(r.fromId) != 0 && usedCharacters.count(r.toId) != 0 &&
            given.count({r.fromId, r.toId}) == 0)
            in.relationships.push_back(r);
    for (const auto& r : setup.relationships)
        if (!zero(r) && given.at({r.fromId, r.toId}) == static_cast<std::size_t>(&r - setup.relationships.data()))
            in.relationships.push_back(r);
    if (!result.issues.empty()) return result;
    for (const auto& issue : race::validateInput(in).issues)
        add(RosterIssueCode::invalidInput, issue.field, std::string(race::toString(issue.code)) + ": " + issue.message);
    if (result.issues.empty()) result.input = std::move(in);
    return result;
}

std::vector<NameEntry> characterNames(const Roster& roster) {
    std::vector<NameEntry> out;
    for (const auto* list : {&roster.drivers, &roster.horses})
        for (const auto& c : *list) out.push_back({c.character.characterId, c.name});
    return out;
}

} // namespace chariot::roster

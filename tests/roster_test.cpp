// G2 tests (ADR-0019): roster validation, building a race input from a
// roster and a setup (grid, laps, characters, equipment, relationships),
// refusals, the default files and their JSON round trip.

#include "chariot/race/session.hpp"
#include "chariot/race/validate.hpp"
#include "chariot/race_json/race_json.hpp"
#include "chariot/race_policies/utility.hpp"
#include "chariot/race_roster/roster.hpp"

#include <algorithm>
#include <fstream>
#include <functional>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace chariot;
using roster::RosterIssueCode;

namespace {

int failures = 0;
int checkCount = 0;

void check(bool condition, std::string_view scenario) {
    ++checkCount;
    if (!condition) {
        ++failures;
        std::cerr << "FAILED: " << scenario << '\n';
    }
}

std::string readFixture(const std::string& name) {
    std::ifstream file(std::string(CHARIOT_SOURCE_DIR) + "/fixtures/" + name, std::ios::binary);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

// The default roster with its relations file (H4), as the game reads it.
roster::Roster defaultRoster() {
    auto parsed = race::json::parseRoster(readFixture("roster/default_roster.json5"));
    for (const auto& i : parsed.issues) std::cerr << "  roster " << i.path << ": " << i.message << '\n';
    auto out = parsed.value.value_or(roster::Roster{});
    auto relations = race::json::parseRelations(readFixture("roster/default_relations.json5"));
    for (const auto& i : relations.issues) std::cerr << "  relations " << i.path << ": " << i.message << '\n';
    out.relationships = relations.value.value_or(std::vector<race::Relationship>{});
    return out;
}

roster::RaceSetup defaultSetup() {
    auto parsed = race::json::parseRaceSetup(readFixture("roster/default_setup.json5"));
    for (const auto& i : parsed.issues) std::cerr << "  setup " << i.path << ": " << i.message << '\n';
    return parsed.value.value_or(roster::RaceSetup{});
}

template<class Issues>
bool has(const Issues& issues, RosterIssueCode code) {
    return std::any_of(issues.begin(), issues.end(), [&](const roster::RosterIssue& i) { return i.code == code; });
}

void defaultFiles() {
    const auto pool = defaultRoster();
    const auto setup = defaultSetup();
    const auto issues = roster::validateRoster(pool);
    for (const auto& i : issues) std::cerr << "  " << roster::toString(i.code) << " " << i.field << ": " << i.message << '\n';
    check(issues.empty(), "the default roster is valid");
    check(pool.drivers.size() == 8 && pool.horses.size() == 24 && pool.chariots.empty() && pool.componentTypes.size() == 9 &&
              pool.componentNames.size() == 9 && pool.tracks.size() == 2 && pool.raceTypes.size() == 3,
          "the default roster holds 8 drivers, 24 horses, 9 named chariot parts (no ready chariots), 2 tracks, 3 race types");
    check(!pool.drivers[0].name.empty() && pool.drivers[0].character.role == race::ActorRole::driver &&
              pool.horses[0].character.role == race::ActorRole::horse,
          "names are read, roles come from the list");
    const auto built = roster::buildRaceInput(pool, setup);
    for (const auto& i : built.issues) std::cerr << "  " << roster::toString(i.code) << " " << i.field << ": " << i.message << '\n';
    check(built.ok(), "the default setup builds");
    if (!built.ok()) return;
    const auto& in = *built.input;
    check(race::validateInput(in).ok(), "the built input passes race validation");
    check(in.schemaVersion == race::input_schema_version_sections && in.category == race::Category::two &&
              in.track.trackId == "track.big_oval" && in.track.laps == 2,
          "schema 5, the race type's category, the track and its default laps");
    check(in.crews.size() == 6 && in.crews[0].crewId == "crew.cassius" && in.crews[0].controlMode == race::ControlMode::player_driver,
          "crews in setup order, crew IDs from the drivers, the player crew kept");
    bool grid = true;
    for (std::size_t i = 0; i < in.crews.size(); ++i)
        grid = grid && in.crews[i].startLane == i % 4 && in.crews[i].startRow == i / 4;
    check(grid, "crews without a slot fill the grid: lanes inward to outward, then the next row");
    check(in.characters.size() == 6 * 3 && in.characters[0].characterId == "driver.cassius" &&
              in.characters[1].characterId == "horse.ventus",
          "characters: each crew's driver, then its horses");
    std::set<race::StableId> types;
    for (const auto& t : in.componentTypes) types.insert(t.typeId);
    std::set<race::StableId> used;
    for (const auto& c : in.crews) used.insert({c.frameTypeId, c.runningGearTypeId, c.harnessTypeId});
    check(types == used, "only the component types the chariots use");
    std::set<race::StableId> racing;
    for (const auto& c : in.characters) racing.insert(c.characterId);
    bool relations = true;
    for (const auto& r : in.relationships) relations = relations && racing.count(r.fromId) && racing.count(r.toId);
    check(relations && !in.relationships.empty() && in.relationships.size() < pool.relationships.size(),
          "only relationships between characters in the race");
    check(in.maxTicks >= 600, "a tick guard is worked out when the setup gives none");

    // It runs: all crews automatic, with the utility policy, to the end.
    auto automatic = setup;
    for (auto& c : automatic.crews) c.controlMode = race::ControlMode::automatic;
    const auto runnable = roster::buildRaceInput(pool, automatic);
    if (runnable.ok()) {
        race::SessionPorts ports;
        ports.policy = std::make_shared<race::policies::UtilityPolicy>();
        auto created = race::RaceSession::create(*runnable.input, {}, ports);
        check(created.session != nullptr, "the built race starts");
        if (created.session) {
            created.session->advance(runnable.input->maxTicks);
            check(created.session->status() == race::SessionStatus::completed, "the built race completes");
        }
    }
    // Every race type on every track builds with enough crews.
    bool all = true;
    for (const auto& type : pool.raceTypes)
        for (const auto& track : pool.tracks) {
            roster::RaceSetup s;
            s.raceId = "race.all";
            s.raceTypeId = type.raceTypeId;
            s.trackId = track.track.trackId;
            const auto horses = static_cast<std::size_t>(type.category);
            for (std::size_t c = 0; c < 4; ++c) {
                roster::SetupCrew crew;
                crew.driverId = pool.drivers[c].character.characterId;
                for (std::size_t h = 0; h < horses; ++h) crew.horseIds.push_back(pool.horses[c * horses + h].character.characterId);
                crew.frameTypeId = "frame.standard";
                crew.runningGearTypeId = "gear.standard";
                crew.harnessTypeId = "harness.standard";
                s.crews.push_back(crew);
            }
            const auto b = roster::buildRaceInput(pool, s);
            for (const auto& i : b.issues) std::cerr << "  " << type.raceTypeId << "/" << track.track.trackId << " " << i.field << ": " << i.message << '\n';
            all = all && b.ok();
        }
    check(all, "every race type builds on every track");
}

void lapsAndSlots() {
    const auto pool = defaultRoster();
    auto setup = defaultSetup();
    auto withType = pool;
    withType.raceTypes[1].laps = 4;
    const auto typeLaps = roster::buildRaceInput(withType, setup);
    check(typeLaps.ok() && typeLaps.input->track.laps == 4, "the race type's laps beat the track's");
    setup.laps = 1;
    const auto setupLaps = roster::buildRaceInput(withType, setup);
    check(setupLaps.ok() && setupLaps.input->track.laps == 1, "the setup's laps beat both");
    setup = defaultSetup();
    setup.maxTicks = 1234;
    setup.tickDurationUs = 50'000;
    setup.seed = 99;
    const auto b = roster::buildRaceInput(pool, setup);
    check(b.ok() && b.input->maxTicks == 1234 && b.input->tickDurationUs == 50'000 && b.input->seed == 99,
          "tick, guard and seed come from the setup");
    // Explicit slots are kept; the others fill around them.
    setup = defaultSetup();
    setup.crews[2].startLane = 0;
    setup.crews[2].startRow = 0;
    const auto slots = roster::buildRaceInput(pool, setup);
    check(slots.ok(), "a setup with one explicit slot builds");
    if (slots.ok()) {
        const auto& crews = slots.input->crews;
        check(crews[2].startLane == 0 && crews[2].startRow == 0 && crews[0].startLane == 1 && crews[1].startLane == 2 &&
                  crews[3].startLane == 3 && crews[4].startRow == 1 && crews[4].startLane == 0,
              "explicit slots stay, the others take the free slots in order");
    }
    // The setup's crewId wins over the driver's.
    setup = defaultSetup();
    setup.crews[0].crewId = "crew.player";
    const auto named = roster::buildRaceInput(pool, setup);
    check(named.ok() && named.input->crews[0].crewId == "crew.player", "a given crew ID is kept");

    // A track whose first section is narrower than the track: the grid uses
    // the first section's lanes (the race checks start lanes against them).
    auto narrowFirst = pool;
    auto& small = narrowFirst.tracks[1].track.sections;  // Small oval: narrow.back has 3 lanes.
    std::rotate(small.begin(), small.begin() + 2, small.end());
    check(roster::validateRoster(narrowFirst).empty(), "a track starting with a narrowing is valid");
    setup = defaultSetup();
    setup.trackId = "track.small_oval";
    const auto narrow = roster::buildRaceInput(narrowFirst, setup);
    check(narrow.ok() && narrow.input->crews[3].startLane == 0 && narrow.input->crews[3].startRow == 1 &&
              narrow.input->crews[2].startLane == 2,
          "the grid fills the first section's open lanes");
    setup.crews[0].startLane = 3;
    setup.crews[0].startRow = 0;
    const auto closed = roster::buildRaceInput(narrowFirst, setup);
    check(!closed.ok() && has(closed.issues, RosterIssueCode::invalidStart), "a start lane closed in the first section is refused");
}

void refusals() {
    const auto pool = defaultRoster();
    auto refused = [&](const std::function<void(roster::RaceSetup&)>& change, RosterIssueCode code) {
        auto setup = defaultSetup();
        change(setup);
        const auto b = roster::buildRaceInput(pool, setup);
        return !b.ok() && has(b.issues, code);
    };
    check(refused([](auto& s) { s.raceTypeId = "race.none"; }, RosterIssueCode::unknownRaceType), "unknown race type");
    check(refused([](auto& s) { s.trackId = "track.none"; }, RosterIssueCode::unknownTrack), "unknown track");
    check(refused([](auto& s) { s.crews[1].driverId = "driver.none"; }, RosterIssueCode::unknownDriver), "unknown driver");
    check(refused([](auto& s) { s.crews[1].horseIds[0] = "horse.none"; }, RosterIssueCode::unknownHorse), "unknown horse");
    check(refused([](auto& s) { s.crews[1].horseIds[0] = "driver.titus"; }, RosterIssueCode::unknownHorse), "a driver is no horse");
    check(refused([](auto& s) { s.crews[1].frameTypeId = "frame.none"; }, RosterIssueCode::unknownComponentType),
          "unknown frame");
    check(refused([](auto& s) { s.crews[1].harnessTypeId = "gear.racing"; }, RosterIssueCode::wrongComponentKind),
          "a part of another kind");
    check(refused([](auto& s) { s.crews[1].runningGearTypeId.clear(); }, RosterIssueCode::invalidSetup), "a missing part");
    {
        auto none = defaultSetup();
        none.crews[1].frameTypeId.clear();
        none.crews[1].runningGearTypeId.clear();
        none.crews[1].harnessTypeId.clear();
        const auto b = roster::buildRaceInput(pool, none);
        check(!b.ok() && b.issues.size() == 1 && b.issues[0].field == "crews[1]", "no chariot at all: one issue on the crew");
    }
    check(refused([](auto& s) { s.crews[1].chariotId = "chariot.1"; }, RosterIssueCode::invalidSetup),
          "a chariot and parts together");
    check(refused([](auto& s) { s.crews[1].horseIds.pop_back(); }, RosterIssueCode::wrongHorseCount), "too few horses for the type");
    check(refused([](auto& s) { s.crews[1].driverId = s.crews[0].driverId; }, RosterIssueCode::usedTwice), "a driver twice");
    check(refused([](auto& s) { s.crews[1].horseIds[0] = s.crews[0].horseIds[0]; }, RosterIssueCode::usedTwice), "a horse twice");
    {
        // Parts serve several crews (GDD §22): the same three parts twice build.
        auto same = defaultSetup();
        same.crews[1].frameTypeId = same.crews[0].frameTypeId;
        same.crews[1].runningGearTypeId = same.crews[0].runningGearTypeId;
        same.crews[1].harnessTypeId = same.crews[0].harnessTypeId;
        check(roster::buildRaceInput(pool, same).ok(), "two crews may race the same parts");
    }
    {
        // A roster with ready chariots (G2) still works: by ID, once each.
        auto withChariots = pool;
        withChariots.chariots = {{"chariot.1", "Первая", "frame.light", "gear.racing", "harness.tight"},
                                 {"chariot.2", "Вторая", "frame.heavy", "gear.standard", "harness.loose"}};
        check(roster::validateRoster(withChariots).empty(), "ready chariots are still valid");
        auto s = defaultSetup();
        for (std::size_t i = 0; i < 2; ++i) {
            s.crews[i].frameTypeId.clear();
            s.crews[i].runningGearTypeId.clear();
            s.crews[i].harnessTypeId.clear();
            s.crews[i].chariotId = withChariots.chariots[i].chariotId;
        }
        const auto b = roster::buildRaceInput(withChariots, s);
        check(b.ok() && b.input->crews[0].frameTypeId == "frame.light" && b.input->crews[1].harnessTypeId == "harness.loose",
              "a ready chariot gives its parts");
        auto mixed = s;
        mixed.crews[1].chariotId.clear();
        mixed.crews[1].frameTypeId = "frame.light";
        mixed.crews[1].runningGearTypeId = "gear.racing";
        mixed.crews[1].harnessTypeId = "harness.tight";
        check(roster::buildRaceInput(withChariots, mixed).ok(), "a ready chariot and a chariot of parts in one race");
        s.crews[1].chariotId = "chariot.1";
        check(has(roster::buildRaceInput(withChariots, s).issues, RosterIssueCode::usedTwice), "a chariot twice");
        s.crews[1].chariotId = "chariot.none";
        check(has(roster::buildRaceInput(withChariots, s).issues, RosterIssueCode::unknownChariot), "unknown chariot");
    }
    check(refused([](auto& s) { s.crews[1].crewId = "crew.cassius"; }, RosterIssueCode::duplicateId), "a crew ID twice");
    check(refused([](auto& s) { s.crews[1].startLane = 2; }, RosterIssueCode::invalidStart), "lane without row");
    check(refused([](auto& s) { s.crews[1].startLane = 9; s.crews[1].startRow = 0; }, RosterIssueCode::invalidStart), "no such lane");
    check(refused([](auto& s) { s.crews.clear(); }, RosterIssueCode::invalidSetup), "no crews");
    check(refused([](auto& s) { s.laps = 0; }, RosterIssueCode::invalidSetup), "zero laps are the setup's error");
    auto future = pool;
    future.schemaVersion = 9;
    const auto later = roster::buildRaceInput(future, defaultSetup());
    check(!later.ok() && has(later.issues, RosterIssueCode::unsupportedSchema), "a roster of another schema does not build");
    auto clash = defaultSetup();
    clash.crews[1].crewId = "crew.cassius";
    const auto clashed = roster::buildRaceInput(pool, clash);
    bool says = false;
    for (const auto& i : clashed.issues) says = says || i.message.find("made from driverId") != std::string::npos ||
                                                 i.message.find("crew.cassius") != std::string::npos;
    check(says, "a crew ID clash names the ID");
    check(refused([](auto& s) { s.schemaVersion = 2; }, RosterIssueCode::unsupportedSchema), "setup schema");
    check(refused([](auto& s) {
              s.crews[1].startLane = 0; s.crews[1].startRow = 0; s.crews[0].startLane = 0; s.crews[0].startRow = 0;
          }, RosterIssueCode::invalidInput),
          "the race's own checks still apply (two crews in one slot)");
    auto limited = pool;
    limited.raceTypes[1].maxCrews = 3;
    const auto many = roster::buildRaceInput(limited, defaultSetup());
    check(!many.ok() && has(many.issues, RosterIssueCode::tooManyCrews), "the race type's largest field");
}

void rosterChecks() {
    auto broken = [](const std::function<void(roster::Roster&)>& change, RosterIssueCode code) {
        auto pool = defaultRoster();
        change(pool);
        return has(roster::validateRoster(pool), code);
    };
    check(broken([](auto& r) { r.horses[1].character.characterId = r.drivers[0].character.characterId; },
                 RosterIssueCode::duplicateId), "character IDs are unique across drivers and horses");
    auto twoChariots = [](roster::Roster& r) {
        r.chariots = {{"chariot.1", "Первая", "frame.light", "gear.racing", "harness.tight"},
                      {"chariot.2", "Вторая", "frame.heavy", "gear.standard", "harness.loose"}};
    };
    check(broken([&](auto& r) { twoChariots(r); r.chariots[1].chariotId = r.chariots[0].chariotId; }, RosterIssueCode::duplicateId),
          "chariot IDs");
    check(broken([&](auto& r) { twoChariots(r); r.chariots[0].frameTypeId = "frame.none"; }, RosterIssueCode::unknownComponentType),
          "a chariot names known component types");
    check(broken([&](auto& r) { twoChariots(r); r.chariots[0].frameTypeId = "gear.standard"; }, RosterIssueCode::wrongComponentKind),
          "of the right kind");
    check(broken([](auto& r) {
              std::erase_if(r.componentTypes, [](const auto& t) { return t.kind == race::ComponentKind::harness; });
              std::erase_if(r.componentNames, [](const auto& n) { return n.first.rfind("harness.", 0) == 0; });
          }, RosterIssueCode::invalidComponentType),
          "without ready chariots every kind of part is needed");
    check(broken([](auto& r) { r.componentNames["frame.none"] = "Нет"; }, RosterIssueCode::unknownComponentType),
          "a name for an unknown part");
    check(broken([](auto& r) { r.tracks[0].track.sections[0].lengthMeters = -5.0; }, RosterIssueCode::invalidTrack),
          "tracks follow the race's track rules");
    check(broken([](auto& r) { r.tracks[0].track.sections[3].obstacles.clear(); }, RosterIssueCode::invalidTrack),
          "including the surface rules");
    check(broken([](auto& r) { r.tracks.clear(); }, RosterIssueCode::invalidTrack), "at least one track");
    check(broken([](auto& r) { r.raceTypes.clear(); }, RosterIssueCode::invalidRaceType), "at least one race type");
    check(broken([](auto& r) { r.relationships[0].toId = "nobody"; }, RosterIssueCode::invalidRelationship),
          "relationships join roster characters");
    check(broken([](auto& r) { r.drivers[0].character.currentStamina = 500.0; }, RosterIssueCode::invalidCharacter),
          "Stamina within its maximum");
    check(broken([](auto& r) { r.horses[0].character.attributes.strength = 9; }, RosterIssueCode::invalidCharacter),
          "attributes 1..6");
    check(broken([](auto& r) { r.componentTypes[0].parameters["bogus"] = 1.0; }, RosterIssueCode::invalidComponentType),
          "component type parameters follow the race's rules");
    check(broken([](auto& r) { r.componentTypes[0].parameters["massKg"] = 9999.0; }, RosterIssueCode::invalidComponentType),
          "and their ranges");
    check(broken([](auto& r) { r.drivers[1].character.traits = {"trait.steady", "trait.steady"}; }, RosterIssueCode::invalidCharacter),
          "traits follow the race's rules");
    {
        auto pool = defaultRoster();
        pool.horses[2].character.attributes.agility = 0;
        const auto found = roster::validateRoster(pool);
        check(std::any_of(found.begin(), found.end(), [](const auto& i) { return i.field.rfind("horses[2]", 0) == 0; }),
              "a character issue names the roster list and index");
    }
    auto pool = defaultRoster();
    pool.tracks[0].track.sections[0].lengthMeters = -5.0;
    const auto issues = roster::validateRoster(pool);
    check(std::any_of(issues.begin(), issues.end(), [](const auto& i) { return i.field.rfind("tracks[0].sections[0]", 0) == 0; }),
          "a track issue names the roster's track and section");
}

void json() {
    auto setup = defaultSetup();
    setup.crews[1].startLane = 3;
    setup.crews[1].startRow = 0;
    setup.laps = 5;
    const auto text = race::json::writeRaceSetup(setup);
    const auto again = race::json::parseRaceSetup(text);
    check(again.ok() && race::json::writeRaceSetup(*again.value) == text, "a setup round-trips");
    auto roleField = readFixture("roster/default_roster.json5");
    const std::string name = "\"name\": \"Кассий\"";
    roleField.replace(roleField.find(name), name.size(), "\"role\": \"driver\"");
    check(!race::json::parseRoster(roleField).ok(), "a roster character has no role field (the list gives it)");
    auto unknown = readFixture("roster/default_setup.json5");
    unknown.replace(unknown.find("\"seed\""), 6, "\"sead\"");
    check(!race::json::parseRaceSetup(unknown).ok(), "unknown setup fields are refused");
    auto emptyCrew = readFixture("roster/default_setup.json5");
    emptyCrew.replace(emptyCrew.find("\"driverId\": \"driver.marcus\""), 0, "\"crewId\": \"\", ");
    check(!race::json::parseRaceSetup(emptyCrew).ok(), "an empty crewId is refused");
    for (const auto& [from, to] : std::vector<std::pair<std::string, std::string>>{
             {"\"category\": 2", "\"category\": 3"},
             {"\"category\": 2", "\"category\": 0"},
             {"\"typeId\": \"frame.light\",", "\"typeId\": 1,"},
             {"\"name\": \"Лёгкий каркас\"", "\"name\": \"\""},
             {"\"maxCrews\": 6", "\"maxCrews\": -1"}}) {
        auto text = readFixture("roster/default_roster.json5");
        text.replace(text.find(from), from.size(), to);
        check(!race::json::parseRoster(text).ok(), "roster refused: " + to);
    }
    for (const auto& [from, to] : std::vector<std::pair<std::string, std::string>>{
             {"\"driverId\": \"driver.marcus\"", "\"driverId\": \"driver.marcus\", \"startLane\": -1, \"startRow\": 0"},
             {"\"driverId\": \"driver.marcus\"", "\"driverId\": \"driver.marcus\", \"startLane\": null, \"startRow\": 0"},
             {"\"driverId\": \"driver.marcus\"", "\"driverId\": \"driver.marcus\", \"plan\": 3"},
             {"\"driverId\": \"driver.marcus\"", "\"driverId\": \"driver.marcus\", \"frameTypeId\": 3"},
             {"\"driverId\": \"driver.marcus\"", "\"driverId\": \"driver.marcus\", \"chariotId\": \"\""},
             {"\"seed\": 7", "\"seed\": 7, \"laps\": -2"}}) {
        auto text = readFixture("roster/default_setup.json5");
        text.replace(text.find(from), from.size(), to);
        check(!race::json::parseRaceSetup(text).ok(), "setup refused: " + to);
    }
    auto wrongKind = readFixture("roster/default_setup.json5");
    wrongKind.replace(wrongKind.find("race-setup"), 10, "race-input");
    check(!race::json::parseRaceSetup(wrongKind).ok(), "a setup says it is one");
}

// H3 (ADR-0025): the GDD character model, skill and trait lists, values for one race.
void characters() {
    const auto pool = defaultRoster();
    check(pool.skills.size() == 23 && pool.traits.size() == 5, "the default roster lists 23 skills and 5 traits");
    const auto& cassius = pool.drivers[0].character;
    check(cassius.worldview.others == race::WorldviewOthers::kind &&
              cassius.worldview.rules == race::WorldviewRules::principled && cassius.attributes.tenderness >= 1,
          "worldview and the new attributes are read");
    auto setup = defaultSetup();
    roster::CharacterOverride o;
    o.characterId = "driver.cassius";
    race::CharacterAttributes a;
    a.strength = 6;
    a.charisma = 1;
    o.attributes = a;
    o.skills = std::map<race::StableId, std::uint32_t, std::less<>>{{"driving", 6}, {"reins", 2}};
    o.traits = std::vector<race::StableId>{"trait.proud"};
    race::Worldview w;
    w.others = race::WorldviewOthers::evil;
    o.worldview = w;
    setup.characters.push_back(o);
    roster::CharacterOverride horse;
    horse.characterId = "horse.ventus";
    horse.traits = std::vector<race::StableId>{};
    setup.characters.push_back(horse);
    const auto built = roster::buildRaceInput(pool, setup);
    check(built.ok(), "values for one race build");
    if (built.ok()) {
        const auto& c = built.input->characters[0];
        check(c.attributes.strength == 6 && c.attributes.charisma == 1 && c.attributes.agility == 3 &&
                  c.skills.at("driving") == 6 && c.skills.size() == 2 && c.traits == std::vector<race::StableId>{"trait.proud"} &&
                  c.worldview.others == race::WorldviewOthers::evil,
              "given parts replace the roster's for this race");
        check(built.input->characters[1].traits.empty() && built.input->characters[1].attributes.strength ==
                                                                 pool.horses[0].character.attributes.strength,
              "parts not given stay as in the roster");
    }
    check(pool.drivers[0].character.attributes.strength != 6, "the roster itself is unchanged");
    auto refused = [&](const std::function<void(roster::RaceSetup&)>& change, RosterIssueCode code) {
        auto s = setup;
        change(s);
        return has(roster::buildRaceInput(pool, s).issues, code);
    };
    check(refused([](auto& s) { s.characters[0].characterId = "driver.nobody"; }, RosterIssueCode::invalidSetup),
          "values for an unknown character");
    check(refused([](auto& s) { s.characters[0].characterId = "driver.sextus"; }, RosterIssueCode::invalidSetup),
          "values for a character not in the race");
    check(refused([](auto& s) { s.characters[1].characterId = "driver.cassius"; }, RosterIssueCode::duplicateId),
          "values for one character twice");
    check(refused([](auto& s) { (*s.characters[0].skills)["obedience"] = 4; }, RosterIssueCode::invalidCharacter),
          "a horse's skill for a driver");
    check(refused([](auto& s) { s.characters[0].traits->push_back("trait.none"); }, RosterIssueCode::invalidCharacter),
          "a trait not in the list");
    check(refused([](auto& s) { s.characters[0].attributes->beauty = 7; }, RosterIssueCode::invalidCharacter),
          "values keep the race's ranges");
    {
        auto s = setup;
        s.characters[1].attributes = race::CharacterAttributes{};
        s.characters[1].attributes->will = 0;
        const auto issues = roster::buildRaceInput(pool, s).issues;
        check(issues.size() == 1 && issues[0].field == "characters[1].attributes.will",
              "a value out of range is reported at the setup's path");
    }
    check(refused([](auto& s) { (*s.characters[0].skills)["reins"] = 9; }, RosterIssueCode::invalidCharacter),
          "skill levels keep 1..6");
    check(refused([](auto& s) { s.characters[0].traits = {"trait.proud", "trait.proud"}; },
                  RosterIssueCode::invalidCharacter),
          "a trait twice");
    auto badRoster = pool;
    badRoster.drivers[0].character.skills["flying"] = 3;
    check(has(roster::validateRoster(badRoster), RosterIssueCode::invalidCharacter), "roster characters keep to the lists");
    badRoster = pool;
    badRoster.skills[1].id = badRoster.skills[0].id;
    check(has(roster::validateRoster(badRoster), RosterIssueCode::duplicateId), "a skill listed twice");
    badRoster = pool;
    badRoster.traits[0].roles.clear();
    check(has(roster::validateRoster(badRoster), RosterIssueCode::invalidCharacter), "a trait says who may have it");
    badRoster = pool;
    badRoster.traits[0].roles = {race::ActorRole::driver, race::ActorRole::driver};
    check(has(roster::validateRoster(badRoster), RosterIssueCode::invalidCharacter), "a role named twice");
    const auto text = race::json::writeRaceSetup(setup);
    const auto again = race::json::parseRaceSetup(text);
    check(again.ok() && race::json::writeRaceSetup(*again.value) == text && again.value->characters.size() == 2 &&
              !again.value->characters[1].attributes && again.value->characters[1].traits &&
              again.value->characters[1].traits->empty(),
          "values for one race round-trip, parts not given stay out");
    auto bad = text;
    bad.replace(bad.find("\"others\": \"evil\""), 17, "\"others\": \"mean\"");
    check(!race::json::parseRaceSetup(bad).ok(), "an unknown worldview state is refused");
    bad = text;
    const auto rules = bad.find("\"rules\"");
    bad.erase(rules, bad.find("\"emotions\"", rules) - rules);
    check(!race::json::parseRaceSetup(bad).ok(), "a worldview in a setup is given whole");
    bad = text;
    const auto strength = bad.find("\"strength\": 6,");
    bad.erase(strength, std::string("\"strength\": 6,").size());
    check(text.find("\"strength\": 6,") != std::string::npos && !race::json::parseRaceSetup(bad).ok(),
          "attributes in a setup are given whole");
    const auto roster = race::json::parseRoster(race::json::writeRoster(pool, false));
    check(roster.ok() && roster.value->skills.size() == 23 && roster.value->drivers[0].character.worldview.others ==
                                                                  race::WorldviewOthers::kind,
          "the lists and worldviews round-trip in the roster");
}

// H1 (ADR-0023): a setup may bring a track of its own instead of a roster track.
void ownTrack() {
    const auto pool = defaultRoster();
    auto setup = defaultSetup();
    roster::RosterTrack own = pool.tracks[1];
    own.track.trackId = "track.own";
    own.name = "Своя";
    own.track.sections.front().lengthMeters = 90.0;
    setup.trackId.clear();
    setup.track = own;
    const auto built = roster::buildRaceInput(pool, setup);
    check(built.ok() && built.input->track.trackId == "track.own" &&
              built.input->track.sections.front().lengthMeters == 90.0 && built.input->track.laps == 3,
          "a setup's own track is raced, with its default laps");
    auto both = setup;
    both.trackId = "track.big_oval";
    const auto b = roster::buildRaceInput(pool, both);
    check(!b.ok() && has(b.issues, RosterIssueCode::invalidSetup), "trackId and track together are refused");
    auto broken = setup;
    broken.track->track.sections[1].innerRadiusMeters = -1.0;
    const auto br = roster::buildRaceInput(pool, broken);
    check(!br.ok() && has(br.issues, RosterIssueCode::invalidTrack) &&
              std::any_of(br.issues.begin(), br.issues.end(), [](const auto& i) { return i.field.rfind("track.sections[1]", 0) == 0; }),
          "an own track follows the race's track rules, its issues name it");
    auto rosterId = setup;
    rosterId.track->track.trackId = "track.big_oval";
    const auto ri = roster::buildRaceInput(pool, rosterId);
    check(!ri.ok() && has(ri.issues, RosterIssueCode::duplicateId), "an own track may not take a roster track's ID");
    auto zeroLaps = setup;
    zeroLaps.track->track.laps = 0;
    const auto zl = roster::buildRaceInput(pool, zeroLaps);
    check(zl.ok() && zl.input->track.laps == 1, "an own track without default laps runs one lap");
    auto noId = setup;
    noId.track->track.trackId.clear();
    const auto ni = roster::buildRaceInput(pool, noId);
    check(!ni.ok() && has(ni.issues, RosterIssueCode::missingId), "an own track needs an ID");
    const auto text = race::json::writeRaceSetup(setup);
    check(text.find("\"trackId\": \"track.own\"") != std::string::npos && text.find("\"track\":") != std::string::npos,
          "the own track is written in the setup");
    const auto again = race::json::parseRaceSetup(text);
    check(again.ok() && race::json::writeRaceSetup(*again.value) == text, "a setup with its own track round-trips");
    auto bothText = text;
    bothText.replace(bothText.find("\"track\":"), 0, "\"trackId\": \"track.big_oval\", ");
    check(!race::json::parseRaceSetup(bothText).ok(), "trackId beside track is refused by the reader");
    auto emptyBoth = text;
    emptyBoth.replace(emptyBoth.find("\"track\":"), 0, "\"trackId\": \"\", ");
    check(!race::json::parseRaceSetup(emptyBoth).ok(), "an empty trackId beside track is refused too");
    auto nullTrack = readFixture("roster/default_setup.json5");
    nullTrack.replace(nullTrack.find("\"seed\""), 0, "\"track\": null, ");
    check(!race::json::parseRaceSetup(nullTrack).ok(), "track: null is refused");
    auto bothSet = setup;
    bothSet.trackId = "track.big_oval";
    const auto bothWritten = race::json::parseRaceSetup(race::json::writeRaceSetup(bothSet));
    check(!bothWritten.ok(), "a setup with both, written, is refused when read back");
    auto none = readFixture("roster/default_setup.json5");
    const std::string trackLine = "\"trackId\": \"track.big_oval\",";
    none.replace(none.find(trackLine), trackLine.size(), "");
    check(!race::json::parseRaceSetup(none).ok(), "a setup without trackId or track is refused");
}

} // namespace

// H4 (ADR-0026): the relations file, and relationships for one race.
void relations() {
    const auto file = race::json::parseRelations(readFixture("roster/default_relations.json5"));
    check(file.ok() && file.value->size() == 9, "the default relations file reads");
    const auto bare = race::json::parseRoster(readFixture("roster/default_roster.json5"));
    check(bare.ok() && bare.value->relationships.empty(), "the roster keeps no relationships of its own");
    if (file.ok()) {
        const auto text = race::json::writeRelations(*file.value);
        const auto again = race::json::parseRelations(text);
        check(again.ok() && race::json::writeRelations(*again.value) == text, "the relations file round-trips");
    }
    check(!race::json::parseRelations(R"({"kind":"race-roster","schemaVersion":1,"relationships":[]})").ok(),
          "another kind of file is refused");
    check(!race::json::parseRelations(R"({"kind":"race-relations","schemaVersion":2,"relationships":[]})").ok(),
          "another schema is refused");
    check(!race::json::parseRelations(
              R"({"kind":"race-relations","schemaVersion":1,"relationships":[{"fromId":"a","toId":"b","love":1}]})")
               .ok(),
          "an unknown field is refused");

    const auto pool = defaultRoster();
    auto setup = defaultSetup();
    auto find = [](const race::RaceInput& in, const char* from, const char* to) -> const race::Relationship* {
        for (const auto& r : in.relationships)
            if (r.fromId == from && r.toId == to) return &r;
        return nullptr;
    };
    const auto before = roster::buildRaceInput(pool, setup);
    check(before.ok() && find(*before.input, "driver.cassius", "driver.marcus") &&
              find(*before.input, "horse.ventus", "driver.cassius"),
          "the file's relationships reach the race, horses' too");
    // A pair given for this race replaces the roster's; 0 0 0 removes one;
    // a new pair is added.
    setup.relationships.push_back({"driver.cassius", "driver.marcus", 3, 3, 3});
    setup.relationships.push_back({"horse.ventus", "driver.cassius", 0, 0, 0});
    setup.relationships.push_back({"driver.marcus", "horse.ventus", -1, 0, 2});
    const auto after = roster::buildRaceInput(pool, setup);
    check(after.ok(), "relationships for one race build");
    if (after.ok()) {
        const auto* replaced = find(*after.input, "driver.cassius", "driver.marcus");
        check(replaced && replaced->affection == 3 && replaced->respect == 3, "a pair given replaces the roster's");
        check(!find(*after.input, "horse.ventus", "driver.cassius"), "0 0 0 removes a pair");
        const auto* added = find(*after.input, "driver.marcus", "horse.ventus");
        check(added && added->affection == -1 && added->respect == 2, "a new pair is added");
        check(find(*after.input, "driver.marcus", "driver.cassius") != nullptr, "other pairs stay");
        check(after.input->relationships.size() == before.input->relationships.size(),
              "one replaced, one removed, one added");
    }
    check(pool.relationships.size() == 9, "the roster itself is unchanged");
    {
        auto s = defaultSetup();
        s.relationships.push_back({"driver.marcus", "horse.ventus", 0, 0, 0});
        const auto none = roster::buildRaceInput(pool, s);
        check(none.ok() && before.ok() && none.input->relationships.size() == before.input->relationships.size() &&
                  !find(*none.input, "driver.marcus", "horse.ventus"),
              "0 0 0 for a pair the roster lacks adds nothing");
    }
    auto refused = [&](const std::function<void(roster::RaceSetup&)>& change, RosterIssueCode code) {
        auto s = setup;
        change(s);
        return has(roster::buildRaceInput(pool, s).issues, code);
    };
    check(refused([](auto& s) { s.relationships[0].toId = "driver.sextus"; }, RosterIssueCode::invalidRelationship),
          "a character not in the race");
    check(refused([](auto& s) { s.relationships[0].toId = "driver.cassius"; }, RosterIssueCode::invalidRelationship),
          "a character to itself");
    check(refused([](auto& s) { s.relationships[0].trust = -4; }, RosterIssueCode::invalidRelationship),
          "values keep -3..+3");
    check(refused([](auto& s) { s.relationships.push_back(s.relationships[0]); }, RosterIssueCode::duplicateId),
          "one pair twice");
    const auto text = race::json::writeRaceSetup(setup);
    const auto again = race::json::parseRaceSetup(text);
    check(again.ok() && again.value->relationships.size() == 3 && race::json::writeRaceSetup(*again.value) == text,
          "relationships for one race round-trip in the setup");
}

int main() {
    defaultFiles();
    ownTrack();
    characters();
    relations();
    lapsAndSlots();
    refusals();
    rosterChecks();
    json();
    std::cout << checkCount - failures << '/' << checkCount << " roster checks passed\n";
    return failures == 0 ? 0 : 1;
}

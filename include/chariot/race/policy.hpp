#pragma once

// Decision port (MODULE_BOUNDARIES: DecisionPolicy). A policy reads a small
// immutable context and returns an intent; it never touches the session.

#include "chariot/race/contracts.hpp"
#include "chariot/race/situation.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace chariot::race {

struct DecisionContext {
    StableId crewId;
    std::uint64_t tick{};
    std::int32_t lap{};               // Completed laps; -1 while behind the start line.
    std::size_t sectionIndex{};
    StableId sectionId;
    SectionKind sectionKind{SectionKind::straight};
    std::uint32_t lane{};
    std::uint32_t laneCount{};
    bool changingLane{};
    double speedMps{};
    bool blocked{};                         // Held back by something ahead in its lane.
    std::optional<double> obstacleAheadMeters;  // Debris or a noticed fixed obstacle (ADR-0018) ahead in its lane, if near.
    std::uint32_t nextSectionOpenLanes{};   // Lanes open after the current section.
    double distanceToSectionEndMeters{};
    std::vector<bool> lanesBlockedAhead;    // Per lane: debris or a noticed fixed obstacle ahead, or closed here or next.
    // P4 (ADR-0013): what the driver's decision can read, the catalogue the
    // session runs with, the crew's current top speed, and a random key for
    // this decision (keyed stream: seed, crew, the crew's decision count), so a
    // policy that draws
    // stays a pure function of the context.
    double topSpeedMps{};
    const ActionCatalog* catalog{};          // Never null during a call.
    DecisionSituation driver;
    std::uint64_t randomKey{};
    bool wantTrace{};                        // Fill CrewIntent::alternatives.
    // P5: the side (-1 inner, +1 outer) of the nearest racing crew alongside in
    // a neighbour lane, the target of aggressive actions.
    std::optional<std::int32_t> rivalBesideSide;
};

// careful: start only when the target lane has room. forced: start anyway.
enum class LaneChangeMode : std::uint8_t { careful, forced };

struct LaneChangeRequest {
    std::int32_t direction{};  // -1 = one lane inward, +1 = one lane outward.
    LaneChangeMode mode{LaneChangeMode::careful};
};

// P5: an aggressive act against the crew alongside on this side. A cut is a
// forced lane change (laneChange) and is reported with it.
enum class AggressionAct : std::uint8_t { cut, press, strike };
struct AggressionIntent {
    AggressionAct act{AggressionAct::press};
    std::int32_t side{};             // -1 inner neighbour lane, +1 outer.
};

// Intent: target pace, an optional one-lane change and an optional aggression.
struct CrewIntent {
    double targetSpeedMps{};
    std::optional<LaneChangeRequest> laneChange;
    // P4: the catalogue action behind this intent (empty for policies without
    // a catalogue, such as ScriptedPolicy), its control focus, and on request
    // the alternatives that were weighed (DecisionTrace; never in the digest).
    StableId actionId;
    double controlFocus{};
    std::optional<AggressionIntent> aggression;
    std::vector<ActionEvaluation> alternatives;
};

class ICrewPolicy {
public:
    virtual ~ICrewPolicy() = default;
    // Must be a pure function of the context (replay relies on it).
    [[nodiscard]] virtual CrewIntent decide(const DecisionContext& context) const = 0;
    // P6: a short identity of the policy and its settings, kept in checkpoints
    // and replay records so that a resume with another policy is refused.
    [[nodiscard]] virtual std::string policyId() const { return {}; }
};

} // namespace chariot::race

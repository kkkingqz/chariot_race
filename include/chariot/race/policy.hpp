#pragma once

// Decision port (MODULE_BOUNDARIES: DecisionPolicy). A policy reads a small
// immutable context and returns an intent; it never touches the session.

#include "chariot/race/contracts.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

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
};

// careful: start only when the target lane has room. forced: start anyway.
enum class LaneChangeMode : std::uint8_t { careful, forced };

struct LaneChangeRequest {
    std::int32_t direction{};  // -1 = one lane inward, +1 = one lane outward.
    LaneChangeMode mode{LaneChangeMode::careful};
};

// Intent: target pace and an optional one-lane change. Aggression arrives in P4/P5.
struct CrewIntent {
    double targetSpeedMps{};
    std::optional<LaneChangeRequest> laneChange;
};

class ICrewPolicy {
public:
    virtual ~ICrewPolicy() = default;
    // Must be a pure function of the context (replay relies on it).
    [[nodiscard]] virtual CrewIntent decide(const DecisionContext& context) const = 0;
};

} // namespace chariot::race

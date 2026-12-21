#pragma once

// Decision port (MODULE_BOUNDARIES: DecisionPolicy). A policy reads a small
// immutable context and returns an intent; it never touches the session.

#include "chariot/race/contracts.hpp"

#include <cstddef>
#include <cstdint>

namespace chariot::race {

struct DecisionContext {
    StableId crewId;
    std::uint64_t tick{};
    std::int32_t lap{};               // Completed laps; -1 while behind the start line.
    std::size_t sectionIndex{};
    StableId sectionId;
    SectionKind sectionKind{SectionKind::straight};
    std::uint32_t lane{};
    double speedMps{};
};

// P1 intent: target pace only. Lane choice and aggression arrive in P2/P4.
struct CrewIntent {
    double targetSpeedMps{};
};

class ICrewPolicy {
public:
    virtual ~ICrewPolicy() = default;
    // Must be a pure function of the context (replay relies on it).
    [[nodiscard]] virtual CrewIntent decide(const DecisionContext& context) const = 0;
};

} // namespace chariot::race

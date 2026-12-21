#pragma once

// Lane geometry of a validated track (ADR-0007). Width never enters the
// math: a lane is a line whose length on a turn grows with its radius.

#include "chariot/race/contracts.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace chariot::race {

class TrackModel {
public:
    // Input must pass validateInput. Schema 1 tracks have equal lane lengths.
    explicit TrackModel(const RaceInput& input);

    [[nodiscard]] std::uint32_t laneCount() const noexcept { return laneCount_; }
    [[nodiscard]] std::size_t sectionCount() const noexcept { return sections_.size(); }
    [[nodiscard]] const TrackSection& section(std::size_t index) const { return sections_.at(index); }
    [[nodiscard]] double laneLength(std::size_t section, std::uint32_t lane) const;
    [[nodiscard]] double referenceLength(std::size_t section) const;  // Lane 0.
    [[nodiscard]] double laneSectionStart(std::size_t section, std::uint32_t lane) const;
    [[nodiscard]] double referenceSectionStart(std::size_t section) const;
    [[nodiscard]] double lapLength(std::uint32_t lane) const;
    [[nodiscard]] double referenceLapLength() const;
    [[nodiscard]] double turnRadius(std::size_t section, std::uint32_t lane) const;  // 0 = straight.
    [[nodiscard]] bool laneOpen(std::size_t section, std::uint32_t lane) const;

private:
    std::uint32_t laneCount_{};
    std::vector<TrackSection> sections_;
    std::vector<std::vector<double>> laneLengths_;  // [section][lane]
    std::vector<std::vector<double>> laneStarts_;   // [section][lane]
    std::vector<double> lapLengths_;                // [lane]
};

// Highest steady speed on a lane of this radius; +infinity on a straight.
[[nodiscard]] double cornerSpeedLimit(double radiusMeters, double lateralAccelMps2) noexcept;

} // namespace chariot::race

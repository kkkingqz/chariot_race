#include "chariot/race/track_model.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace chariot::race {

TrackModel::TrackModel(const RaceInput& input) : sections_(input.track.sections) {
    if (input.schemaVersion < input_schema_version_lanes)
        for (auto& section : sections_) section.innerRadiusMeters = section.laneSpacingMeters = 0.0;
    laneCount_ = input.track.laneCount;
    if (input.schemaVersion < input_schema_version_lanes || laneCount_ == 0) {
        laneCount_ = 0;
        for (const auto& section : sections_) laneCount_ = std::max(laneCount_, section.laneCount);
    }
    laneLengths_.assign(sections_.size(), std::vector<double>(laneCount_, 0.0));
    laneStarts_.assign(sections_.size(), std::vector<double>(laneCount_, 0.0));
    lapLengths_.assign(laneCount_, 0.0);
    for (std::size_t s = 0; s < sections_.size(); ++s) {
        const auto& section = sections_[s];
        const bool turn = input.schemaVersion >= input_schema_version_lanes &&
                          section.kind == SectionKind::turn && section.innerRadiusMeters > 0.0;
        for (std::uint32_t lane = 0; lane < laneCount_; ++lane) {
            double length = section.lengthMeters;
            if (turn) {
                const double radius = section.innerRadiusMeters + lane * section.laneSpacingMeters;
                length = section.lengthMeters * radius / section.innerRadiusMeters;
            }
            laneLengths_[s][lane] = length;
            laneStarts_[s][lane] = lapLengths_[lane];
            lapLengths_[lane] += length;
        }
    }
}

double TrackModel::laneLength(std::size_t section, std::uint32_t lane) const {
    return laneLengths_.at(section).at(lane);
}
double TrackModel::referenceLength(std::size_t section) const { return laneLength(section, 0); }
double TrackModel::laneSectionStart(std::size_t section, std::uint32_t lane) const {
    return laneStarts_.at(section).at(lane);
}
double TrackModel::referenceSectionStart(std::size_t section) const { return laneSectionStart(section, 0); }
double TrackModel::lapLength(std::uint32_t lane) const { return lapLengths_.at(lane); }
double TrackModel::referenceLapLength() const { return lapLength(0); }

double TrackModel::turnRadius(std::size_t section, std::uint32_t lane) const {
    const auto& s = sections_.at(section);
    if (s.kind != SectionKind::turn || s.innerRadiusMeters <= 0.0) return 0.0;
    return s.innerRadiusMeters + lane * s.laneSpacingMeters;
}

bool TrackModel::laneOpen(std::size_t section, std::uint32_t lane) const {
    return lane < sections_.at(section).laneCount && lane < laneCount_;
}

double cornerSpeedLimit(double radiusMeters, double lateralAccelMps2) noexcept {
    if (radiusMeters <= 0.0) return std::numeric_limits<double>::infinity();
    return std::sqrt(lateralAccelMps2 * radiusMeters);
}

} // namespace chariot::race

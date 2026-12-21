#pragma once

// Exact piecewise-constant-acceleration motion inside one tick: speed moves
// toward the target at the given rate, then holds. Pure functions.

#include <optional>

namespace chariot::race {

struct TickMotion {
    double distanceMeters{};
    double endSpeedMps{};
};

[[nodiscard]] TickMotion integrateTick(double startSpeed, double targetSpeed,
                                       double acceleration, double braking, double seconds) noexcept;

// Seconds from the tick start until `distance` is covered, if within the tick.
[[nodiscard]] std::optional<double> timeToCover(double startSpeed, double targetSpeed,
                                                double acceleration, double braking,
                                                double seconds, double distance) noexcept;

} // namespace chariot::race

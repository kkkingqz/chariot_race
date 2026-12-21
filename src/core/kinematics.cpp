#include "chariot/race/kinematics.hpp"

#include <algorithm>
#include <cmath>

namespace chariot::race {
namespace {
struct Phases {
    double rate;      // Signed acceleration of phase 1.
    double t1;        // Duration of phase 1 within the tick.
    double v1;        // Speed at the end of phase 1.
};
Phases phases(double v0, double target, double acceleration, double braking, double seconds) {
    if (target > v0) {
        const double t = std::min(seconds, (target - v0) / acceleration);
        return {acceleration, t, v0 + acceleration * t};
    }
    if (target < v0) {
        const double t = std::min(seconds, (v0 - target) / braking);
        return {-braking, t, std::max(target, v0 - braking * t)};
    }
    return {0.0, 0.0, v0};
}
} // namespace

TickMotion integrateTick(double startSpeed, double targetSpeed, double acceleration,
                         double braking, double seconds) noexcept {
    targetSpeed = std::max(0.0, targetSpeed);
    const auto p = phases(startSpeed, targetSpeed, acceleration, braking, seconds);
    const double d1 = startSpeed * p.t1 + 0.5 * p.rate * p.t1 * p.t1;
    const double d2 = p.v1 * (seconds - p.t1);
    return {std::max(0.0, d1 + d2), p.v1};
}

std::optional<double> timeToCover(double startSpeed, double targetSpeed, double acceleration,
                                  double braking, double seconds, double distance) noexcept {
    if (distance <= 0.0) return 0.0;
    targetSpeed = std::max(0.0, targetSpeed);
    const auto p = phases(startSpeed, targetSpeed, acceleration, braking, seconds);
    const double d1 = startSpeed * p.t1 + 0.5 * p.rate * p.t1 * p.t1;
    if (distance <= d1) {
        if (p.rate == 0.0) return startSpeed > 0.0 ? std::optional<double>(distance / startSpeed) : std::nullopt;
        // 0.5 a t^2 + v0 t - d = 0, smallest nonnegative root.
        const double disc = startSpeed * startSpeed + 2.0 * p.rate * distance;
        if (disc < 0.0) return std::nullopt;
        // Stable form of (-v0 + sqrt(disc)) / a; also valid for a < 0.
        const double denominator = startSpeed + std::sqrt(disc);
        if (denominator <= 0.0) return std::nullopt;
        const double t = 2.0 * distance / denominator;
        return std::clamp(t, 0.0, p.t1);
    }
    if (p.v1 <= 0.0) return std::nullopt;
    const double t = p.t1 + (distance - d1) / p.v1;
    if (t > seconds) return std::nullopt;
    return t;
}

} // namespace chariot::race

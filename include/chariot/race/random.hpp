#pragma once

// Deterministic random streams (ADR-0009). One stream per (seed, domain,
// subject, counter) key, so an extra draw in one place never shifts another.

#include <cstdint>
#include <string_view>

namespace chariot::race {

inline constexpr std::uint32_t rng_algorithm_version = 1;  // PCG32 XSH-RR + SplitMix64 keys.

enum class RngDomain : std::uint32_t {
    decision = 1,     // Choice of an action (P4).
    laneChange = 2,   // Success of a lane change (P2).
    contact = 3,      // Outcome of a contact (P2).
    horse = 4,        // Horse refusal, panic (P4).
    injury = 5,       // Injury resolution (P5).
    horseInitiative = 6,  // A horse's own decision between the driver's (owner, 2026-12-22).
};

// FNV-1a 64 of the bytes; stable across platforms.
[[nodiscard]] std::uint64_t stableHash(std::string_view text) noexcept;
[[nodiscard]] std::uint64_t splitMix64(std::uint64_t& state) noexcept;

class Pcg32 {
public:
    Pcg32(std::uint64_t seed, std::uint64_t stream) noexcept;
    [[nodiscard]] std::uint32_t nextU32() noexcept;
    [[nodiscard]] double nextUnit() noexcept;  // [0, 1), 53 bits.

private:
    std::uint64_t state_{};
    std::uint64_t increment_{};
};

[[nodiscard]] Pcg32 makeStream(std::uint64_t seed, RngDomain domain,
                               std::string_view subject, std::uint64_t counter) noexcept;

} // namespace chariot::race

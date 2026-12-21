#include "chariot/race/random.hpp"

namespace chariot::race {

std::uint64_t stableHash(std::string_view text) noexcept {
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const char c : text) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 0x100000001b3ULL;
    }
    return hash;
}

std::uint64_t splitMix64(std::uint64_t& state) noexcept {
    std::uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

Pcg32::Pcg32(std::uint64_t seed, std::uint64_t stream) noexcept
    : increment_((stream << 1u) | 1u) {
    (void)nextU32();
    state_ += seed;
    (void)nextU32();
}

std::uint32_t Pcg32::nextU32() noexcept {
    const std::uint64_t old = state_;
    state_ = old * 6364136223846793005ULL + increment_;
    const auto xorshifted = static_cast<std::uint32_t>(((old >> 18u) ^ old) >> 27u);
    const auto rot = static_cast<std::uint32_t>(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
}

double Pcg32::nextUnit() noexcept {
    const std::uint64_t high = nextU32() >> 6u;  // 26 bits
    const std::uint64_t low = nextU32() >> 5u;   // 27 bits
    return static_cast<double>((high << 27u) | low) * (1.0 / 9007199254740992.0);
}

Pcg32 makeStream(std::uint64_t seed, RngDomain domain, std::string_view subject,
                 std::uint64_t counter) noexcept {
    std::uint64_t key = seed;
    std::uint64_t mixed = splitMix64(key);
    mixed ^= static_cast<std::uint64_t>(domain) * 0x9e3779b97f4a7c15ULL;
    key = mixed;
    mixed = splitMix64(key) ^ stableHash(subject);
    key = mixed;
    mixed = splitMix64(key) ^ counter;
    key = mixed;
    const std::uint64_t streamSeed = splitMix64(key);
    const std::uint64_t streamId = splitMix64(key);
    return Pcg32(streamSeed, streamId);
}

} // namespace chariot::race

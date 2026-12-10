// Seeded, deterministic random numbers.
//
// Requirement from the product blueprint: "the same seed and settings must
// reproduce the same pattern". That makes the generator part of the file
// format: changing it silently would change every saved project. The algorithm
// here is xoshiro256** seeded through splitmix64. Both are pure fixed-width
// integer arithmetic, so a given seed produces the same stream on every
// platform, compiler and build type. Tests pin the stream with known values.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace genesis {

// Stable 64-bit hash of a human-readable seed ("melodic techno 01").
// FNV-1a, then splitmix64 finalisation so short seeds spread well.
std::uint64_t hash_seed(std::string_view text) noexcept;

class Rng {
public:
    explicit Rng(std::uint64_t seed = 0) noexcept { reseed(seed); }

    void reseed(std::uint64_t seed) noexcept;

    std::uint64_t seed() const noexcept { return seed_; }

    std::uint64_t next_u64() noexcept;
    std::uint32_t next_u32() noexcept;

    // Uniform in [0, 1). Uses 53 bits of mantissa, so it is exact in a double.
    double next_double() noexcept;

    // Uniform in [lo, hi], both ends included. If hi < lo the arguments are
    // swapped; if they are equal, that value is returned without consuming
    // randomness.
    int next_int(int lo, int hi) noexcept;

    // Uniform integer in [0, n). Returns 0 for n == 0. Rejection-sampled, so
    // the distribution has no modulo bias.
    std::size_t pick_index(std::size_t n) noexcept;

    // True with probability p. p <= 0 never fires, p >= 1 always fires, and
    // neither consumes randomness.
    bool chance(double p) noexcept;

    // Symmetric jitter in [-amount, +amount].
    double jitter(double amount) noexcept;

    template <typename T>
    const T& pick(const std::vector<T>& values) {
        return values[pick_index(values.size())];
    }

    // Deterministic fingerprint of the current stream position, for tests and
    // for storing a "generation trail" without storing every number.
    std::uint64_t state_hash() const noexcept;

private:
    std::uint64_t s_[4];
    std::uint64_t seed_;
};

}  // namespace genesis

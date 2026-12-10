#include "genesis/core/rng.hpp"

namespace genesis {
namespace {

inline std::uint64_t rotl(std::uint64_t x, int k) noexcept {
    return (x << k) | (x >> (64 - k));
}

// splitmix64: expands one seed into the four words xoshiro needs.
inline std::uint64_t splitmix64(std::uint64_t& x) noexcept {
    x += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = x;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

}  // namespace

std::uint64_t hash_seed(std::string_view text) noexcept {
    std::uint64_t h = 0xCBF29CE484222325ULL;
    for (char c : text) {
        h ^= static_cast<std::uint64_t>(static_cast<unsigned char>(c));
        h *= 0x100000001B3ULL;
    }
    std::uint64_t mix = h;
    return splitmix64(mix);
}

void Rng::reseed(std::uint64_t seed) noexcept {
    seed_ = seed;
    std::uint64_t x = seed;
    for (auto& word : s_) {
        word = splitmix64(x);
    }
    // An all-zero state is the one degenerate state for xoshiro; splitmix never
    // produces it, but guard anyway so a future refactor cannot break it.
    if ((s_[0] | s_[1] | s_[2] | s_[3]) == 0) {
        s_[0] = 0x9E3779B97F4A7C15ULL;
    }
}

std::uint64_t Rng::next_u64() noexcept {
    const std::uint64_t result = rotl(s_[1] * 5, 7) * 9;
    const std::uint64_t t = s_[1] << 17;
    s_[2] ^= s_[0];
    s_[3] ^= s_[1];
    s_[1] ^= s_[2];
    s_[0] ^= s_[3];
    s_[2] ^= t;
    s_[3] = rotl(s_[3], 45);
    return result;
}

std::uint32_t Rng::next_u32() noexcept {
    return static_cast<std::uint32_t>(next_u64() >> 32);
}

double Rng::next_double() noexcept {
    // 53 significant bits: every value is exactly representable, and the result
    // is strictly below 1.0.
    return static_cast<double>(next_u64() >> 11) * (1.0 / 9007199254740992.0);
}

int Rng::next_int(int lo, int hi) noexcept {
    if (hi < lo) {
        const int tmp = lo;
        lo = hi;
        hi = tmp;
    }
    if (hi == lo) {
        return lo;
    }
    const auto span = static_cast<std::uint64_t>(static_cast<std::int64_t>(hi) - lo) + 1ULL;
    return static_cast<int>(static_cast<std::int64_t>(lo) + static_cast<std::int64_t>(pick_index(span)));
}

std::size_t Rng::pick_index(std::size_t n) noexcept {
    if (n <= 1) {
        return 0;
    }
    const auto bound = static_cast<std::uint64_t>(n);
    const std::uint64_t threshold = (0ULL - bound) % bound;  // 2^64 mod bound
    std::uint64_t r = next_u64();
    while (r < threshold) {
        r = next_u64();
    }
    return static_cast<std::size_t>(r % bound);
}

bool Rng::chance(double p) noexcept {
    if (!(p > 0.0)) {  // also catches NaN
        return false;
    }
    if (p >= 1.0) {
        return true;
    }
    return next_double() < p;
}

double Rng::jitter(double amount) noexcept {
    if (!(amount > 0.0)) {
        return 0.0;
    }
    return (next_double() * 2.0 - 1.0) * amount;
}

std::uint64_t Rng::state_hash() const noexcept {
    std::uint64_t h = seed_ * 0x9E3779B97F4A7C15ULL;
    for (std::uint64_t word : s_) {
        h ^= word + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2);
    }
    return h;
}

}  // namespace genesis

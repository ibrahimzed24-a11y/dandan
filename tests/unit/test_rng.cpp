#include "genesis/core/rng.hpp"
#include "harness.hpp"

#include <cmath>
#include <set>
#include <vector>

using genesis::Rng;

TEST(rng, same_seed_same_stream) {
    Rng a(12345);
    Rng b(12345);
    for (int i = 0; i < 500; ++i) {
        CHECK_EQ(a.next_u64(), b.next_u64());
    }
}

// These constants pin the generator. If a change makes this test fail, every
// saved project would generate different music, which is a file-format break.
TEST(rng, known_values_pinned) {
    Rng r(42);
    CHECK_EQ(r.next_u64(), 0x15780b2e0c2ec716ULL);
    CHECK_EQ(r.next_u64(), 0x6104d9866d113a7eULL);
    CHECK_EQ(r.next_u64(), 0xae17533239e499a1ULL);
    CHECK_EQ(r.next_u64(), 0xecb8ad4703b360a1ULL);
    CHECK_EQ(r.next_u64(), 0xfde6dc7fe2ec5e64ULL);
}

TEST(rng, state_hash_pinned) {
    Rng r(1);
    CHECK_EQ(r.state_hash(), 0x71029e3a19b137ddULL);
    for (int i = 0; i < 100; ++i) {
        (void)r.next_u64();
    }
    CHECK_EQ(r.state_hash(), 0xd679956b5c812658ULL);
}

TEST(rng, hash_seed_stable) {
    CHECK_EQ(genesis::hash_seed("genesis"), 0xb0f96f6e49d064faULL);
    CHECK_EQ(genesis::hash_seed("melodic techno 01"), 0x8d1ef8a1f6efd1fbULL);
    CHECK(genesis::hash_seed("a") != genesis::hash_seed("b"));
    CHECK_EQ(genesis::hash_seed(""), genesis::hash_seed(""));
}

TEST(rng, different_seeds_diverge) {
    Rng a(1);
    Rng b(2);
    int differences = 0;
    for (int i = 0; i < 50; ++i) {
        if (a.next_u64() != b.next_u64()) {
            ++differences;
        }
    }
    CHECK(differences > 45);
}

TEST(rng, next_int_stays_in_bounds) {
    Rng r(99);
    bool saw_low = false;
    bool saw_high = false;
    for (int i = 0; i < 5000; ++i) {
        const int value = r.next_int(-3, 4);
        CHECK(value >= -3);
        CHECK(value <= 4);
        saw_low = saw_low || value == -3;
        saw_high = saw_high || value == 4;
    }
    CHECK(saw_low);
    CHECK(saw_high);
}

TEST(rng, next_int_swaps_reversed_bounds) {
    Rng a(5);
    Rng b(5);
    for (int i = 0; i < 20; ++i) {
        CHECK_EQ(a.next_int(10, 2), b.next_int(2, 10));
    }
}

TEST(rng, degenerate_bounds_do_not_draw) {
    Rng a(11);
    const std::uint64_t before = a.state_hash();
    CHECK_EQ(a.next_int(7, 7), 7);
    CHECK_EQ(a.pick_index(1), static_cast<std::size_t>(0));
    CHECK_EQ(a.pick_index(0), static_cast<std::size_t>(0));
    CHECK_EQ(a.state_hash(), before);
}

TEST(rng, chance_extremes_do_not_draw) {
    Rng a(7);
    Rng b(7);
    for (int i = 0; i < 100; ++i) {
        CHECK(!a.chance(0.0));
        CHECK(b.chance(1.0));
        CHECK(!a.chance(-1.0));
    }
    CHECK_EQ(a.state_hash(), b.state_hash());
}

TEST(rng, next_int_is_uniform) {
    Rng r(2024);
    std::vector<int> counts(6, 0);
    const int draws = 60000;
    for (int i = 0; i < draws; ++i) {
        ++counts[static_cast<std::size_t>(r.next_int(0, 5))];
    }
    for (int count : counts) {
        CHECK_NEAR(count, draws / 6, 600);
    }
}

TEST(rng, pick_index_is_uniform) {
    Rng r(77);
    std::vector<int> counts(3, 0);
    const int draws = 60000;
    for (int i = 0; i < draws; ++i) {
        ++counts[r.pick_index(3)];
    }
    for (int count : counts) {
        CHECK_NEAR(count, draws / 3, 600);
    }
}

TEST(rng, next_double_in_unit_interval) {
    Rng r(3);
    for (int i = 0; i < 20000; ++i) {
        const double value = r.next_double();
        CHECK(value >= 0.0);
        CHECK(value < 1.0);
    }
}

TEST(rng, reseed_reproduces_stream) {
    Rng r(555);
    std::vector<std::uint64_t> first;
    for (int i = 0; i < 32; ++i) {
        first.push_back(r.next_u64());
    }
    r.reseed(555);
    for (std::size_t i = 0; i < first.size(); ++i) {
        CHECK_EQ(r.next_u64(), first[i]);
    }
    CHECK_EQ(r.seed(), 555ULL);
}

TEST(rng, jitter_respects_amount) {
    Rng r(8);
    for (int i = 0; i < 1000; ++i) {
        const double value = r.jitter(4.0);
        CHECK(value >= -4.0);
        CHECK(value <= 4.0);
    }
    CHECK_NEAR(r.jitter(0.0), 0.0, 1e-12);
}

TEST(rng, zero_seed_is_usable) {
    Rng r(0);
    std::set<std::uint64_t> values;
    for (int i = 0; i < 16; ++i) {
        values.insert(r.next_u64());
    }
    CHECK_EQ(values.size(), static_cast<std::size_t>(16));
}

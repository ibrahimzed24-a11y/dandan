// Tempo map: piecewise tempo, and the tick/sample conversion that depends on it.
#include "genesis/midi/tempo_map.hpp"
#include "harness.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::midi;

namespace {

constexpr double kRate = 48000.0;
constexpr int kPpq = 960;

}  // namespace

TEST(tempo_map, a_constant_map_matches_plain_tempo_maths) {
    TempoMap map;
    map.set_constant(120.0);
    CHECK_EQ(map.point_count(), 1);
    CHECK(!map.empty());
    CHECK_NEAR(map.bpm_at(0), 120.0, 1e-12);
    CHECK_NEAR(map.bpm_at(100000), 120.0, 1e-12);
    // One beat at 120 bpm is half a second.
    CHECK_NEAR(map.samples_at(kPpq, kPpq, kRate), 24000.0, 1e-6);
    CHECK_NEAR(map.samples_at(4 * kPpq, kPpq, kRate), 96000.0, 1e-6);
}

TEST(tempo_map, a_tempo_change_integrates_the_segments) {
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0}, {4 * kPpq, 60.0}}, &error));
    // First bar at 120 bpm = 2 s, second bar at 60 bpm = 4 s.
    CHECK_NEAR(map.samples_at(4 * kPpq, kPpq, kRate), 96000.0, 1e-6);
    CHECK_NEAR(map.samples_at(8 * kPpq, kPpq, kRate), 96000.0 + 192000.0, 1e-6);
    CHECK_NEAR(map.bpm_at(4 * kPpq - 1), 120.0, 1e-12);
    CHECK_NEAR(map.bpm_at(4 * kPpq), 60.0, 1e-12);
}

TEST(tempo_map, tick_and_sample_conversion_round_trip_across_a_change) {
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 132.0}, {2 * kPpq, 96.0}, {6 * kPpq, 174.0}}, &error));
    for (int tick = 0; tick < 12 * kPpq; tick += 137) {
        const double samples = map.samples_at(tick, kPpq, kRate);
        const double back = map.tick_at(samples, kPpq, kRate);
        CHECK_NEAR(back, static_cast<double>(tick), 1e-6);
    }
}

TEST(tempo_map, conversion_is_monotonic_and_continuous_at_the_change) {
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0}, {kPpq, 60.0}}, &error));
    double previous = -1.0;
    for (int tick = 0; tick <= 4 * kPpq; tick += 60) {
        const double samples = map.samples_at(tick, kPpq, kRate);
        CHECK(samples > previous);
        previous = samples;
    }
    const double before = map.samples_at(kPpq - 1, kPpq, kRate);
    const double at = map.samples_at(kPpq, kPpq, kRate);
    // One tick at 120 bpm and 960 ppq is 60/(120*960) s = 25 samples at 48 kHz.
    CHECK_NEAR(at - before, 25.0, 0.5);
}

TEST(tempo_map, next_change_is_reported_only_when_one_follows) {
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0}, {960, 140.0}, {1920, 90.0}}, &error));
    Tick next = -1;
    CHECK(map.next_change_after(0, &next));
    CHECK_EQ(next, 960);
    CHECK(map.next_change_after(960, &next));
    CHECK_EQ(next, 1920);
    CHECK(!map.next_change_after(1920, &next));
    CHECK(!map.next_change_after(9999, &next));
}

TEST(tempo_map, invalid_maps_are_refused) {
    TempoMap map;
    std::string error;
    CHECK(!map.set({}, &error));
    CHECK(!error.empty());
    CHECK(!map.set({{960, 120.0}}, &error));            // does not start at 0
    CHECK(!map.set({{0, 120.0}, {0, 100.0}}, &error));   // not strictly increasing
    CHECK(!map.set({{0, 120.0}, {960, 0.0}}, &error));   // zero bpm
    CHECK(!map.set({{0, 120.0}, {960, -60.0}}, &error));
    CHECK(map.empty());
    std::vector<TempoPoint> many;
    for (int i = 0; i < TempoMap::kMaxPoints + 1; ++i) {
        many.push_back(TempoPoint{i * 10, 120.0});
    }
    CHECK(!map.set(many, &error));
}

TEST(tempo_map, an_empty_map_converts_nothing_and_clears_cleanly) {
    TempoMap map;
    CHECK(map.empty());
    CHECK_NEAR(map.samples_at(960, kPpq, kRate), 0.0, 1e-12);
    CHECK_NEAR(map.tick_at(48000.0, kPpq, kRate), 0.0, 1e-12);
    CHECK_NEAR(map.bpm_at(0), 0.0, 1e-12);
    map.set_constant(100.0);
    map.clear();
    CHECK(map.empty());
    CHECK_EQ(map.point_count(), 0);
}

// ---- ramps: tempo moving in a straight line instead of stepping ----

namespace {

// Numeric check of the same integral, so the closed form is tested against something
// that shares no algebra with it.
double numeric_seconds(Tick from, Tick to, double bpm_a, double bpm_b, int steps) {
    double total = 0.0;
    const double span = static_cast<double>(to - from);
    const double slope = (bpm_b - bpm_a) / span;
    for (int i = 0; i < steps; ++i) {
        const double mid = static_cast<double>(from) + span * (static_cast<double>(i) + 0.5) / steps;
        const double bpm = bpm_a + slope * (mid - static_cast<double>(from));
        total += (span / steps) * (60.0 / (bpm * static_cast<double>(kPpq)));
    }
    return total;
}

}  // namespace

TEST(tempo_map, a_ramp_moves_the_tempo_between_its_points) {
    TempoMap map;
    std::string error;
    TempoPoint a{0, 120.0, true};
    TempoPoint b{4 * kPpq, 60.0, false};
    CHECK(map.set({a, b}, &error));
    CHECK(error.empty());
    CHECK_NEAR(map.bpm_for(0.0), 120.0, 1e-12);
    CHECK_NEAR(map.bpm_for(4.0 * kPpq), 60.0, 1e-12);
    CHECK_NEAR(map.bpm_for(2.0 * kPpq), 90.0, 1e-12);   // halfway in ticks, halfway in bpm
    CHECK_NEAR(map.bpm_for(1.0 * kPpq), 105.0, 1e-12);
    // The ramp is monotonic, so a later tick is never faster than an earlier one.
    CHECK(map.bpm_for(3.0 * kPpq) < map.bpm_for(2.0 * kPpq));
}

TEST(tempo_map, a_ramp_integrates_to_the_same_time_as_a_numeric_sum) {
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0, true}, {4 * kPpq, 60.0, false}}, &error));
    const double exact = map.samples_at(4 * kPpq, kPpq, kRate);
    const double numeric = numeric_seconds(0, 4 * kPpq, 120.0, 60.0, 200000) * kRate;
    CHECK_NEAR(exact, numeric, 0.05);
    // And the ramp is slower than holding 120 and faster than holding 60 throughout.
    CHECK(exact > map.samples_at(4 * kPpq, kPpq, kRate) * 0.0);   // sanity: positive
    const double as_fast = 4.0 * kPpq * (60.0 / (120.0 * kPpq)) * kRate;
    const double as_slow = 4.0 * kPpq * (60.0 / (60.0 * kPpq)) * kRate;
    CHECK(exact > as_fast);
    CHECK(exact < as_slow);
}

TEST(tempo_map, a_ramp_with_equal_ends_is_exactly_a_hold) {
    TempoMap ramped;
    TempoMap held;
    std::string error;
    CHECK(ramped.set({{0, 100.0, true}, {8 * kPpq, 100.0, false}}, &error));
    CHECK(held.set({{0, 100.0}, {8 * kPpq, 100.0}}, &error));
    for (Tick tick = 0; tick <= 8 * kPpq; tick += kPpq) {
        CHECK_NEAR(ramped.samples_at(tick, kPpq, kRate), held.samples_at(tick, kPpq, kRate), 1e-6);
    }
}

TEST(tempo_map, tick_at_inverts_the_ramp) {
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 90.0, true}, {8 * kPpq, 150.0, false}}, &error));
    for (int beat = 0; beat <= 32; ++beat) {
        const double tick = static_cast<double>(beat) * kPpq / 4.0;
        const double samples = map.samples_for(tick, kPpq, kRate);
        CHECK_NEAR(map.tick_at(samples, kPpq, kRate), tick, 1e-6);
    }
    // Past the last point the ramp's final tempo holds.
    CHECK_NEAR(map.bpm_for(20 * kPpq), 150.0, 1e-12);
}

TEST(tempo_map, a_ramp_on_the_last_point_is_refused) {
    TempoMap map;
    std::string error;
    CHECK(!map.set({{0, 120.0, true}}, &error));
    CHECK(error.find("ramp") != std::string::npos);
    error.clear();
    CHECK(map.set({{0, 120.0, false}, {4 * kPpq, 60.0, true}, {8 * kPpq, 90.0, false}}, &error));
    CHECK(error.empty());
}

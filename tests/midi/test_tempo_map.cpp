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

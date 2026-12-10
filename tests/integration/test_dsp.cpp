// The DSP primitives, measured on rendered audio rather than on their own
// coefficient maths: a sine goes in, the output is measured back.
#include "genesis/core/rng.hpp"
#include "genesis/dsp/biquad.hpp"
#include "harness.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::dsp;

namespace {

constexpr double kPi = 3.14159265358979323846;

// Renders a sine through a filter and returns the measured gain in dB at that
// frequency, after the filter has settled.
double measured_gain_db(double frequency_hz, double sample_rate, Biquad& filter) {
    const int settle = static_cast<int>(sample_rate * 0.25);
    const int measure = static_cast<int>(sample_rate * 0.5);
    double input_sum = 0.0;
    double output_sum = 0.0;
    for (int i = 0; i < settle + measure; ++i) {
        const double phase = 2.0 * kPi * frequency_hz * static_cast<double>(i) / sample_rate;
        const double input = std::sin(phase);
        const double output = filter.process(input);
        if (i >= settle) {
            input_sum += input * input;
            output_sum += output * output;
        }
    }
    const double in_rms = std::sqrt(input_sum / static_cast<double>(measure));
    const double out_rms = std::sqrt(output_sum / static_cast<double>(measure));
    return 20.0 * std::log10(out_rms / in_rms);
}

Biquad make(FilterKind kind, double frequency_hz, double q, double gain_db, double sample_rate = 48000.0) {
    Biquad filter;
    BiquadSettings settings;
    settings.kind = kind;
    settings.frequency_hz = frequency_hz;
    settings.q = q;
    settings.gain_db = gain_db;
    std::string error;
    CHECK(filter.configure(settings, sample_rate, &error));
    CHECK(error.empty());
    return filter;
}

}  // namespace

TEST(dsp, a_peaking_band_boosts_its_own_frequency_and_leaves_far_ones_alone) {
    Biquad filter = make(FilterKind::Peak, 1000.0, 0.9, 6.0);
    const double at_centre = measured_gain_db(1000.0, 48000.0, filter);
    CHECK_NEAR(at_centre, 6.0, 0.15);
    filter.reset();
    const double far_below = measured_gain_db(50.0, 48000.0, filter);
    CHECK(std::fabs(far_below) < 0.5);
    filter.reset();
    const double far_above = measured_gain_db(18000.0, 48000.0, filter);
    CHECK(std::fabs(far_above) < 1.0);
    // The analytic response agrees with the rendered measurement.
    Biquad analytic = make(FilterKind::Peak, 1000.0, 0.9, 6.0);
    CHECK_NEAR(analytic.magnitude_db(1000.0, 48000.0), 6.0, 0.1);
}

TEST(dsp, a_high_pass_cuts_below_its_corner_and_passes_above) {
    Biquad filter = make(FilterKind::HighPass, 1000.0, 0.707, 0.0);
    const double below = measured_gain_db(125.0, 48000.0, filter);
    CHECK(below < -35.0);
    filter.reset();
    const double at_corner = measured_gain_db(1000.0, 48000.0, filter);
    CHECK_NEAR(at_corner, -3.0, 0.5);
    filter.reset();
    const double above = measured_gain_db(8000.0, 48000.0, filter);
    CHECK(std::fabs(above) < 0.3);
}

TEST(dsp, cascading_two_low_passes_steepens_the_slope) {
    FilterCascade one;
    FilterCascade two;
    std::string error;
    CHECK(one.configure(FilterKind::LowPass, 2000.0, 0.707, 0.0, 1, 48000.0, &error));
    CHECK(two.configure(FilterKind::LowPass, 2000.0, 0.707, 0.0, 2, 48000.0, &error));
    const double one_db = one.magnitude_db(8000.0, 48000.0);
    const double two_db = two.magnitude_db(8000.0, 48000.0);
    // 8 kHz is two octaves above a 2 kHz corner: a two-pole filter is about
    // 12 dB per octave, so about -24 dB, and four poles about -48 dB.
    CHECK_NEAR(one_db, -24.0, 2.0);
    CHECK_NEAR(two_db, -48.0, 4.0);
    CHECK(two_db < one_db - 20.0);
    FilterCascade too_many;
    CHECK(!too_many.configure(FilterKind::LowPass, 2000.0, 0.707, 0.0, 5, 48000.0, &error));
}

TEST(dsp, shelves_lift_their_own_end_of_the_spectrum) {
    Biquad low = make(FilterKind::LowShelf, 200.0, 0.707, 6.0);
    CHECK_NEAR(low.magnitude_db(20.0, 48000.0), 6.0, 1.0);
    CHECK(std::fabs(low.magnitude_db(10000.0, 48000.0)) < 1.0);
    Biquad high = make(FilterKind::HighShelf, 6000.0, 0.707, -6.0);
    CHECK_NEAR(high.magnitude_db(20000.0, 48000.0), -6.0, 1.5);
    CHECK(std::fabs(high.magnitude_db(100.0, 48000.0)) < 1.0);
}

TEST(dsp, an_extreme_setting_stays_stable_and_finite) {
    Biquad filter = make(FilterKind::Peak, 40.0, 38.0, 24.0);
    Rng rng(1);
    double peak = 0.0;
    for (int i = 0; i < 480000; ++i) {
        const double input = rng.next_double() * 2.0 - 1.0;
        const double output = filter.process(input);
        CHECK(std::isfinite(output));
        if (!std::isfinite(output)) {
            break;
        }
        peak = std::max(peak, std::fabs(output));
    }
    // A 24 dB boost at Q 38 is allowed to be loud, but not to run away.
    CHECK(peak < 64.0);
    std::string error;
    BiquadSettings bad;
    bad.frequency_hz = 30000.0;
    CHECK(!bad.validate(48000.0, &error));       // above Nyquist
    bad = BiquadSettings{};
    bad.q = 0.0;
    CHECK(!bad.validate(48000.0, &error));
    bad = BiquadSettings{};
    bad.gain_db = 80.0;
    CHECK(!bad.validate(48000.0, &error));
}

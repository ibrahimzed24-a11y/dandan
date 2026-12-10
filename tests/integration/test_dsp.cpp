// The DSP primitives, measured on rendered audio rather than on their own
// coefficient maths: a sine goes in, the output is measured back.
#include "genesis/core/rng.hpp"
#include "genesis/dsp/biquad.hpp"
#include "genesis/dsp/dynamics.hpp"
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

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

// RMS level in dB of a steady sine, measured after a settling period.
double sine_level_db(double amplitude, double frequency_hz, double sample_rate, int frames) {
    double sum = 0.0;
    for (int i = 0; i < frames; ++i) {
        const double value = amplitude * std::sin(kTwoPi * frequency_hz * static_cast<double>(i) / sample_rate);
        sum += value * value;
    }
    return 10.0 * std::log10(std::max(sum / static_cast<double>(frames), 1e-24));
}

}  // namespace

TEST(dsp, the_compressor_pulls_a_loud_sine_down_by_the_ratio_it_was_given) {
    Compressor compressor;
    CompressorSettings settings;
    settings.threshold_db = -20.0;
    settings.ratio = 4.0;
    settings.attack_ms = 1.0;
    settings.release_ms = 50.0;
    settings.knee_db = 0.0;
    settings.makeup_db = 0.0;
    std::string error;
    CHECK(compressor.configure(settings, 48000.0, &error));
    CHECK(error.empty());

    // A sine at -6 dBFS peak sits 14 dB over the threshold; at 4:1 it should come
    // out 14/4 = 3.5 dB over, which is -16.5 dBFS.
    const double input_peak = 0.5;
    const int frames = 48000;
    double sum = 0.0;
    for (int i = 0; i < frames; ++i) {
        double left = input_peak * std::sin(kTwoPi * 440.0 * static_cast<double>(i) / 48000.0);
        double right = left;
        compressor.process(left, right);
        if (i > frames / 2) {
            sum += left * left;
        }
    }
    const double output_db = 10.0 * std::log10(sum / static_cast<double>(frames / 2));
    const double input_db = sine_level_db(input_peak, 440.0, 48000.0, frames / 2);
    const double reduction = input_db - output_db;
    CHECK_NEAR(reduction, 10.5, 1.0);            // 14 dB over, 4:1, so 3.5 dB over
    CHECK_NEAR(compressor.gain_reduction_db(), 10.5, 1.0);

    // A signal under the threshold is left alone.
    compressor.reset();
    double quiet_left = 0.01;
    double quiet_right = 0.01;
    for (int i = 0; i < 24000; ++i) {
        quiet_left = 0.01 * std::sin(kTwoPi * 440.0 * static_cast<double>(i) / 48000.0);
        quiet_right = quiet_left;
        compressor.process(quiet_left, quiet_right);
    }
    CHECK(std::fabs(compressor.gain_reduction_db()) < 0.5);
    CHECK(std::isfinite(quiet_left));
}

TEST(dsp, the_compressor_releases_after_the_loud_part_ends) {
    Compressor compressor;
    CompressorSettings settings;
    settings.threshold_db = -20.0;
    settings.ratio = 8.0;
    settings.attack_ms = 1.0;
    settings.release_ms = 100.0;
    settings.knee_db = 0.0;
    std::string error;
    CHECK(compressor.configure(settings, 48000.0, &error));
    for (int i = 0; i < 24000; ++i) {
        double left = 0.5 * std::sin(kTwoPi * 440.0 * static_cast<double>(i) / 48000.0);
        double right = left;
        compressor.process(left, right);
    }
    const double held = compressor.gain_reduction_db();
    CHECK(held > 6.0);
    // 100 ms release: after 100 ms the gain reduction should be most of the way
    // back to zero (one time constant is 63% of the way).
    for (int i = 0; i < 4800; ++i) {
        double left = 0.0;
        double right = 0.0;
        compressor.process(left, right);
    }
    const double released = compressor.gain_reduction_db();
    CHECK(released < held * 0.4);
}

TEST(dsp, the_gate_closes_below_its_threshold_and_opens_above_it) {
    Gate gate;
    GateSettings settings;
    settings.threshold_db = -40.0;
    settings.attack_ms = 1.0;
    settings.release_ms = 20.0;
    settings.range_db = -60.0;
    std::string error;
    CHECK(gate.configure(settings, 48000.0, &error));

    double loud_left = 0.5;
    double loud_right = 0.5;
    for (int i = 0; i < 2400; ++i) {
        loud_left = 0.5 * std::sin(kTwoPi * 200.0 * static_cast<double>(i) / 48000.0);
        loud_right = loud_left;
        gate.process(loud_left, loud_right);
    }
    CHECK(gate.is_open());
    CHECK(std::fabs(gate.gain_db()) < 1.0);

    for (int i = 0; i < 48000; ++i) {
        double quiet_left = 0.0005 * std::sin(kTwoPi * 200.0 * static_cast<double>(i) / 48000.0);
        double quiet_right = quiet_left;
        gate.process(quiet_left, quiet_right);
    }
    CHECK(!gate.is_open());
    CHECK(gate.gain_db() < -50.0);
}

TEST(dsp, the_limiter_holds_its_ceiling_on_a_signal_that_would_overload) {
    Limiter limiter;
    LimiterSettings settings;
    settings.ceiling_db = -1.0;
    settings.lookahead_ms = 2.0;
    settings.release_ms = 80.0;
    std::string error;
    CHECK(limiter.configure(settings, 48000.0, &error));
    CHECK(limiter.lookahead_frames() > 0u);

    double peak = 0.0;
    for (int i = 0; i < 96000; ++i) {
        // A sine four times over the ceiling, so the limiter has to work.
        double left = 4.0 * std::sin(kTwoPi * 220.0 * static_cast<double>(i) / 48000.0);
        double right = left;
        limiter.process(left, right);
        if (i > 4800) {
            peak = std::max(peak, std::max(std::fabs(left), std::fabs(right)));
        }
    }
    const double ceiling = std::pow(10.0, -1.0 / 20.0);
    CHECK(peak <= ceiling + 1e-9);
    CHECK(limiter.gain_reduction_db() > 10.0);
}

TEST(dsp, the_clipper_shapes_its_ceiling_and_counts_what_it_caught) {
    Clipper soft;
    ClipperSettings settings;
    settings.kind = ClipKind::Soft;
    settings.drive_db = 12.0;
    settings.ceiling_db = -0.5;
    std::string error;
    CHECK(soft.configure(settings, &error));
    const double ceiling = std::pow(10.0, -0.5 / 20.0);
    double peak = 0.0;
    for (int i = 0; i < 4800; ++i) {
        double left = 0.9 * std::sin(kTwoPi * 100.0 * static_cast<double>(i) / 48000.0);
        double right = left;
        soft.process(left, right);
        peak = std::max(peak, std::fabs(left));
        CHECK(std::isfinite(left));
    }
    CHECK(peak <= ceiling + 1e-9);
    CHECK(soft.clipped_samples() > 0u);

    Clipper hard;
    settings.kind = ClipKind::Hard;
    CHECK(hard.configure(settings, &error));
    double hard_peak = 0.0;
    for (int i = 0; i < 4800; ++i) {
        double left = 0.9 * std::sin(kTwoPi * 100.0 * static_cast<double>(i) / 48000.0);
        double right = left;
        hard.process(left, right);
        hard_peak = std::max(hard_peak, std::fabs(left));
    }
    CHECK_NEAR(hard_peak, ceiling, 1e-9);   // hard clipping reaches the ceiling flat
    CHECK(hard.clipped_samples() > 0u);
}

TEST(dsp, dynamics_settings_outside_their_range_are_refused) {
    std::string error;
    CompressorSettings compressor;
    compressor.ratio = 0.5;
    CHECK(!compressor.validate(&error));
    compressor = CompressorSettings{};
    compressor.attack_ms = -1.0;
    CHECK(!compressor.validate(&error));
    GateSettings gate;
    gate.range_db = 10.0;
    CHECK(!gate.validate(&error));
    LimiterSettings limiter;
    limiter.lookahead_ms = 40.0;
    CHECK(!limiter.validate(&error));
    ClipperSettings clipper;
    clipper.drive_db = 60.0;
    CHECK(!clipper.validate(&error));
    // And a refusal leaves the object unusable rather than half configured.
    Compressor refused;
    CompressorSettings bad;
    bad.ratio = 100.0;
    CHECK(!refused.configure(bad, 48000.0, &error));
}

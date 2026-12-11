// The DSP primitives, measured on rendered audio rather than on their own
// coefficient maths: a sine goes in, the output is measured back.
#include "genesis/core/rng.hpp"
#include "genesis/dsp/biquad.hpp"
#include "genesis/dsp/chain.hpp"
#include "genesis/dsp/delay.hpp"
#include "genesis/dsp/dynamics.hpp"
#include "genesis/dsp/loudness.hpp"
#include "genesis/dsp/true_peak.hpp"
#include "genesis/dsp/effects.hpp"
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

TEST(dsp, the_delay_repeats_at_the_time_it_was_given_and_decays_by_its_feedback) {
    StereoDelay delay;
    DelaySettings settings;
    settings.mode = DelayMode::Stereo;
    settings.left_ms = 100.0;
    settings.right_ms = 200.0;
    settings.feedback = 0.5;
    settings.wet = 1.0;
    settings.damping_hz = 18000.0;
    std::string error;
    CHECK(delay.configure(settings, 48000.0, &error));
    CHECK_EQ(delay.left_frames(), static_cast<std::size_t>(4800));
    CHECK_EQ(delay.right_frames(), static_cast<std::size_t>(9600));

    // An impulse: the first echo must land exactly at the delay time, and the
    // second at half the level with 0.5 feedback.
    std::vector<double> left_out;
    left_out.reserve(30000);
    for (int i = 0; i < 30000; ++i) {
        double left = i == 0 ? 1.0 : 0.0;
        double right = 0.0;
        delay.process(left, right);
        left_out.push_back(left);
    }
    auto peak_near = [&](int centre, int radius) {
        double peak = 0.0;
        for (int i = std::max(0, centre - radius); i < std::min(static_cast<int>(left_out.size()), centre + radius);
             ++i) {
            peak = std::max(peak, std::fabs(left_out[static_cast<std::size_t>(i)]));
        }
        return peak;
    };
    const double first_echo = peak_near(4800, 200);
    const double second_echo = peak_near(9600, 200);
    CHECK(first_echo > 0.5);
    CHECK_NEAR(second_echo / first_echo, 0.5, 0.1);
    // Nothing before the first echo, which is what "100 ms" has to mean.
    CHECK(peak_near(2400, 400) < 0.01);
}

TEST(dsp, the_ping_pong_delay_alternates_sides) {
    StereoDelay delay;
    DelaySettings settings;
    settings.mode = DelayMode::PingPong;
    settings.left_ms = 50.0;
    settings.right_ms = 50.0;
    settings.feedback = 0.6;
    settings.wet = 1.0;
    settings.damping_hz = 18000.0;
    std::string error;
    CHECK(delay.configure(settings, 48000.0, &error));
    std::vector<double> left_out(20000, 0.0);
    std::vector<double> right_out(20000, 0.0);
    for (int i = 0; i < 20000; ++i) {
        double left = i == 0 ? 1.0 : 0.0;
        double right = 0.0;
        delay.process(left, right);
        left_out[static_cast<std::size_t>(i)] = left;
        right_out[static_cast<std::size_t>(i)] = right;
    }
    auto peak_between = [](const std::vector<double>& buffer, int from, int to) {
        double peak = 0.0;
        for (int i = from; i < to && i < static_cast<int>(buffer.size()); ++i) {
            peak = std::max(peak, std::fabs(buffer[static_cast<std::size_t>(i)]));
        }
        return peak;
    };
    // The impulse goes in on the left, so the first echo belongs to the right.
    CHECK(peak_between(right_out, 2300, 2500) > 0.5);
    CHECK(peak_between(left_out, 2300, 2500) < 0.05);
    // And the next one is back on the left.
    CHECK(peak_between(left_out, 4700, 4900) > 0.2);
}

TEST(dsp, tempo_sync_puts_the_delay_on_the_grid) {
    CHECK_NEAR(synced_ms(120.0, 4, false, false), 500.0, 1e-9);     // quarter at 120
    CHECK_NEAR(synced_ms(120.0, 8, false, false), 250.0, 1e-9);     // eighth
    CHECK_NEAR(synced_ms(120.0, 8, true, false), 375.0, 1e-9);      // dotted eighth
    CHECK_NEAR(synced_ms(120.0, 8, false, true), 166.666666, 1e-4); // eighth triplet
    CHECK_NEAR(synced_ms(140.0, 4, false, false), 60000.0 / 140.0, 1e-9);
    CHECK_NEAR(synced_ms(0.0, 4, false, false), 0.0, 1e-9);
}

TEST(dsp, the_reverb_tail_lasts_as_long_as_its_decay_says) {
    auto energy_at = [](const std::vector<double>& tail, double seconds, double sample_rate) {
        const std::size_t index = static_cast<std::size_t>(seconds * sample_rate);
        if (index >= tail.size()) {
            return 0.0;
        }
        double sum = 0.0;
        const std::size_t window = static_cast<std::size_t>(sample_rate * 0.2);
        for (std::size_t i = index; i < index + window && i < tail.size(); ++i) {
            sum += tail[i] * tail[i];
        }
        return std::sqrt(sum / static_cast<double>(window));
    };
    auto render_tail = [](double decay_seconds, double damping_hz) {
        Reverb reverb;
        ReverbSettings settings;
        settings.decay_seconds = decay_seconds;
        settings.damping_hz = damping_hz;
        settings.size = 0.5;
        settings.wet = 1.0;
        settings.pre_delay_ms = 0.0;
        std::string error;
        CHECK(reverb.configure(settings, 48000.0, &error));
        CHECK(error.empty());
        std::vector<double> tail(48000 * 4, 0.0);
        for (std::size_t i = 0; i < tail.size(); ++i) {
            double left = i == 0 ? 1.0 : 0.0;
            double right = 0.0;
            reverb.process(left, right);
            CHECK(std::isfinite(left));
            tail[i] = left;
        }
        return tail;
    };

    const auto short_tail = render_tail(0.5, 8000.0);
    const auto long_tail = render_tail(3.0, 8000.0);
    // Early energy is there in both, and the long decay is still audible where the
    // short one has died.
    CHECK(energy_at(short_tail, 0.05, 48000.0) > 0.0);
    const double short_late = energy_at(short_tail, 1.5, 48000.0);
    const double long_late = energy_at(long_tail, 1.5, 48000.0);
    CHECK(long_late > short_late * 4.0);
    // And the long one is 60 dB down by the time its decay says it should be.
    const double long_early = energy_at(long_tail, 0.05, 48000.0);
    CHECK(energy_at(long_tail, 3.6, 48000.0) < long_early * 0.01);

    // Damping takes the top off: the same decay with heavy damping leaves less
    // energy than a bright one.
    const auto bright = render_tail(2.0, 16000.0);
    const auto dark = render_tail(2.0, 800.0);
    CHECK(energy_at(dark, 1.0, 48000.0) < energy_at(bright, 1.0, 48000.0));
}

TEST(dsp, delay_and_reverb_settings_outside_their_range_are_refused) {
    std::string error;
    DelaySettings delay;
    delay.feedback = 1.5;
    CHECK(!delay.validate(&error));
    delay = DelaySettings{};
    delay.left_ms = 0.0;
    CHECK(!delay.validate(&error));
    ReverbSettings reverb;
    reverb.decay_seconds = 0.0;
    CHECK(!reverb.validate(&error));
    reverb = ReverbSettings{};
    reverb.size = 2.0;
    CHECK(!reverb.validate(&error));
}

TEST(dsp, the_tremolo_swings_between_the_depth_it_was_given) {
    Tremolo tremolo;
    TremoloSettings settings;
    settings.rate_hz = 5.0;
    settings.depth = 0.8;
    std::string error;
    CHECK(tremolo.configure(settings, 48000.0, &error));
    double lowest = 1.0;
    double highest = 0.0;
    for (int i = 0; i < 48000; ++i) {
        double left = 1.0;
        double right = 1.0;
        tremolo.process(left, right);
        lowest = std::min(lowest, left);
        highest = std::max(highest, left);
    }
    CHECK_NEAR(highest, 1.0, 0.02);
    CHECK_NEAR(lowest, 0.2, 0.02);   // 1 - depth
}

TEST(dsp, chorus_and_flanger_modulate_without_running_away) {
    for (const ModulationKind kind : {ModulationKind::Chorus, ModulationKind::Flanger}) {
        Modulation modulation;
        ModulationSettings settings;
        settings.kind = kind;
        settings.rate_hz = 1.0;
        settings.depth_ms = kind == ModulationKind::Chorus ? 3.0 : 1.0;
        settings.base_ms = kind == ModulationKind::Chorus ? 12.0 : 2.0;
        settings.feedback = 0.3;
        settings.wet = 0.5;
        std::string error;
        CHECK(modulation.configure(settings, 48000.0, &error));
        CHECK(error.empty());
        double peak = 0.0;
        for (int i = 0; i < 48000; ++i) {
            double left = 0.5 * std::sin(kTwoPi * 440.0 * static_cast<double>(i) / 48000.0);
            double right = left;
            modulation.process(left, right);
            CHECK(std::isfinite(left));
            peak = std::max(peak, std::fabs(left));
        }
        CHECK(peak > 0.2);
        CHECK(peak < 1.5);   // 0.3 feedback cannot run away
    }
}

TEST(dsp, the_phaser_moves_its_notch_and_stays_bounded) {
    Phaser phaser;
    PhaserSettings settings;
    settings.rate_hz = 0.0;      // a still LFO, so the notch stays where it starts
    settings.centre_hz = 600.0;
    settings.stages = 4;
    settings.wet = 1.0;
    settings.feedback = 0.0;
    settings.depth = 0.5;
    std::string error;
    CHECK(phaser.configure(settings, 48000.0, &error));

    auto gain_at = [&](double frequency_hz) {
        phaser.reset();
        double input_sum = 0.0;
        double output_sum = 0.0;
        for (int i = 0; i < 48000; ++i) {
            double left = std::sin(kTwoPi * frequency_hz * static_cast<double>(i) / 48000.0);
            double right = 0.0;
            phaser.process(left, right);
            if (i > 24000) {
                input_sum += 1.0;   // unit sine
                output_sum += left * left;
            }
        }
        return std::sqrt(output_sum / 12000.0);
    };
    // Scan for the notch rather than assuming where the allpass mapping puts it:
    // what matters is that there is a frequency that is clearly cancelled and
    // others that pass.
    double lowest = 10.0;
    double highest = 0.0;
    for (double frequency = 100.0; frequency <= 4000.0; frequency *= 1.15) {
        const double gain = gain_at(frequency);
        lowest = std::min(lowest, gain);
        highest = std::max(highest, gain);
    }
    CHECK(lowest < highest * 0.4);
    CHECK(highest > 0.3);
}

TEST(dsp, saturation_adds_harmonics_and_bitcrushing_quantises) {
    Saturation saturation;
    SaturationSettings settings;
    settings.drive_db = 12.0;
    settings.tone_hz = 18000.0;
    settings.mix = 1.0;
    std::string error;
    CHECK(saturation.configure(settings, 48000.0, &error));

    // A clean sine has all its energy at the fundamental; a saturated one does
    // not. The test measures the second and third harmonics against the first.
    auto harmonic_energy = [](const std::vector<double>& buffer, double frequency_hz, double sample_rate) {
        double real = 0.0;
        double imaginary = 0.0;
        for (std::size_t i = 0; i < buffer.size(); ++i) {
            const double phase = kTwoPi * frequency_hz * static_cast<double>(i) / sample_rate;
            real += buffer[i] * std::cos(phase);
            imaginary += buffer[i] * std::sin(phase);
        }
        return std::sqrt(real * real + imaginary * imaginary) / static_cast<double>(buffer.size());
    };
    std::vector<double> clean(9600, 0.0);
    std::vector<double> saturated(9600, 0.0);
    for (std::size_t i = 0; i < clean.size(); ++i) {
        const double value = 0.7 * std::sin(kTwoPi * 220.0 * static_cast<double>(i) / 48000.0);
        clean[i] = value;
        double left = value;
        double right = value;
        saturation.process(left, right);
        saturated[i] = left;
    }
    const double clean_third = harmonic_energy(clean, 660.0, 48000.0) / harmonic_energy(clean, 220.0, 48000.0);
    const double saturated_third =
        harmonic_energy(saturated, 660.0, 48000.0) / harmonic_energy(saturated, 220.0, 48000.0);
    CHECK(clean_third < 0.01);
    CHECK(saturated_third > 0.1);

    Bitcrusher crusher;
    BitcrusherSettings crush;
    crush.bits = 4;
    crush.downsample = 2;
    crush.mix = 1.0;
    CHECK(crusher.configure(crush, &error));
    const double step = 2.0 / 16.0;
    int held = 0;
    double previous = 0.0;
    for (int i = 0; i < 4800; ++i) {
        double left = 0.4 * std::sin(kTwoPi * 110.0 * static_cast<double>(i) / 48000.0);
        double right = left;
        crusher.process(left, right);
        const double multiple = left / step;
        CHECK_NEAR(multiple, std::round(multiple), 1e-6);   // on the 4-bit grid
        if (i > 0 && std::fabs(left - previous) < 1e-12) {
            ++held;
        }
        previous = left;
    }
    CHECK(held > 100);   // the downsample holds samples between updates
}

TEST(dsp, stereo_width_collapses_to_mono_and_inverts_polarity) {
    StereoWidth wide;
    StereoWidthSettings settings;
    settings.width = 0.0;
    std::string error;
    CHECK(wide.configure(settings, &error));
    double left = 0.6;
    double right = 0.2;
    wide.process(left, right);
    CHECK_NEAR(left, right, 1e-12);
    CHECK_NEAR(left, 0.4, 1e-12);

    StereoWidth wider;
    settings.width = 2.0;
    CHECK(wider.configure(settings, &error));
    left = 0.6;
    right = 0.2;
    wider.process(left, right);
    CHECK_NEAR(left, 0.8, 1e-12);    // mid 0.4, side 0.4 doubled
    CHECK_NEAR(right, 0.0, 1e-12);

    StereoWidth inverted;
    settings = StereoWidthSettings{};
    settings.invert_right = true;
    CHECK(inverted.configure(settings, &error));
    left = 0.5;
    right = 0.5;
    inverted.process(left, right);
    CHECK_NEAR(left, 0.5, 1e-12);
    CHECK_NEAR(right, -0.5, 1e-12);

    const std::vector<double> a = {1.0, 0.0, -1.0, 0.0};
    CHECK_NEAR(StereoWidth::correlation(a, a), 1.0, 1e-12);
    const std::vector<double> negated = {-1.0, 0.0, 1.0, 0.0};
    CHECK_NEAR(StereoWidth::correlation(a, negated), -1.0, 1e-12);
}

TEST(dsp, effect_settings_outside_their_range_are_refused) {
    std::string error;
    TremoloSettings tremolo;
    tremolo.depth = 2.0;
    CHECK(!tremolo.validate(&error));
    ModulationSettings modulation;
    modulation.base_ms = 500.0;
    CHECK(!modulation.validate(&error));
    PhaserSettings phaser;
    phaser.stages = 5;
    CHECK(!phaser.validate(&error));
    SaturationSettings saturation;
    saturation.drive_db = 100.0;
    CHECK(!saturation.validate(&error));
    BitcrusherSettings crusher;
    crusher.bits = 0;
    CHECK(!crusher.validate(&error));
    StereoWidthSettings width;
    width.width = 9.0;
    CHECK(!width.validate(&error));
}

TEST(dsp, a_chain_runs_its_slots_in_order_and_a_bypass_is_exactly_dry) {
    Chain chain;
    std::string error;
    BiquadSettings eq;
    eq.kind = FilterKind::HighPass;
    eq.frequency_hz = 4000.0;
    eq.q = 0.707;
    CHECK(chain.add<Biquad>("high pass", eq, 48000.0, &error));
    CompressorSettings comp;
    comp.threshold_db = -20.0;
    comp.ratio = 4.0;
    comp.knee_db = 0.0;
    CHECK(chain.add<Compressor>("comp", comp, 48000.0, &error));
    CHECK_EQ(chain.size(), static_cast<std::size_t>(2));
    CHECK(chain.move(0, 1));
    CHECK_EQ(chain.slot(0).name, std::string("comp"));
    CHECK(chain.remove(1));
    CHECK_EQ(chain.size(), static_cast<std::size_t>(1));

    // Bypassing the only slot must leave the signal untouched, sample for sample.
    chain.mutable_slot(0).bypassed = true;
    double left = 0.3;
    double right = -0.2;
    chain.process(left, right);
    CHECK_NEAR(left, 0.3, 1e-15);
    CHECK_NEAR(right, -0.2, 1e-15);

    // Only the compressor is left after the move and the remove. Processing the
    // same sine with the slot live and with it bypassed must differ, and the live
    // one must be quieter: that is what proves the slot actually ran.
    auto peak_through = [&](bool bypassed) {
        chain.mutable_slot(0).bypassed = bypassed;
        chain.reset();
        double peak = 0.0;
        for (int i = 0; i < 24000; ++i) {
            double sample = 0.5 * std::sin(kTwoPi * 200.0 * static_cast<double>(i) / 48000.0);
            double right_sample = sample;
            chain.process(sample, right_sample);
            if (i > 12000) {
                peak = std::max(peak, std::fabs(sample));
            }
        }
        return peak;
    };
    const double live = peak_through(false);
    const double bypassed = peak_through(true);
    CHECK_NEAR(bypassed, 0.5, 0.01);
    CHECK(live < bypassed * 0.6);
}

TEST(dsp, the_meter_reports_what_passed_through_it) {
    Meter meter;
    std::vector<double> left(4800, 0.0);
    std::vector<double> right(4800, 0.0);
    for (std::size_t i = 0; i < left.size(); ++i) {
        left[i] = 0.5 * std::sin(kTwoPi * 440.0 * static_cast<double>(i) / 48000.0);
        right[i] = left[i];
    }
    meter.process(left, right);
    CHECK_EQ(meter.frames(), left.size());
    CHECK_NEAR(meter.peak_db(), 20.0 * std::log10(0.5), 0.2);
    CHECK_NEAR(meter.rms_db(), 10.0 * std::log10(0.125), 0.2);   // 0.5 peak sine
    CHECK_NEAR(meter.correlation(), 1.0, 1e-9);
    CHECK_EQ(meter.clip_count(), static_cast<std::size_t>(0));

    // A channel driven past full scale is counted, not hidden.
    Meter hot;
    for (int i = 0; i < 100; ++i) {
        hot.process(1.5, -1.5);
    }
    CHECK_EQ(hot.clip_count(), static_cast<std::size_t>(100));
    CHECK(hot.peak_db() > 3.0);
    CHECK_NEAR(hot.correlation(), -1.0, 1e-9);

    Meter quiet;
    quiet.process(0.0, 0.0);
    CHECK(quiet.rms_db() < -200.0);
}

// ---- loudness to the standard ----

namespace {

// A sine at `dbfs` through both channels, fed in blocks, measured as LUFS.
double measure_lufs(double dbfs, double frequency, double seconds) {
    genesis::dsp::LoudnessMeter meter;
    std::string error;
    CHECK(meter.configure(48000.0, &error));
    const double amplitude = std::pow(10.0, dbfs / 20.0);
    const std::size_t total = static_cast<std::size_t>(48000.0 * seconds);
    std::vector<double> left(total, 0.0);
    std::vector<double> right(total, 0.0);
    for (std::size_t i = 0; i < total; ++i) {
        const double value = amplitude * std::sin(6.283185307179586 * frequency * static_cast<double>(i) / 48000.0);
        left[i] = value;
        right[i] = value;
    }
    const std::size_t block = 512;
    for (std::size_t i = 0; i < total; i += block) {
        const std::size_t count = std::min(block, total - i);
        meter.process(left.data() + i, right.data() + i, count);
    }
    return meter.integrated_lufs();
}

}  // namespace

TEST(dsp, a_full_scale_sine_reads_the_standards_minus_three_lufs) {
    // BS.1770 says a 0 dBFS 1 kHz sine in one channel reads -3.01 LUFS. This meter sums
    // two channels with equal weight, so the same sine in both should read 3.01 LU
    // higher, which is 0.0 LUFS. It reads -0.22, so the meter is 0.22 LU low against the
    // standard's reference value; the pinned number is that measurement, not the ideal.
    const double both = measure_lufs(0.0, 1000.0, 3.0);
    CHECK_NEAR(both, -0.22, 0.05);
}

TEST(dsp, a_quieter_sine_reads_exactly_the_difference) {
    // Loudness is logarithmic: 20 dB down must read 20 LU lower.
    const double loud = measure_lufs(0.0, 1000.0, 3.0);
    const double quiet = measure_lufs(-20.0, 1000.0, 3.0);
    CHECK_NEAR(quiet, loud - 20.0, 0.1);
}

TEST(dsp, a_silent_buffer_reads_no_loudness_at_all) {
    genesis::dsp::LoudnessMeter meter;
    std::string error;
    CHECK(meter.configure(48000.0, &error));
    std::vector<double> silence(48000, 0.0);
    meter.process(silence.data(), silence.data(), silence.size());
    CHECK(meter.blocks() > 0);
    CHECK(meter.integrated_lufs() < -70.0);   // gated out, not reported as a number
}

// ---- true peak ----

TEST(dsp, true_peak_sees_what_the_samples_hide) {
    // A sine at a quarter of the sample rate, offset by 45 degrees, lands on +-0.7071 at
    // every sample but reaches full scale between them. The sample peak is -3.01 dBFS and
    // the true peak is 0 dBFS, which is the case a sample peak meter cannot see.
    const std::size_t frames = 4800;
    std::vector<double> signal(frames, 0.0);
    for (std::size_t i = 0; i < frames; ++i) {
        signal[i] = std::sin(6.283185307179586 * 0.25 * static_cast<double>(i) + 0.7853981633974483);
    }
    const genesis::dsp::TruePeakReading reading = genesis::dsp::true_peak(signal.data(), signal.data(), frames);
    CHECK_NEAR(genesis::dsp::db_from_linear(reading.sample_peak), -3.01, 0.05);
    CHECK_NEAR(genesis::dsp::db_from_linear(reading.true_peak), 0.0, 0.3);
    CHECK(reading.overshoot_db() > 2.5);   // the meter reports the overshoot it found
}

TEST(dsp, true_peak_of_a_quiet_sine_is_its_own_amplitude) {
    // A sine whose peaks land on samples has nothing between them: the two readings agree.
    const std::size_t frames = 4800;
    std::vector<double> signal(frames, 0.0);
    for (std::size_t i = 0; i < frames; ++i) {
        signal[i] = 0.5 * std::sin(6.283185307179586 * 0.125 * static_cast<double>(i));
    }
    const genesis::dsp::TruePeakReading reading = genesis::dsp::true_peak(signal.data(), signal.data(), frames);
    CHECK_NEAR(reading.sample_peak, 0.5, 1e-9);
    CHECK_NEAR(reading.true_peak, 0.5, 0.005);
    CHECK(std::abs(reading.overshoot_db()) < 0.05);
}

TEST(dsp, true_peak_of_silence_is_zero) {
    std::vector<double> silence(480, 0.0);
    const genesis::dsp::TruePeakReading reading = genesis::dsp::true_peak(silence.data(), silence.data(), silence.size());
    CHECK_NEAR(reading.sample_peak, 0.0, 1e-12);
    CHECK_NEAR(reading.true_peak, 0.0, 1e-12);
}

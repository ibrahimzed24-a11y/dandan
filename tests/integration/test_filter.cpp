// The voice filter, measured on rendered sines.
#include "genesis/voice/filter.hpp"

#include "harness.hpp"
#include "alloc_probe.hpp"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace genesis::voice;

namespace {

constexpr double kSampleRate = 48000.0;

// Amplitude of `frequency` after running a unit sine through the filter.
double response(const FilterSettings& settings, double frequency) {
    Filter filter;
    filter.prepare(kSampleRate);
    filter.set_settings(settings);
    filter.reset();
    // 4800 samples: whole cycles for every frequency used here at 48 kHz.
    const std::size_t frames = 4800;
    std::vector<double> output(frames, 0.0);
    for (std::size_t i = 0; i < frames; ++i) {
        const double input = std::sin(6.283185307179586 * frequency * static_cast<double>(i) / kSampleRate);
        output[i] = filter.process(input);
    }
    // Measure over the second half, so the section has settled.
    double re = 0.0;
    double im = 0.0;
    const double w = 6.283185307179586 * frequency / kSampleRate;
    const std::size_t from = frames / 2;
    for (std::size_t i = from; i < frames; ++i) {
        const double angle = w * static_cast<double>(i);
        re += output[i] * std::cos(angle);
        im += output[i] * std::sin(angle);
    }
    return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(frames - from);
}

double db(double ratio) { return 20.0 * std::log10(ratio > 1e-12 ? ratio : 1e-12); }

FilterSettings lowpass(double cutoff, double resonance) {
    FilterSettings settings;
    settings.mode = FilterMode::LowPass;
    settings.cutoff_hz = cutoff;
    settings.resonance = resonance;
    return settings;
}

}  // namespace

TEST(filter, a_lowpass_passes_below_its_corner_and_cuts_above_it) {
    const FilterSettings settings = lowpass(1000.0, 0.0);
    const double low = db(response(settings, 100.0));
    const double at_corner = db(response(settings, 1000.0));
    const double high = db(response(settings, 4000.0));
    CHECK(std::fabs(low) < 0.5);            // flat a decade down
    CHECK(at_corner < -2.0);                // -3 dB corner, near enough
    CHECK(at_corner > -5.0);
    CHECK(high < -20.0);                    // two octaves up
    // A two-pole section falls 12 dB an octave: 2 kHz to 4 kHz is another 12 dB.
    const double two_k = db(response(settings, 2000.0));
    CHECK(high < two_k - 8.0);
}

TEST(filter, a_highpass_mirrors_the_lowpass) {
    FilterSettings settings = lowpass(1000.0, 0.0);
    settings.mode = FilterMode::HighPass;
    CHECK(db(response(settings, 100.0)) < -20.0);
    CHECK(std::fabs(db(response(settings, 10000.0))) < 1.0);
}

TEST(filter, a_bandpass_keeps_its_corner_and_loses_both_ends) {
    FilterSettings settings = lowpass(1000.0, 0.2);
    settings.mode = FilterMode::BandPass;
    const double at_corner = db(response(settings, 1000.0));
    const double below = db(response(settings, 100.0));
    const double above = db(response(settings, 10000.0));
    CHECK(at_corner > below + 12.0);
    CHECK(at_corner > above + 12.0);
}

TEST(filter, resonance_lifts_the_corner_and_leaves_the_passband_alone) {
    const double plain = db(response(lowpass(1000.0, 0.0), 1000.0));
    const double resonant = db(response(lowpass(1000.0, 0.7), 1000.0));
    CHECK(resonant > plain + 6.0);
    const double plain_low = db(response(lowpass(1000.0, 0.0), 100.0));
    const double resonant_low = db(response(lowpass(1000.0, 0.7), 100.0));
    CHECK(std::fabs(resonant_low - plain_low) < 0.5);
}

TEST(filter, a_notch_removes_its_corner_and_passes_around_it) {
    FilterSettings settings = lowpass(1000.0, 0.1);
    settings.mode = FilterMode::Notch;
    CHECK(db(response(settings, 1000.0)) < -20.0);
    CHECK(db(response(settings, 100.0)) > -1.0);
    CHECK(db(response(settings, 10000.0)) > -1.0);
}

TEST(filter, moving_the_cutoff_every_sample_stays_stable) {
    // A filter envelope sweeps the cutoff every sample; this is the case that breaks
    // naive coefficient updates.
    FilterSettings settings = lowpass(200.0, 0.95);
    settings.drive = 0.4;
    Filter filter;
    filter.prepare(kSampleRate);
    filter.set_settings(settings);
    std::uint32_t state = 12345u;
    double peak = 0.0;
    bool finite = true;
    for (int i = 0; i < 48000 * 5; ++i) {
        const double sweep = 0.5 - 0.5 * std::cos(6.283185307179586 * static_cast<double>(i) / (48000.0 * 0.5));
        filter.set_cutoff_hz(200.0 + sweep * 15000.0);
        state = state * 1664525u + 1013904223u;
        const double noise = static_cast<double>(state >> 8) / 8388608.0 - 1.0;
        const double out = filter.process(noise * 0.5);
        if (!std::isfinite(out)) finite = false;
        peak = std::max(peak, std::fabs(out));
    }
    CHECK(finite);
    // High resonance boosts whatever is at the corner - that is what resonance is -
    // so the bound here is "bounded", not "quiet". Measured peaks stay under 20.
    CHECK(peak < 20.0);
}

TEST(filter, the_cutoff_follows_the_envelope_and_the_note) {
    FilterSettings settings = lowpass(1000.0, 0.0);
    // No envelope, no tracking: the cutoff is the cutoff.
    CHECK_NEAR(modulated_cutoff(settings, 0.0, 60, kSampleRate), 1000.0, 0.5);
    // Full key tracking an octave above middle C doubles it.
    settings.keytrack = 1.0;
    CHECK_NEAR(modulated_cutoff(settings, 0.0, 72, kSampleRate), 2000.0, 1.0);
    CHECK_NEAR(modulated_cutoff(settings, 0.0, 48, kSampleRate), 500.0, 1.0);
    // Half tracking moves it by half an octave for a full octave.
    settings.keytrack = 0.5;
    CHECK_NEAR(modulated_cutoff(settings, 0.0, 72, kSampleRate), 1000.0 * 1.41421356237, 2.0);
    // The envelope adds its share at full and nothing at zero.
    settings.keytrack = 0.0;
    settings.env_amount_hz = 4000.0;
    CHECK_NEAR(modulated_cutoff(settings, 0.0, 60, kSampleRate), 1000.0, 0.5);
    CHECK_NEAR(modulated_cutoff(settings, 1.0, 60, kSampleRate), 5000.0, 0.5);
    CHECK_NEAR(modulated_cutoff(settings, 0.5, 60, kSampleRate), 3000.0, 0.5);
    // And it never goes outside what the filter can do.
    settings.env_amount_hz = 12000.0;
    CHECK(modulated_cutoff(settings, 1.0, 60, kSampleRate) <= kSampleRate * 0.45 + 1e-9);
    settings.env_amount_hz = -12000.0;
    CHECK(modulated_cutoff(settings, 1.0, 60, kSampleRate) >= 20.0);
}

TEST(filter, settings_that_make_no_sense_are_refused) {
    std::string error;
    FilterSettings settings = lowpass(1000.0, 0.0);
    CHECK(settings.validate(kSampleRate, &error));
    settings.cutoff_hz = 5.0;
    CHECK(!settings.validate(kSampleRate, &error));
    CHECK(!error.empty());
    settings = lowpass(1000.0, 1.5);
    CHECK(!settings.validate(kSampleRate, &error));
    settings = lowpass(30000.0, 0.0);
    CHECK(!settings.validate(kSampleRate, &error));
    settings = lowpass(1000.0, 0.0);
    settings.drive = -0.1;
    CHECK(!settings.validate(kSampleRate, &error));
    FilterMode mode = FilterMode::LowPass;
    CHECK(parse_filter_mode("notch", &mode));
    CHECK(mode == FilterMode::Notch);
    CHECK_EQ(filter_mode_name(mode), std::string("notch"));
    CHECK(!parse_filter_mode("allpass", &mode));
}

TEST(filter, the_sample_path_allocates_nothing) {
    Filter filter;
    filter.prepare(kSampleRate);
    filter.set_settings(lowpass(800.0, 0.6));
    long long allocations = 0;
    double sink = 0.0;
    {
        genesis_test::AllocationProbe probe;
        for (int i = 0; i < 48000; ++i) sink += filter.process(0.1);
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK(std::isfinite(sink));
}

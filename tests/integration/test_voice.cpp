// The voice envelope, measured.
#include "genesis/voice/envelope.hpp"

#include "harness.hpp"
#include "alloc_probe.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace genesis::voice;

namespace {

constexpr double kSampleRate = 48000.0;

EnvelopeSettings linear_settings() {
    EnvelopeSettings settings;
    settings.attack_s = 0.01;    // 480 samples
    settings.decay_s = 0.02;     // 960 samples
    settings.sustain = 0.5;
    settings.release_s = 0.03;   // 1440 samples
    settings.curve = Curve::Linear;
    return settings;
}

// Runs the envelope for `samples` samples and returns the levels.
std::vector<double> run(Envelope& envelope, int samples) {
    std::vector<double> levels;
    levels.reserve(static_cast<std::size_t>(samples));
    for (int i = 0; i < samples; ++i) levels.push_back(envelope.process());
    return levels;
}

}  // namespace

TEST(voice, a_linear_attack_reaches_the_top_at_the_time_it_promised) {
    Envelope envelope;
    envelope.prepare(kSampleRate);
    envelope.set_settings(linear_settings());
    envelope.note_on();
    CHECK(envelope.stage() == EnvelopeStage::Attack);
    const std::vector<double> levels = run(envelope, 480);
    // Halfway through the attack a linear ramp is at half.
    CHECK_NEAR(levels[239], 0.5, 0.01);
    // And the attack ends at the top, on the sample the time says.
    CHECK_NEAR(levels[479], 1.0, 0.01);
    CHECK(envelope.stage() == EnvelopeStage::Decay);
}

TEST(voice, decay_lands_on_the_sustain_level_and_holds_it) {
    Envelope envelope;
    envelope.prepare(kSampleRate);
    envelope.set_settings(linear_settings());
    envelope.note_on();
    run(envelope, 480);                    // attack
    const std::vector<double> decay = run(envelope, 960);
    CHECK_NEAR(decay.back(), 0.5, 0.01);
    CHECK(envelope.stage() == EnvelopeStage::Sustain);
    const std::vector<double> held = run(envelope, 4800);
    for (double level : held) CHECK_NEAR(level, 0.5, 1e-9);
    CHECK(envelope.active());
}

TEST(voice, release_reaches_exact_silence_and_goes_idle) {
    Envelope envelope;
    envelope.prepare(kSampleRate);
    envelope.set_settings(linear_settings());
    envelope.note_on();
    run(envelope, 2000);   // through attack and decay into sustain
    envelope.note_off();
    CHECK(envelope.stage() == EnvelopeStage::Release);
    const std::vector<double> release = run(envelope, 1440);
    CHECK_NEAR(release[719], 0.25, 0.02);   // halfway down from 0.5
    CHECK_EQ(release.back(), 0.0);
    CHECK(envelope.stage() == EnvelopeStage::Idle);
    CHECK(!envelope.active());
    CHECK_EQ(envelope.level(), 0.0);
    // And it stays silent, exactly.
    for (double level : run(envelope, 1000)) CHECK_EQ(level, 0.0);
}

TEST(voice, an_exponential_attack_is_ahead_of_a_linear_one) {
    EnvelopeSettings settings = linear_settings();
    settings.curve = Curve::Exponential;
    Envelope envelope;
    envelope.prepare(kSampleRate);
    envelope.set_settings(settings);
    envelope.note_on();
    const std::vector<double> levels = run(envelope, 480);
    CHECK(levels[239] > 0.85);      // most of the way up halfway through
    CHECK_NEAR(levels.back(), 1.0, 0.01);
    // Still monotonic: an envelope that overshoots or dips would be audible.
    for (std::size_t i = 1; i < levels.size(); ++i) CHECK(levels[i] >= levels[i - 1] - 1e-12);
}

TEST(voice, retriggering_from_a_release_does_not_jump) {
    Envelope envelope;
    envelope.prepare(kSampleRate);
    envelope.set_settings(linear_settings());
    envelope.note_on();
    run(envelope, 2000);
    envelope.note_off();
    run(envelope, 700);                  // part way down
    const double before = envelope.level();
    CHECK(before > 0.2);
    envelope.note_on();
    const double first = envelope.process();
    CHECK(std::fabs(first - before) < 0.01);   // continues from where it was
    CHECK(first > before - 0.01);
    const std::vector<double> after = run(envelope, 480);
    CHECK_NEAR(after.back(), 1.0, 0.02);
}

TEST(voice, zero_length_stages_land_immediately_instead_of_dividing_by_zero) {
    EnvelopeSettings settings;
    settings.attack_s = 0.0;
    settings.decay_s = 0.0;
    settings.sustain = 0.6;
    settings.release_s = 0.0;
    settings.curve = Curve::Exponential;
    Envelope envelope;
    envelope.prepare(kSampleRate);
    envelope.set_settings(settings);
    envelope.note_on();
    CHECK(envelope.stage() == EnvelopeStage::Sustain);
    CHECK_NEAR(envelope.process(), 0.6, 1e-9);
    envelope.note_off();
    CHECK(envelope.stage() == EnvelopeStage::Idle);
    CHECK_EQ(envelope.process(), 0.0);
}

TEST(voice, a_shape_that_makes_no_sense_is_refused) {
    EnvelopeSettings settings;
    std::string error;
    settings.attack_s = -1.0;
    CHECK(!settings.validate(&error));
    CHECK(!error.empty());
    settings = EnvelopeSettings{};
    settings.sustain = 1.5;
    CHECK(!settings.validate(&error));
    settings = EnvelopeSettings{};
    settings.release_s = 61.0;
    CHECK(!settings.validate(&error));
    Curve curve = Curve::Linear;
    CHECK(parse_curve("exponential", &curve));
    CHECK(curve == Curve::Exponential);
    CHECK_EQ(curve_name(curve), std::string("exponential"));
    CHECK(!parse_curve("logarithmic", &curve));
    CHECK_EQ(stage_name(EnvelopeStage::Sustain), std::string("sustain"));
}

TEST(voice, the_sample_path_allocates_nothing_and_stays_in_range) {
    EnvelopeSettings settings = linear_settings();
    Envelope envelope;
    envelope.prepare(kSampleRate);
    envelope.set_settings(settings);
    envelope.note_on();
    long long allocations = 0;
    double peak = 0.0;
    double previous = 0.0;
    double biggest_step = 0.0;
    {
        genesis_test::AllocationProbe probe;
        for (int i = 0; i < 20000; ++i) {
            const double level = envelope.process();
            if (i == 10000) envelope.note_off();
            peak = std::max(peak, level);
            biggest_step = std::max(biggest_step, std::fabs(level - previous));
            previous = level;
        }
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK(peak <= 1.0);
    CHECK(peak >= 0.99);
    // A linear ramp of this length moves a few ten-thousandths a sample; a jump
    // would be a click.
    CHECK(biggest_step < 0.01);
}

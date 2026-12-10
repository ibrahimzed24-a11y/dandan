// The assembled voice: oscillators, filter, envelopes and matrix running together.
#include "genesis/voice/voice.hpp"

#include "harness.hpp"
#include "alloc_probe.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace genesis::voice;

namespace {

constexpr double kSampleRate = 48000.0;

VoiceSettings base_settings() {
    VoiceSettings settings;
    settings.stack.sample_rate = kSampleRate;
    settings.stack.unison = 3;
    settings.stack.unison_detune_cents = 8.0;
    settings.stack.wavetable_level = 0.6;
    settings.stack.drift_cents = 0.0;
    settings.stack.seed = 11u;
    settings.amp_envelope.attack_s = 0.01;
    settings.amp_envelope.decay_s = 0.05;
    settings.amp_envelope.sustain = 0.7;
    settings.amp_envelope.release_s = 0.05;
    settings.filter_envelope.attack_s = 0.001;
    settings.filter_envelope.decay_s = 0.1;
    settings.filter_envelope.sustain = 0.2;
    settings.filter_envelope.release_s = 0.05;
    settings.filter.mode = FilterMode::LowPass;
    settings.filter.cutoff_hz = 800.0;
    settings.filter.resonance = 0.2;
    return settings;
}

struct Render {
    std::vector<double> left;
    std::vector<double> right;
};

Render render_note(const VoiceSettings& settings, const genesis::oscillator::Wavetable* table, int note,
                   double seconds, double release_at) {
    Voice voice;
    voice.prepare(settings, table);
    voice.note_on(note, 0.9);
    const int frames = static_cast<int>(seconds * kSampleRate);
    const int release = static_cast<int>(release_at * kSampleRate);
    Render out;
    out.left.assign(static_cast<std::size_t>(frames), 0.0);
    out.right.assign(static_cast<std::size_t>(frames), 0.0);
    int done = 0;
    while (done < frames) {
        const int block = std::min(256, frames - done);
        if (done <= release && release < done + block) voice.note_off();
        voice.render(out.left.data() + done, out.right.data() + done, block);
        done += block;
    }
    return out;
}

// Crude brightness: the energy of the first difference, which rises with high
// frequency content.
double brightness(const std::vector<double>& buffer, std::size_t from, std::size_t to) {
    double sum = 0.0;
    for (std::size_t i = from + 1; i < to; ++i) {
        const double difference = buffer[i] - buffer[i - 1];
        sum += difference * difference;
    }
    return std::sqrt(sum / static_cast<double>(to - from));
}

double rms(const std::vector<double>& buffer, std::size_t from, std::size_t to) {
    double sum = 0.0;
    for (std::size_t i = from; i < to; ++i) sum += buffer[i] * buffer[i];
    return std::sqrt(sum / static_cast<double>(to - from));
}

double magnitude_at(const std::vector<double>& buffer, double frequency, std::size_t from, std::size_t to) {
    double re = 0.0;
    double im = 0.0;
    const double w = 6.283185307179586 * frequency / kSampleRate;
    for (std::size_t i = from; i < to; ++i) {
        const double angle = w * static_cast<double>(i);
        re += buffer[i] * std::cos(angle);
        im += buffer[i] * std::sin(angle);
    }
    return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(to - from);
}

}  // namespace

TEST(voice_engine, a_note_sounds_and_then_goes_completely_quiet) {
    const genesis::oscillator::Wavetable saw = genesis::oscillator::Wavetable::preset("saw");
    VoiceSettings settings = base_settings();
    const Render out = render_note(settings, &saw, 57, 0.6, 0.3);
    // Sound while the note is held.
    CHECK(rms(out.left, 2400, 12000) > 0.01);
    // Silence after the release has run: exactly zero, not "small".
    const std::size_t tail = out.left.size() - 2400;
    for (std::size_t i = tail; i < out.left.size(); ++i) {
        CHECK_EQ(out.left[i], 0.0);
        CHECK_EQ(out.right[i], 0.0);
    }
}

TEST(voice_engine, the_amplifier_envelope_shapes_the_level) {
    const genesis::oscillator::Wavetable saw = genesis::oscillator::Wavetable::preset("saw");
    VoiceSettings settings = base_settings();
    settings.amp_envelope.attack_s = 0.1;
    settings.amp_envelope.sustain = 0.25;
    settings.amp_envelope.curve = Curve::Linear;
    const Render out = render_note(settings, &saw, 45, 0.5, 0.45);
    const double sustained = rms(out.left, 9600, 19200);

    // A slow attack is quieter than the sustain level early on; a fast one is not.
    VoiceSettings fast = settings;
    fast.amp_envelope.attack_s = 0.001;
    const Render fast_out = render_note(fast, &saw, 45, 0.5, 0.45);
    const double slow_early = rms(out.left, 0, 960);
    const double fast_early = rms(fast_out.left, 0, 960);
    CHECK(slow_early < fast_early);
    CHECK(slow_early < sustained);
    // Both reach the same sustain level once the attack is over.
    const double fast_sustained = rms(fast_out.left, 9600, 19200);
    CHECK_NEAR(sustained, fast_sustained, 0.01);
}

TEST(voice_engine, the_filter_envelope_opens_the_filter_at_the_start_of_the_note) {
    const genesis::oscillator::Wavetable saw = genesis::oscillator::Wavetable::preset("saw");
    VoiceSettings settings = base_settings();
    settings.filter.cutoff_hz = 400.0;
    settings.filter.env_amount_hz = 6000.0;
    settings.filter_envelope.attack_s = 0.001;
    settings.filter_envelope.decay_s = 0.08;
    settings.filter_envelope.sustain = 0.0;
    settings.amp_envelope.sustain = 1.0;
    const Render out = render_note(settings, &saw, 45, 0.4, 0.4);
    const double early = brightness(out.left, 96, 480);       // 2 to 10 ms in
    const double later = brightness(out.left, 14400, 19200);  // quarter of a second in
    CHECK(early > later * 1.5);

    // With no envelope amount the note does not brighten and darken.
    VoiceSettings flat = settings;
    flat.filter.env_amount_hz = 0.0;
    const Render flat_out = render_note(flat, &saw, 45, 0.4, 0.4);
    const double flat_early = brightness(flat_out.left, 480, 2400);
    const double flat_later = brightness(flat_out.left, 14400, 19200);
    CHECK(std::fabs(flat_early - flat_later) < 0.5 * flat_later);
}

TEST(voice_engine, a_matrix_route_moves_a_destination_while_the_note_plays) {
    const genesis::oscillator::Wavetable saw = genesis::oscillator::Wavetable::preset("saw");
    VoiceSettings settings = base_settings();
    settings.amp_envelope.sustain = 1.0;
    settings.filter.cutoff_hz = 600.0;
    settings.lfo1.rate_hz = 1.0;
    std::string error;
    CHECK(settings.matrix.add_route({ModSource::Lfo1, ModDest::CutoffHz, 5000.0}, &error));

    Voice voice;
    voice.prepare(settings, &saw);
    voice.note_on(45, 0.9);
    std::vector<double> left(48000, 0.0);
    std::vector<double> right(48000, 0.0);
    double largest_cutoff_offset = 0.0;
    for (int block = 0; block + 256 <= 48000; block += 256) {
        voice.render(left.data() + block, right.data() + block, 256);
        largest_cutoff_offset = std::max(largest_cutoff_offset, std::fabs(voice.modulation().cutoff_hz));
    }

    // One hertz: a tenth to two tenths of a second is the top of the sweep, six
    // tenths to seven tenths is the bottom, so the two windows differ.
    const double first = brightness(left, 4800, 9600);
    const double second = brightness(left, 28800, 33600);
    CHECK(std::fabs(first - second) > 0.25 * std::max(first, second));
    // And the matrix really did carry the LFO: the route reaches most of its depth.
    CHECK(largest_cutoff_offset > 3000.0);
}

TEST(voice_engine, a_pitch_route_tunes_the_voice) {
    const genesis::oscillator::Wavetable sine = genesis::oscillator::Wavetable::preset("sine");
    VoiceSettings settings = base_settings();
    settings.stack.unison = 1;
    settings.stack.unison_detune_cents = 0.0;
    settings.amp_envelope.sustain = 1.0;
    settings.filter.cutoff_hz = 12000.0;
    settings.filter.resonance = 0.0;
    std::string error;
    // A constant route of +1200 cents doubles the frequency: A3 becomes A4.
    CHECK(settings.matrix.add_route({ModSource::Constant, ModDest::PitchCents, 1200.0}, &error));
    const Render out = render_note(settings, &sine, 57, 0.5, 0.5);
    const double at_440 = magnitude_at(out.left, 440.0, 9600, 24000);
    const double at_220 = magnitude_at(out.left, 220.0, 9600, 24000);
    CHECK(at_440 > 20.0 * at_220);
}

TEST(voice_engine, the_same_settings_and_seed_produce_the_same_audio) {
    const genesis::oscillator::Wavetable basic = genesis::oscillator::Wavetable::preset("basic");
    VoiceSettings settings = base_settings();
    settings.stack.scan.mode = genesis::oscillator::ScanMode::PingPong;
    settings.stack.scan.rate_hz = 2.0;
    settings.lfo1.rate_hz = 3.0;
    std::string error;
    CHECK(settings.matrix.add_route({ModSource::Lfo1, ModDest::ScanPosition, 0.5}, &error));
    const Render first = render_note(settings, &basic, 60, 0.3, 0.2);
    const Render second = render_note(settings, &basic, 60, 0.3, 0.2);
    CHECK(first.left == second.left);
    CHECK(first.right == second.right);
}

TEST(voice_engine, the_voice_renders_without_allocating) {
    const genesis::oscillator::Wavetable basic = genesis::oscillator::Wavetable::preset("basic");
    VoiceSettings settings = base_settings();
    settings.stack.unison = 6;
    settings.stack.analog_on = true;
    settings.stack.sub_on = true;
    settings.stack.noise_on = true;
    settings.stack.scan.mode = genesis::oscillator::ScanMode::Forward;
    settings.stack.drift_cents = 3.0;
    settings.lfo1.rate_hz = 2.0;
    std::string error;
    CHECK(settings.matrix.add_route({ModSource::Lfo1, ModDest::CutoffHz, 3000.0}, &error));
    CHECK(settings.matrix.add_route({ModSource::Envelope1, ModDest::Level, 0.3}, &error));

    Voice voice;
    voice.prepare(settings, &basic);
    voice.note_on(60, 0.8);
    std::vector<double> left(1024, 0.0);
    std::vector<double> right(1024, 0.0);
    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int block = 0; block < 20; ++block) voice.render(left.data(), right.data(), 1024);
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK(rms(left, 0, left.size()) > 0.0);
}

TEST(voice_engine, settings_that_make_no_sense_are_refused_before_anything_runs) {
    VoiceSettings settings = base_settings();
    std::string error;
    CHECK(settings.validate(&error));
    settings.filter.cutoff_hz = 40000.0;
    CHECK(!settings.validate(&error));
    CHECK(!error.empty());
    settings = base_settings();
    settings.lfo1.rate_hz = 0.0;
    CHECK(!settings.validate(&error));
    settings = base_settings();
    settings.amp_envelope.sustain = 2.0;
    CHECK(!settings.validate(&error));
}

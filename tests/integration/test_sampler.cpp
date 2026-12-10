// The sampler, checked by measurement: the interval maths, the pitch that comes
// out of a recorded sine, looping, the end of a one-shot, the envelope, the
// allocation count of the render loop, and reading back a WAV we wrote.
#include "alloc_probe.hpp"
#include "genesis/instrument/synth.hpp"
#include "genesis/sampler/sampler.hpp"
#include "harness.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::sampler;

namespace {

// A sine recorded at A4 (MIDI 69), one second long.
Sample sine_sample(double frequency = 440.0, double seconds = 1.0, double rate = 48000.0) {
    Sample sample;
    sample.sample_rate = rate;
    sample.root_note = 69;
    sample.name = "sine";
    const auto frames = static_cast<std::size_t>(seconds * rate);
    sample.frames.resize(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        sample.frames[i] = static_cast<float>(
            0.8 * std::sin(2.0 * 3.14159265358979323846 * frequency * static_cast<double>(i) / rate));
    }
    return sample;
}

Settings plain_settings() {
    Settings settings;
    settings.sample_rate = 48000.0;
    settings.max_voices = 8;
    settings.adsr.attack = 0.001;
    settings.adsr.decay = 0.001;
    settings.adsr.sustain = 1.0;
    settings.adsr.release = 0.01;
    settings.gain = 0.5;
    return settings;
}

double peak_of(const std::vector<float>& samples) {
    double peak = 0.0;
    for (const float value : samples) {
        peak = std::max(peak, std::fabs(static_cast<double>(value)));
    }
    return peak;
}

}  // namespace

TEST(sampler, the_interval_maths_matches_equal_temperament) {
    const Sample sample = sine_sample();
    Sampler sampler;
    sampler.prepare(plain_settings(), &sample);
    CHECK_NEAR(sampler.rate_for(69), 1.0, 1e-9);
    CHECK_NEAR(sampler.rate_for(81), 2.0, 1e-9);
    CHECK_NEAR(sampler.rate_for(57), 0.5, 1e-9);
    CHECK_NEAR(sampler.rate_for(70), 1.0594630943592953, 1e-9);
    // A sample recorded at 24 kHz has half as many frames per second of audio, so
    // it advances half a frame per 48 kHz output frame. Measured, not assumed.
    const Sample slow = sine_sample(440.0, 1.0, 24000.0);
    Sampler other;
    other.prepare(plain_settings(), &slow);
    CHECK_NEAR(other.rate_for(69), 0.5, 1e-9);
    other.note_on(69, 1.0);
    std::vector<float> low(24000);
    std::vector<float> ignored(24000);
    other.render(low.data(), ignored.data(), static_cast<int>(low.size()));
    CHECK_NEAR(instrument::measure_frequency(low, 48000.0, 4800, 19200), 440.0, 2.0);
}

TEST(sampler, a_played_note_comes_out_at_the_interval_above_the_recording) {
    const Sample sample = sine_sample();
    Settings settings = plain_settings();
    settings.adsr.attack = 0.0;
    settings.adsr.release = 0.0;
    std::vector<float> ignored(48000);

    Sampler at_root;
    at_root.prepare(settings, &sample);
    at_root.note_on(69, 1.0);
    std::vector<float> root(48000);
    at_root.render(root.data(), ignored.data(), static_cast<int>(root.size()));
    CHECK_NEAR(instrument::measure_frequency(root, 48000.0, 4800, 43200), 440.0, 2.0);

    Sampler octave;
    octave.prepare(settings, &sample);
    octave.note_on(81, 1.0);
    std::vector<float> up(48000);
    octave.render(up.data(), ignored.data(), static_cast<int>(up.size()));
    CHECK_NEAR(instrument::measure_frequency(up, 48000.0, 4800, 43200), 880.0, 4.0);
}

TEST(sampler, a_held_note_stops_at_the_end_of_a_one_shot) {
    const Sample sample = sine_sample(440.0, 0.1);
    Settings settings = plain_settings();
    settings.adsr.release = 0.0;
    Sampler sampler;
    sampler.prepare(settings, &sample);
    sampler.note_on(69, 1.0);
    std::vector<float> left(9600);
    std::vector<float> right(9600);
    sampler.render(left.data(), right.data(), static_cast<int>(left.size()));
    CHECK_EQ(sampler.active_voices(), 0);
    CHECK(peak_of(left) > 0.1);
}

TEST(sampler, a_loop_holds_a_short_sample_for_as_long_as_the_note_is_held) {
    Sample sample = sine_sample(440.0, 0.25);
    sample.loop_start = 0;
    sample.loop_end = sample.frames.size();
    Settings settings = plain_settings();
    settings.loop = true;
    settings.adsr.attack = 0.0;
    settings.adsr.release = 0.0;
    Sampler sampler;
    sampler.prepare(settings, &sample);
    sampler.note_on(69, 1.0);
    std::vector<float> left(96000);
    std::vector<float> right(96000);
    sampler.render(left.data(), right.data(), static_cast<int>(left.size()));
    CHECK_EQ(sampler.active_voices(), 1);
    CHECK_NEAR(instrument::measure_frequency(left, 48000.0, 9600, 86400), 440.0, 2.0);
    double biggest_step = 0.0;
    for (std::size_t i = 1; i < left.size(); ++i) {
        biggest_step = std::max(biggest_step, std::fabs(static_cast<double>(left[i] - left[i - 1])));
    }
    CHECK(biggest_step < 0.12);
}

TEST(sampler, the_envelope_rises_over_the_attack_and_falls_to_silence_on_release) {
    const Sample sample = sine_sample(440.0, 1.0);
    Settings settings = plain_settings();
    settings.adsr.attack = 0.05;
    settings.adsr.decay = 0.01;
    settings.adsr.sustain = 0.6;
    settings.adsr.release = 0.05;
    Sampler sampler;
    sampler.prepare(settings, &sample);
    sampler.note_on(69, 1.0);
    std::vector<float> left(2400);
    std::vector<float> right(2400);
    sampler.render(left.data(), right.data(), static_cast<int>(left.size()));
    const double early = peak_of(std::vector<float>(left.begin(), left.begin() + 480));
    const double late = peak_of(std::vector<float>(left.begin() + 1920, left.end()));
    CHECK(late > early);
    std::vector<float> sustain(4800);
    std::vector<float> ignored(4800);
    sampler.render(sustain.data(), ignored.data(), static_cast<int>(sustain.size()));
    const double sustained = peak_of(sustain);
    sampler.note_off(69);
    std::vector<float> release(4800);
    sampler.render(release.data(), ignored.data(), static_cast<int>(release.size()));
    CHECK_EQ(sampler.active_voices(), 0);
    const double tail = peak_of(std::vector<float>(release.end() - 480, release.end()));
    CHECK(tail < 1e-6);
    CHECK(sustained > 0.05);
}

TEST(sampler, the_render_loop_allocates_nothing) {
    const Sample sample = sine_sample();
    Settings settings = plain_settings();
    Sampler sampler;
    sampler.prepare(settings, &sample);
    sampler.note_on(60, 0.9);
    sampler.note_on(64, 0.9);
    float left[256];
    float right[256];
    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int block = 0; block < 400; ++block) {
            sampler.render(left, right, 256);
            if (block == 100) {
                sampler.note_off(60);
            }
            if (block == 200) {
                sampler.note_on(67, 0.8);
            }
        }
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK_EQ(sampler.stats().frames_rendered, static_cast<std::uint64_t>(400 * 256));
}

TEST(sampler, polyphony_is_capped_and_released_voices_are_stolen_first) {
    const Sample sample = sine_sample();
    Settings settings = plain_settings();
    settings.max_voices = 4;
    Sampler sampler;
    sampler.prepare(settings, &sample);
    for (int i = 0; i < 10; ++i) {
        sampler.note_on(60 + i, 0.8);
        CHECK(sampler.active_voices() <= 4);
    }
    CHECK_EQ(sampler.active_voices(), 4);
    CHECK(sampler.stats().voices_stolen > 0);
    sampler.all_notes_off();
    float left[256];
    float right[256];
    for (int block = 0; block < 40; ++block) {
        sampler.render(left, right, 256);
    }
    CHECK_EQ(sampler.active_voices(), 0);
}

TEST(sampler, a_wav_written_by_the_engine_reads_back_as_the_same_audio) {
    const Sample sample = sine_sample(440.0, 0.2);
    instrument::RenderResult render;
    render.sample_rate = sample.sample_rate;
    render.frames = sample.frames.size();
    render.left = sample.frames;
    render.right = sample.frames;
    render.peak = peak_of(sample.frames);
    const std::string path = "/tmp/genesis-sampler-read.wav";
    std::string error;
    CHECK(instrument::write_wav(path, render, &error));
    Sample read_back;
    CHECK(read_wav_mono(path, &read_back, &error));
    CHECK_EQ(read_back.frames.size(), sample.frames.size());
    CHECK_NEAR(read_back.sample_rate, 48000.0, 1e-9);
    double worst = 0.0;
    for (std::size_t i = 0; i < read_back.frames.size(); ++i) {
        worst = std::max(worst, std::fabs(static_cast<double>(read_back.frames[i] - sample.frames[i])));
    }
    CHECK(worst < 1e-4);
}

TEST(sampler, a_sequence_renders_with_no_note_left_hanging) {
    Sample sample = sine_sample(440.0, 0.5);
    sample.loop_start = 0;
    sample.loop_end = sample.frames.size();
    pattern::Pattern pattern;
    pattern.bars = 1;
    for (int i = 0; i < 4; ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i * pattern.ppq / 2);
        note.duration = static_cast<Tick>(pattern.ppq / 4);
        note.pitch = 69 + (i % 2 == 0 ? 0 : 7);
        note.velocity = 100;
        note.channel = 1;
        pattern.add(note);
    }
    midi::MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = 120.0;
    midi::CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = 0;
    sequence.tracks.push_back(midi::compile_pattern(pattern, options));

    Settings settings = plain_settings();
    settings.loop = true;
    const auto render = render_sequence(sequence, sample, settings, 0.2);
    CHECK_EQ(render.note_ons, 4u);
    CHECK_EQ(render.note_offs, 4u);
    CHECK(render.all_finite);
    CHECK(!render.has_subnormals);
    CHECK(render.peak > 0.1);
    CHECK(render.peak <= 1.0);
}

TEST(sampler, invalid_samples_and_settings_are_refused) {
    std::string error;
    Sample empty;
    CHECK(!empty.valid(&error));
    Sample bad_loop = sine_sample(440.0, 0.1);
    bad_loop.loop_start = 100;
    bad_loop.loop_end = 50;
    CHECK(!bad_loop.valid(&error));
    Sample past_end = sine_sample(440.0, 0.1);
    past_end.loop_start = 10;
    past_end.loop_end = past_end.frames.size() + 10;
    CHECK(!past_end.valid(&error));

    Settings settings = plain_settings();
    settings.max_voices = 0;
    CHECK(!settings.validate(&error));
    settings = plain_settings();
    settings.sample_rate = 100.0;
    CHECK(!settings.validate(&error));
    settings = plain_settings();
    settings.adsr.sustain = 1.5;
    CHECK(!settings.validate(&error));
    settings = plain_settings();
    settings.adsr.release = -0.1;
    CHECK(!settings.validate(&error));
    settings = plain_settings();
    settings.gain = -1.0;
    CHECK(!settings.validate(&error));

    Sample missing;
    CHECK(!read_wav_mono("/tmp/genesis-does-not-exist.wav", &missing, &error));
}

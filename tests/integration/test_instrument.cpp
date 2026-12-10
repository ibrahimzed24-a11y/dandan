// The built-in instrument, checked by measurement.
//
// Nothing here is judged by ear: the tests measure the fundamental of a known
// note, the size of the step at a note boundary, the finiteness and bound of the
// output, exact silence after release, and the allocation count of the render
// loop.
#include "alloc_probe.hpp"
#include "genesis/instrument/synth.hpp"
#include "genesis/midi/sequence.hpp"
#include "harness.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::instrument;

namespace {

Settings sine_settings() {
    Settings settings;
    settings.sample_rate = 48000.0;
    settings.max_voices = 8;
    settings.wave = Waveform::Sine;
    settings.adsr.attack = 0.005;
    settings.adsr.decay = 0.05;
    settings.adsr.sustain = 0.8;
    settings.adsr.release = 0.05;
    settings.filter.cutoff_hz = 18000.0;
    settings.filter.resonance = 0.0;
    settings.gain = 0.3;
    return settings;
}

midi::MidiSequence one_note(int note, Tick start, Tick duration) {
    pattern::Pattern pattern;
    pattern.bars = 1;
    pattern::Note n;
    n.start = start;
    n.duration = duration;
    n.pitch = note;
    n.velocity = 100;
    n.channel = 1;
    pattern.add(n);
    midi::MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = 120.0;
    midi::CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = 0;
    sequence.tracks.push_back(midi::compile_pattern(pattern, options));
    return sequence;
}

}  // namespace

TEST(instrument, a_known_note_renders_at_its_own_fundamental) {
    const auto render = render_sequence(one_note(69, 0, 1920), sine_settings(), 0.2);
    CHECK(render.all_finite);
    CHECK(render.frames > 1000);
    // Skip the attack, measure the steady part.
    const std::size_t from = static_cast<std::size_t>(0.05 * render.sample_rate);
    const std::size_t to = static_cast<std::size_t>(0.4 * render.sample_rate);
    const double frequency = measure_frequency(render.left, render.sample_rate, from, to);
    CHECK(frequency > 0.0);
    CHECK_NEAR(frequency, 440.0, 4.4);  // within 1%
    // An octave up is twice the frequency, so the measurement is not a constant.
    const auto high = render_sequence(one_note(81, 0, 1920), sine_settings(), 0.2);
    const double high_frequency = measure_frequency(high.left, high.sample_rate, from, to);
    CHECK_NEAR(high_frequency, 880.0, 8.8);
}

TEST(instrument, the_output_is_finite_and_bounded) {
    Settings settings = sine_settings();
    settings.wave = Waveform::Saw;
    settings.max_voices = 16;
    pattern::Pattern pattern;
    pattern.bars = 2;
    for (int i = 0; i < 32; ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i) * 240;
        note.duration = 200;
        note.pitch = 48 + (i % 24);
        note.velocity = 120;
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

    const auto render = render_sequence(sequence, settings, 0.5);
    CHECK(render.all_finite);
    CHECK(!render.has_subnormals);
    CHECK(render.peak <= 1.0);
    CHECK(render.peak > 0.01);
    for (float sample : render.left) {
        CHECK(std::isfinite(sample));
    }
}

TEST(instrument, a_note_boundary_does_not_click) {
    // With a short attack and release the sample step at the boundary must stay
    // inside the range the waveform itself already produces. A click shows up as
    // a step far larger than the waveform's own maximum.
    Settings settings = sine_settings();
    settings.adsr.attack = 0.004;
    settings.adsr.release = 0.004;
    const auto render = render_sequence(one_note(69, 0, 960), settings, 0.3);
    CHECK(render.all_finite);
    const std::size_t on_frame = 0;
    const std::size_t off_frame = static_cast<std::size_t>(0.5 * render.sample_rate);  // one beat at 120 bpm
    double steady_max_step = 0.0;
    for (std::size_t i = on_frame + 2000; i < off_frame - 2000 && i + 1 < render.frames; ++i) {
        steady_max_step = std::max(steady_max_step, std::fabs(static_cast<double>(render.left[i + 1]) -
                                                              static_cast<double>(render.left[i])));
    }
    CHECK(steady_max_step > 0.0);
    double boundary_max_step = 0.0;
    for (std::size_t i = on_frame; i < on_frame + 8 && i + 1 < render.frames; ++i) {
        boundary_max_step = std::max(boundary_max_step, std::fabs(static_cast<double>(render.left[i + 1]) -
                                                                  static_cast<double>(render.left[i])));
    }
    for (std::size_t i = off_frame; i + 1 < off_frame + 400 && i + 1 < render.frames; ++i) {
        boundary_max_step = std::max(boundary_max_step, std::fabs(static_cast<double>(render.left[i + 1]) -
                                                                  static_cast<double>(render.left[i])));
    }
    CHECK(boundary_max_step <= steady_max_step * 1.5);
}

TEST(instrument, the_tail_decays_to_exact_silence_with_no_denormals) {
    Settings settings = sine_settings();
    settings.wave = Waveform::Triangle;  // the integrator is where denormals appear
    const auto render = render_sequence(one_note(60, 0, 480), settings, 1.5);
    CHECK(render.all_finite);
    CHECK(!render.has_subnormals);
    const std::size_t last_quarter = render.frames - render.frames / 4;
    bool all_zero = true;
    for (std::size_t i = last_quarter; i < render.frames; ++i) {
        if (render.left[i] != 0.0f) {
            all_zero = false;
            break;
        }
    }
    CHECK(all_zero);
}

TEST(instrument, the_render_loop_allocates_nothing) {
    Settings settings = sine_settings();
    Synth synth;
    synth.prepare(settings);
    synth.note_on(60, 0.9);
    synth.note_on(64, 0.9);
    float left[256];
    float right[256];
    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int block = 0; block < 400; ++block) {
            synth.render(left, right, 256);
            if (block == 100) {
                synth.note_off(60);
            }
            if (block == 200) {
                synth.note_on(67, 0.8);
            }
        }
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK(synth.stats().frames_rendered == static_cast<std::uint64_t>(400 * 256));
}

TEST(instrument, polyphony_is_capped_and_voices_are_stolen_rather_than_queued) {
    Settings settings = sine_settings();
    settings.max_voices = 4;
    Synth synth;
    synth.prepare(settings);
    for (int i = 0; i < 10; ++i) {
        synth.note_on(60 + i, 0.8);
        CHECK(synth.active_voices() <= 4);
    }
    CHECK_EQ(synth.active_voices(), 4);
    CHECK(synth.stats().voices_stolen > 0);
    synth.all_notes_off();
    float left[256];
    float right[256];
    for (int block = 0; block < 40; ++block) {
        synth.render(left, right, 256);
    }
    CHECK_EQ(synth.active_voices(), 0);
}

TEST(instrument, the_envelope_rises_over_the_attack_and_falls_over_the_release) {
    Settings settings = sine_settings();
    settings.adsr.attack = 0.05;
    settings.adsr.sustain = 0.5;
    settings.adsr.release = 0.05;
    settings.filter.cutoff_hz = 18000.0;
    Synth synth;
    synth.prepare(settings);
    synth.note_on(69, 1.0);
    float left[256];
    float right[256];
    // First block is inside the attack: peak must grow block over block.
    synth.render(left, right, 256);
    double first_peak = 0.0;
    for (int i = 0; i < 256; ++i) {
        first_peak = std::max(first_peak, std::fabs(static_cast<double>(left[i])));
    }
    synth.render(left, right, 256);
    double second_peak = 0.0;
    for (int i = 0; i < 256; ++i) {
        second_peak = std::max(second_peak, std::fabs(static_cast<double>(left[i])));
    }
    CHECK(second_peak > first_peak);
    // And after release the voice is gone.
    synth.note_off(69);
    for (int block = 0; block < 40; ++block) {
        synth.render(left, right, 256);
    }
    CHECK_EQ(synth.active_voices(), 0);
}

TEST(instrument, a_wav_file_is_written_with_a_readable_header) {
    const auto render = render_sequence(one_note(69, 0, 960), sine_settings(), 0.2);
    const std::string path = "/tmp/genesis-instrument-test.wav";
    std::string error;
    CHECK(write_wav(path, render, &error));
    std::ifstream file(path, std::ios::binary);
    CHECK(file.good());
    char header[44];
    file.read(header, 44);
    CHECK_EQ(std::string(header, 4), std::string("RIFF"));
    CHECK_EQ(std::string(header + 8, 4), std::string("WAVE"));
    CHECK_EQ(std::string(header + 36, 4), std::string("data"));
    const auto read_u32 = [&](int offset) {
        return static_cast<std::uint32_t>(static_cast<unsigned char>(header[offset])) |
               (static_cast<std::uint32_t>(static_cast<unsigned char>(header[offset + 1])) << 8) |
               (static_cast<std::uint32_t>(static_cast<unsigned char>(header[offset + 2])) << 16) |
               (static_cast<std::uint32_t>(static_cast<unsigned char>(header[offset + 3])) << 24);
    };
    const auto read_u16 = [&](int offset) {
        return static_cast<std::uint16_t>(static_cast<unsigned char>(header[offset]) |
                                          (static_cast<unsigned char>(header[offset + 1]) << 8));
    };
    CHECK_EQ(read_u16(20), static_cast<std::uint16_t>(1));   // PCM
    CHECK_EQ(read_u16(22), static_cast<std::uint16_t>(2));   // stereo
    CHECK_EQ(read_u32(24), static_cast<std::uint32_t>(48000));
    CHECK_EQ(read_u16(34), static_cast<std::uint16_t>(16));
    CHECK_EQ(read_u32(40), static_cast<std::uint32_t>(render.frames * 4));
    file.seekg(0, std::ios::end);
    const auto size = static_cast<std::size_t>(file.tellg());
    CHECK_EQ(size, static_cast<std::size_t>(44) + render.frames * 4);
    std::remove(path.c_str());
}

TEST(instrument, invalid_settings_are_rejected) {
    std::string error;
    Settings settings = sine_settings();
    CHECK(settings.validate(&error));
    settings.max_voices = 0;
    CHECK(!settings.validate(&error));
    CHECK(!error.empty());
    settings = sine_settings();
    settings.sample_rate = 1000.0;
    CHECK(!settings.validate(&error));
    settings = sine_settings();
    settings.filter.cutoff_hz = 40000.0;  // above Nyquist at 48 kHz
    CHECK(!settings.validate(&error));
    settings = sine_settings();
    settings.adsr.sustain = 1.5;
    CHECK(!settings.validate(&error));
}

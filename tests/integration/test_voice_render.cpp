// Rendering a MIDI sequence through the voice pool: the bridge the generators will
// use once the render path is switched.
#include "genesis/voice/preset.hpp"
#include "genesis/voice/render.hpp"

#include "genesis/pattern/pattern.hpp"

#include "harness.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace genesis::voice;

namespace {

constexpr double kSampleRate = 48000.0;

genesis::midi::MidiSequence chord_sequence(const std::vector<int>& notes, genesis::Tick start, genesis::Tick duration) {
    genesis::pattern::Pattern pattern;
    pattern.bars = 2;
    for (int note : notes) {
        genesis::pattern::Note n;
        n.start = start;
        n.duration = duration;
        n.pitch = note;
        n.velocity = 100;
        n.channel = 1;
        pattern.add(n);
    }
    genesis::midi::MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = 120.0;
    genesis::midi::CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = 0;
    sequence.tracks.push_back(genesis::midi::compile_pattern(pattern, options));
    return sequence;
}

PolySettings preset_settings(const std::string& name) {
    VoicePreset preset;
    if (!find_preset(name, &preset)) return PolySettings{};
    preset.settings.voice.stack.sample_rate = kSampleRate;
    return preset.settings;
}

double rms(const std::vector<float>& buffer, std::size_t from, std::size_t to) {
    double sum = 0.0;
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(buffer[i]) * buffer[i];
    return std::sqrt(sum / static_cast<double>(to - from));
}

}  // namespace

TEST(voice_render, a_sequence_renders_the_length_it_promises) {
    const genesis::midi::MidiSequence sequence = chord_sequence({60, 64, 67}, 0, 960);   // one beat at 120 bpm
    const PolySettings settings = preset_settings("pluck");
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(settings.table);
    const VoiceRender render = render_sequence(sequence, settings, &table, 1.0);
    // One beat at 120 bpm is half a second, plus a one second tail.
    CHECK_NEAR(static_cast<double>(render.frames), 1.5 * kSampleRate, 2.0);
    CHECK_EQ(render.left.size(), render.frames);
    CHECK_EQ(render.right.size(), render.frames);
    CHECK(render.all_finite);
    CHECK(render.note_ons >= 3);
    CHECK(render.peak > 0.01);
    CHECK(render.table == settings.table);
}

TEST(voice_render, nothing_sounds_before_the_first_note) {
    const genesis::midi::MidiSequence sequence = chord_sequence({60, 64, 67}, 1920, 960);   // starts on beat 3
    // init sustains, so the window after the attack is still sounding; a pluck would
    // have decayed by then and the check would say nothing.
    const PolySettings settings = preset_settings("init");
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(settings.table);
    const VoiceRender render = render_sequence(sequence, settings, &table, 0.5);
    // At 120 bpm and 960 ppq a tick is 1/1920 of a second, so tick 1920 is one second
    // in: silence up to sample 48000, then the chord.
    CHECK_EQ(rms(render.left, 0, 44000), 0.0);
    CHECK(rms(render.left, 52000, 66000) > 0.001);
}

TEST(voice_render, a_chord_uses_more_than_one_voice_and_steals_nothing) {
    const genesis::midi::MidiSequence sequence = chord_sequence({48, 52, 55, 59, 62}, 0, 960);
    PolySettings settings = preset_settings("warm_pad");
    settings.max_voices = 8;
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(settings.table);
    const VoiceRender render = render_sequence(sequence, settings, &table, 0.5);
    CHECK_EQ(render.peak_voices, 5);
    CHECK_EQ(static_cast<int>(render.stolen), 0);
}

TEST(voice_render, a_pool_smaller_than_the_chord_steals_and_still_renders) {
    const genesis::midi::MidiSequence sequence = chord_sequence({48, 52, 55, 59, 62}, 0, 960);
    PolySettings settings = preset_settings("pluck");
    settings.max_voices = 2;
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(settings.table);
    const VoiceRender render = render_sequence(sequence, settings, &table, 0.5);
    CHECK_EQ(render.peak_voices, 2);
    CHECK(render.stolen >= 3);
    CHECK(render.all_finite);
    CHECK(render.peak < 2.0);
}

TEST(voice_render, the_same_sequence_and_preset_render_the_same_audio) {
    const genesis::midi::MidiSequence sequence = chord_sequence({57, 60, 64}, 0, 1920);
    const PolySettings settings = preset_settings("glass_bell");
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(settings.table);
    const VoiceRender first = render_sequence(sequence, settings, &table, 0.5);
    const VoiceRender second = render_sequence(sequence, settings, &table, 0.5);
    CHECK(first.left == second.left);
    CHECK(first.right == second.right);
}

TEST(voice_render, an_empty_sequence_renders_silence_of_the_promised_length) {
    genesis::midi::MidiSequence sequence;
    sequence.ppq = genesis::kDefaultPpq;
    sequence.bpm = 120.0;
    const PolySettings settings = preset_settings("init");
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(settings.table);
    const VoiceRender render = render_sequence(sequence, settings, &table, 0.25);
    CHECK_EQ(render.frames, static_cast<std::size_t>(0.25 * kSampleRate));
    CHECK_EQ(render.note_ons, 0u);
    for (float value : render.left) CHECK_EQ(value, 0.0f);
}

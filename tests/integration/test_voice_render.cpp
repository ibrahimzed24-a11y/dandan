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

// ---- rendering against a tempo map, so a ramp is heard ----

namespace {

// A two-bar sequence with one note on each bar line, so where a note lands is visible.
genesis::midi::MidiSequence two_bar_sequence() {
    genesis::pattern::Pattern pattern;
    pattern.bars = 2;
    for (int bar = 0; bar < 2; ++bar) {
        genesis::pattern::Note note;
        note.start = static_cast<genesis::Tick>(bar) * 4 * 960;
        note.duration = 480;
        note.pitch = 60;
        note.velocity = 110;
        note.channel = 1;
        pattern.add(note);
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

std::size_t first_loud_frame(const std::vector<float>& buffer) {
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        if (std::abs(buffer[i]) > 1e-4f) return i;
    }
    return buffer.size();
}

}  // namespace

TEST(voice_render, a_tempo_map_sets_the_length_of_the_render) {
    const genesis::midi::MidiSequence sequence = two_bar_sequence();
    const PolySettings settings = preset_settings("pluck");
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(settings.table);

    // The length is the last event's end, not the pattern's bar count: the second note
    // ends at tick 4320, which is 2.25 s at 120 bpm.
    const VoiceRender flat = render_sequence(sequence, settings, &table, 0.0);
    CHECK_NEAR(static_cast<double>(flat.frames) / kSampleRate, 2.25, 1e-3);

    // Ramping 120 down to 60 across the two bars takes the integral of the straight line,
    // which is 2 * ln(2) / (1/2) / ... computed here as the map's own answer.
    genesis::midi::TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0, true}, {8 * 960, 60.0, false}}, &error));
    const VoiceRender ramped = render_sequence(sequence, settings, &table, map, 0.0);
    const double expected = map.samples_for(static_cast<double>(sequence.length_ticks()), sequence.ppq, kSampleRate);
    CHECK_NEAR(static_cast<double>(ramped.frames), expected, 2.0);
    CHECK(ramped.frames > flat.frames);   // slower on average, so longer
}

TEST(voice_render, a_tempo_map_moves_where_a_note_lands) {
    const genesis::midi::MidiSequence sequence = two_bar_sequence();
    const PolySettings settings = preset_settings("pluck");
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(settings.table);
    genesis::midi::TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0, true}, {8 * 960, 60.0, false}}, &error));

    // A sequence whose only note sits on bar 2: where its sound starts is the map's
    // answer for that tick, and it must be later than the flat-tempo answer.
    genesis::pattern::Pattern pattern;
    pattern.bars = 2;
    genesis::pattern::Note note;
    note.start = 4 * 960;
    note.duration = 480;
    note.pitch = 60;
    note.velocity = 110;
    note.channel = 1;
    pattern.add(note);
    genesis::midi::MidiSequence second;
    second.ppq = pattern.ppq;
    second.bpm = 120.0;
    genesis::midi::CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = 0;
    second.tracks.push_back(genesis::midi::compile_pattern(pattern, options));

    const VoiceRender flat = render_sequence(second, settings, &table, 0.0);
    const VoiceRender ramped = render_sequence(second, settings, &table, map, 0.0);
    const std::size_t flat_start = first_loud_frame(flat.left);
    const std::size_t ramped_start = first_loud_frame(ramped.left);
    CHECK_NEAR(static_cast<double>(flat_start) / kSampleRate, 2.0, 0.01);   // bar 2 at 120 bpm
    const double expected = map.samples_for(4.0 * 960, sequence.ppq, kSampleRate);
    // Within one render block (256 samples): an event fires at the start of the block
    // whose span contains it, which is how the renderer has always placed events.
    CHECK_NEAR(static_cast<double>(ramped_start), expected, 260.0);
    CHECK(ramped_start > flat_start);
}

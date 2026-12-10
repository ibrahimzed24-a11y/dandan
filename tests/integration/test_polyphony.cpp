// The voice pool: allocation, stealing and the silence at the end.
#include "genesis/voice/polyphony.hpp"

#include "harness.hpp"
#include "alloc_probe.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace genesis::voice;

namespace {

constexpr double kSampleRate = 48000.0;

PolySettings base_settings() {
    PolySettings settings;
    settings.max_voices = 8;
    settings.voice.stack.sample_rate = kSampleRate;
    settings.voice.stack.unison = 1;
    settings.voice.stack.unison_detune_cents = 0.0;
    settings.voice.stack.wavetable_level = 0.5;
    settings.voice.stack.drift_cents = 0.0;
    settings.voice.stack.seed = 3u;
    settings.voice.amp_envelope.attack_s = 0.005;
    settings.voice.amp_envelope.decay_s = 0.02;
    settings.voice.amp_envelope.sustain = 0.8;
    settings.voice.amp_envelope.release_s = 0.05;
    settings.voice.filter.cutoff_hz = 12000.0;
    settings.voice.filter.resonance = 0.0;
    return settings;
}

void render_pool(Polyphony& pool, std::vector<double>& left, std::vector<double>& right, int frames) {
    for (int done = 0; done + 256 <= frames; done += 256) {
        pool.render(left.data() + done, right.data() + done, 256);
    }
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

double rms(const std::vector<double>& buffer, std::size_t from, std::size_t to) {
    double sum = 0.0;
    for (std::size_t i = from; i < to; ++i) sum += buffer[i] * buffer[i];
    return std::sqrt(sum / static_cast<double>(to - from));
}

double note_hz(int note) { return genesis::oscillator::midi_note_frequency(note); }

}  // namespace

TEST(polyphony, two_notes_held_at_once_are_both_there) {
    const genesis::oscillator::Wavetable sine = genesis::oscillator::Wavetable::preset("sine");
    Polyphony pool;
    pool.prepare(base_settings(), &sine);
    pool.note_on(57, 0.9);   // A3, 220 Hz
    pool.note_on(64, 0.9);   // E4, 329.6 Hz
    CHECK_EQ(pool.active_voices(), 2);
    std::vector<double> left(24000, 0.0);
    std::vector<double> right(24000, 0.0);
    render_pool(pool, left, right, 24000);
    const double a3 = magnitude_at(left, note_hz(57), 4800, 24000);
    const double e4 = magnitude_at(left, note_hz(64), 4800, 24000);
    CHECK(a3 > 0.05);
    CHECK(e4 > 0.05);
    // Neither note is a whisper of the other: both are within 6 dB.
    CHECK(a3 > e4 * 0.5);
    CHECK(e4 > a3 * 0.5);
}

TEST(polyphony, releasing_one_note_leaves_the_other_sounding) {
    const genesis::oscillator::Wavetable sine = genesis::oscillator::Wavetable::preset("sine");
    Polyphony pool;
    pool.prepare(base_settings(), &sine);
    pool.note_on(57, 0.9);
    pool.note_on(64, 0.9);
    std::vector<double> left(48000, 0.0);
    std::vector<double> right(48000, 0.0);
    render_pool(pool, left, right, 12000);
    pool.note_off(57);
    for (int done = 12000; done + 256 <= 48000; done += 256) {
        pool.render(left.data() + done, right.data() + done, 256);
    }
    // A3 has released; E4 is still held.
    const double a3_late = magnitude_at(left, note_hz(57), 36000, 48000);
    const double e4_late = magnitude_at(left, note_hz(64), 36000, 48000);
    CHECK(e4_late > 20.0 * a3_late);
    CHECK_EQ(pool.active_voices(), 1);
}

TEST(polyphony, a_repeated_note_retriggers_its_own_voice) {
    const genesis::oscillator::Wavetable sine = genesis::oscillator::Wavetable::preset("sine");
    Polyphony pool;
    pool.prepare(base_settings(), &sine);
    pool.note_on(60, 0.9);
    pool.note_on(60, 0.9);
    pool.note_on(60, 0.9);
    CHECK_EQ(pool.active_voices(), 1);
    CHECK_EQ(static_cast<int>(pool.stats().retriggered), 2);
    CHECK_EQ(static_cast<int>(pool.stats().stolen), 0);
}

TEST(polyphony, more_notes_than_voices_steals_instead_of_dropping) {
    const genesis::oscillator::Wavetable sine = genesis::oscillator::Wavetable::preset("sine");
    PolySettings settings = base_settings();
    settings.max_voices = 4;
    settings.stealing = Stealing::Oldest;
    Polyphony pool;
    pool.prepare(settings, &sine);
    for (int note = 60; note < 70; ++note) pool.note_on(note, 0.8);
    CHECK_EQ(pool.active_voices(), 4);
    CHECK_EQ(static_cast<int>(pool.stats().stolen), 6);
    CHECK_EQ(static_cast<int>(pool.stats().note_ons), 10);
    // The oldest four were replaced, so the newest four notes are the ones held.
    std::vector<int> notes;
    for (int i = 0; i < 4; ++i) notes.push_back(pool.voice_note(i));
    std::sort(notes.begin(), notes.end());
    CHECK_EQ(notes[0], 66);
    CHECK_EQ(notes[3], 69);
}

TEST(polyphony, the_quietest_rule_gives_up_the_quietest_voice) {
    const genesis::oscillator::Wavetable sine = genesis::oscillator::Wavetable::preset("sine");
    PolySettings settings = base_settings();
    settings.max_voices = 2;
    settings.stealing = Stealing::Quietest;
    Polyphony pool;
    pool.prepare(settings, &sine);
    pool.note_on(60, 1.0);    // loud
    pool.note_on(64, 0.1);    // quiet
    std::vector<double> left(4800, 0.0);
    std::vector<double> right(4800, 0.0);
    render_pool(pool, left, right, 4800);
    pool.note_on(67, 0.9);    // a third note has to take one of them
    CHECK_EQ(pool.active_voices(), 2);
    bool loud_survived = false;
    bool quiet_survived = false;
    for (int i = 0; i < 2; ++i) {
        if (pool.voice_note(i) == 60) loud_survived = true;
        if (pool.voice_note(i) == 64) quiet_survived = true;
    }
    CHECK(loud_survived);
    CHECK(!quiet_survived);
}

TEST(polyphony, the_nearest_rule_takes_the_voice_closest_in_pitch) {
    const genesis::oscillator::Wavetable sine = genesis::oscillator::Wavetable::preset("sine");
    PolySettings settings = base_settings();
    settings.max_voices = 3;
    settings.stealing = Stealing::Nearest;
    Polyphony pool;
    pool.prepare(settings, &sine);
    pool.note_on(48, 0.8);
    pool.note_on(60, 0.8);
    pool.note_on(72, 0.8);
    pool.note_on(61, 0.8);   // nearest is 60
    bool has_48 = false;
    bool has_60 = false;
    bool has_72 = false;
    bool has_61 = false;
    for (int i = 0; i < 3; ++i) {
        const int note = pool.voice_note(i);
        has_48 = has_48 || note == 48;
        has_60 = has_60 || note == 60;
        has_72 = has_72 || note == 72;
        has_61 = has_61 || note == 61;
    }
    CHECK(has_48);
    CHECK(has_72);
    CHECK(has_61);
    CHECK(!has_60);
}

TEST(polyphony, when_every_note_is_released_the_output_is_exactly_silence) {
    const genesis::oscillator::Wavetable saw = genesis::oscillator::Wavetable::preset("saw");
    Polyphony pool;
    pool.prepare(base_settings(), &saw);
    for (int note = 60; note < 66; ++note) pool.note_on(note, 0.7);
    std::vector<double> left(96000, 0.0);
    std::vector<double> right(96000, 0.0);
    render_pool(pool, left, right, 24000);
    pool.all_notes_off();
    for (int done = 24000; done + 256 <= 96000; done += 256) {
        pool.render(left.data() + done, right.data() + done, 256);
    }
    CHECK_EQ(pool.active_voices(), 0);
    // Everything after the release has finished is exactly zero.
    for (std::size_t i = 72000; i < left.size(); ++i) {
        CHECK_EQ(left[i], 0.0);
        CHECK_EQ(right[i], 0.0);
    }
}

TEST(polyphony, the_same_note_sequence_and_seed_produce_the_same_audio) {
    const genesis::oscillator::Wavetable basic = genesis::oscillator::Wavetable::preset("basic");
    auto render_once = [&](std::vector<double>& left) {
        Polyphony pool;
        pool.prepare(base_settings(), &basic);
        std::vector<double> right(left.size(), 0.0);
        const int notes[4] = {60, 64, 67, 72};
        for (int i = 0; i < 4; ++i) {
            pool.note_on(notes[i], 0.8);
            pool.render(left.data() + i * 3000, right.data() + i * 3000, 2048);
        }
        return;
    };
    std::vector<double> first(12000, 0.0);
    std::vector<double> second(12000, 0.0);
    render_once(first);
    render_once(second);
    CHECK(first == second);
    CHECK(rms(first, 0, first.size()) > 0.0);
}

TEST(polyphony, the_pool_renders_without_allocating) {
    const genesis::oscillator::Wavetable basic = genesis::oscillator::Wavetable::preset("basic");
    PolySettings settings = base_settings();
    settings.max_voices = 16;
    settings.voice.stack.unison = 2;
    settings.voice.stack.analog_on = true;
    Polyphony pool;
    pool.prepare(settings, &basic);
    for (int note = 48; note < 60; ++note) pool.note_on(note, 0.7);
    std::vector<double> left(1024, 0.0);
    std::vector<double> right(1024, 0.0);
    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int block = 0; block < 16; ++block) pool.render(left.data(), right.data(), 1024);
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK(rms(left, 0, left.size()) > 0.0);
}

TEST(polyphony, a_pool_size_that_makes_no_sense_is_refused) {
    std::string error;
    PolySettings settings = base_settings();
    CHECK(settings.validate(&error));
    settings.max_voices = 0;
    CHECK(!settings.validate(&error));
    CHECK(!error.empty());
    settings = base_settings();
    settings.max_voices = kMaxPoolVoices + 1;
    CHECK(!settings.validate(&error));
    Stealing stealing = Stealing::Quietest;
    CHECK(parse_stealing("nearest", &stealing));
    CHECK(stealing == Stealing::Nearest);
    CHECK_EQ(stealing_name(stealing), std::string("nearest"));
    CHECK(!parse_stealing("random", &stealing));
}

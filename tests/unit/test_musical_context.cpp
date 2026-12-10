// The shared musical context: one answer to "what is happening at this tick".
#include "genesis/intelligence/context.hpp"
#include "genesis/intelligence/intelligence.hpp"

#include "harness.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::theory;

namespace {

Key c_major() { return Key::from(0, ScaleId::Major); }

// Four bars of one chord per bar: I, vi, IV, V7.
harmony::Progression four_chords() {
    harmony::Progression progression;
    const std::vector<std::pair<int, ChordQuality>> plan = {
        {0, ChordQuality::Major}, {9, ChordQuality::Minor}, {5, ChordQuality::Major}, {7, ChordQuality::Dominant7}};
    for (std::size_t i = 0; i < plan.size(); ++i) {
        harmony::ChordSpan span;
        span.chord = make_chord(plan[i].first, plan[i].second);
        span.degree = static_cast<int>(i);
        span.start = static_cast<Tick>(i) * 4 * 960;
        span.duration = 4 * 960;
        progression.chords.push_back(span);
    }
    return progression;
}

intelligence::MusicalContext context_in_4_4() {
    intelligence::ContextSettings settings;
    settings.ppq = 960;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    settings.phrase_bars = 2;
    settings.low_pitch = 36;
    settings.high_pitch = 84;
    intelligence::MusicalContext context;
    std::string error;
    CHECK(context.prepare(c_major(), four_chords(), settings, &error));
    CHECK(error.empty());
    return context;
}

pattern::Pattern melody_with(const std::vector<int>& pitches) {
    pattern::Pattern pattern;
    pattern.name = "Melody";
    pattern.bars = 1;
    for (std::size_t i = 0; i < pitches.size(); ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i) * 960;
        note.duration = 900;
        note.pitch = pitches[i];
        note.velocity = 96;
        note.channel = 1;
        pattern.add(note);
    }
    return pattern;
}

}  // namespace

TEST(musical_context, a_tick_resolves_to_its_bar_beat_and_phrase) {
    const intelligence::MusicalContext context = context_in_4_4();
    const intelligence::Moment first = context.at(0);
    CHECK_EQ(first.bar, 0);
    CHECK_EQ(first.beat, 0);
    CHECK_EQ(first.phrase, 0);
    CHECK_EQ(first.beat_in_phrase, 0);
    // Beat 2 of bar 1 is beat index 6: still the first phrase (two bars).
    const intelligence::Moment later = context.at(6 * 960);
    CHECK_EQ(later.bar, 1);
    CHECK_EQ(later.beat, 2);
    CHECK_EQ(later.phrase, 0);
    CHECK_EQ(later.beat_in_phrase, 6);
    // Bar 2 starts the second phrase.
    const intelligence::Moment third_bar = context.at(8 * 960);
    CHECK_EQ(third_bar.bar, 2);
    CHECK_EQ(third_bar.phrase, 1);
    CHECK_EQ(third_bar.beat_in_phrase, 0);
}

TEST(musical_context, the_metre_is_the_one_the_context_was_given_not_the_one_4_4_assumes) {
    intelligence::ContextSettings settings;
    settings.ppq = 960;
    settings.beats_per_bar = 6;
    settings.beat_unit = 8;
    settings.phrase_bars = 4;
    intelligence::MusicalContext context;
    CHECK(context.prepare(c_major(), four_chords(), settings, nullptr));
    // In 6/8 a beat is a half of a quarter note: 480 ticks.
    const intelligence::Moment moment = context.at(7 * 480);
    CHECK_EQ(moment.bar, 1);
    CHECK_EQ(moment.beat, 1);
    const intelligence::Moment first = context.at(0);
    CHECK_EQ(first.bar, 0);
}

TEST(musical_context, the_chord_in_force_is_the_one_spanning_the_tick_and_nothing_past_the_end) {
    const intelligence::MusicalContext context = context_in_4_4();
    CHECK(context.at(0).chord != nullptr);
    CHECK_EQ(context.at(0).chord->chord.root_pc, 0);
    CHECK_EQ(context.at(3 * 960 + 480).chord->chord.root_pc, 0);   // still bar 1
    CHECK_EQ(context.at(5 * 960).chord->chord.root_pc, 9);         // bar 2, vi
    CHECK_EQ(context.at(13 * 960).chord->chord.root_pc, 7);        // bar 4, V7
    const intelligence::Moment past = context.at(16 * 960);
    CHECK(past.chord == nullptr);
    CHECK_NEAR(past.tension, 0.0, 1e-12);
}

TEST(musical_context, tension_starts_at_the_tonic_and_rises_with_the_chord_distance) {
    const intelligence::MusicalContext context = context_in_4_4();
    const double tonic = context.at(0).tension;              // I
    const double submediant = context.at(4 * 960).tension;   // vi
    const double subdominant = context.at(8 * 960).tension;  // IV
    const double dominant = context.at(12 * 960).tension;    // V7
    CHECK_NEAR(tonic, 0.0, 1e-12);
    CHECK(submediant > tonic);
    CHECK(subdominant > submediant);
    CHECK(dominant > subdominant);
    CHECK(dominant <= 1.0);
    CHECK(submediant >= 0.0);
    // A chord of the key cannot be outside it, so nothing reaches the maximum.
    CHECK(dominant < 1.0);
}

TEST(musical_context, the_bass_root_is_the_chord_root_inside_the_context_register) {
    const intelligence::MusicalContext context = context_in_4_4();
    for (const Tick tick : {0, 4 * 960, 8 * 960, 12 * 960}) {
        const intelligence::Moment moment = context.at(tick);
        CHECK(moment.chord != nullptr);
        CHECK(moment.bass_root >= 36);
        CHECK(moment.bass_root <= 84);
        CHECK_EQ(moment.bass_root % 12, moment.chord->chord.root_pc);
    }
}

TEST(musical_context, the_layer_through_a_context_gives_the_same_notes_as_the_key_and_progression_path) {
    // The old signature is a wrapper around the context path; this pins that the notes
    // and the counts it produces have not moved.
    const auto progression = four_chords();
    auto by_context = melody_with({62, 64, 65, 67});
    auto by_key = by_context;
    intelligence::Settings settings;
    settings.enabled = true;
    intelligence::ContextSettings context_settings;
    context_settings.ppq = 960;
    context_settings.beats_per_bar = 4;
    context_settings.beat_unit = 4;
    intelligence::MusicalContext context;
    CHECK(context.prepare(c_major(), progression, context_settings, nullptr));
    const auto context_report = intelligence::apply(by_context, context, settings);
    const auto key_report = intelligence::apply(by_key, c_major(), progression, settings);
    CHECK_EQ(by_context.notes.size(), by_key.notes.size());
    for (std::size_t i = 0; i < by_context.notes.size() && i < by_key.notes.size(); ++i) {
        CHECK_EQ(by_context.notes[i].pitch, by_key.notes[i].pitch);
        CHECK_EQ(by_context.notes[i].start, by_key.notes[i].start);
    }
    CHECK_EQ(context_report.notes_checked, key_report.notes_checked);
    CHECK_EQ(context_report.notes_snapped, key_report.notes_snapped);
    CHECK_EQ(context_report.notes_exempt, key_report.notes_exempt);
    CHECK_EQ(context_report.chord_tone_notes, key_report.chord_tone_notes);
    CHECK_EQ(context_report.notes_snapped, 2);   // the pinned result, not just "equal"
}

TEST(musical_context, settings_that_make_no_sense_are_refused_and_leave_the_context_unready) {
    intelligence::ContextSettings settings;
    settings.ppq = 0;
    intelligence::MusicalContext context;
    std::string error;
    CHECK(!context.prepare(c_major(), four_chords(), settings, &error));
    CHECK(!error.empty());
    CHECK(!context.ready());
    // And an unready context still answers without a chord rather than reading garbage.
    const intelligence::Moment moment = context.at(0);
    CHECK(moment.chord == nullptr);
}

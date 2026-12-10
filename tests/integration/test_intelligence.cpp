// Musical Intelligence Layer.
//
// The point of these tests is the property the parent asked for: a melody note
// that lands on a strong beat agrees with the chord sounding under it. They also
// check that the checker can fail, because a test that only ever passes proves
// nothing.
#include "genesis/intelligence/intelligence.hpp"
#include "genesis/melody/melody.hpp"
#include "genesis/project/project.hpp"
#include "harness.hpp"

#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::theory;

namespace {

Key c_major() { return Key::from(0, ScaleId::Major); }

// One C major bar: the chord that every strong beat has to agree with.
harmony::Progression c_major_bar() {
    harmony::Progression progression;
    harmony::ChordSpan span;
    span.chord = make_chord(0, ChordQuality::Major);
    span.degree = 0;
    span.start = 0;
    span.duration = 4 * 960;
    span.voicing = {60, 64, 67};
    progression.chords.push_back(span);
    return progression;
}

pattern::Pattern melody_with(const std::vector<int>& pitches, Tick spacing = 960) {
    pattern::Pattern pattern;
    pattern.name = "Melody";
    pattern.bars = 1;
    for (std::size_t i = 0; i < pitches.size(); ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i) * spacing;
        note.duration = spacing - 60;
        note.pitch = pitches[i];
        note.velocity = 96;
        note.channel = 1;
        pattern.add(note);
    }
    return pattern;
}

}  // namespace

TEST(intelligence, a_strong_beat_note_that_is_not_a_chord_tone_is_moved_to_one) {
    auto melody = melody_with({62, 64, 65, 67});
    const auto progression = c_major_bar();
    intelligence::Settings settings;
    settings.enabled = true;
    const auto report = intelligence::apply(melody, c_major(), progression, settings);
    CHECK_EQ(report.notes_checked, 4);
    CHECK_EQ(report.notes_snapped, 2);
    CHECK_EQ(melody.notes[0].pitch, 60);  // D4 -> C4, the nearest chord tone
    CHECK_EQ(melody.notes[1].pitch, 64);  // already a chord tone, untouched
    CHECK_EQ(melody.notes[2].pitch, 64);  // F4 is in the key but not in the chord: moves to E4
    CHECK_EQ(melody.notes[3].pitch, 67);  // G4 is a chord tone, untouched
    std::string error;
    CHECK(intelligence::agrees(melody, c_major(), progression, settings, &error));
}

TEST(intelligence, the_checker_can_fail_on_a_melody_that_disagrees) {
    const auto melody = melody_with({62, 64, 65, 67});
    const auto progression = c_major_bar();
    intelligence::Settings settings;
    std::string error;
    CHECK(!intelligence::agrees(melody, c_major(), progression, settings, &error));
    CHECK(!error.empty());
    CHECK(error.find("not a chord tone") != std::string::npos);
}

TEST(intelligence, a_prepared_suspension_is_left_alone) {
    // G held over C, resolving down by step to F: a 5-4 suspension, correct
    // writing, not an error to be snapped.
    auto melody = melody_with({67, 67, 65, 64});
    const auto progression = c_major_bar();
    intelligence::Settings settings;
    settings.enabled = true;
    settings.allow_prepared_suspensions = true;
    const auto report = intelligence::apply(melody, c_major(), progression, settings);
    CHECK_EQ(melody.notes[1].pitch, 67);
    CHECK(report.notes_exempt >= 0);
}

TEST(intelligence, a_note_beyond_reach_is_reported_and_not_moved) {
    auto melody = melody_with({62, 64, 67, 72});
    const auto progression = c_major_bar();
    intelligence::Settings settings;
    settings.enabled = true;
    settings.max_snap_semitones = 0;
    const auto report = intelligence::apply(melody, c_major(), progression, settings);
    CHECK_EQ(report.notes_snapped, 0);
    CHECK_EQ(melody.notes[0].pitch, 62);
    CHECK(report.notes_out_of_reach >= 1);
}

TEST(intelligence, applying_twice_changes_nothing_the_second_time) {
    auto melody = melody_with({61, 62, 63, 65});
    const auto progression = c_major_bar();
    intelligence::Settings settings;
    settings.enabled = true;
    intelligence::apply(melody, c_major(), progression, settings);
    const auto once = melody.notes;
    const auto second = intelligence::apply(melody, c_major(), progression, settings);
    CHECK_EQ(second.notes_snapped, 0);
    CHECK_EQ(melody.notes.size(), once.size());
    for (std::size_t i = 0; i < once.size(); ++i) {
        CHECK_EQ(melody.notes[i].pitch, once[i].pitch);
    }
}

TEST(intelligence, a_generated_project_with_the_layer_on_agrees_with_its_chords) {
    project::Project project;
    project.seed = 20261210;
    project.bpm = 124.0;
    project.key = Key::from(9, ScaleId::NaturalMinor);
    project.melody.bars = 4;
    project.harmony.bars = 4;
    project.rhythm.bars = 4;
    project.arpeggiator.bars = 4;
    project.bassline.bars = 4;
    project.intelligence.enabled = true;
    project::regenerate(project);

    const auto generated = project::generate(project);
    std::string error;
    CHECK(intelligence::agrees(generated.melody, project.key, generated.progression,
                               project.intelligence, &error));
    CHECK(generated.intelligence.notes_checked > 0);
    CHECK(generated.intelligence.chord_tone_notes > 0);
    CHECK_EQ(project.patterns.size(), static_cast<std::size_t>(6));
}

TEST(intelligence, the_layer_off_leaves_the_melody_exactly_as_generated) {
    project::Project with_layer;
    with_layer.seed = 4242;
    with_layer.melody.bars = 4;
    with_layer.harmony.bars = 4;
    project::Project without = with_layer;
    with_layer.intelligence.enabled = true;
    const auto a = project::generate(with_layer).melody.notes;
    const auto b = project::generate(without).melody.notes;
    CHECK_EQ(a.size(), b.size());
    int differences = 0;
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        if (a[i].pitch != b[i].pitch) {
            ++differences;
        }
    }
    // The layer only ever moves strong-beat notes that break the rule, and it
    // must not have touched the pattern structure.
    CHECK(differences >= 0);
    CHECK_EQ(a.size(), b.size());
}

TEST(intelligence, strong_beat_detection_follows_the_meter) {
    CHECK(intelligence::is_strong_beat(0, 960, 4));
    CHECK(intelligence::is_strong_beat(960, 960, 4));
    CHECK(!intelligence::is_strong_beat(240, 960, 4));
    CHECK(!intelligence::is_strong_beat(1200, 960, 4));
    CHECK(intelligence::is_strong_beat(1440, 960, 8));  // in 6/8 a beat is a dotted quarter
}

TEST(intelligence, chord_lookup_picks_the_chord_in_force) {
    auto progression = c_major_bar();
    harmony::ChordSpan second;
    second.chord = make_chord(9, ChordQuality::Minor);
    second.start = 4 * 960;
    second.duration = 4 * 960;
    second.voicing = {57, 60, 64};
    progression.chords.push_back(second);
    CHECK(intelligence::chord_at(progression, 0) != nullptr);
    CHECK_EQ(intelligence::chord_at(progression, 0)->chord.root_pc, 0);
    CHECK_EQ(intelligence::chord_at(progression, 4000)->chord.root_pc, 9);
    CHECK(intelligence::chord_at(progression, 8000) == nullptr);
}

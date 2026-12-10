#include "genesis/theory/chord.hpp"
#include "genesis/theory/key.hpp"
#include "genesis/theory/pitch.hpp"
#include "genesis/theory/scale.hpp"
#include "genesis/theory/voice_leading.hpp"
#include "harness.hpp"

#include <algorithm>
#include <string>

using namespace genesis::theory;

TEST(theory, pitch_names_and_octaves) {
    CHECK_EQ(pitch_class(60), 0);
    CHECK_EQ(pitch_class(61), 1);
    CHECK_EQ(pitch_class(-1), 11);
    CHECK_EQ(octave_of(60), 4);
    CHECK_EQ(octave_of(0), -1);
    CHECK_EQ(octave_of(127), 9);
    CHECK_EQ(midi_note(0, 4), 60);
    CHECK_EQ(note_name(60), std::string("C4"));
    CHECK_EQ(note_name(61), std::string("C#4"));
    CHECK_EQ(note_name(0), std::string("C-1"));
    CHECK_EQ(pitch_class_name(10), std::string("A#"));
}

TEST(theory, parse_note_names) {
    CHECK_EQ(parse_note_name("C4").value(), 60);
    CHECK_EQ(parse_note_name("c4").value(), 60);
    CHECK_EQ(parse_note_name("F#3").value(), 54);
    CHECK_EQ(parse_note_name("Bb2").value(), 46);
    CHECK_EQ(parse_note_name("A-1").value(), 9);
    CHECK(!parse_note_name("H4").has_value());
    CHECK(!parse_note_name("C").has_value());   // no octave: refuse to guess
    CHECK(!parse_note_name("C#99").has_value());
    CHECK(!parse_note_name("").has_value());
}

TEST(theory, every_builtin_scale_is_well_formed) {
    CHECK_EQ(all_scales().size(), static_cast<std::size_t>(18));
    for (const auto& scale : all_scales()) {
        CHECK(valid_degrees(scale.degrees));
        CHECK_EQ(scale.degrees.front(), 0);
        CHECK(!scale.name.empty());
    }
    CHECK_EQ(builtin_scale(ScaleId::Major).degrees.size(), static_cast<std::size_t>(7));
    CHECK_EQ(builtin_scale(ScaleId::MajorPentatonic).degrees.size(), static_cast<std::size_t>(5));
    CHECK_EQ(builtin_scale(ScaleId::DiminishedWholeHalf).degrees.size(), static_cast<std::size_t>(8));
}

TEST(theory, invalid_degrees_are_rejected) {
    CHECK(!valid_degrees({}));
    CHECK(!valid_degrees({2, 4, 7}));       // does not start on the tonic
    CHECK(!valid_degrees({0, 4, 4, 7}));    // not strictly ascending
    CHECK(!valid_degrees({0, 4, 12}));      // 12 is the octave, not a degree
    CHECK(valid_degrees({0, 4, 7}));
    CHECK_THROWS(make_scale("broken", {1, 2, 3}));
}

TEST(theory, scale_lookup_and_aliases) {
    CHECK_EQ(find_scale("major")->name, std::string("major"));
    CHECK_EQ(find_scale("ionian")->name, std::string("major"));
    CHECK_EQ(find_scale("minor")->name, std::string("natural_minor"));
    CHECK_EQ(find_scale("aeolian")->name, std::string("natural_minor"));
    CHECK_EQ(find_scale("Harmonic Minor")->name, std::string("harmonic_minor"));
    CHECK_EQ(find_scale("pentatonic_minor")->name, std::string("minor_pentatonic"));
    CHECK(find_scale("klingon") == nullptr);
    CHECK_EQ(scale_id_name(ScaleId::Dorian), std::string("dorian"));
}

TEST(theory, scale_membership) {
    const Scale& major = builtin_scale(ScaleId::Major);
    CHECK(is_in_scale(major, 0, 60));
    CHECK(is_in_scale(major, 0, 62));
    CHECK(!is_in_scale(major, 0, 61));
    CHECK(is_in_scale(major, 0, 72));   // C5
    CHECK(!is_in_scale(major, 0, 66));  // F#
    const Scale& minor_pent = builtin_scale(ScaleId::MinorPentatonic);
    CHECK(is_in_scale(minor_pent, 9, 60));   // C in A minor pentatonic
    CHECK(!is_in_scale(minor_pent, 9, 61));
}

TEST(theory, scale_degrees_and_pitches) {
    const Scale& major = builtin_scale(ScaleId::Major);
    CHECK_EQ(scale_degree(major, 60, 60), 0);
    CHECK_EQ(scale_degree(major, 60, 62), 1);
    CHECK_EQ(scale_degree(major, 60, 72), 7);
    CHECK_EQ(scale_degree(major, 60, 48), -7);
    CHECK_EQ(scale_degree(major, 60, 59), -1);
    CHECK_EQ(scale_degree(major, 60, 61), -1);
    CHECK_EQ(pitch_at_degree(major, 60, 0), 60);
    CHECK_EQ(pitch_at_degree(major, 60, 7), 72);
    CHECK_EQ(pitch_at_degree(major, 60, -1), 59);
    CHECK_EQ(pitch_at_degree(major, 60, 9), 76);

    const std::vector<int> pitches = scale_pitches(major, 0, 60, 72);
    CHECK_EQ(pitches.size(), static_cast<std::size_t>(8));
    CHECK_EQ(pitches.front(), 60);
    CHECK_EQ(pitches.back(), 72);
}

TEST(theory, snap_to_scale_prefers_lower_on_a_tie) {
    const Scale& major = builtin_scale(ScaleId::Major);
    CHECK_EQ(snap_to_scale(major, 0, 61), 60);
    CHECK_EQ(snap_to_scale(major, 0, 60), 60);
    CHECK_EQ(snap_to_scale(major, 0, 63), 62);   // 1 below vs 1 above -> lower
    CHECK_EQ(snap_to_scale(major, 0, 66), 65);   // F# -> F
    CHECK_EQ(snap_to_scale(major, 0, 68), 67);
}

TEST(theory, custom_scale_round_trip) {
    const Scale whole = make_scale("my_whole_tone", {0, 2, 4, 6, 8, 10});
    CHECK(is_in_scale(whole, 0, 62));
    CHECK(!is_in_scale(whole, 0, 63));
    CHECK_EQ(scale_pitch_classes(whole, 0).size(), static_cast<std::size_t>(6));
}

TEST(theory, chord_construction) {
    const Chord c_major = make_chord(0, ChordQuality::Major);
    CHECK_EQ(c_major.size(), 3);
    CHECK_EQ(chord_name(c_major), std::string("C"));
    CHECK_EQ(chord_name(make_chord(6, ChordQuality::Minor7)), std::string("F#m7"));
    const std::vector<int> pcs = c_major.pitch_classes();
    CHECK_EQ(pcs.size(), static_cast<std::size_t>(3));
    CHECK_EQ(pcs[0], 0);
    CHECK_EQ(pcs[1], 4);
    CHECK_EQ(pcs[2], 7);
    CHECK(c_major.contains_pitch_class(4));
    CHECK(!c_major.contains_pitch_class(5));
    CHECK(is_triad(ChordQuality::Major));
    CHECK(!is_triad(ChordQuality::Major7));
}

TEST(theory, classify_chord_recovers_every_named_quality) {
    const std::vector<ChordQuality> qualities = {
        ChordQuality::Major,      ChordQuality::Minor,       ChordQuality::Diminished,
        ChordQuality::Augmented,  ChordQuality::Sus2,        ChordQuality::Sus4,
        ChordQuality::Major7,     ChordQuality::Minor7,      ChordQuality::Dominant7,
        ChordQuality::HalfDiminished7, ChordQuality::Diminished7, ChordQuality::MinorMajor7,
        ChordQuality::AugmentedMajor7, ChordQuality::Major9, ChordQuality::Minor9,
        ChordQuality::Dominant9};
    for (ChordQuality quality : qualities) {
        for (int root = 0; root < 12; ++root) {
            const Chord chord = make_chord(root, quality);
            const Chord recovered = classify_chord(root, chord.pitch_classes());
            CHECK_EQ(chord_quality_name(recovered.quality), chord_quality_name(quality));
            CHECK_EQ(recovered.root_pc, root);
        }
    }
}

TEST(theory, unnamed_chord_keeps_its_intervals) {
    // A quartal stack (C F Bb) is not in the catalogue; it must survive intact.
    const Chord quartal = classify_chord(0, {0, 5, 10});
    CHECK_EQ(chord_quality_name(quartal.quality), std::string("other"));
    CHECK_EQ(quartal.intervals.size(), static_cast<std::size_t>(3));
    CHECK(is_voicing_of(voicing_from_root(quartal, 60), quartal));
}

TEST(theory, inversions_keep_pitch_classes) {
    const Chord chord = make_chord(0, ChordQuality::Major);
    const std::vector<int> root_position = voicing_from_root(chord, 60);
    CHECK_EQ(root_position[0], 60);
    for (int inversion = 0; inversion < 3; ++inversion) {
        const std::vector<int> inverted = invert_voicing(root_position, inversion);
        CHECK_EQ(inverted.size(), static_cast<std::size_t>(3));
        CHECK(is_voicing_of(inverted, chord));
        CHECK(std::is_sorted(inverted.begin(), inverted.end()));
    }
    const std::vector<int> first_inversion = invert_voicing(root_position, 1);
    CHECK_EQ(first_inversion[0], 64);
    CHECK_EQ(first_inversion[2], 72);
}

TEST(theory, voicing_respects_register) {
    for (int root = 0; root < 12; ++root) {
        const Chord chord = make_chord(root, ChordQuality::Minor7);
        for (int inversion = 0; inversion < 4; ++inversion) {
            const std::vector<int> voicing = voicing_in_range(chord, 48, 72, inversion);
            CHECK(!voicing.empty());
            CHECK(voicing.front() >= 48);
            CHECK(voicing.back() <= 72);
            CHECK(is_voicing_of(voicing, chord));
        }
    }
    // A register narrower than the chord cannot hold it.
    CHECK(voicing_in_range(make_chord(0, ChordQuality::Major), 60, 62, 0).empty());
}

TEST(theory, diatonic_triads_in_c_major) {
    const Key key = Key::from(0, ScaleId::Major);
    const std::vector<std::string> expected = {"C", "Dm", "Em", "F", "G", "Am", "Bdim"};
    for (int degree = 0; degree < 7; ++degree) {
        CHECK_EQ(chord_name(key.diatonic_chord(degree, 3)), expected[static_cast<std::size_t>(degree)]);
    }
}

TEST(theory, diatonic_sevenths_in_c_major) {
    const Key key = Key::from(0, ScaleId::Major);
    CHECK_EQ(chord_name(key.diatonic_chord(0, 4)), std::string("Cmaj7"));
    CHECK_EQ(chord_name(key.diatonic_chord(1, 4)), std::string("Dm7"));
    CHECK_EQ(chord_name(key.diatonic_chord(4, 4)), std::string("G7"));
    CHECK_EQ(chord_name(key.diatonic_chord(6, 4)), std::string("Bm7b5"));
}

TEST(theory, harmonic_minor_produces_its_own_chords) {
    const Key key = Key::from(9, ScaleId::HarmonicMinor);  // A harmonic minor
    CHECK_EQ(chord_name(key.diatonic_chord(0, 3)), std::string("Am"));
    CHECK_EQ(chord_name(key.diatonic_chord(2, 3)), std::string("Caug"));
    CHECK_EQ(chord_name(key.diatonic_chord(4, 3)), std::string("E"));
    CHECK_EQ(chord_name(key.diatonic_chord(4, 4)), std::string("E7"));
}

TEST(theory, mode_chords_differ_from_major) {
    const Key dorian = Key::from(2, ScaleId::Dorian);  // D dorian
    CHECK_EQ(chord_name(dorian.diatonic_chord(0, 3)), std::string("Dm"));
    CHECK_EQ(chord_name(dorian.diatonic_chord(3, 3)), std::string("G"));
    const Key lydian = Key::from(5, ScaleId::Lydian);  // F lydian
    CHECK_EQ(chord_name(lydian.diatonic_chord(0, 3)), std::string("F"));
    CHECK_EQ(chord_name(lydian.diatonic_chord(1, 3)), std::string("G"));
}

TEST(theory, pentatonic_chords_stay_in_the_scale) {
    const Key key = Key::from(0, ScaleId::MinorPentatonic);
    for (int degree = 0; degree < key.scale.size(); ++degree) {
        const Chord chord = key.diatonic_chord(degree, 3);
        for (int pc : chord.pitch_classes()) {
            bool found = false;
            for (int scale_pc : scale_pitch_classes(key.scale, key.tonic_pc)) {
                found = found || scale_pc == pc;
            }
            CHECK(found);
        }
    }
}

TEST(theory, roman_numerals) {
    const Key key = Key::from(0, ScaleId::Major);
    CHECK_EQ(roman_numeral(0, key.diatonic_chord(0, 3)), std::string("I"));
    CHECK_EQ(roman_numeral(5, key.diatonic_chord(5, 3)), std::string("vi"));
    CHECK_EQ(roman_numeral(4, key.diatonic_chord(4, 4)), std::string("V7"));
    CHECK_EQ(roman_numeral(0, key.diatonic_chord(0, 4)), std::string("Imaj7"));
    CHECK_EQ(roman_numeral(6, key.diatonic_chord(6, 3)), std::string("viio"));
    CHECK_EQ(roman_numeral(6, key.diatonic_chord(6, 4)), std::string("vii\xC3\xB8" "7"));
}

TEST(theory, voice_leading_reduces_movement) {
    const std::vector<int> previous = voicing_from_root(make_chord(0, ChordQuality::Major), 60);
    const Chord f_major = make_chord(5, ChordQuality::Major);
    const VoicingChoice choice = voice_lead(previous, f_major, 48, 76);
    CHECK(!choice.notes.empty());
    CHECK(is_voicing_of(choice.notes, f_major));
    const std::vector<int> root_position = voicing_in_range(f_major, 48, 76, 0);
    CHECK(choice.cost < voicing_distance(previous, root_position));

    const VoicingChoice unchanged = voice_lead(previous, make_chord(0, ChordQuality::Major), 48, 76);
    CHECK_EQ(unchanged.cost, 0);
    CHECK_EQ(unchanged.inversion, 0);
}

TEST(theory, voice_leading_is_deterministic) {
    const Chord from = make_chord(0, ChordQuality::Major7);
    const Chord to = make_chord(9, ChordQuality::Minor7);
    const VoicingChoice a = voice_lead(voicing_from_root(from, 60), to, 48, 84);
    const VoicingChoice b = voice_lead(voicing_from_root(from, 60), to, 48, 84);
    CHECK(a.notes == b.notes);
    CHECK_EQ(a.inversion, b.inversion);
    CHECK_EQ(a.cost, b.cost);
}

TEST(theory, voicing_distance_is_symmetric) {
    const std::vector<int> a = {60, 64, 67};
    const std::vector<int> b = {62, 65, 69};
    CHECK_EQ(voicing_distance(a, b), voicing_distance(b, a));
    CHECK_EQ(voicing_distance(a, a), 0);
    CHECK_EQ(voicing_distance(a, {}), 0);
}

TEST(theory, key_helpers) {
    const Key key = Key::from(9, ScaleId::NaturalMinor);
    CHECK_EQ(key.tonic_midi(4), 69);
    CHECK(key.contains(69));
    CHECK(!key.contains(70));
    CHECK_EQ(key.snap(70), 69);
    CHECK_EQ(key.name(), std::string("A natural_minor"));
    CHECK(key == Key::from(9, ScaleId::NaturalMinor));
    CHECK(key != Key::from(9, ScaleId::Major));
    CHECK_EQ(Key::from(0, ScaleId::Major).degree_pitch(7), 72);
}

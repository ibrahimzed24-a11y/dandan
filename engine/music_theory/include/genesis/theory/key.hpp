// A key is a tonic plus a scale, and knows how to build its own diatonic chords.
//
// Diatonic chord quality is derived by stacking the scale, not looked up from a
// fixed table, so modes, harmonic minor and custom scales all produce correct
// chords (including the augmented III in harmonic minor and the odd stacks a
// pentatonic scale yields).
#pragma once

#include "genesis/theory/chord.hpp"
#include "genesis/theory/scale.hpp"

#include <string>
#include <vector>

namespace genesis::theory {

struct Key {
    int tonic_pc = 0;
    Scale scale;

    Key();
    Key(int tonic_pc_value, Scale scale_value);

    static Key from(int tonic_pc_value, ScaleId id);

    // Tonic as a MIDI note in the given octave (C4 = 60 for tonic C).
    int tonic_midi(int octave) const noexcept;

    bool contains(int midi_note) const noexcept;
    int snap(int midi_note) const noexcept;
    std::vector<int> pitches(int low, int high) const;

    // Degree 0 is the tonic. Negative degrees and degrees past the octave wrap.
    int degree_pitch(int degree, int root_octave = 4) const noexcept;

    // Diatonic chord on a degree: voices 3 gives a triad, 4 a seventh chord,
    // 5 a ninth. Quality comes from the stacked scale, so exotic scales can
    // return ChordQuality::Other with the intervals kept.
    Chord diatonic_chord(int degree, int voices = 3) const;

    // "C major", "F# harmonic minor".
    std::string name() const;

    bool operator==(const Key& other) const noexcept;
    bool operator!=(const Key& other) const noexcept { return !(*this == other); }
};

// "I", "vi", "bVII" is not modelled yet; this covers the diatonic case used by
// the harmony generator, with seventh chords written "V7", "ii7", "viiø7".
std::string roman_numeral(int degree, const Chord& chord);

}  // namespace genesis::theory

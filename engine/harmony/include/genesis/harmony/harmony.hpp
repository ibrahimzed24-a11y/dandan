// Harmony engine (ENGINE 02), first working slice.
//
// Diatonic chord construction comes from the key itself (stacking the scale),
// so modes and exotic scales produce their own chords rather than major-scale
// chords with the wrong notes. Voicings are chosen by voice leading, which is
// what keeps a progression from lurching between registers.
//
// Implemented here: chord progressions over any scale in the catalogue,
// triads/sevenths/ninths, inversions, voice-led voicings, deterministic
// generation, chord spans that line up with the pattern grid.
// Not implemented yet: borrowed and chromatic chords, modulation, per-chord
// probability weighting, tension curve.
#pragma once

#include "genesis/core/rng.hpp"
#include "genesis/theory/key.hpp"
#include "genesis/theory/voice_leading.hpp"
#include "genesis/pattern/pattern.hpp"

#include <string>
#include <vector>

namespace genesis::harmony {

struct Settings {
    int ppq = kDefaultPpq;
    int bars = 4;
    int beats_per_bar = 4;
    int beat_unit = 4;

    // Scale degrees, 0-based, repeated to fill the pattern. Empty means the
    // generator chooses a progression.
    std::vector<int> progression;

    int beats_per_chord = 4;
    int voices = 3;                    // 3 = triad, 4 = seventh, 5 = ninth
    double seventh_probability = 0.0;  // when voices >= 4

    int low_pitch = 48;
    int high_pitch = 76;
    bool voice_leading = true;
    double inversion_probability = 0.0;

    int channel = 2;
    int velocity = 78;

    bool validate(std::string* error) const;
};

struct ChordSpan {
    theory::Chord chord;
    int degree = 0;
    Tick start = 0;
    Tick duration = 0;
    std::vector<int> voicing;
};

struct Progression {
    std::vector<ChordSpan> chords;
    pattern::Pattern pattern;
};

Progression generate(const theory::Key& key, const Settings& settings, Rng& rng);

}  // namespace genesis::harmony

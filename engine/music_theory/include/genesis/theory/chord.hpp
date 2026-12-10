// Chords: quality catalogue, construction from a root, inversion, voicing.
//
// A Chord stores its intervals explicitly. Quality is a label derived from
// those intervals, so a chord that a scale produces but the catalogue has no
// name for (a quartal stack in a pentatonic mode, say) is still representable
// and still exports as correct MIDI. Nothing is ever snapped to the nearest
// named chord.
#pragma once

#include <string>
#include <vector>

namespace genesis::theory {

enum class ChordQuality {
    Major = 0,
    Minor,
    Diminished,
    Augmented,
    Sus2,
    Sus4,
    Major7,
    Minor7,
    Dominant7,
    HalfDiminished7,
    Diminished7,
    MinorMajor7,
    AugmentedMajor7,
    Major9,
    Minor9,
    Dominant9,
    Other
};

// "major", "minor", "dominant7", ... ("other" for unnamed structures).
std::string chord_quality_name(ChordQuality quality);

// Lead-sheet suffix: "", "m", "dim", "aug", "sus2", "sus4", "maj7", "m7",
// "7", "m7b5", "dim7", "mMaj7", "augMaj7", "maj9", "m9", "9", "?".
std::string chord_quality_symbol(ChordQuality quality);

// Semitone offsets from the root, ascending. 9th chords use 14, not 2, so a
// close-position voicing stays in order.
std::vector<int> quality_intervals(ChordQuality quality);

// True when the quality is a triad (three notes, no seventh or ninth).
bool is_triad(ChordQuality quality) noexcept;

struct Chord {
    int root_pc = 0;
    ChordQuality quality = ChordQuality::Major;
    std::vector<int> intervals;

    int size() const noexcept { return static_cast<int>(intervals.size()); }
    std::vector<int> pitch_classes() const;
    bool contains_pitch_class(int pitch_class) const noexcept;
};

Chord make_chord(int root_pc, ChordQuality quality);

// Builds a chord from its pitch classes; the given root is trusted. Unknown
// structures come back as ChordQuality::Other with their intervals preserved.
Chord classify_chord(int root_pc, const std::vector<int>& pitch_classes);

// "Cmaj7", "F#m", "Bb7".
std::string chord_name(const Chord& chord);

// Lowest MIDI note at or above `low` whose pitch class is the chord root.
int root_midi_at_or_above(const Chord& chord, int low) noexcept;

// Close-position voicing starting at the chord root (root position).
std::vector<int> voicing_from_root(const Chord& chord, int root_midi);

// Moves the lowest `inversion` notes up an octave each, keeping the set of
// pitch classes intact.
std::vector<int> invert_voicing(const std::vector<int>& voicing, int inversion);

// Close-position voicing of the requested inversion, placed so the lowest note
// is >= low and the highest is <= high. Empty when the chord cannot fit.
std::vector<int> voicing_in_range(const Chord& chord, int low, int high, int inversion);

// True when the voicing sounds exactly the chord's pitch classes.
bool is_voicing_of(const std::vector<int>& voicing, const Chord& chord) noexcept;

}  // namespace genesis::theory

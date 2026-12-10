// Scales and modes.
//
// A scale is a name plus its semitone offsets from the tonic, always starting
// at 0 and strictly ascending. Custom scales are first-class: the same type
// covers the built-in catalogue and anything the user draws in the UI, and the
// project file stores the degrees, not just a name.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace genesis::theory {

// Catalogue ids. Values are stable and are what the project file stores for a
// built-in scale; the degree list is stored alongside so a future catalogue
// change cannot silently reinterpret an old project.
enum class ScaleId {
    Major = 0,
    NaturalMinor,
    HarmonicMinor,
    MelodicMinor,
    Dorian,
    Phrygian,
    Lydian,
    Mixolydian,
    Locrian,
    MajorPentatonic,
    MinorPentatonic,
    Blues,
    WholeTone,
    DiminishedWholeHalf,
    DiminishedHalfWhole,
    PhrygianDominant,
    HungarianMinor,
    Chromatic,
    Custom
};

struct Scale {
    std::string name;          // canonical id string, e.g. "dorian"
    std::vector<int> degrees;  // semitone offsets from the tonic, ascending

    int size() const noexcept { return static_cast<int>(degrees.size()); }
    bool empty() const noexcept { return degrees.empty(); }
};

// True when degrees are usable: non-empty, at most 12 entries, first is 0,
// strictly ascending, every entry in [0, 12).
bool valid_degrees(const std::vector<int>& degrees) noexcept;

// Throws std::invalid_argument when the degrees are invalid, so an invalid
// scale cannot exist in a running engine.
Scale make_scale(std::string name, std::vector<int> degrees);

const std::vector<Scale>& all_scales();
const Scale& builtin_scale(ScaleId id);

// Looks up by canonical name or alias ("minor", "aeolian", "pentatonic_minor",
// "harmonicminor", ...). Case and separators are normalised. Returns nullptr
// when unknown.
const Scale* find_scale(std::string_view name);

// Canonical name for a built-in id ("natural_minor", "dorian", ...).
std::string scale_id_name(ScaleId id);

bool is_in_scale(const Scale& scale, int tonic_pc, int midi_note) noexcept;

// Diatonic index of the note within the scale, or -1 when the note is not in
// the scale. `tonic_midi` is the tonic in a specific octave and is degree 0, so
// with tonic_midi = 60 in C major, C4 is degree 0 and C5 is degree 7. Negative
// degrees are notes below that tonic.
int scale_degree(const Scale& scale, int tonic_midi, int midi_note) noexcept;

// Pitch at a degree relative to a tonic note. Negative degrees and degrees
// beyond one octave wrap into lower/higher octaves.
int pitch_at_degree(const Scale& scale, int root_midi, int degree) noexcept;

// Every MIDI note in [low, high] that belongs to the scale.
std::vector<int> scale_pitches(const Scale& scale, int tonic_pc, int low, int high);

// Nearest scale note to midi_note. On an exact tie the lower note wins, so the
// function is deterministic. Input outside 0..127 is clamped by the search.
int snap_to_scale(const Scale& scale, int tonic_pc, int midi_note) noexcept;

// Pitch classes of the scale.
std::vector<int> scale_pitch_classes(const Scale& scale, int tonic_pc);

}  // namespace genesis::theory

#include "genesis/theory/chord.hpp"

#include "genesis/core/types.hpp"
#include "genesis/theory/pitch.hpp"

#include <algorithm>

namespace genesis::theory {
namespace {

struct QualityEntry {
    ChordQuality quality;
    const char* name;
    const char* symbol;
    std::vector<int> intervals;
};

const std::vector<QualityEntry>& qualities() {
    static const std::vector<QualityEntry> table = {
        {ChordQuality::Major, "major", "", {0, 4, 7}},
        {ChordQuality::Minor, "minor", "m", {0, 3, 7}},
        {ChordQuality::Diminished, "diminished", "dim", {0, 3, 6}},
        {ChordQuality::Augmented, "augmented", "aug", {0, 4, 8}},
        {ChordQuality::Sus2, "sus2", "sus2", {0, 2, 7}},
        {ChordQuality::Sus4, "sus4", "sus4", {0, 5, 7}},
        {ChordQuality::Major7, "major7", "maj7", {0, 4, 7, 11}},
        {ChordQuality::Minor7, "minor7", "m7", {0, 3, 7, 10}},
        {ChordQuality::Dominant7, "dominant7", "7", {0, 4, 7, 10}},
        {ChordQuality::HalfDiminished7, "half_diminished7", "m7b5", {0, 3, 6, 10}},
        {ChordQuality::Diminished7, "diminished7", "dim7", {0, 3, 6, 9}},
        {ChordQuality::MinorMajor7, "minor_major7", "mMaj7", {0, 3, 7, 11}},
        {ChordQuality::AugmentedMajor7, "augmented_major7", "augMaj7", {0, 4, 8, 11}},
        {ChordQuality::Major9, "major9", "maj9", {0, 4, 7, 11, 14}},
        {ChordQuality::Minor9, "minor9", "m9", {0, 3, 7, 10, 14}},
        {ChordQuality::Dominant9, "dominant9", "9", {0, 4, 7, 10, 14}},
    };
    return table;
}

std::vector<int> normalised_classes(const std::vector<int>& intervals) {
    std::vector<int> out;
    out.reserve(intervals.size());
    for (int interval : intervals) {
        out.push_back(pitch_class(interval));
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

}  // namespace

std::string chord_quality_name(ChordQuality quality) {
    for (const auto& entry : qualities()) {
        if (entry.quality == quality) {
            return entry.name;
        }
    }
    return "other";
}

std::string chord_quality_symbol(ChordQuality quality) {
    for (const auto& entry : qualities()) {
        if (entry.quality == quality) {
            return entry.symbol;
        }
    }
    return "?";
}

std::vector<int> quality_intervals(ChordQuality quality) {
    for (const auto& entry : qualities()) {
        if (entry.quality == quality) {
            return entry.intervals;
        }
    }
    return {};
}

bool is_triad(ChordQuality quality) noexcept {
    switch (quality) {
        case ChordQuality::Major:
        case ChordQuality::Minor:
        case ChordQuality::Diminished:
        case ChordQuality::Augmented:
        case ChordQuality::Sus2:
        case ChordQuality::Sus4:
            return true;
        default:
            return false;
    }
}

std::vector<int> Chord::pitch_classes() const {
    std::vector<int> out;
    out.reserve(intervals.size());
    for (int interval : intervals) {
        out.push_back(pitch_class(root_pc + interval));
    }
    return out;
}

bool Chord::contains_pitch_class(int pitch_class_value) const noexcept {
    const int target = pitch_class(pitch_class_value);
    for (int interval : intervals) {
        if (pitch_class(root_pc + interval) == target) {
            return true;
        }
    }
    return false;
}

Chord make_chord(int root_pc_value, ChordQuality quality) {
    Chord chord;
    chord.root_pc = pitch_class(root_pc_value);
    chord.quality = quality;
    chord.intervals = quality_intervals(quality);
    return chord;
}

Chord classify_chord(int root_pc_value, const std::vector<int>& pitch_classes) {
    const int root = pitch_class(root_pc_value);
    std::vector<int> relative;
    relative.reserve(pitch_classes.size());
    for (int pc : pitch_classes) {
        relative.push_back(pitch_class(pc - root));
    }
    std::sort(relative.begin(), relative.end());
    relative.erase(std::unique(relative.begin(), relative.end()), relative.end());

    for (const auto& entry : qualities()) {
        if (normalised_classes(entry.intervals) == relative) {
            return make_chord(root, entry.quality);
        }
    }
    Chord chord;
    chord.root_pc = root;
    chord.quality = ChordQuality::Other;
    chord.intervals = relative;
    return chord;
}

std::string chord_name(const Chord& chord) {
    return pitch_class_name(chord.root_pc) + chord_quality_symbol(chord.quality);
}

int root_midi_at_or_above(const Chord& chord, int low) noexcept {
    const int delta = pitch_class(chord.root_pc - low);
    return low + delta;
}

std::vector<int> voicing_from_root(const Chord& chord, int root_midi) {
    std::vector<int> out;
    out.reserve(chord.intervals.size());
    for (int interval : chord.intervals) {
        out.push_back(root_midi + interval);
    }
    return out;
}

std::vector<int> invert_voicing(const std::vector<int>& voicing, int inversion) {
    std::vector<int> notes = voicing;
    if (notes.empty()) {
        return notes;
    }
    const int count = static_cast<int>(notes.size());
    const int steps = ((inversion % count) + count) % count;
    for (int i = 0; i < steps; ++i) {
        std::sort(notes.begin(), notes.end());
        notes.front() += 12;
    }
    std::sort(notes.begin(), notes.end());
    return notes;
}

std::vector<int> voicing_in_range(const Chord& chord, int low, int high, int inversion) {
    if (chord.intervals.empty()) {
        return {};
    }
    const int span = chord.intervals.back() - chord.intervals.front();
    int root = root_midi_at_or_above(chord, low);
    // Walk the root down until the whole voicing fits inside [low, high].
    while (root + span > high && root - 12 + span >= low) {
        root -= 12;
    }
    if (root < low || root + span > high) {
        return {};
    }
    std::vector<int> notes = invert_voicing(voicing_from_root(chord, root), inversion);
    for (int& note : notes) {
        while (note - 12 >= low) {
            note -= 12;
        }
        while (note < low) {
            note += 12;
        }
    }
    std::sort(notes.begin(), notes.end());
    if (notes.front() < low || notes.back() > high) {
        return {};
    }
    return notes;
}

bool is_voicing_of(const std::vector<int>& voicing, const Chord& chord) noexcept {
    std::vector<int> sounded;
    sounded.reserve(voicing.size());
    for (int note : voicing) {
        sounded.push_back(pitch_class(note));
    }
    std::sort(sounded.begin(), sounded.end());
    sounded.erase(std::unique(sounded.begin(), sounded.end()), sounded.end());
    std::vector<int> expected = chord.pitch_classes();
    std::sort(expected.begin(), expected.end());
    expected.erase(std::unique(expected.begin(), expected.end()), expected.end());
    return sounded == expected;
}

}  // namespace genesis::theory

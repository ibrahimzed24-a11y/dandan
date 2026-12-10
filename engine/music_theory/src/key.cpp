#include "genesis/theory/key.hpp"

#include "genesis/theory/pitch.hpp"

namespace genesis::theory {

Key::Key() : tonic_pc(0), scale(builtin_scale(ScaleId::Major)) {}

Key::Key(int tonic_pc_value, Scale scale_value)
    : tonic_pc(pitch_class(tonic_pc_value)), scale(std::move(scale_value)) {}

Key Key::from(int tonic_pc_value, ScaleId id) {
    return Key(tonic_pc_value, builtin_scale(id));
}

int Key::tonic_midi(int octave) const noexcept {
    return midi_note(tonic_pc, octave);
}

bool Key::contains(int midi_note_value) const noexcept {
    return is_in_scale(scale, tonic_pc, midi_note_value);
}

int Key::snap(int midi_note_value) const noexcept {
    return snap_to_scale(scale, tonic_pc, midi_note_value);
}

std::vector<int> Key::pitches(int low, int high) const {
    return scale_pitches(scale, tonic_pc, low, high);
}

int Key::degree_pitch(int degree, int root_octave) const noexcept {
    return pitch_at_degree(scale, tonic_midi(root_octave), degree);
}

Chord Key::diatonic_chord(int degree, int voices) const {
    if (voices < 3) {
        voices = 3;
    }
    const int root = degree_pitch(degree);
    std::vector<int> pcs;
    pcs.reserve(static_cast<std::size_t>(voices));
    for (int voice = 0; voice < voices; ++voice) {
        pcs.push_back(pitch_class(degree_pitch(degree + 2 * voice)));
    }
    return classify_chord(pitch_class(root), pcs);
}

std::string Key::name() const {
    return pitch_class_name(tonic_pc) + " " + scale.name;
}

bool Key::operator==(const Key& other) const noexcept {
    return tonic_pc == other.tonic_pc && scale.degrees == other.scale.degrees &&
           scale.name == other.scale.name;
}

std::string roman_numeral(int degree, const Chord& chord) {
    static const char* kUpper[] = {"I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI", "XII"};
    static const char* kLower[] = {"i", "ii", "iii", "iv", "v", "vi", "vii", "viii", "ix", "x", "xi", "xii"};
    const int index = ((degree % 12) + 12) % 12;
    const bool minorish = chord.quality == ChordQuality::Minor || chord.quality == ChordQuality::Minor7 ||
                          chord.quality == ChordQuality::Minor9 ||
                          chord.quality == ChordQuality::MinorMajor7 ||
                          chord.quality == ChordQuality::Diminished ||
                          chord.quality == ChordQuality::Diminished7 ||
                          chord.quality == ChordQuality::HalfDiminished7;
    std::string out = minorish ? kLower[index] : kUpper[index];
    switch (chord.quality) {
        case ChordQuality::Diminished:
            out += "o";
            break;
        case ChordQuality::Diminished7:
            out += "o7";
            break;
        case ChordQuality::HalfDiminished7:
            out += "\xC3\xB8" "7";  // ø7
            break;
        case ChordQuality::Augmented:
            out += "+";
            break;
        case ChordQuality::Major7:
            out += "maj7";
            break;
        case ChordQuality::Minor7:
            out += "7";
            break;
        case ChordQuality::Dominant7:
            out += "7";
            break;
        case ChordQuality::MinorMajor7:
            out += "maj7";
            break;
        case ChordQuality::Major9:
            out += "maj9";
            break;
        case ChordQuality::Minor9:
            out += "9";
            break;
        case ChordQuality::Dominant9:
            out += "9";
            break;
        default:
            break;
    }
    return out;
}

}  // namespace genesis::theory

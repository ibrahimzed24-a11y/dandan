#include "genesis/theory/pitch.hpp"

#include "genesis/core/types.hpp"

#include <cctype>

namespace genesis::theory {
namespace {
constexpr const char* kNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

int letter_semitone(char letter) noexcept {
    switch (static_cast<char>(std::toupper(static_cast<unsigned char>(letter)))) {
        case 'C': return 0;
        case 'D': return 2;
        case 'E': return 4;
        case 'F': return 5;
        case 'G': return 7;
        case 'A': return 9;
        case 'B': return 11;
        default: return -1;
    }
}
}  // namespace

int pitch_class(int midi_note) noexcept {
    const int pc = midi_note % kPitchClassCount;
    return pc < 0 ? pc + kPitchClassCount : pc;
}

int octave_of(int midi_note) noexcept {
    // Scientific pitch notation: MIDI 60 is C4, so the octave is the floor
    // division of the note by 12, minus one. 0 -> -1, 60 -> 4, 127 -> 9.
    const int octave = midi_note / kPitchClassCount;
    return ((midi_note % kPitchClassCount < 0) ? octave - 1 : octave) - 1;
}

int midi_note(int pitch_class_value, int octave) noexcept {
    const int pc = pitch_class(pitch_class_value);
    return (octave + 1) * kPitchClassCount + pc;
}

std::string pitch_class_name(int pitch_class_value) {
    return kNames[pitch_class(pitch_class_value)];
}

std::string note_name(int midi_note) {
    return pitch_class_name(pitch_class(midi_note)) + std::to_string(octave_of(midi_note));
}

std::optional<int> parse_note_name(std::string_view text) {
    if (text.size() < 2) {
        return std::nullopt;
    }
    const int base = letter_semitone(text[0]);
    if (base < 0) {
        return std::nullopt;
    }
    std::size_t i = 1;
    int semitone = base;
    if (i < text.size() && (text[i] == '#' || text[i] == 'b')) {
        semitone += (text[i] == '#') ? 1 : -1;
        ++i;
    }
    if (i >= text.size()) {
        return std::nullopt;  // no octave: refuse rather than guess
    }
    bool negative = false;
    if (text[i] == '-') {
        negative = true;
        ++i;
    }
    if (i >= text.size()) {
        return std::nullopt;
    }
    int octave = 0;
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (c < '0' || c > '9') {
            return std::nullopt;
        }
        octave = octave * 10 + (c - '0');
        if (octave > 12) {
            return std::nullopt;
        }
    }
    if (negative) {
        octave = -octave;
    }
    const int note = midi_note(semitone, octave);
    if (!is_valid_midi_note(note)) {
        return std::nullopt;
    }
    return note;
}

int transpose(int midi_note_value, int semitones) noexcept {
    return midi_note_value + semitones;
}

bool is_valid_midi_note(int midi_note_value) noexcept {
    return midi_note_value >= kMinMidiNote && midi_note_value <= kMaxMidiNote;
}

}  // namespace genesis::theory

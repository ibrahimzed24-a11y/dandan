// Pitch, pitch classes and note names.
//
// Convention: MIDI note 60 is C4 (scientific pitch notation), pitch class 0 is
// C. Everything is expressed in MIDI note numbers (0..127) plus pitch classes
// (0..11) so the theory layer can be tested without any audio.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace genesis::theory {

inline constexpr int kPitchClassCount = 12;

// 0..11 for any integer; negative input wraps correctly.
int pitch_class(int midi_note) noexcept;

// Scientific octave of a MIDI note: 60 -> 4, 0 -> -1, 127 -> 9.
int octave_of(int midi_note) noexcept;

// MIDI note for a pitch class in a given octave. pitch_class is wrapped into
// 0..11 first. The result may fall outside 0..127; callers that need a valid
// MIDI note clamp or reject.
int midi_note(int pitch_class_value, int octave) noexcept;

// "C4", "F#3", "Bb2".
std::string note_name(int midi_note);

// "C", "C#", "D", ... (sharps).
std::string pitch_class_name(int pitch_class_value);

// Accepts "C4", "c#4", "Db3", "A-1". Rejects anything else, including a bare
// pitch class with no octave, so callers never silently guess an octave.
std::optional<int> parse_note_name(std::string_view text);

int transpose(int midi_note, int semitones) noexcept;

bool is_valid_midi_note(int midi_note) noexcept;

}  // namespace genesis::theory

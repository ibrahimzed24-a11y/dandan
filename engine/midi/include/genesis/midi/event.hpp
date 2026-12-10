// A single MIDI event with everything the engine needs to place it in time.
//
// The blueprint requires each event to carry channel, note, velocity, duration,
// musical tick, absolute sample position, event type and a pattern/track
// identifier. It also carries a pair id, which is how the engine proves that
// every note-on has exactly one matching note-off instead of hoping so.
#pragma once

#include "genesis/core/types.hpp"

#include <cstdint>

namespace genesis::midi {

enum class MidiEventType : std::uint8_t {
    NoteOn = 0,
    NoteOff,
    ControlChange,
    ProgramChange,
    PitchBend
};

// Note-offs sort before note-ons at the same tick, so a repeated note at the
// same position is never swallowed by its own note-off.
inline constexpr std::uint8_t kPriorityNoteOff = 0;
inline constexpr std::uint8_t kPriorityNoteOn = 1;
inline constexpr std::uint8_t kPriorityController = 2;

struct MidiEvent {
    MidiEventType type = MidiEventType::NoteOn;

    Tick tick = 0;           // musical position, in ticks
    SampleTime sample = 0;   // absolute sample position, filled in by the scheduler

    int channel = 1;         // 1..16
    int note = 60;           // 0..127
    int velocity = 0;        // 0..127

    Tick duration = 0;       // note-on only: length in ticks
    TrackId track = 0;       // pattern/track this event belongs to
    std::uint8_t priority = kPriorityNoteOn;
    std::uint32_t pair_id = 0;  // links a note-on to its note-off

    int controller = 0;      // ControlChange only
    int value = 0;           // ControlChange / ProgramChange / PitchBend (0..16383)
};

inline bool is_note_on(const MidiEvent& event) noexcept {
    return event.type == MidiEventType::NoteOn && event.velocity > 0;
}

inline bool is_note_off(const MidiEvent& event) noexcept {
    return event.type == MidiEventType::NoteOff || (event.type == MidiEventType::NoteOn && event.velocity == 0);
}

inline bool is_note_event(const MidiEvent& event) noexcept {
    return event.type == MidiEventType::NoteOn || event.type == MidiEventType::NoteOff;
}

// Total order used everywhere the engine sorts events. Deterministic by
// construction: no pointer values, no sort instability.
inline bool event_less(const MidiEvent& a, const MidiEvent& b) noexcept {
    if (a.tick != b.tick) return a.tick < b.tick;
    if (a.priority != b.priority) return a.priority < b.priority;
    if (a.track != b.track) return a.track < b.track;
    if (a.note != b.note) return a.note < b.note;
    return a.pair_id < b.pair_id;
}

}  // namespace genesis::midi

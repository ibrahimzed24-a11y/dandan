// A compiled sequence: patterns turned into paired note events, ready for the
// scheduler or the MIDI file writer.
//
// Compilation is where note-on/note-off pairing is established. It happens off
// the audio thread, so the scheduler only ever walks a sorted list and never has
// to invent an event at run time.
#pragma once

#include "genesis/core/types.hpp"
#include "genesis/midi/event.hpp"
#include "genesis/pattern/pattern.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace genesis::midi {

struct MidiTrack {
    TrackId id = 0;
    std::string name;
    std::vector<MidiEvent> events;  // sorted by (tick, priority, note, pair_id)
};

struct MidiSequence {
    int ppq = kDefaultPpq;
    double bpm = 120.0;
    int beats_per_bar = 4;
    int beat_unit = 4;
    std::vector<MidiTrack> tracks;

    Tick length_ticks() const;
    std::size_t note_count() const;

    // All events from all tracks in one deterministic order, which is what the
    // scheduler plays.
    std::vector<MidiEvent> flatten() const;

    // Every note-on has exactly one note-off with the same pair id, pitch and
    // channel, at or after its note-on; no orphan note-offs. Returns false and
    // fills `error` otherwise.
    bool validate(std::string* error) const;
};

struct CompileOptions {
    int ppq = kDefaultPpq;
    TrackId track = 0;
    std::string name;
    int channel = 0;              // 0 keeps each note's own channel
    bool clip_to_pattern = true;  // clip notes that run past the pattern end
};

// Turns a pattern into a track of paired events. Notes are clipped to the
// pattern length when clip_to_pattern is set (the alternative is to reject the
// pattern, which validate() already does).
MidiTrack compile_pattern(const pattern::Pattern& pattern, const CompileOptions& options);

// Compiles a pattern onto an existing track, preserving its events.
void append_pattern(MidiTrack& track, const pattern::Pattern& pattern, const CompileOptions& options);

}  // namespace genesis::midi

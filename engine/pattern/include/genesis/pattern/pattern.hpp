// The pattern data model: the unit a producer sees and edits.
//
// A pattern is bars of notes at a fixed PPQ, in a fixed meter, belonging to one
// track. Notes carry a stable id so the UI and the evolution engine can lock
// and mutate individual notes without relying on vector positions, which move
// whenever a note is added or the pattern is re-sorted.
#pragma once

#include "genesis/core/types.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace genesis::pattern {

struct Note {
    Tick start = 0;
    Tick duration = 0;
    int pitch = 60;
    int velocity = 96;
    int channel = 1;
    bool locked = false;      // motif lock: regeneration must preserve it
    std::int32_t id = 0;      // stable, unique inside its pattern

    Tick end() const noexcept { return start + duration; }
};

struct Pattern {
    std::string name = "Pattern";
    int ppq = kDefaultPpq;
    int bars = 4;
    int beats_per_bar = 4;
    int beat_unit = 4;
    TrackId track = 0;
    std::vector<Note> notes;

    Tick ticks_per_beat() const noexcept { return genesis::ticks_per_beat(ppq, beat_unit); }
    Tick ticks_per_bar() const noexcept {
        return genesis::ticks_per_bar(ppq, beats_per_bar, beat_unit);
    }
    Tick length_ticks() const noexcept { return ticks_per_bar() * static_cast<Tick>(bars); }

    // Adds a note, assigning the next free id when note.id == 0. Returns the id.
    std::int32_t add(Note note);
    void sort_notes();

    std::size_t note_count() const noexcept { return notes.size(); }
    bool empty() const noexcept { return notes.empty(); }

    // Notes that sound at any point in [from, to).
    std::vector<Note> notes_in_range(Tick from, Tick to) const;

    const Note* find(std::int32_t id) const;
    Note* find(std::int32_t id);
    bool remove(std::int32_t id);
    bool set_locked(std::int32_t id, bool locked);
    std::size_t locked_count() const;

    // Highest and lowest pitch, or 0/-1 for an empty pattern.
    int lowest_pitch() const;
    int highest_pitch() const;

    // Structural validation used before export and after generation.
    // Returns false and fills `error` on the first problem found.
    bool validate(std::string* error) const;

    // True when no two notes in the same channel overlap in time.
    bool is_monophonic(int channel = 0) const;

    std::int32_t next_id() const;
};

}  // namespace genesis::pattern

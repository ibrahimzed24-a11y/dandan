// Song arrangement: patterns placed one after another into a song.
//
// Every engine here produces one pattern, and a pattern is one loop. A song is
// the next thing up: a list of sections, each naming a pattern and how many times
// it plays, which is what turns a loop into something with a beginning, a middle
// and an end. The arrangement owns no notes of its own - it places the patterns it
// was given, and the patterns keep their notes, locks and channels untouched.
#pragma once

#include "genesis/core/types.hpp"
#include "genesis/midi/sequence.hpp"
#include "genesis/pattern/pattern.hpp"

#include <string>
#include <vector>

namespace genesis::arrangement {

// One section: a pattern, played `repeats` times.
struct Section {
    std::string name;
    int pattern = 0;    // index into Song::patterns
    int repeats = 1;    // 1..64
    bool validate(std::string* error) const;
};

struct Song {
    std::string name = "Song";
    int ppq = kDefaultPpq;
    double bpm = 120.0;
    int beats_per_bar = 4;
    int beat_unit = 4;
    std::vector<pattern::Pattern> patterns;
    std::vector<Section> sections;

    // The whole song in bars, which is the sum of each section's pattern length
    // times its repeat count.
    int bars() const noexcept;
    Tick length_ticks() const noexcept;

    bool validate(std::string* error) const;

    // The song as one pattern: every section placed at its own start tick, in
    // order, with repeats. Note ids are reassigned so the result is a normal
    // pattern a piano roll or the evolution engine can edit.
    pattern::Pattern flatten() const;

    // The song as one MIDI track. Each note keeps its own channel, so a drum
    // pattern stays on channel 10 and a bass on its own.
    midi::MidiSequence to_sequence() const;
};

}  // namespace genesis::arrangement

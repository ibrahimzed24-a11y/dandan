// A fixed sequence used by the golden-file MIDI test and by the
// genesis_make_golden helper that regenerates tests/golden/*.mid.
#pragma once

#include "genesis/midi/sequence.hpp"
#include "genesis/pattern/pattern.hpp"

namespace genesis_test {

inline genesis::midi::MidiSequence golden_sequence() {
    using namespace genesis;
    pattern::Pattern pattern;
    pattern.name = "Golden";
    pattern.ppq = 960;
    pattern.bars = 2;
    pattern.beats_per_bar = 4;
    pattern.beat_unit = 4;
    pattern.track = 7;

    auto add = [&pattern](Tick start, Tick duration, int pitch, int velocity, int channel) {
        pattern::Note note;
        note.start = start;
        note.duration = duration;
        note.pitch = pitch;
        note.velocity = velocity;
        note.channel = channel;
        pattern.add(note);
    };
    add(0, 480, 60, 100, 1);
    add(480, 240, 64, 90, 1);
    add(720, 240, 67, 90, 1);
    add(960, 960, 72, 110, 1);
    add(1920, 480, 60, 80, 1);
    add(1920, 480, 64, 80, 1);
    add(1920, 480, 67, 80, 1);
    add(2400, 1440, 59, 70, 2);

    midi::MidiSequence sequence;
    sequence.ppq = 960;
    sequence.bpm = 124.0;
    sequence.beats_per_bar = 4;
    sequence.beat_unit = 4;
    midi::CompileOptions options;
    options.ppq = 960;
    options.track = 7;
    options.name = "Golden";
    sequence.tracks.push_back(midi::compile_pattern(pattern, options));
    return sequence;
}

}  // namespace genesis_test

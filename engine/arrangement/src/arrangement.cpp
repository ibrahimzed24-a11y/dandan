#include "genesis/arrangement/arrangement.hpp"

#include <algorithm>
#include <limits>

namespace genesis::arrangement {
namespace {

bool fail(std::string* error, const std::string& message) {
    if (error != nullptr) {
        *error = message;
    }
    return false;
}

}  // namespace

bool Section::validate(std::string* error) const {
    if (repeats < 1 || repeats > 64) {
        return fail(error, "section repeats must be 1..64");
    }
    if (pattern < 0) {
        return fail(error, "section has no pattern");
    }
    return true;
}

int Song::bars() const noexcept {
    int total = 0;
    for (const Section& section : sections) {
        if (section.pattern < 0 || section.pattern >= static_cast<int>(patterns.size())) {
            continue;
        }
        total += patterns[static_cast<std::size_t>(section.pattern)].bars * section.repeats;
    }
    return total;
}

Tick Song::length_ticks() const noexcept {
    Tick total = 0;
    for (const Section& section : sections) {
        if (section.pattern < 0 || section.pattern >= static_cast<int>(patterns.size())) {
            continue;
        }
        total += patterns[static_cast<std::size_t>(section.pattern)].length_ticks() *
                 static_cast<Tick>(section.repeats);
    }
    return total;
}

bool Song::validate(std::string* error) const {
    if (ppq <= 0) {
        return fail(error, "song ppq must be positive");
    }
    if (bpm <= 0.0) {
        return fail(error, "song tempo must be positive");
    }
    if (beats_per_bar < 1 || beats_per_bar > 32) {
        return fail(error, "song beats per bar must be 1..32");
    }
    if (beat_unit < 1 || beat_unit > 32) {
        return fail(error, "song beat unit must be 1..32");
    }
    if (sections.empty()) {
        return fail(error, "a song needs at least one section");
    }
    if (patterns.empty()) {
        return fail(error, "a song needs at least one pattern");
    }
    for (const pattern::Pattern& entry : patterns) {
        if (entry.ppq != ppq) {
            return fail(error, "every pattern must be at the song's ppq");
        }
        if (entry.bars < 1 || entry.bars > 64) {
            return fail(error, "a pattern must be 1..64 bars");
        }
        if (entry.beats_per_bar != beats_per_bar || entry.beat_unit != beat_unit) {
            return fail(error, "every pattern must be in the song's meter");
        }
    }
    for (const Section& section : sections) {
        std::string reason;
        if (!section.validate(&reason)) {
            return fail(error, reason);
        }
        if (section.pattern >= static_cast<int>(patterns.size())) {
            return fail(error, "a section names a pattern the song does not have");
        }
    }
    if (bars() > 1024) {
        return fail(error, "a song may not be longer than 1024 bars");
    }
    return true;
}

pattern::Pattern Song::flatten() const {
    pattern::Pattern out;
    out.name = name;
    out.ppq = ppq;
    out.bars = std::max(1, bars());
    out.beats_per_bar = beats_per_bar;
    out.beat_unit = beat_unit;
    out.track = patterns.empty() ? 0 : patterns.front().track;
    Tick cursor = 0;
    for (const Section& section : sections) {
        if (section.pattern < 0 || section.pattern >= static_cast<int>(patterns.size())) {
            continue;
        }
        const pattern::Pattern& source = patterns[static_cast<std::size_t>(section.pattern)];
        const Tick span = source.length_ticks();
        for (int repeat = 0; repeat < section.repeats; ++repeat) {
            for (const pattern::Note& note : source.notes) {
                pattern::Note placed = note;
                placed.start = note.start + cursor;
                placed.id = 0;          // the flattened pattern assigns its own ids
                out.add(placed);
            }
            cursor += span;
        }
    }
    out.sort_notes();
    return out;
}

midi::MidiSequence Song::to_sequence() const {
    midi::MidiSequence sequence;
    sequence.ppq = ppq;
    sequence.bpm = bpm;
    sequence.beats_per_bar = beats_per_bar;
    sequence.beat_unit = beat_unit;
    midi::CompileOptions options;
    options.ppq = ppq;
    options.track = 0;
    options.name = name;
    options.channel = 0;   // 0 keeps each note's own channel
    const pattern::Pattern whole = flatten();
    midi::MidiTrack track = midi::compile_pattern(whole, options);
    track.name = name;
    sequence.tracks.push_back(std::move(track));
    return sequence;
}

}  // namespace genesis::arrangement

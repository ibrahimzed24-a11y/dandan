#include "genesis/midi/sequence.hpp"
#include "harness.hpp"

#include <string>

using namespace genesis;
using namespace genesis::midi;

namespace {

pattern::Pattern two_note_pattern() {
    pattern::Pattern pattern;
    pattern.name = "Two";
    pattern.bars = 1;
    pattern.track = 3;

    pattern::Note first;
    first.start = 0;
    first.duration = 480;
    first.pitch = 60;
    first.velocity = 100;
    first.channel = 1;
    pattern.add(first);

    pattern::Note second;
    second.start = 480;
    second.duration = 480;
    second.pitch = 64;
    second.velocity = 90;
    second.channel = 1;
    pattern.add(second);
    return pattern;
}

CompileOptions options() {
    CompileOptions options;
    options.ppq = 960;
    options.track = 3;
    options.name = "Two";
    return options;
}

}  // namespace

TEST(sequence, compile_pairs_every_note) {
    const pattern::Pattern pattern = two_note_pattern();
    const MidiTrack track = compile_pattern(pattern, options());
    CHECK_EQ(track.events.size(), static_cast<std::size_t>(4));
    CHECK_EQ(track.id, 3);
    CHECK_EQ(track.name, std::string("Two"));

    int ons = 0;
    int offs = 0;
    for (const auto& event : track.events) {
        if (is_note_on(event)) {
            ++ons;
        } else if (is_note_off(event)) {
            ++offs;
        }
    }
    CHECK_EQ(ons, 2);
    CHECK_EQ(offs, 2);

    MidiSequence sequence;
    sequence.ppq = 960;
    sequence.tracks.push_back(track);
    std::string error;
    CHECK(sequence.validate(&error));
    CHECK(error.empty());
    CHECK_EQ(sequence.note_count(), static_cast<std::size_t>(2));
    CHECK_EQ(sequence.length_ticks(), 960);
}

TEST(sequence, events_are_sorted_with_note_offs_first) {
    pattern::Pattern pattern;
    pattern.bars = 1;
    // A note that ends exactly where the next one starts.
    pattern::Note first;
    first.start = 0;
    first.duration = 480;
    first.pitch = 60;
    pattern.add(first);
    pattern::Note second;
    second.start = 480;
    second.duration = 480;
    second.pitch = 60;
    pattern.add(second);

    const MidiTrack track = compile_pattern(pattern, options());
    CHECK_EQ(track.events.size(), static_cast<std::size_t>(4));
    for (std::size_t i = 1; i < track.events.size(); ++i) {
        CHECK(event_less(track.events[i - 1], track.events[i]));
    }
    // At tick 480 the note-off must come first, or the retrigger is lost.
    CHECK_EQ(track.events[1].tick, 480);
    CHECK(is_note_off(track.events[1]));
    CHECK_EQ(track.events[2].tick, 480);
    CHECK(is_note_on(track.events[2]));
}

TEST(sequence, durations_match_note_off_positions) {
    const MidiTrack track = compile_pattern(two_note_pattern(), options());
    for (const auto& on : track.events) {
        if (!is_note_on(on)) {
            continue;
        }
        bool found = false;
        for (const auto& off : track.events) {
            if (is_note_off(off) && off.pair_id == on.pair_id) {
                CHECK_EQ(off.note, on.note);
                CHECK_EQ(off.channel, on.channel);
                CHECK_EQ(off.tick - on.tick, on.duration);
                found = true;
            }
        }
        CHECK(found);
    }
}

TEST(sequence, notes_past_the_end_are_clipped) {
    pattern::Pattern pattern;
    pattern.bars = 1;  // 3840 ticks
    pattern::Note note;
    note.start = 3600;
    note.duration = 960;  // would end at 4560
    note.pitch = 60;
    pattern.add(note);

    const MidiTrack track = compile_pattern(pattern, options());
    CHECK_EQ(track.events.size(), static_cast<std::size_t>(2));
    const MidiEvent& on = track.events[0];
    const MidiEvent& off = track.events[1];
    CHECK_EQ(on.tick, 3600);
    CHECK_EQ(off.tick, 3840);
    CHECK_EQ(on.duration, 240);
}

TEST(sequence, clipping_can_remove_a_note_entirely) {
    pattern::Pattern pattern;
    pattern.bars = 1;
    pattern::Note note;
    note.start = 3840;  // exactly at the end
    note.duration = 240;
    note.pitch = 60;
    pattern.add(note);
    const MidiTrack track = compile_pattern(pattern, options());
    CHECK(track.events.empty());
}

TEST(sequence, validate_catches_broken_pairing) {
    MidiSequence sequence;
    sequence.ppq = 960;
    MidiTrack track = compile_pattern(two_note_pattern(), options());
    track.events.pop_back();  // remove one note-off
    sequence.tracks.push_back(track);

    std::string error;
    CHECK(!sequence.validate(&error));
    CHECK(!error.empty());

    MidiSequence orphan;
    orphan.ppq = 960;
    MidiTrack orphan_track = compile_pattern(two_note_pattern(), options());
    MidiEvent stray;
    stray.type = MidiEventType::NoteOff;
    stray.tick = 960;
    stray.pair_id = 999;
    stray.priority = kPriorityNoteOff;
    orphan_track.events.push_back(stray);
    orphan.tracks.push_back(orphan_track);
    error.clear();
    CHECK(!orphan.validate(&error));
    CHECK(error.find("note-o") != std::string::npos);
}

TEST(sequence, append_keeps_pair_ids_unique) {
    MidiTrack track = compile_pattern(two_note_pattern(), options());
    append_pattern(track, two_note_pattern(), options());
    CHECK_EQ(track.events.size(), static_cast<std::size_t>(8));

    MidiSequence sequence;
    sequence.ppq = 960;
    sequence.tracks.push_back(track);
    std::string error;
    CHECK(sequence.validate(&error));
    CHECK(error.empty());
}

TEST(sequence, flatten_merges_tracks_in_order) {
    pattern::Pattern low = two_note_pattern();
    low.track = 0;
    pattern::Pattern high = two_note_pattern();
    high.track = 1;

    MidiSequence sequence;
    sequence.ppq = 960;
    CompileOptions low_options = options();
    low_options.track = 0;
    CompileOptions high_options = options();
    high_options.track = 1;
    sequence.tracks.push_back(compile_pattern(low, low_options));
    sequence.tracks.push_back(compile_pattern(high, high_options));

    const std::vector<MidiEvent> flat = sequence.flatten();
    CHECK_EQ(flat.size(), static_cast<std::size_t>(8));
    for (std::size_t i = 1; i < flat.size(); ++i) {
        CHECK(!event_less(flat[i], flat[i - 1]));
    }
    CHECK_EQ(sequence.note_count(), static_cast<std::size_t>(4));
}

TEST(sequence, channel_override_applies_to_all_notes) {
    CompileOptions override_options = options();
    override_options.channel = 10;
    const MidiTrack track = compile_pattern(two_note_pattern(), override_options);
    for (const auto& event : track.events) {
        CHECK_EQ(event.channel, 10);
    }
}

TEST(sequence, empty_sequence_is_valid) {
    MidiSequence sequence;
    sequence.ppq = 960;
    std::string error;
    CHECK(sequence.validate(&error));
    CHECK_EQ(sequence.note_count(), static_cast<std::size_t>(0));
    CHECK_EQ(sequence.length_ticks(), 0);
    CHECK(sequence.flatten().empty());
}

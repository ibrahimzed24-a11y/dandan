// Song arrangement: patterns placed into a song, and the song played back.
#include "genesis/arrangement/arrangement.hpp"
#include "harness.hpp"

#include <string>

using namespace genesis;
using namespace genesis::arrangement;

namespace {

pattern::Pattern loop(int bars, int pitch, int ppq = kDefaultPpq) {
    pattern::Pattern out;
    out.name = "loop";
    out.ppq = ppq;
    out.bars = bars;
    pattern::Note first;
    first.start = 0;
    first.duration = ppq;
    first.pitch = pitch;
    first.channel = 1;
    out.add(first);
    pattern::Note later;
    later.start = out.ticks_per_bar() * static_cast<Tick>(bars - 1);
    later.duration = ppq;
    later.pitch = pitch + 7;
    later.channel = 1;
    out.add(later);
    return out;
}

Song two_part_song() {
    Song song;
    song.name = "Two part";
    song.ppq = kDefaultPpq;
    song.bpm = 124.0;
    song.patterns.push_back(loop(4, 48));
    song.patterns.push_back(loop(8, 55));
    Section intro;
    intro.name = "intro";
    intro.pattern = 0;
    intro.repeats = 2;
    song.sections.push_back(intro);
    Section main;
    main.name = "main";
    main.pattern = 1;
    main.repeats = 1;
    song.sections.push_back(main);
    return song;
}

}  // namespace

TEST(arrangement, a_song_is_as_long_as_its_sections_add_up_to) {
    const Song song = two_part_song();
    std::string error;
    CHECK(song.validate(&error));
    CHECK_EQ(song.bars(), 16);                          // 4 bars twice, then 8
    CHECK_EQ(song.length_ticks(), song.length_ticks());
    CHECK_EQ(song.length_ticks(), static_cast<Tick>(16) * song.patterns[0].ticks_per_bar());

    // One repeat of a four bar pattern is four bars, not one.
    Song single;
    single.ppq = kDefaultPpq;
    single.patterns.push_back(loop(4, 48));
    Section only;
    only.pattern = 0;
    only.repeats = 3;
    single.sections.push_back(only);
    CHECK(single.validate(&error));
    CHECK_EQ(single.bars(), 12);
}

TEST(arrangement, the_flattened_song_places_every_section_at_its_own_start) {
    const Song song = two_part_song();
    const pattern::Pattern whole = song.flatten();
    const Tick bar = whole.ticks_per_bar();
    CHECK_EQ(whole.bars, 16);
    CHECK_EQ(whole.note_count(), static_cast<std::size_t>(6));   // two notes, three plays

    // First note of the first play at 0, of the second play at bar 4, of the main
    // section at bar 8, and each pattern's last-bar note where it belongs.
    bool at_0 = false;
    bool at_4 = false;
    bool at_8 = false;
    bool at_15 = false;
    bool last_note_of_intro = false;
    for (const auto& note : whole.notes) {
        if (note.pitch == 48 && note.start == 0) at_0 = true;
        if (note.pitch == 48 && note.start == 4 * bar) at_4 = true;
        if (note.pitch == 55 && note.start == 8 * bar) at_8 = true;
        if (note.pitch == 62 && note.start == 15 * bar) at_15 = true;
        if (note.pitch == 55 && note.start == 7 * bar) last_note_of_intro = true;
    }
    CHECK(at_0);
    CHECK(at_4);
    CHECK(at_8);
    CHECK(at_15);
    CHECK(last_note_of_intro);   // the intro's own last-bar note, inside its second play

    // Ids are fresh, so the flattened pattern can be edited like any other.
    CHECK_EQ(whole.notes.front().id > 0, true);
    CHECK_EQ(whole.notes.back().id > 0, true);
    // And the source patterns were not touched.
    CHECK_EQ(song.patterns[0].notes.front().start, static_cast<Tick>(0));
}

TEST(arrangement, the_song_compiles_to_one_track_of_the_right_length) {
    const Song song = two_part_song();
    const midi::MidiSequence sequence = song.to_sequence();
    std::string error;
    CHECK(sequence.validate(&error));
    CHECK_EQ(sequence.tracks.size(), static_cast<std::size_t>(1));
    CHECK_NEAR(sequence.bpm, 124.0, 1e-12);
    // A sequence is as long as its last event, not as long as the arrangement: the
    // song's own length is 16 bars, and the final note ends one beat into bar 15.
    CHECK_EQ(sequence.length_ticks(), static_cast<Tick>(15) * song.patterns[0].ticks_per_bar() + kDefaultPpq);
    CHECK(sequence.length_ticks() <= song.length_ticks());

    int note_ons = 0;
    int note_offs = 0;
    Tick last_tick = 0;
    for (const auto& event : sequence.tracks[0].events) {
        if (event.type == midi::MidiEventType::NoteOn && event.velocity > 0) {
            ++note_ons;
        } else if (event.type == midi::MidiEventType::NoteOff) {
            ++note_offs;
        }
        last_tick = std::max(last_tick, event.tick);
    }
    CHECK_EQ(note_ons, 6);
    CHECK_EQ(note_offs, 6);
    CHECK(last_tick <= sequence.length_ticks());

    // The same song twice is the same sequence: no hidden state, no clock.
    const midi::MidiSequence again = song.to_sequence();
    CHECK_EQ(again.tracks[0].events.size(), sequence.tracks[0].events.size());
    for (std::size_t i = 0; i < sequence.tracks[0].events.size(); ++i) {
        CHECK_EQ(again.tracks[0].events[i].tick, sequence.tracks[0].events[i].tick);
        CHECK_EQ(again.tracks[0].events[i].note, sequence.tracks[0].events[i].note);
    }
}

TEST(arrangement, a_song_that_cannot_play_is_refused_with_a_reason) {
    Song empty;
    std::string error;
    CHECK(!empty.validate(&error));
    CHECK(error.find("section") != std::string::npos);

    Song missing_pattern = two_part_song();
    missing_pattern.sections[0].pattern = 5;
    CHECK(!missing_pattern.validate(&error));
    CHECK(error.find("pattern") != std::string::npos);

    Song no_repeats = two_part_song();
    no_repeats.sections[0].repeats = 0;
    CHECK(!no_repeats.validate(&error));

    Song too_many_repeats = two_part_song();
    too_many_repeats.sections[0].repeats = 65;
    CHECK(!too_many_repeats.validate(&error));

    Song wrong_ppq = two_part_song();
    wrong_ppq.patterns[1].ppq = 480;
    CHECK(!wrong_ppq.validate(&error));
    CHECK(error.find("ppq") != std::string::npos);

    Song wrong_meter = two_part_song();
    wrong_meter.patterns[0].beats_per_bar = 3;
    CHECK(!wrong_meter.validate(&error));

    Song bad_tempo = two_part_song();
    bad_tempo.bpm = 0.0;
    CHECK(!bad_tempo.validate(&error));
}

TEST(arrangement, a_drum_pattern_stays_on_its_own_channel_through_the_arrangement) {
    // The drum machine writes channel 10 and a bass writes channel 4; flattening
    // must not merge them, or the render would send drums to the melodic voice.
    Song song;
    song.ppq = kDefaultPpq;
    pattern::Pattern drums;
    drums.bars = 2;
    pattern::Note hit;
    hit.start = 0;
    hit.duration = 120;
    hit.pitch = 36;
    hit.channel = 10;
    drums.add(hit);
    pattern::Pattern bass;
    bass.bars = 2;
    pattern::Note note;
    note.start = 0;
    note.duration = 480;
    note.pitch = 40;
    note.channel = 4;
    bass.add(note);
    song.patterns = {drums, bass};
    Section drums_section;
    drums_section.pattern = 0;
    drums_section.repeats = 2;
    Section bass_section;
    bass_section.pattern = 1;
    bass_section.repeats = 2;
    song.sections = {drums_section, bass_section};
    std::string error;
    CHECK(song.validate(&error));
    const pattern::Pattern whole = song.flatten();
    int drum_notes = 0;
    int bass_notes = 0;
    for (const auto& entry : whole.notes) {
        if (entry.channel == 10) {
            ++drum_notes;
        } else if (entry.channel == 4) {
            ++bass_notes;
        }
    }
    CHECK_EQ(drum_notes, 2);
    CHECK_EQ(bass_notes, 2);
    CHECK_EQ(whole.bars, 8);

    const midi::MidiSequence sequence = song.to_sequence();
    int drum_events = 0;
    for (const auto& event : sequence.tracks[0].events) {
        if (event.channel == 10) {
            ++drum_events;
        }
    }
    CHECK(drum_events > 0);
}

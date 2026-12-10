// Live MIDI input, tested by feeding event sequences: the shapes a keyboard
// actually sends, and the ways notes get stuck in real life.
#include "genesis/midi_input/normalizer.hpp"
#include "harness.hpp"

#include <vector>

using namespace genesis;
using namespace genesis::midi_input;

namespace {

RawMessage note_on(int note, int velocity, int channel = 1) {
    RawMessage message;
    message.kind = RawMessage::Kind::NoteOn;
    message.channel = channel;
    message.data1 = note;
    message.data2 = velocity;
    return message;
}

RawMessage note_off(int note, int channel = 1) {
    RawMessage message;
    message.kind = RawMessage::Kind::NoteOff;
    message.channel = channel;
    message.data1 = note;
    return message;
}

RawMessage control(int controller, int value, int channel = 1) {
    RawMessage message;
    message.kind = RawMessage::Kind::ControlChange;
    message.channel = channel;
    message.data1 = controller;
    message.data2 = value;
    return message;
}

RawMessage bend(int value, int channel = 1) {
    RawMessage message;
    message.kind = RawMessage::Kind::PitchBend;
    message.channel = channel;
    message.bend = value;
    return message;
}

struct Output {
    midi::MidiEvent events[4];
    int count = 0;
};

Output feed(Normalizer& normalizer, const RawMessage& message, Tick tick) {
    Output output;
    output.count = normalizer.process(message, tick, output.events, 4);
    return output;
}

}  // namespace

TEST(midi_input, a_note_on_and_off_pair_up_and_nothing_is_left_held) {
    Normalizer normalizer;
    normalizer.prepare(Config{});
    auto on = feed(normalizer, note_on(60, 100), 0);
    CHECK_EQ(on.count, 1);
    CHECK(on.events[0].type == midi::MidiEventType::NoteOn);
    CHECK_EQ(on.events[0].note, 60);
    CHECK_EQ(on.events[0].velocity, 100);
    CHECK_EQ(normalizer.held_notes(), 1);
    auto off = feed(normalizer, note_off(60), 480);
    CHECK_EQ(off.count, 1);
    CHECK(off.events[0].type == midi::MidiEventType::NoteOff);
    CHECK_EQ(off.events[0].tick, 480);
    CHECK_EQ(normalizer.held_notes(), 0);
}

TEST(midi_input, a_note_on_with_velocity_zero_is_a_note_off) {
    Normalizer normalizer;
    normalizer.prepare(Config{});
    feed(normalizer, note_on(64, 90), 0);
    auto off = feed(normalizer, note_on(64, 0), 240);
    CHECK_EQ(off.count, 1);
    CHECK(off.events[0].type == midi::MidiEventType::NoteOff);
    CHECK_EQ(normalizer.held_notes(), 0);
}

TEST(midi_input, retriggering_a_held_note_releases_the_old_one_first) {
    Normalizer normalizer;
    normalizer.prepare(Config{});
    feed(normalizer, note_on(60, 80), 0);
    auto again = feed(normalizer, note_on(60, 110), 120);
    CHECK_EQ(again.count, 2);
    CHECK(again.events[0].type == midi::MidiEventType::NoteOff);
    CHECK(again.events[1].type == midi::MidiEventType::NoteOn);
    CHECK_EQ(again.events[1].velocity, 110);
    CHECK_EQ(normalizer.held_notes(), 1);
}

TEST(midi_input, the_sustain_pedal_holds_notes_and_lifting_it_releases_them) {
    Normalizer normalizer;
    normalizer.prepare(Config{});
    feed(normalizer, control(64, 127), 0);
    CHECK(normalizer.sustain_down());
    feed(normalizer, note_on(60, 100), 10);
    auto key_up = feed(normalizer, note_off(60), 100);
    CHECK_EQ(key_up.count, 0);          // the pedal is still down
    CHECK_EQ(normalizer.held_notes(), 1);
    CHECK(normalizer.is_held(60, 1));
    auto pedal_up = feed(normalizer, control(64, 0), 240);
    CHECK_EQ(pedal_up.count, 2);        // the release, then the pedal message
    CHECK(pedal_up.events[0].type == midi::MidiEventType::NoteOff);
    CHECK_EQ(pedal_up.events[0].note, 60);
    CHECK(pedal_up.events[1].type == midi::MidiEventType::ControlChange);
    CHECK_EQ(normalizer.held_notes(), 0);
    CHECK(!normalizer.sustain_down());
}

TEST(midi_input, a_device_that_disappears_leaves_no_note_behind) {
    Normalizer normalizer;
    normalizer.prepare(Config{});
    for (int i = 0; i < 8; ++i) {
        feed(normalizer, note_on(60 + i, 100), static_cast<Tick>(i));
    }
    CHECK_EQ(normalizer.held_notes(), 8);
    midi::MidiEvent flush[16];
    const int written = normalizer.flush(999, flush, 16);
    CHECK_EQ(written, 8);
    for (int i = 0; i < written; ++i) {
        CHECK(flush[i].type == midi::MidiEventType::NoteOff);
        CHECK_EQ(flush[i].tick, 999);
    }
    CHECK_EQ(normalizer.held_notes(), 0);
    CHECK_EQ(normalizer.flush(1000, flush, 16), 0);   // idempotent
}

TEST(midi_input, a_channel_filter_ignores_the_other_channels) {
    Normalizer normalizer;
    Config config;
    config.channel_filter = 3;
    normalizer.prepare(config);
    CHECK_EQ(feed(normalizer, note_on(60, 100, 1), 0).count, 0);
    CHECK_EQ(feed(normalizer, note_on(60, 100, 3), 0).count, 1);
    CHECK_EQ(normalizer.held_notes(), 1);
    CHECK_EQ(feed(normalizer, note_off(60, 1), 10).count, 0);
    CHECK_EQ(normalizer.held_notes(), 1);
    CHECK_EQ(feed(normalizer, note_off(60, 3), 20).count, 1);
    CHECK_EQ(normalizer.held_notes(), 0);
}

TEST(midi_input, bend_mod_wheel_and_aftertouch_are_kept_as_values) {
    Normalizer normalizer;
    normalizer.prepare(Config{});
    auto centre = feed(normalizer, bend(8192), 0);
    CHECK_EQ(centre.count, 1);
    CHECK(centre.events[0].type == midi::MidiEventType::PitchBend);
    CHECK_NEAR(normalizer.bend_semitones(2.0), 0.0, 1e-9);
    feed(normalizer, bend(16383), 10);
    CHECK_NEAR(normalizer.bend_semitones(2.0), 2.0 * 8191.0 / 8192.0, 1e-6);
    feed(normalizer, bend(0), 20);
    CHECK_NEAR(normalizer.bend_semitones(2.0), -2.0, 1e-9);
    feed(normalizer, control(1, 64), 30);
    CHECK_EQ(normalizer.mod_wheel(), 64);
    RawMessage pressure;
    pressure.kind = RawMessage::Kind::ChannelAftertouch;
    pressure.data1 = 90;
    feed(normalizer, pressure, 40);
    CHECK_EQ(normalizer.channel_aftertouch(), 90);
}

TEST(midi_input, a_full_held_table_drops_the_new_note_instead_of_forgetting_one) {
    Config config;
    config.max_held_notes = 4;
    Normalizer normalizer;
    normalizer.prepare(config);
    for (int i = 0; i < 6; ++i) {
        feed(normalizer, note_on(60 + i, 100), static_cast<Tick>(i));
    }
    CHECK_EQ(normalizer.held_notes(), 4);
    CHECK(normalizer.is_held(60, 1));
    CHECK(!normalizer.is_held(64, 1));
    midi::MidiEvent flush[8];
    CHECK_EQ(normalizer.flush(100, flush, 8), 4);
}

TEST(midi_input, a_short_output_buffer_never_overruns) {
    Normalizer normalizer;
    normalizer.prepare(Config{});
    feed(normalizer, note_on(60, 100), 0);
    midi::MidiEvent one[1];
    // A retrigger wants two events; with room for one it must write one and stop.
    const int written = normalizer.process(note_on(60, 90), 10, one, 1);
    CHECK_EQ(written, 1);
    CHECK(one[0].type == midi::MidiEventType::NoteOff);
    CHECK_EQ(normalizer.process(note_on(61, 90), 20, nullptr, 4), 0);
    CHECK_EQ(normalizer.process(note_on(61, 90), 20, one, 0), 0);
}

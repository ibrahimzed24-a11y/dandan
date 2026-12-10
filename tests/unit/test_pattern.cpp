#include "genesis/pattern/pattern.hpp"
#include "harness.hpp"

#include <string>

using namespace genesis;

namespace {

pattern::Note make_note(Tick start, Tick duration, int pitch) {
    pattern::Note note;
    note.start = start;
    note.duration = duration;
    note.pitch = pitch;
    note.velocity = 96;
    note.channel = 1;
    return note;
}

}  // namespace

TEST(pattern, meter_maths) {
    pattern::Pattern four_four;
    four_four.bars = 1;
    CHECK_EQ(four_four.ticks_per_beat(), 960);
    CHECK_EQ(four_four.ticks_per_bar(), 3840);
    CHECK_EQ(four_four.length_ticks(), 3840);

    pattern::Pattern seven_eight;
    seven_eight.bars = 2;
    seven_eight.beats_per_bar = 7;
    seven_eight.beat_unit = 8;
    CHECK_EQ(seven_eight.ticks_per_beat(), 480);
    CHECK_EQ(seven_eight.ticks_per_bar(), 3360);
    CHECK_EQ(seven_eight.length_ticks(), 6720);

    pattern::Pattern three_four;
    three_four.beats_per_bar = 3;
    CHECK_EQ(three_four.length_ticks(), 11520);
}

TEST(pattern, add_assigns_unique_ids) {
    pattern::Pattern pattern;
    CHECK_EQ(pattern.add(make_note(0, 240, 60)), 1);
    CHECK_EQ(pattern.add(make_note(240, 240, 62)), 2);
    CHECK_EQ(pattern.note_count(), static_cast<std::size_t>(2));
    CHECK_EQ(pattern.next_id(), 3);
    CHECK(pattern.find(1) != nullptr);
    CHECK(pattern.find(99) == nullptr);
}

TEST(pattern, add_keeps_explicit_id) {
    pattern::Pattern pattern;
    pattern::Note note = make_note(0, 100, 60);
    note.id = 42;
    CHECK_EQ(pattern.add(note), 42);
    CHECK_EQ(pattern.next_id(), 43);
}

TEST(pattern, sort_orders_by_start_then_pitch) {
    pattern::Pattern pattern;
    pattern.add(make_note(960, 100, 67));
    pattern.add(make_note(0, 100, 72));
    pattern.add(make_note(0, 100, 60));
    pattern.sort_notes();
    CHECK_EQ(pattern.notes[0].pitch, 60);
    CHECK_EQ(pattern.notes[1].pitch, 72);
    CHECK_EQ(pattern.notes[2].start, 960);
}

TEST(pattern, notes_in_range_uses_overlap) {
    pattern::Pattern pattern;
    pattern.add(make_note(0, 960, 60));
    pattern.add(make_note(960, 480, 62));
    pattern.add(make_note(1920, 480, 64));
    CHECK_EQ(pattern.notes_in_range(0, 960).size(), static_cast<std::size_t>(1));
    CHECK_EQ(pattern.notes_in_range(960, 1440).size(), static_cast<std::size_t>(1));
    CHECK_EQ(pattern.notes_in_range(500, 1000).size(), static_cast<std::size_t>(2));
    CHECK_EQ(pattern.notes_in_range(5000, 6000).size(), static_cast<std::size_t>(0));
}

TEST(pattern, remove_and_lock) {
    pattern::Pattern pattern;
    const std::int32_t id = pattern.add(make_note(0, 240, 60));
    CHECK(pattern.set_locked(id, true));
    CHECK_EQ(pattern.locked_count(), static_cast<std::size_t>(1));
    CHECK(pattern.find(id)->locked);
    CHECK(pattern.remove(id));
    CHECK(!pattern.remove(id));
    CHECK_EQ(pattern.note_count(), static_cast<std::size_t>(0));
}

TEST(pattern, pitch_extremes) {
    pattern::Pattern pattern;
    CHECK_EQ(pattern.highest_pitch(), -1);
    CHECK_EQ(pattern.lowest_pitch(), 0);
    pattern.add(make_note(0, 100, 72));
    pattern.add(make_note(0, 100, 48));
    CHECK_EQ(pattern.highest_pitch(), 72);
    CHECK_EQ(pattern.lowest_pitch(), 48);
}

TEST(pattern, validate_accepts_a_sane_pattern) {
    pattern::Pattern pattern;
    pattern.add(make_note(0, 240, 60));
    pattern.add(make_note(240, 240, 64));
    std::string error;
    CHECK(pattern.validate(&error));
    CHECK(error.empty());
}

TEST(pattern, validate_rejects_bad_notes) {
    auto expect_invalid = [](pattern::Pattern pattern) {
        std::string error;
        const bool ok = pattern.validate(&error);
        CHECK(!ok);
        CHECK(!error.empty());
    };

    pattern::Pattern zero_duration;
    zero_duration.add(make_note(0, 0, 60));
    expect_invalid(zero_duration);

    pattern::Pattern bad_pitch;
    bad_pitch.add(make_note(0, 240, 200));
    expect_invalid(bad_pitch);

    pattern::Pattern silent;
    pattern::Note quiet = make_note(0, 240, 60);
    quiet.velocity = 0;
    silent.add(quiet);
    expect_invalid(silent);

    pattern::Pattern bad_channel;
    pattern::Note channel = make_note(0, 240, 60);
    channel.channel = 17;
    bad_channel.add(channel);
    expect_invalid(bad_channel);

    pattern::Pattern past_end;
    past_end.bars = 1;  // 3840 ticks
    past_end.add(make_note(3800, 240, 60));
    expect_invalid(past_end);

    pattern::Pattern negative;
    negative.add(make_note(-10, 240, 60));
    expect_invalid(negative);

    pattern::Pattern duplicate;
    pattern::Note first = make_note(0, 240, 60);
    first.id = 5;
    pattern::Note second = make_note(480, 240, 62);
    second.id = 5;
    duplicate.add(first);
    duplicate.add(second);
    expect_invalid(duplicate);
}

TEST(pattern, monophony_detection) {
    pattern::Pattern melody;
    melody.add(make_note(0, 240, 60));
    melody.add(make_note(240, 240, 62));
    CHECK(melody.is_monophonic());

    pattern::Pattern chord;
    chord.add(make_note(0, 480, 60));
    chord.add(make_note(0, 480, 64));
    CHECK(!chord.is_monophonic());

    pattern::Pattern other_channel;
    pattern::Note second = make_note(0, 480, 64);
    second.channel = 2;
    other_channel.add(make_note(0, 480, 60));
    other_channel.add(second);
    CHECK(other_channel.is_monophonic(1));
    CHECK(!other_channel.is_monophonic(0));
}

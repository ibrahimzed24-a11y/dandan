#include "genesis/midi/scheduler.hpp"
#include "harness.hpp"

#include <cmath>

#include <vector>

using namespace genesis;
using namespace genesis::midi;

namespace {

struct Recorded {
    MidiEvent event;
    int block = 0;
    int frame_offset = 0;
};

struct Collector {
    std::vector<Recorded> events;
    int blocks = 0;

    void run(MidiScheduler& scheduler, int frames, int block_count, int capacity = 512) {
        std::vector<ScheduledEvent> buffer(static_cast<std::size_t>(capacity));
        for (int i = 0; i < block_count; ++i) {
            const int written = scheduler.process(frames, buffer.data(), capacity);
            for (int j = 0; j < written; ++j) {
                const ScheduledEvent& scheduled = buffer[static_cast<std::size_t>(j)];
                events.push_back(Recorded{scheduled.event, blocks, scheduled.frame_offset});
            }
            ++blocks;
        }
    }

    std::size_t count_note_ons() const {
        std::size_t count = 0;
        for (const auto& recorded : events) {
            if (is_note_on(recorded.event)) {
                ++count;
            }
        }
        return count;
    }

    std::size_t count_note_offs() const {
        std::size_t count = 0;
        for (const auto& recorded : events) {
            if (is_note_off(recorded.event)) {
                ++count;
            }
        }
        return count;
    }

    bool has_pitch(int pitch) const {
        for (const auto& recorded : events) {
            if (is_note_on(recorded.event) && recorded.event.note == pitch) {
                return true;
            }
        }
        return false;
    }
};

pattern::Pattern single_note(Tick start, Tick duration, int pitch) {
    pattern::Pattern pattern;
    pattern.bars = 4;
    pattern::Note note;
    note.start = start;
    note.duration = duration;
    note.pitch = pitch;
    note.velocity = 100;
    note.channel = 1;
    pattern.add(note);
    return pattern;
}

MidiSequence sequence_of(const pattern::Pattern& pattern, double bpm = 120.0) {
    MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = bpm;
    sequence.beats_per_bar = pattern.beats_per_bar;
    sequence.beat_unit = pattern.beat_unit;
    CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = pattern.track;
    options.name = pattern.name;
    sequence.tracks.push_back(compile_pattern(pattern, options));
    return sequence;
}

}  // namespace

TEST(scheduler, sample_accurate_offsets) {
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(single_note(960, 480, 60)));
    CHECK_EQ(scheduler.ppq(), 960);
    CHECK_NEAR(scheduler.tempo(), 120.0, 1e-9);
    scheduler.play(0);

    Collector collector;
    collector.run(scheduler, 512, 200);

    const std::size_t on_index = [&]() {
        for (std::size_t i = 0; i < collector.events.size(); ++i) {
            if (is_note_on(collector.events[i].event)) return i;
        }
        return collector.events.size();
    }();
    CHECK(on_index < collector.events.size());

    // Tick 960 at 120 bpm and 960 PPQ is 0.5 s = 22050 samples.
    const MidiEvent& on = collector.events[on_index].event;
    CHECK_NEAR(on.sample, 22050, 1);
    const Recorded& recorded = collector.events[on_index];
    CHECK_EQ(on.sample, static_cast<SampleTime>(recorded.block) * 512 + recorded.frame_offset);
    CHECK(recorded.frame_offset >= 0);
    CHECK(recorded.frame_offset < 512);
}

TEST(scheduler, emits_every_event_exactly_once) {
    pattern::Pattern pattern;
    pattern.bars = 2;
    for (int i = 0; i < 8; ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i) * 480;
        note.duration = 240;
        note.pitch = 60 + i;
        note.velocity = 100;
        note.channel = 1;
        pattern.add(note);
    }
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 256);
    scheduler.set_sequence(sequence_of(pattern));
    scheduler.play(0);

    Collector collector;
    collector.run(scheduler, 256, 1500);

    CHECK_EQ(collector.count_note_ons(), static_cast<std::size_t>(8));
    CHECK_EQ(collector.count_note_offs(), static_cast<std::size_t>(8));
    CHECK_EQ(scheduler.stats().events_dropped, 0ULL);
    CHECK_EQ(scheduler.active_note_count(), 0);
    CHECK_EQ(scheduler.stats().note_offs_skipped, 0ULL);

    // Ordering: strictly non-decreasing sample positions.
    for (std::size_t i = 1; i < collector.events.size(); ++i) {
        CHECK(collector.events[i].event.sample >= collector.events[i - 1].event.sample);
    }
}

TEST(scheduler, every_note_on_is_closed) {
    pattern::Pattern pattern;
    pattern.bars = 2;
    for (int i = 0; i < 6; ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i) * 480;
        note.duration = 300 + i * 60;
        note.pitch = 60 + i * 2;
        note.velocity = 90;
        note.channel = 1;
        pattern.add(note);
    }
    MidiScheduler scheduler;
    scheduler.prepare(48000.0, 512);
    scheduler.set_sequence(sequence_of(pattern));
    scheduler.play(0);
    Collector collector;
    collector.run(scheduler, 512, 1200);

    for (const auto& recorded : collector.events) {
        if (!is_note_on(recorded.event)) {
            continue;
        }
        bool closed = false;
        for (const auto& other : collector.events) {
            if (is_note_off(other.event) && other.event.pair_id == recorded.event.pair_id) {
                CHECK(other.event.note == recorded.event.note);
                CHECK(other.event.sample >= recorded.event.sample);
                closed = true;
            }
        }
        CHECK(closed);
    }
    CHECK_EQ(scheduler.active_note_count(), 0);
}

TEST(scheduler, stop_closes_sounding_notes) {
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(single_note(0, 3840, 60)));
    scheduler.play(0);
    Collector collector;
    collector.run(scheduler, 512, 4);
    CHECK_EQ(scheduler.active_note_count(), 1);
    CHECK(scheduler.playing());

    scheduler.stop();
    CHECK(!scheduler.playing());
    const std::size_t before = collector.events.size();
    collector.run(scheduler, 512, 1);
    CHECK_EQ(scheduler.active_note_count(), 0);
    CHECK(collector.events.size() > before);
    CHECK(is_note_off(collector.events.back().event));
    CHECK_EQ(collector.events.back().frame_offset, 0);
}

TEST(scheduler, seek_closes_notes_and_continues) {
    pattern::Pattern pattern;
    pattern.bars = 2;
    pattern::Note first;
    first.start = 0;
    first.duration = 1920;
    first.pitch = 60;
    pattern.add(first);
    pattern::Note second;
    second.start = 3840;
    second.duration = 480;
    second.pitch = 72;
    pattern.add(second);

    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(pattern));
    scheduler.play(0);

    Collector collector;
    collector.run(scheduler, 512, 4);
    CHECK_EQ(scheduler.active_note_count(), 1);

    // Seek to a point inside the first note but past its start, so the note is
    // closed and not restarted.
    scheduler.seek(480);
    const std::size_t before = collector.events.size();
    collector.run(scheduler, 512, 1);
    CHECK(collector.events.size() > before);
    CHECK(is_note_off(collector.events[before].event));
    CHECK_EQ(collector.events[before].frame_offset, 0);
    CHECK_EQ(scheduler.active_note_count(), 0);

    // Jump straight to the second note.
    scheduler.seek(3840);
    collector.run(scheduler, 512, 40);
    CHECK(collector.has_pitch(72));
}

TEST(scheduler, loop_wrap_closes_notes_and_restarts) {
    pattern::Pattern pattern;
    pattern.bars = 2;  // the last note runs past the one-bar loop end
    for (int i = 0; i < 4; ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i) * 960;
        note.duration = (i == 3) ? 1920 : 960;
        note.pitch = 60 + i;
        pattern.add(note);
    }
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(pattern));
    scheduler.set_loop(true, 0, 3840);
    CHECK(scheduler.loop_enabled());
    scheduler.play(0);

    Collector collector;
    // 3 bars at 120 bpm = 6 s = 264600 samples, about 517 blocks of 512.
    collector.run(scheduler, 512, 600);

    CHECK(scheduler.stats().loop_wraps >= 2ULL);
    CHECK(collector.count_note_ons() > 4);
    CHECK(scheduler.stats().flushes > 0ULL);  // notes crossing the boundary closed

    scheduler.stop();
    collector.run(scheduler, 512, 1);
    CHECK_EQ(scheduler.active_note_count(), 0);
    CHECK_EQ(collector.count_note_ons(), collector.count_note_offs());
}

TEST(scheduler, tempo_change_keeps_position) {
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(single_note(0, 480, 60), 120.0));
    scheduler.play(0);
    Collector collector;
    collector.run(scheduler, 512, 50);
    const Tick before = scheduler.position_ticks();
    CHECK(before > 1000);

    scheduler.set_tempo(60.0);
    CHECK_NEAR(scheduler.tempo(), 60.0, 1e-9);
    CHECK_EQ(scheduler.position_ticks(), before);

    collector.run(scheduler, 512, 50);
    const Tick after = scheduler.position_ticks();
    const Tick advanced = after - before;
    // At half the tempo the same number of blocks advances half as many ticks.
    CHECK_NEAR(advanced, before / 2.0, 30);
}

TEST(scheduler, position_does_not_drift) {
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(single_note(0, 480, 60), 120.0));
    scheduler.play(0);
    Collector collector;
    collector.run(scheduler, 512, 2000);

    // 2000 blocks of 512 frames at 120 bpm / 960 ppq.
    const double expected = 2000.0 * 512.0 * (120.0 / 60.0) * 960.0 / 44100.0;
    CHECK_NEAR(scheduler.position_ticks(), expected, 1.0);
    CHECK_EQ(scheduler.sample_position(), static_cast<SampleTime>(2000) * 512);
}

TEST(scheduler, active_table_overflow_never_leaves_stuck_notes) {
    pattern::Pattern pattern;
    pattern.bars = 1;
    for (int i = 0; i < 600; ++i) {
        pattern::Note note;
        note.start = 0;
        note.duration = 240;
        note.pitch = i % 128;
        note.velocity = 80;
        note.channel = 1 + (i % 16);
        pattern.add(note);
    }
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(pattern));
    scheduler.play(0);

    Collector collector;
    collector.run(scheduler, 512, 100);

    CHECK(scheduler.stats().note_ons_dropped > 0ULL);
    CHECK_EQ(scheduler.active_note_count(), 0);
    CHECK_EQ(collector.count_note_ons(), static_cast<std::size_t>(MidiScheduler::kMaxActiveNotes));
}

TEST(scheduler, small_output_buffer_drops_and_counts) {
    pattern::Pattern pattern;
    pattern.bars = 1;
    for (int i = 0; i < 32; ++i) {
        pattern::Note note;
        note.start = 0;
        note.duration = 240;
        note.pitch = 40 + i;
        pattern.add(note);
    }
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(pattern));
    scheduler.play(0);

    Collector collector;
    collector.run(scheduler, 512, 10, 4);
    CHECK(scheduler.stats().events_dropped > 0ULL);
    CHECK(collector.events.size() <= 4 * 10);
    scheduler.stop();
    collector.run(scheduler, 512, 1, 4);
    CHECK_EQ(scheduler.active_note_count(), 0);
}

TEST(scheduler, pattern_swap_during_playback_is_safe) {
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(single_note(0, 3840, 60)));
    scheduler.play(0);

    Collector collector;
    collector.run(scheduler, 512, 4);
    CHECK_EQ(scheduler.active_note_count(), 1);
    CHECK(scheduler.publish_ready());

    // Replace the pattern mid-playback with a different one.
    pattern::Pattern replacement;
    replacement.bars = 4;
    pattern::Note note;
    note.start = 960;
    note.duration = 480;
    note.pitch = 72;
    replacement.add(note);
    scheduler.set_events(sequence_of(replacement).flatten());

    collector.run(scheduler, 512, 1);
    CHECK_EQ(scheduler.active_note_count(), 0);  // old note closed at the swap
    CHECK(scheduler.publish_ready());

    collector.run(scheduler, 512, 60);
    CHECK(collector.has_pitch(72));
    scheduler.stop();
    collector.run(scheduler, 512, 1);
    CHECK_EQ(scheduler.active_note_count(), 0);
}

TEST(scheduler, process_guards) {
    MidiScheduler scheduler;
    ScheduledEvent buffer[4];
    CHECK_EQ(scheduler.process(0, buffer, 4), 0);
    CHECK_EQ(scheduler.process(128, nullptr, 4), 0);
    CHECK_EQ(scheduler.process(128, buffer, 0), 0);
    CHECK_EQ(scheduler.process(-5, buffer, 4), 0);
}

TEST(scheduler, position_reports_the_next_block_start) {
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(single_note(960, 480, 60)));
    CHECK_EQ(scheduler.position_ticks(), 0);
    scheduler.play(0);
    Collector collector;
    collector.run(scheduler, 512, 10);
    // 10 blocks of 512 frames = 5120 samples = 223.3 ticks at 120 bpm.
    CHECK_NEAR(scheduler.position_ticks(), 5120.0 * 0.0435375, 1.0);
    CHECK_EQ(scheduler.sample_position(), static_cast<SampleTime>(5120));
}

TEST(scheduler, stopped_scheduler_does_not_advance) {
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(sequence_of(single_note(0, 480, 60)));
    Collector collector;
    collector.run(scheduler, 512, 5);
    CHECK_EQ(scheduler.sample_position(), static_cast<SampleTime>(0));
    CHECK_EQ(scheduler.position_ticks(), 0);
    CHECK(collector.events.empty());
}

// ---------------------------------------------------------------- tempo map ----

TEST(scheduler, a_tempo_map_places_events_by_integrated_time) {
    using namespace genesis::midi;
    pattern::Pattern pattern;
    pattern.bars = 4;
    for (int i = 0; i < 4; ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i) * 4 * 960;  // one note per bar
        note.duration = 960;
        note.pitch = 60 + i;
        note.velocity = 90;
        note.channel = 1;
        pattern.add(note);
    }
    MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = 120.0;
    CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = 0;
    sequence.tracks.push_back(compile_pattern(pattern, options));

    // Half tempo from bar 2 onwards.
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0}, {4 * 960, 60.0}}, &error));

    MidiScheduler plain;
    plain.prepare(48000.0, 512);
    plain.set_sequence(sequence);
    plain.play(0);

    MidiScheduler mapped;
    mapped.prepare(48000.0, 512);
    mapped.set_sequence(sequence);
    mapped.set_tempo_map(map);
    mapped.play(0);

    ScheduledEvent buffer[512];
    std::vector<SampleTime> plain_ons;
    std::vector<SampleTime> mapped_ons;
    const int blocks = static_cast<int>(48000.0 * 20.0 / 512.0);
    for (int i = 0; i < blocks; ++i) {
        const int n = plain.process(512, buffer, 512);
        for (int j = 0; j < n; ++j) {
            if (is_note_on(buffer[j].event)) {
                plain_ons.push_back(buffer[j].event.sample);
            }
        }
        const int m = mapped.process(512, buffer, 512);
        for (int j = 0; j < m; ++j) {
            if (is_note_on(buffer[j].event)) {
                mapped_ons.push_back(buffer[j].event.sample);
            }
        }
    }
    CHECK_EQ(plain_ons.size(), static_cast<std::size_t>(4));
    CHECK_EQ(mapped_ons.size(), static_cast<std::size_t>(4));
    // First two bars are identical, the third note is late by the tempo change.
    CHECK_EQ(plain_ons[0], mapped_ons[0]);
    CHECK_EQ(plain_ons[1], mapped_ons[1]);
    CHECK(mapped_ons[2] > plain_ons[2]);
    for (std::size_t i = 0; i < mapped_ons.size() && i < 4; ++i) {
        const Tick tick = static_cast<Tick>(i) * 4 * 960;
        const double expected = map.samples_at(tick, 960, 48000.0);
        CHECK_NEAR(static_cast<double>(mapped_ons[i]), expected, 1.0);
    }
}

TEST(scheduler, a_ramping_tempo_map_places_events_where_the_integral_says) {
    using namespace genesis::midi;
    pattern::Pattern pattern;
    pattern.bars = 4;
    for (int i = 0; i < 4; ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i) * 4 * 960;   // one note per bar
        note.duration = 960;
        note.pitch = 60 + i;
        note.velocity = 90;
        note.channel = 1;
        pattern.add(note);
    }
    MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = 120.0;
    CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = 0;
    sequence.tracks.push_back(compile_pattern(pattern, options));

    // The tempo ramps from 120 down to 60 across the whole four bars instead of
    // stepping at a bar line, so every bar is a little slower than the one before it.
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0, true}, {4 * 4 * 960, 60.0, false}}, &error));

    MidiScheduler scheduler;
    scheduler.prepare(48000.0, 512);
    scheduler.set_sequence(sequence);
    scheduler.set_tempo_map(map);
    scheduler.play(0);

    ScheduledEvent buffer[512];
    std::vector<SampleTime> ons;
    const int blocks = static_cast<int>(48000.0 * 30.0 / 512.0);
    for (int i = 0; i < blocks; ++i) {
        const int n = scheduler.process(512, buffer, 512);
        for (int j = 0; j < n; ++j) {
            if (is_note_on(buffer[j].event)) {
                ons.push_back(buffer[j].event.sample);
            }
        }
    }
    CHECK_EQ(ons.size(), static_cast<std::size_t>(4));
    for (std::size_t i = 0; i < ons.size(); ++i) {
        const Tick tick = static_cast<Tick>(i) * 4 * 960;
        const double expected = map.samples_at(tick, 960, 48000.0);
        CHECK_NEAR(static_cast<double>(ons[i]), expected, 1.0);
    }
    // Each gap is longer than the one before it, which is what a ramp does and a step
    // at bar 2 would not: the gaps grow instead of jumping once.
    CHECK(ons.size() >= 4);
    const double gap1 = static_cast<double>(ons[1] - ons[0]);
    const double gap2 = static_cast<double>(ons[2] - ons[1]);
    const double gap3 = static_cast<double>(ons[3] - ons[2]);
    CHECK(gap2 > gap1);
    CHECK(gap3 > gap2);
}

TEST(scheduler, setting_a_single_tempo_replaces_the_map) {
    using namespace genesis::midi;
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 90.0}, {960, 180.0}}, &error));
    MidiScheduler scheduler;
    scheduler.prepare(48000.0, 512);
    scheduler.set_tempo_map(map);
    CHECK_EQ(scheduler.tempo_map().point_count(), 2);
    scheduler.set_tempo(120.0);
    CHECK(scheduler.tempo_map().empty());
    CHECK_NEAR(scheduler.tempo(), 120.0, 1e-12);
}

TEST(scheduler, an_event_inside_a_block_straddling_a_tempo_change_is_sample_exact) {
    using namespace genesis::midi;
    // The change sits in the middle of a block, and the note is 137 ticks after
    // it, so its frame offset cannot be derived from either tempo alone.
    const Tick change = 3 * 960;
    pattern::Pattern pattern;
    pattern.bars = 4;
    pattern::Note note;
    note.start = change + 137;
    note.duration = 240;
    note.pitch = 60;
    note.velocity = 90;
    note.channel = 1;
    pattern.add(note);

    MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = 120.0;
    CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = 0;
    sequence.tracks.push_back(compile_pattern(pattern, options));

    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0}, {change, 61.7}}, &error));

    MidiScheduler scheduler;
    scheduler.prepare(48000.0, 512);
    scheduler.set_sequence(sequence);
    scheduler.set_tempo_map(map);
    scheduler.play(0);

    ScheduledEvent buffer[64];
    SampleTime on_sample = -1;
    for (int block = 0; block < 200 && on_sample < 0; ++block) {
        const int n = scheduler.process(512, buffer, 64);
        for (int j = 0; j < n; ++j) {
            if (is_note_on(buffer[j].event)) {
                on_sample = buffer[j].event.sample;
            }
        }
    }
    CHECK(on_sample >= 0);
    const double expected = map.samples_for(static_cast<double>(note.start), 960, 48000.0);
    CHECK_NEAR(static_cast<double>(on_sample), expected, 1.0);
    // And the old single-tempo arithmetic would have been visibly wrong.
    const double naive = static_cast<double>(note.start) * (60.0 / (120.0 * 960.0)) * 48000.0;
    CHECK(std::fabs(naive - expected) > 100.0);
}

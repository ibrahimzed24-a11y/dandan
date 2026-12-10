// Real-time safety tests.
//
// The blueprint makes these non-negotiable: no allocation, no blocking, no file
// access in the audio callback. These tests check the part that can be checked
// mechanically: the scheduler's process() performs zero heap allocations, the
// event types are trivially copyable, and the lock-free queue used to hand work
// between threads neither loses nor reorders items.
#include "alloc_probe.hpp"
#include "genesis/core/spsc_queue.hpp"
#include "genesis/midi/scheduler.hpp"
#include "harness.hpp"

#include <atomic>
#include <thread>
#include <type_traits>
#include <vector>

using namespace genesis;
using namespace genesis::midi;

namespace {

MidiSequence busy_sequence() {
    pattern::Pattern pattern;
    pattern.bars = 4;
    for (int i = 0; i < 128; ++i) {
        pattern::Note note;
        note.start = static_cast<Tick>(i) * 120;
        note.duration = 90;
        note.pitch = 40 + (i % 40);
        note.velocity = 80 + (i % 30);
        note.channel = 1 + (i % 4);
        pattern.add(note);
    }
    MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = 128.0;
    CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = 0;
    options.name = pattern.name;
    sequence.tracks.push_back(compile_pattern(pattern, options));
    return sequence;
}

}  // namespace

TEST(rt, event_types_are_trivially_copyable) {
    static_assert(std::is_trivially_copyable_v<MidiEvent>);
    static_assert(std::is_trivially_copyable_v<ScheduledEvent>);
    static_assert(std::is_trivially_copyable_v<pattern::Note>);
    static_assert(noexcept(std::declval<MidiScheduler&>().process(1, nullptr, 1)));
    CHECK(true);
}

TEST(rt, process_performs_no_heap_allocation) {
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(busy_sequence());
    scheduler.play(0);

    std::vector<ScheduledEvent> buffer(512);
    // Warm up outside the measured region so any one-time work is excluded.
    (void)scheduler.process(512, buffer.data(), 512);

    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int block = 0; block < 2000; ++block) {
            (void)scheduler.process(512, buffer.data(), 512);
        }
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK(scheduler.stats().note_ons > 0ULL);
}

TEST(rt, control_calls_do_not_allocate) {
    MidiScheduler scheduler;
    scheduler.prepare(44100.0, 512);
    scheduler.set_sequence(busy_sequence());
    std::vector<ScheduledEvent> buffer(512);
    (void)scheduler.process(512, buffer.data(), 512);

    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        scheduler.play(0);
        scheduler.set_tempo(130.0);
        scheduler.set_loop(true, 0, 3840);
        (void)scheduler.process(512, buffer.data(), 512);
        scheduler.seek(960);
        (void)scheduler.process(512, buffer.data(), 512);
        scheduler.stop();
        (void)scheduler.process(512, buffer.data(), 512);
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
}

TEST(rt, spsc_queue_is_fifo) {
    SpscQueue<int, 8> queue;
    CHECK(queue.empty());
    for (int i = 0; i < 7; ++i) {  // capacity - 1 items fit
        CHECK(queue.push(i));
    }
    CHECK(!queue.push(99));  // full
    CHECK_EQ(queue.size(), static_cast<std::size_t>(7));
    for (int i = 0; i < 7; ++i) {
        int value = -1;
        CHECK(queue.pop(value));
        CHECK_EQ(value, i);
    }
    int empty = -1;
    CHECK(!queue.pop(empty));
    CHECK(queue.empty());
}

TEST(rt, spsc_queue_survives_a_thread_handoff) {
    constexpr int kItems = 200000;
    SpscQueue<int, 1024> queue;
    std::atomic<bool> producer_done{false};
    std::atomic<int> consumed{0};
    std::atomic<bool> order_ok{true};

    std::thread producer([&queue, &producer_done]() {
        for (int i = 0; i < kItems; ++i) {
            while (!queue.push(i)) {
                std::this_thread::yield();
            }
        }
        producer_done.store(true);
    });

    std::thread consumer([&queue, &producer_done, &consumed, &order_ok]() {
        int expected = 0;
        int value = 0;
        while (true) {
            if (queue.pop(value)) {
                if (value != expected) {
                    order_ok.store(false);
                }
                ++expected;
                consumed.store(expected);
            } else if (producer_done.load() && queue.empty()) {
                break;
            }
        }
    });

    producer.join();
    consumer.join();

    CHECK(order_ok.load());
    CHECK_EQ(consumed.load(), kItems);
}

TEST(rt, spsc_queue_carries_midi_events) {
    SpscQueue<MidiEvent, 64> queue;
    MidiEvent event;
    event.type = MidiEventType::NoteOn;
    event.tick = 480;
    event.note = 64;
    event.velocity = 100;
    CHECK(queue.push(event));
    MidiEvent received;
    CHECK(queue.pop(received));
    CHECK_EQ(received.tick, 480);
    CHECK_EQ(received.note, 64);
    CHECK_EQ(received.velocity, 100);
}

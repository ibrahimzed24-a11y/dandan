// Sample-accurate MIDI playback clock.
//
// Design constraints (blueprint section 3.4, "critical audio-engine rules"):
//   * process() is called from the audio thread. It allocates nothing, locks
//     nothing, touches no file and does no unbounded work.
//   * Events are compiled, sorted and paired off the audio thread. At run time
//     the scheduler walks a sorted list and writes into a caller-provided
//     buffer.
//   * Every note that is started is tracked, so stop, seek, loop wrap, panic
//     and regeneration during playback close their notes instead of leaving
//     them stuck.
//
// Time model: ticks are musical, samples are absolute. A reference pair
// (tick, sample) is re-anchored whenever tempo or transport changes, so the
// position never drifts: each block computes its tick from an absolute sample
// count rather than accumulating a per-block delta.
#pragma once

#include "genesis/core/types.hpp"
#include "genesis/midi/event.hpp"
#include "genesis/midi/sequence.hpp"
#include "genesis/midi/tempo_map.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace genesis::midi {

struct ScheduledEvent {
    MidiEvent event;
    int frame_offset = 0;  // frames from the start of the block, in [0, frames)
};

class MidiScheduler {
public:
    static constexpr int kMaxActiveNotes = 512;

    struct Stats {
        std::uint64_t blocks = 0;
        std::uint64_t note_ons = 0;
        std::uint64_t note_offs = 0;
        std::uint64_t events_dropped = 0;     // output buffer too small
        std::uint64_t note_ons_dropped = 0;   // active-note table full
        std::uint64_t note_offs_skipped = 0;  // note-off with no sounding note
        std::uint64_t loop_wraps = 0;
        std::uint64_t flushes = 0;
    };

    MidiScheduler();

    // --- preparation: may allocate, never call from the audio thread ---
    void prepare(double sample_rate, int max_block_frames = 512);
    void set_sequence(const MidiSequence& sequence);
    void set_events(std::vector<MidiEvent> events);

    // True when the audio thread has picked up the last published event set, so
    // another set_events() call cannot overwrite a buffer still being read.
    bool publish_ready() const noexcept;

    // --- control: allocation free, safe to call between blocks ---
    void set_tempo(double bpm) noexcept;
    void set_sample_rate(double sample_rate) noexcept;
    void set_ppq(int ppq) noexcept;
    void set_loop(bool enabled, Tick start_tick, Tick end_tick) noexcept;
    void play(Tick from_tick = 0) noexcept;
    void stop() noexcept;
    void seek(Tick tick) noexcept;
    void panic() noexcept;

    // --- audio thread ---
    // Writes at most `capacity` events into `out`, returns how many were
    // written. Events beyond capacity are dropped and counted, never buffered.
    int process(int frames, ScheduledEvent* out, int capacity) noexcept;

    // --- state ---
    bool playing() const noexcept { return playing_; }
    Tick position_ticks() const noexcept;
    SampleTime sample_position() const noexcept { return sample_pos_; }
    int active_note_count() const noexcept { return active_count_; }
    const Stats& stats() const noexcept { return stats_; }
    double tempo() const noexcept { return bpm_; }

    // A tempo map overrides the single tempo for the whole piece. Set it off the
    // audio thread and after set_sequence(), which resets the tempo; the current
    // position is preserved across the change.
    void set_tempo_map(const TempoMap& map) noexcept;
    // Sample position of a (possibly fractional) tick, honouring the tempo map.
    double sample_at_tick(double tick) const noexcept;
    const TempoMap& tempo_map() const noexcept { return tempo_map_; }
    double sample_rate() const noexcept { return sample_rate_; }
    int ppq() const noexcept { return ppq_; }
    bool loop_enabled() const noexcept { return loop_enabled_; }
    Tick loop_start() const noexcept { return loop_start_; }
    Tick loop_end() const noexcept { return loop_end_; }
    std::size_t event_count() const noexcept;

private:
    struct ActiveNote {
        std::uint32_t pair_id = 0;
        int note = 0;
        int channel = 0;
        TrackId track = 0;
    };

    struct EventBuffer {
        std::vector<MidiEvent> events;
    };

    double ticks_per_sample() const noexcept;
    double tick_at(SampleTime sample) const noexcept;
    void anchor(Tick tick, SampleTime sample) noexcept;
    void move_cursor(Tick tick) noexcept;
    const std::vector<MidiEvent>& active_events() const noexcept;
    bool remove_active(std::uint32_t pair_id) noexcept;

    double sample_rate_ = 48000.0;
    double bpm_ = 120.0;
    TempoMap tempo_map_{};
    int ppq_ = kDefaultPpq;
    int max_block_frames_ = 512;

    EventBuffer buffers_[2];
    std::atomic<int> published_{0};
    std::atomic<int> active_buffer_{-1};

    Tick ref_tick_ = 0;
    SampleTime ref_sample_ = 0;
    SampleTime sample_pos_ = 0;
    std::size_t cursor_ = 0;

    bool playing_ = false;
    bool flush_pending_ = false;
    bool loop_enabled_ = false;
    Tick loop_start_ = 0;
    Tick loop_end_ = 0;

    std::array<ActiveNote, kMaxActiveNotes> active_{};
    int active_count_ = 0;

    Stats stats_{};
};

}  // namespace genesis::midi

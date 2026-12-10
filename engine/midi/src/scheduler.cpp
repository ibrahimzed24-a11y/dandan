#include "genesis/midi/scheduler.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::midi {

MidiScheduler::MidiScheduler() = default;

void MidiScheduler::prepare(double sample_rate, int max_block_frames) {
    if (sample_rate > 0.0) {
        sample_rate_ = sample_rate;
    }
    if (max_block_frames > 0) {
        max_block_frames_ = max_block_frames;
    }
}

double MidiScheduler::ticks_per_sample() const noexcept {
    // ticks per second = bpm / 60 * ppq
    const double ticks_per_second = (bpm_ / 60.0) * static_cast<double>(ppq_);
    return ticks_per_second / sample_rate_;
}

double MidiScheduler::tick_at(SampleTime sample) const noexcept {
    if (!tempo_map_.empty()) {
        // Integrate the tempo map instead of scaling by one tempo: the map knows
        // where the reference tick sits in samples, and the inverse conversion is
        // exact at every tempo segment boundary.
        const double origin = tempo_map_.samples_at(ref_tick_, ppq_, sample_rate_);
        const double samples = origin + static_cast<double>(sample - ref_sample_);
        return tempo_map_.tick_at(samples, ppq_, sample_rate_);
    }
    return static_cast<double>(ref_tick_) + static_cast<double>(sample - ref_sample_) * ticks_per_sample();
}

double MidiScheduler::sample_at_tick(double tick) const noexcept {
    if (tempo_map_.empty()) {
        return static_cast<double>(ref_sample_) +
               (tick - static_cast<double>(ref_tick_)) / ticks_per_sample();
    }
    const double origin = tempo_map_.samples_for(static_cast<double>(ref_tick_), ppq_, sample_rate_);
    return static_cast<double>(ref_sample_) +
           (tempo_map_.samples_for(tick, ppq_, sample_rate_) - origin);
}

void MidiScheduler::set_tempo_map(const TempoMap& map) noexcept {
    const Tick position = position_ticks();
    tempo_map_ = map;
    anchor(position, sample_pos_);
}

void MidiScheduler::anchor(Tick tick, SampleTime sample) noexcept {
    ref_tick_ = tick;
    ref_sample_ = sample;
}

const std::vector<MidiEvent>& MidiScheduler::active_events() const noexcept {
    const int index = active_buffer_.load(std::memory_order_acquire);
    return buffers_[index < 0 ? 0 : index].events;
}

void MidiScheduler::move_cursor(Tick tick) noexcept {
    const auto& events = active_events();
    const auto it = std::lower_bound(events.begin(), events.end(), tick,
                                     [](const MidiEvent& event, Tick value) { return event.tick < value; });
    cursor_ = static_cast<std::size_t>(it - events.begin());
}

void MidiScheduler::set_events(std::vector<MidiEvent> events) {
    std::sort(events.begin(), events.end(), event_less);
    const int published = published_.load(std::memory_order_relaxed);
    const int target = (published == 0) ? 1 : 0;
    buffers_[target].events = std::move(events);
    published_.store(target, std::memory_order_release);
}

bool MidiScheduler::publish_ready() const noexcept {
    return published_.load(std::memory_order_acquire) == active_buffer_.load(std::memory_order_acquire);
}

void MidiScheduler::set_sequence(const MidiSequence& sequence) {
    if (sequence.ppq >= kMinPpq && sequence.ppq <= kMaxPpq) {
        set_ppq(sequence.ppq);
    }
    if (sequence.bpm > 0.0) {
        set_tempo(sequence.bpm);
    }
    set_events(sequence.flatten());
}

void MidiScheduler::set_tempo(double bpm) noexcept {
    if (!(bpm > 0.0)) {
        return;
    }
    // Re-anchor so the musical position does not jump when tempo changes. An
    // explicit single tempo replaces any map, so the two cannot disagree.
    const Tick position = position_ticks();
    tempo_map_.clear();
    bpm_ = bpm;
    anchor(position, sample_pos_);
}

void MidiScheduler::set_sample_rate(double sample_rate) noexcept {
    if (!(sample_rate > 0.0)) {
        return;
    }
    const Tick position = position_ticks();
    sample_rate_ = sample_rate;
    anchor(position, sample_pos_);
}

void MidiScheduler::set_ppq(int ppq) noexcept {
    if (ppq < kMinPpq || ppq > kMaxPpq) {
        return;
    }
    const Tick position = position_ticks();
    ppq_ = ppq;
    anchor(position, sample_pos_);
}

void MidiScheduler::set_loop(bool enabled, Tick start_tick, Tick end_tick) noexcept {
    if (enabled && end_tick > start_tick) {
        loop_enabled_ = true;
        loop_start_ = std::max<Tick>(0, start_tick);
        loop_end_ = end_tick;
    } else {
        loop_enabled_ = false;
        loop_start_ = 0;
        loop_end_ = 0;
    }
}

void MidiScheduler::play(Tick from_tick) noexcept {
    anchor(std::max<Tick>(0, from_tick), sample_pos_);
    move_cursor(ref_tick_);
    flush_pending_ = true;  // close anything still sounding from a previous run
    playing_ = true;
}

void MidiScheduler::stop() noexcept {
    anchor(position_ticks(), sample_pos_);
    playing_ = false;
    flush_pending_ = true;
}

void MidiScheduler::seek(Tick tick) noexcept {
    anchor(std::max<Tick>(0, tick), sample_pos_);
    move_cursor(ref_tick_);
    flush_pending_ = true;
}

void MidiScheduler::panic() noexcept { flush_pending_ = true; }

Tick MidiScheduler::position_ticks() const noexcept {
    return static_cast<Tick>(std::llround(tick_at(sample_pos_)));
}

std::size_t MidiScheduler::event_count() const noexcept { return active_events().size(); }

bool MidiScheduler::remove_active(std::uint32_t pair_id) noexcept {
    for (int i = active_count_ - 1; i >= 0; --i) {
        if (active_[static_cast<std::size_t>(i)].pair_id == pair_id) {
            active_[static_cast<std::size_t>(i)] = active_[static_cast<std::size_t>(active_count_ - 1)];
            --active_count_;
            return true;
        }
    }
    return false;
}

int MidiScheduler::process(int frames, ScheduledEvent* out, int capacity) noexcept {
    if (out == nullptr || capacity <= 0 || frames <= 0) {
        return 0;
    }
    ++stats_.blocks;

    // Pick up a newly published event set. The generation swap happens here,
    // inside the audio thread, so a regeneration during playback takes effect
    // at a block boundary and never mid-block.
    const int published = published_.load(std::memory_order_acquire);
    if (published != active_buffer_.load(std::memory_order_relaxed)) {
        active_buffer_.store(published, std::memory_order_release);
        move_cursor(position_ticks());
        flush_pending_ = true;  // the old pattern's notes must not survive
    }

    int written = 0;

    auto write_slot = [&](const MidiEvent& source, int frame_offset) -> bool {
        if (written >= capacity) {
            ++stats_.events_dropped;
            return false;
        }
        ScheduledEvent& slot = out[written];
        slot.event = source;
        slot.event.sample = sample_pos_ + frame_offset;
        slot.frame_offset = frame_offset;
        ++written;
        return true;
    };

    // Close every sounding note at `frame_offset`. Used by stop, seek, panic,
    // loop wrap and pattern swap.
    auto flush_active = [&](int frame_offset) {
        if (active_count_ == 0) {
            return;
        }
        ++stats_.flushes;
        for (int i = 0; i < active_count_; ++i) {
            const ActiveNote& note = active_[static_cast<std::size_t>(i)];
            MidiEvent off;
            off.type = MidiEventType::NoteOff;
            off.tick = static_cast<Tick>(std::llround(tick_at(sample_pos_ + frame_offset)));
            off.channel = note.channel;
            off.note = note.note;
            off.velocity = 0;
            off.track = note.track;
            off.priority = kPriorityNoteOff;
            off.pair_id = note.pair_id;
            if (write_slot(off, frame_offset)) {
                ++stats_.note_offs;
            }
        }
        active_count_ = 0;
    };

    auto emit = [&](const MidiEvent& source, int frame_offset) {
        if (is_note_on(source)) {
            if (active_count_ >= kMaxActiveNotes) {
                // Never start a note we could not close again.
                ++stats_.note_ons_dropped;
                return;
            }
            if (!write_slot(source, frame_offset)) {
                return;
            }
            active_[static_cast<std::size_t>(active_count_)] = ActiveNote{source.pair_id, source.note,
                                                                          source.channel, source.track};
            ++active_count_;
            ++stats_.note_ons;
        } else if (is_note_off(source)) {
            if (!remove_active(source.pair_id)) {
                ++stats_.note_offs_skipped;
                return;
            }
            if (!write_slot(source, frame_offset)) {
                return;
            }
            ++stats_.note_offs;
        } else {
            if (write_slot(source, frame_offset)) {
                // controllers are counted in events_dropped terms only
            }
        }
    };

    if (flush_pending_) {
        flush_pending_ = false;
        flush_active(0);
    }

    if (!playing_) {
        return written;
    }

    const double tps = ticks_per_sample();
    const auto& events = active_events();
    int frame = 0;
    while (frame < frames) {
        const double tick_now = tick_at(sample_pos_ + frame);
        int segment = frames - frame;

        if (loop_enabled_) {
            const double ticks_left = static_cast<double>(loop_end_) - tick_now;
            if (ticks_left <= 0.0) {
                flush_active(frame);
                anchor(loop_start_, sample_pos_ + frame);
                move_cursor(loop_start_);
                ++stats_.loop_wraps;
                continue;
            }
            const double frames_to_boundary = ticks_left / tps;
            const int boundary = static_cast<int>(std::ceil(frames_to_boundary));
            if (boundary < segment) {
                segment = boundary;
            }
            if (segment < 1) {
                segment = 1;
            }
        }

        // A tempo change inside the block is a boundary too: the mapping either
        // side of it has a different slope, so an event cannot be placed from one
        // segment's arithmetic across it.
        if (!tempo_map_.empty()) {
            Tick change = 0;
            if (tempo_map_.next_change_after(static_cast<Tick>(std::floor(tick_now)), &change)) {
                const double frames_to_change =
                    sample_at_tick(static_cast<double>(change)) - static_cast<double>(sample_pos_ + frame);
                const int boundary = static_cast<int>(std::ceil(frames_to_change));
                if (boundary > 0 && boundary < segment) {
                    segment = boundary;
                }
            }
        }

        const double tick_end = tick_at(sample_pos_ + frame + segment);
        while (cursor_ < events.size()) {
            const MidiEvent& event = events[cursor_];
            if (!(static_cast<double>(event.tick) < tick_end)) {
                break;
            }
            // Place the event from the map when there is one, so the frame
            // offset is exact rather than scaled by a single tempo.
            const double offset = tempo_map_.empty()
                ? (static_cast<double>(event.tick) - tick_now) / tps
                : sample_at_tick(static_cast<double>(event.tick)) - static_cast<double>(sample_pos_ + frame);
            int frame_offset = frame + static_cast<int>(std::floor(offset + 1e-9));
            if (frame_offset < frame) {
                frame_offset = frame;
            }
            if (frame_offset >= frames) {
                frame_offset = frames - 1;
            }
            emit(event, frame_offset);
            ++cursor_;
        }
        frame += segment;
    }

    sample_pos_ += frames;
    return written;
}

}  // namespace genesis::midi

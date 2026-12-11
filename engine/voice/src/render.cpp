#include "genesis/voice/render.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::voice {

namespace {

VoiceRender render_with(const midi::MidiSequence& sequence, const PolySettings& settings,
                        const oscillator::Wavetable* table, double tail_seconds,
                        const midi::TempoMap* tempo) {
    VoiceRender result;
    result.sample_rate = settings.voice.stack.sample_rate > 0.0 ? settings.voice.stack.sample_rate : 48000.0;
    result.table = settings.table;

    const Tick length_ticks = sequence.length_ticks();
    const double seconds = tempo != nullptr
                               ? tempo->samples_for(static_cast<double>(length_ticks), sequence.ppq,
                                                    result.sample_rate) /
                                     result.sample_rate
                               : (static_cast<double>(length_ticks) / static_cast<double>(sequence.ppq)) *
                                     (60.0 / std::max(1e-9, sequence.bpm));
    const std::size_t frames = static_cast<std::size_t>(
        std::llround((seconds + std::max(0.0, tail_seconds)) * result.sample_rate));
    result.frames = frames;
    result.left.assign(frames, 0.0f);
    result.right.assign(frames, 0.0f);

    Polyphony pool;
    pool.prepare(settings, table);

    std::vector<midi::MidiEvent> events = sequence.flatten();
    std::stable_sort(events.begin(), events.end(), midi::event_less);

    const double ticks_per_second = (sequence.bpm / 60.0) * static_cast<double>(sequence.ppq);
    std::size_t cursor = 0;
    const int block = 256;
    std::vector<double> left(static_cast<std::size_t>(block), 0.0);
    std::vector<double> right(static_cast<std::size_t>(block), 0.0);

    std::size_t frame = 0;
    while (frame < frames) {
        const int count = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), frames - frame));
        while (cursor < events.size()) {
            const std::size_t event_frame =
                tempo != nullptr
                    ? static_cast<std::size_t>(tempo->samples_for(static_cast<double>(events[cursor].tick),
                                                                  sequence.ppq, result.sample_rate))
                    : static_cast<std::size_t>((static_cast<double>(events[cursor].tick) / ticks_per_second) *
                                               result.sample_rate);
            if (event_frame >= frame + static_cast<std::size_t>(count)) break;
            const midi::MidiEvent& event = events[cursor];
            if (event.type == midi::MidiEventType::NoteOn) {
                pool.note_on(event.note, static_cast<double>(event.velocity) / 127.0);
                ++result.note_ons;
            } else if (event.type == midi::MidiEventType::NoteOff) {
                pool.note_off(event.note);
                ++result.note_offs;
            }
            ++cursor;
        }

        for (int i = 0; i < count; ++i) {
            left[static_cast<std::size_t>(i)] = 0.0;
            right[static_cast<std::size_t>(i)] = 0.0;
        }
        pool.render(left.data(), right.data(), count);
        for (int i = 0; i < count; ++i) {
            const double l = left[static_cast<std::size_t>(i)];
            const double r = right[static_cast<std::size_t>(i)];
            if (!std::isfinite(l) || !std::isfinite(r)) result.all_finite = false;
            result.peak = std::max(result.peak, std::max(std::fabs(l), std::fabs(r)));
            result.left[frame + static_cast<std::size_t>(i)] = static_cast<float>(l);
            result.right[frame + static_cast<std::size_t>(i)] = static_cast<float>(r);
        }
        frame += static_cast<std::size_t>(count);
    }

    result.stolen = pool.stats().stolen;
    result.peak_voices = pool.stats().peak_voices;
    return result;
}

}  // namespace

VoiceRender render_sequence(const midi::MidiSequence& sequence, const PolySettings& settings,
                            const oscillator::Wavetable* table, double tail_seconds) {
    return render_with(sequence, settings, table, tail_seconds, nullptr);
}

VoiceRender render_sequence(const midi::MidiSequence& sequence, const PolySettings& settings,
                            const oscillator::Wavetable* table, const midi::TempoMap& tempo,
                            double tail_seconds) {
    return render_with(sequence, settings, table, tail_seconds, &tempo);
}

}  // namespace genesis::voice

#include "genesis/midi_input/normalizer.hpp"

#include <algorithm>

namespace genesis::midi_input {
namespace {

bool channel_matches(const Config& config, int channel) noexcept {
    return config.channel_filter == 0 || config.channel_filter == channel;
}

midi::MidiEvent note_event(midi::MidiEventType type, int channel, int note, int velocity, Tick tick) noexcept {
    midi::MidiEvent event;
    event.type = type;
    event.channel = channel;
    event.note = note;
    event.velocity = velocity;
    event.tick = tick;
    event.priority = type == midi::MidiEventType::NoteOff ? midi::kPriorityNoteOff : midi::kPriorityNoteOn;
    return event;
}

}  // namespace

void Normalizer::prepare(const Config& config) {
    config_ = config;
    config_.channel_filter = std::clamp(config_.channel_filter, 0, 16);
    config_.max_held_notes = std::clamp(config_.max_held_notes, 1, kMaxHeld);
    reset();
}

void Normalizer::reset() noexcept {
    for (auto& entry : held_) {
        entry = Held{};
    }
    sustain_down_ = false;
    mod_wheel_ = 0;
    channel_aftertouch_ = 0;
    bend_ = 8192;
}

void Normalizer::remember(int note, int channel, Tick tick) noexcept {
    for (auto& entry : held_) {
        if (!entry.active) {
            entry.active = true;
            entry.note = note;
            entry.channel = channel;
            entry.started = tick;
            return;
        }
    }
}

void Normalizer::forget(int note, int channel) noexcept {
    for (auto& entry : held_) {
        if (entry.active && entry.note == note && entry.channel == channel) {
            entry = Held{};
            return;
        }
    }
}

int Normalizer::held_notes() const noexcept {
    int count = 0;
    for (const auto& entry : held_) {
        if (entry.active) {
            ++count;
        }
    }
    return count;
}

bool Normalizer::is_held(int note, int channel) const noexcept {
    for (const auto& entry : held_) {
        if (entry.active && entry.note == note && entry.channel == channel) {
            return true;
        }
    }
    return false;
}

double Normalizer::bend_semitones(double range) const noexcept {
    const double centred = static_cast<double>(bend_) - 8192.0;
    return (centred / 8192.0) * range;
}

int Normalizer::release(int note, int channel, Tick tick, midi::MidiEvent* out, int capacity) noexcept {
    if (!is_held(note, channel)) {
        return 0;
    }
    forget(note, channel);
    if (capacity < 1 || out == nullptr) {
        return 0;
    }
    out[0] = note_event(midi::MidiEventType::NoteOff, channel, note, 0, tick);
    return 1;
}

int Normalizer::process(const RawMessage& message, Tick tick, midi::MidiEvent* out, int capacity) noexcept {
    if (out == nullptr || capacity <= 0) {
        return 0;
    }
    if (message.channel < 1 || message.channel > 16) {
        return 0;
    }
    if (!channel_matches(config_, message.channel)) {
        return 0;
    }
    switch (message.kind) {
        case RawMessage::Kind::NoteOn: {
            const int note = std::clamp(message.data1, 0, 127);
            const int velocity = std::clamp(message.data2, 0, 127);
            if (velocity == 0) {
                // A note-on with velocity zero is a note-off; this is the most
                // common way a keyboard releases a key.
                return release(note, message.channel, tick, out, capacity);
            }
            int written = 0;
            if (held_notes() >= config_.max_held_notes) {
                // The table is full: drop the new note rather than forget an old one.
                return 0;
            }
            // Retriggering a note that is already sounding releases it first, so a
            // repeated note can never leave the first one hanging.
            written += release(note, message.channel, tick, out, capacity);
            if (written >= capacity) {
                return written;
            }
            out[written] = note_event(midi::MidiEventType::NoteOn, message.channel, note, velocity, tick);
            remember(note, message.channel, tick);
            ++written;
            return written;
        }
        case RawMessage::Kind::NoteOff: {
            const int note = std::clamp(message.data1, 0, 127);
            if (sustain_down_ && is_held(note, message.channel)) {
                // The key is up but the pedal holds it. The note is marked, not
                // forgotten, so lifting the pedal releases it and nothing sticks.
                for (auto& entry : held_) {
                    if (entry.active && entry.note == note && entry.channel == message.channel) {
                        entry.sustained = true;
                    }
                }
                return 0;
            }
            return release(note, message.channel, tick, out, capacity);
        }
        case RawMessage::Kind::ControlChange: {
            const int controller = std::clamp(message.data1, 0, 127);
            const int value = std::clamp(message.data2, 0, 127);
            if (controller == config_.sustain_controller) {
                const bool down = value >= 64;
                int written = 0;
                if (sustain_down_ && !down) {
                    sustain_down_ = false;
                    written = release_sustained(tick, out, capacity);
                } else if (!sustain_down_ && down) {
                    sustain_down_ = true;
                }
                if (written >= capacity) {
                    return written;
                }
                // The pedal is still forwarded, so a downstream instrument agrees.
                out[written] = midi::MidiEvent{};
                out[written].type = midi::MidiEventType::ControlChange;
                out[written].channel = message.channel;
                out[written].controller = controller;
                out[written].value = value;
                out[written].tick = tick;
                out[written].priority = midi::kPriorityController;
                return written + 1;
            }
            if (controller == 1) {
                mod_wheel_ = value;
            }
            out[0] = midi::MidiEvent{};
            out[0].type = midi::MidiEventType::ControlChange;
            out[0].channel = message.channel;
            out[0].controller = controller;
            out[0].value = value;
            out[0].tick = tick;
            out[0].priority = midi::kPriorityController;
            return 1;
        }
        case RawMessage::Kind::ChannelAftertouch: {
            channel_aftertouch_ = std::clamp(message.data2 != 0 ? message.data2 : message.data1, 0, 127);
            return 0;
        }
        case RawMessage::Kind::PolyAftertouch:
            // Per-note aftertouch is not in the engine's event model yet; it is
            // counted here and reported through last_aftertouch, not invented.
            channel_aftertouch_ = std::clamp(message.data2, 0, 127);
            return 0;
        case RawMessage::Kind::PitchBend: {
            bend_ = std::clamp(message.bend, 0, 16383);
            out[0] = midi::MidiEvent{};
            out[0].type = midi::MidiEventType::PitchBend;
            out[0].channel = message.channel;
            out[0].value = bend_;
            out[0].tick = tick;
            out[0].priority = midi::kPriorityController;
            return 1;
        }
        case RawMessage::Kind::ProgramChange: {
            out[0] = midi::MidiEvent{};
            out[0].type = midi::MidiEventType::ProgramChange;
            out[0].channel = message.channel;
            out[0].value = std::clamp(message.data1, 0, 127);
            out[0].tick = tick;
            out[0].priority = midi::kPriorityController;
            return 1;
        }
    }
    return 0;
}

int Normalizer::release_sustained(Tick tick, midi::MidiEvent* out, int capacity) noexcept {
    int written = 0;
    for (auto& entry : held_) {
        if (!entry.active || !entry.sustained || written >= capacity) {
            continue;
        }
        out[written] = note_event(midi::MidiEventType::NoteOff, entry.channel, entry.note, 0, tick);
        entry = Held{};
        ++written;
    }
    return written;
}

int Normalizer::flush(Tick tick, midi::MidiEvent* out, int capacity) noexcept {
    if (out == nullptr || capacity <= 0) {
        return 0;
    }
    int written = 0;
    for (auto& entry : held_) {
        if (!entry.active || written >= capacity) {
            continue;
        }
        out[written] = note_event(midi::MidiEventType::NoteOff, entry.channel, entry.note, 0, tick);
        entry = Held{};
        ++written;
    }
    sustain_down_ = false;
    return written;
}

}  // namespace genesis::midi_input

// Live MIDI input, normalised into the engine's own event model.
//
// A device delivers whatever its driver sends: note-ons that are really
// note-offs, a sustain pedal, bend, mod wheel, aftertouch, a device that vanishes
// mid-chord. The normaliser turns all of that into `midi::MidiEvent`s and keeps
// the table of notes it has actually left sounding, so nothing can stay stuck.
//
// This layer knows nothing about an operating system, a driver or a host. The
// native side feeds it raw messages; it can be tested by feeding sequences.
#pragma once

#include "genesis/core/types.hpp"
#include "genesis/midi/event.hpp"

#include <array>
#include <string>

namespace genesis::midi_input {

// One message exactly as a device reports it, before the engine interprets it.
struct RawMessage {
    enum class Kind : std::uint8_t {
        NoteOn = 0,
        NoteOff,
        PolyAftertouch,
        ChannelAftertouch,
        ControlChange,
        ProgramChange,
        PitchBend
    };

    Kind kind = Kind::NoteOn;
    int channel = 1;      // 1..16
    int data1 = 0;        // note, controller or program number
    int data2 = 0;        // velocity or controller value
    int bend = 8192;      // 14-bit, 8192 is centre
};

struct Config {
    int channel_filter = 0;        // 0 = listen to every channel
    int sustain_controller = 64;   // the pedal this build treats as sustain
    int max_held_notes = 128;      // hard cap: a stuck table cannot grow
};

// What a device is, as far as the engine is concerned. Filled by the native side.
struct DeviceInfo {
    std::string name;
    std::string identifier;
    bool active = false;
};

class Normalizer {
public:
    static constexpr int kMaxHeld = 128;

    void prepare(const Config& config);
    void reset() noexcept;

    // Turns one raw message into zero, one or two engine events. Returns how many
    // were written. `capacity` is checked, never trusted.
    int process(const RawMessage& message, Tick tick, midi::MidiEvent* out, int capacity) noexcept;

    // Note-offs for everything still held, for a device disappearing, a transport
    // stop or a panic. Returns how many events were written.
    int flush(Tick tick, midi::MidiEvent* out, int capacity) noexcept;

    int held_notes() const noexcept;
    bool is_held(int note, int channel) const noexcept;
    bool sustain_down() const noexcept { return sustain_down_; }
    int mod_wheel() const noexcept { return mod_wheel_; }
    int channel_aftertouch() const noexcept { return channel_aftertouch_; }
    double bend_semitones(double range) const noexcept;

private:
    struct Held {
        bool active = false;
        bool sustained = false;   // key is up, the pedal is holding it
        int note = 0;
        int channel = 0;
        Tick started = 0;
    };

    int release(int note, int channel, Tick tick, midi::MidiEvent* out, int capacity) noexcept;
    void remember(int note, int channel, Tick tick) noexcept;
    void forget(int note, int channel) noexcept;
    int release_sustained(Tick tick, midi::MidiEvent* out, int capacity) noexcept;

    Config config_{};
    std::array<Held, kMaxHeld> held_{};
    bool sustain_down_ = false;
    int mod_wheel_ = 0;
    int channel_aftertouch_ = 0;
    int bend_ = 8192;
};

}  // namespace genesis::midi_input

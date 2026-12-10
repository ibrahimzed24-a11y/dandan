// The oscillator system: the part of a voice that makes a pitch.
//
// Three pieces, each usable on its own and together:
//   * WavetableOscillator - reads a Wavetable, interpolates within and between
//     frames, picks a band-limited mip level from its own pitch, and can scan the
//     frame stack on its own (static position, ramp, ping-pong or stepped random).
//     Scanning is what makes a wavetable sound move rather than sit still.
//   * AnalogOscillator - saw, square, pulse and triangle with polyBLEP band-limiting
//     at the discontinuities. It is the classic analogue voice and it costs four
//     multiplies a sample.
//   * OscillatorStack - what a voice actually plays: unison wavetable oscillators
//     with detune and stereo spread, an optional analogue layer, an optional sub an
//     octave down, optional noise, and slow per-oscillator drift so unison does not
//     sound like a chorus of clones.
//
// Real-time rules, same as the rest of the engine: prepare() allocates, everything
// after it does not. No locks, no file access, no unbounded loops in the sample path.
// Determinism: phases and drift come from a seeded generator, so the same settings
// and the same seed produce the same samples.
//
// Filters, envelopes and the modulation matrix are not here; this is the source, and
// the next stage shapes it.
#pragma once

#include "genesis/oscillator/wavetable.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace genesis::oscillator {

// Equal temperament, A4 = 440 Hz.
double midi_note_frequency(int note) noexcept;

enum class ScanMode { Static = 0, Forward, PingPong, Random };
std::string scan_mode_name(ScanMode mode);
bool parse_scan_mode(std::string_view name, ScanMode* out);

// How the read position moves through the frame stack.
struct ScanSettings {
    ScanMode mode = ScanMode::Static;
    double rate_hz = 0.5;    // one sweep (or one step, for Random) per 1/rate seconds
    double depth = 1.0;      // 0..1 of the stack swept around the base position
    double position = 0.0;   // 0..1 base position in the stack
    bool validate(std::string* error) const;
};

class WavetableOscillator {
public:
    void prepare(double sample_rate) noexcept;
    void set_table(const Wavetable* table) noexcept;   // not owned; outlives the oscillator
    void set_frequency(double hz) noexcept;
    void set_scan(const ScanSettings& scan) noexcept;
    void note_on(double phase01) noexcept;             // restarts the phase and the scan
    void reset() noexcept;

    double process() noexcept;

    double position() const noexcept { return position_; }
    int mip_level() const noexcept { return mip_level_; }
    double phase_increment() const noexcept { return increment_; }
    const ScanSettings& scan() const noexcept { return scan_; }

private:
    void update_increment() noexcept;

    const Wavetable* table_ = nullptr;
    double sample_rate_ = 48000.0;
    double frequency_hz_ = 440.0;
    double phase_ = 0.0;
    double increment_ = 0.0;
    double scan_phase_ = 0.0;
    double scan_increment_ = 0.0;
    double position_ = 0.0;
    double held_value_ = 0.0;
    std::uint32_t random_ = 0x9E3779B9u;
    int mip_level_ = 0;
    ScanSettings scan_{};
};

enum class AnalogShape { Saw = 0, Square, Pulse, Triangle };
std::string analog_shape_name(AnalogShape shape);
bool parse_analog_shape(std::string_view name, AnalogShape* out);

class AnalogOscillator {
public:
    void prepare(double sample_rate) noexcept;
    void set_frequency(double hz) noexcept;
    void set_shape(AnalogShape shape) noexcept;
    void set_pulse_width(double width) noexcept;   // 0.05..0.95, used by Pulse
    void reset() noexcept;

    double process() noexcept;

    double frequency_hz() const noexcept { return frequency_hz_; }
    AnalogShape shape() const noexcept { return shape_; }

private:
    double sample_rate_ = 48000.0;
    double frequency_hz_ = 440.0;
    double increment_ = 0.0;
    double phase_ = 0.0;
    double pulse_width_ = 0.5;
    double triangle_state_ = 0.0;
    AnalogShape shape_ = AnalogShape::Saw;
};

inline constexpr int kMaxUnison = 16;

struct StackSettings {
    double sample_rate = 48000.0;

    // Wavetable layer.
    bool wavetable_on = true;
    double wavetable_level = 0.7;
    int unison = 3;                  // 1..kMaxUnison
    double unison_detune_cents = 12.0;
    double unison_spread = 0.8;      // 0..1, how far apart the unison voices sit in stereo
    ScanSettings scan{};

    // Analogue layer, one oscillator, detuned from the wavetable by its own amount.
    bool analog_on = false;
    AnalogShape analog_shape = AnalogShape::Saw;
    double analog_level = 0.4;
    double analog_pulse_width = 0.5;
    double analog_detune_cents = 0.0;

    // Sub oscillator, one octave below the note.
    bool sub_on = false;
    double sub_level = 0.35;

    // Noise.
    bool noise_on = false;
    double noise_level = 0.05;

    // Slow, per-oscillator pitch wander, in cents, peak.
    double drift_cents = 3.0;

    std::uint32_t seed = 1;

    bool validate(std::string* error) const;
};

// What a voice plays. render() adds into the two buffers and allocates nothing.
class OscillatorStack {
public:
    void prepare(const StackSettings& settings, const Wavetable* table) noexcept;
    void set_table(const Wavetable* table) noexcept;
    void set_frequency(double hz) noexcept;
    void set_scan(const ScanSettings& scan) noexcept;

    // Restarts phases. With random_phase the unison voices start spread out (a
    // fuller, wider attack); without it they start together (a sharper, more
    // digital attack). Both are deterministic for a given seed.
    void note_on(double frequency_hz, double velocity01, bool random_phase) noexcept;
    void reset() noexcept;

    void render(double* left, double* right, int frames) noexcept;

    double frequency_hz() const noexcept { return frequency_hz_; }
    const StackSettings& settings() const noexcept { return settings_; }
    // Peak absolute sample since the last reset, for tests and meters.
    double peak_since_reset() const noexcept { return peak_; }

private:
    double next_random_unit() noexcept;   // 0..1 from the seeded generator
    static double detune_ratio(double cents) noexcept;
    void apply_frequencies() noexcept;
    void update_drift() noexcept;

    StackSettings settings_{};
    const Wavetable* table_ = nullptr;
    WavetableOscillator unison_[kMaxUnison]{};
    AnalogOscillator analog_{};
    AnalogOscillator sub_{};
    double frequency_hz_ = 440.0;
    double velocity_ = 1.0;
    double peak_ = 0.0;
    double drift_ratio_[kMaxUnison]{};
    double pan_left_[kMaxUnison]{};
    double pan_right_[kMaxUnison]{};
    double voice_gain_ = 1.0;
    int drift_countdown_ = 0;
    std::uint32_t random_ = 1u;
};

}  // namespace genesis::oscillator

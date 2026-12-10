// The built-in instrument: a polyphonic synthesiser that turns scheduled events
// into audio, offline.
//
// There is no audio device in this project and no plugin host, so the instrument
// renders to a buffer and a WAV file. That is enough for the product's promise
// that a user hears generated notes without installing anything else.
//
// Real-time rules the render loop keeps: no allocation, no locks, no file access,
// no unbounded loops. Voices live in a fixed array, so a note that cannot get a
// voice is either stolen or dropped, never queued.
//
// Verification is by measurement, not by ear: tests check the fundamental of a
// known note, that the output is finite and bounded, that note boundaries do not
// click, that the tail decays to exact silence with no denormals, and that the
// render loop allocates nothing.
#pragma once

#include "genesis/core/types.hpp"
#include "genesis/midi/sequence.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace genesis::instrument {

enum class Waveform { Sine = 0, Saw, Square, Triangle, Noise, Pulse };
std::string waveform_name(Waveform wave);

// Linear-segment ADSR, in seconds. Linear is a deliberate choice: it is exact,
// cheap, and its shape is easy to assert in a test.
struct Adsr {
    double attack = 0.005;
    double decay = 0.08;
    double sustain = 0.7;   // level, 0..1
    double release = 0.12;
};

// Cytomic-style state variable low-pass, one per voice.
struct FilterSettings {
    double cutoff_hz = 12000.0;
    double resonance = 0.0;   // 0..0.95
    double env_amount = 0.0;  // Hz added to cutoff at full envelope
};

struct Settings {
    double sample_rate = 48000.0;
    int max_voices = 32;
    Waveform wave = Waveform::Saw;
    Adsr adsr{};
    FilterSettings filter{};
    double pulse_width = 0.5;  // duty cycle for Waveform::Pulse, 0.05..0.95
    double gain = 0.22;       // per voice, before the master
    double master_gain = 1.0;

    // Performance controls. Bend and mod wheel are smoothed, so a jump from a
    // keyboard, a host or a UI never steps the output.
    double bend_range_semitones = 2.0;
    double vibrato_hz = 5.5;
    double vibrato_depth_semitones = 0.5;   // at full mod wheel
    double mod_cutoff_hz = 4000.0;          // cutoff opened by a full mod wheel
    double smoothing_seconds = 0.005;

    bool validate(std::string* error) const;
};

struct Stats {
    std::uint64_t note_ons = 0;
    std::uint64_t note_offs = 0;
    std::uint64_t voices_stolen = 0;
    std::uint64_t note_ons_dropped = 0;
    std::uint64_t frames_rendered = 0;
    int peak_voices = 0;
};

class Synth {
public:
    static constexpr int kMaxVoices = 64;

    // Allocates nothing and prepares the voice table. Safe to call between
    // blocks, never from inside the render loop.
    void prepare(const Settings& settings);
    void reset() noexcept;

    void note_on(int note, double velocity01) noexcept;
    void note_off(int note) noexcept;
    void all_notes_off() noexcept;

    // Performance controls. Safe to call between blocks; never from inside render.
    void set_pitch_bend(double semitones) noexcept;
    void set_mod_wheel(double value01) noexcept;
    void set_cutoff_hz(double hz) noexcept;
    double pitch_scale() const noexcept { return pitch_scale_; }

    // Adds `frames` samples into the buffer. Allocation free.
    void render(float* left, float* right, int frames) noexcept;

    int active_voices() const noexcept;
    const Settings& settings() const noexcept { return settings_; }
    const Stats& stats() const noexcept { return stats_; }

private:
    struct Voice {
        bool active = false;
        bool held = false;
        int note = -1;
        double phase = 0.0;
        double phase_inc = 0.0;
        double level = 0.0;     // envelope value
        int stage = 0;          // 0 attack, 1 decay, 2 sustain, 3 release, 4 finished
        double attack_inc = 0.0;
        double decay_dec = 0.0;
        double release_dec = 0.0;
        double velocity = 0.0;
        double ic1 = 0.0;
        double ic2 = 0.0;
        std::uint32_t noise = 0x12345678u;
        std::uint64_t age = 0;
    };

    int allocate_voice() noexcept;
    double oscillator(Voice& voice) noexcept;

    Settings settings_{};
    Voice voices_[kMaxVoices]{};
    Stats stats_{};
    std::uint64_t age_counter_ = 0;
    double cutoff_coeff_ = 0.0;
    double filter_k_ = 0.0;
    double bend_target_ = 0.0;
    double bend_value_ = 0.0;
    double mod_target_ = 0.0;
    double mod_value_ = 0.0;
    double vibrato_phase_ = 0.0;
    double cutoff_target_ = 0.0;
    double cutoff_value_ = 0.0;
    double smooth_coeff_ = 0.0;
    double pitch_scale_ = 1.0;
    double dc_blocker_x1_ = 0.0;
    double dc_blocker_y1_ = 0.0;
};

// Offline render of a whole sequence. Produces float stereo at the settings'
// sample rate; peak is the absolute maximum before any master gain clamp.
struct RenderResult {
    std::vector<float> left;
    std::vector<float> right;
    std::size_t frames = 0;
    double sample_rate = 48000.0;
    double peak = 0.0;
    bool all_finite = true;
    bool has_subnormals = false;
    std::uint64_t note_ons = 0;
    std::uint64_t note_offs = 0;
    int peak_voices = 0;
};

RenderResult render_sequence(const midi::MidiSequence& sequence, const Settings& settings,
                             double tail_seconds = 1.0);

// 16-bit PCM stereo WAV, written with the standard library only.
bool write_wav(const std::string& path, const RenderResult& render, std::string* error);

// Fundamental frequency measured by counting positive zero crossings over the
// steady part of the buffer. Used by the tests, and useful for diagnostics.
double measure_frequency(const std::vector<float>& samples, double sample_rate, std::size_t from,
                         std::size_t to);

}  // namespace genesis::instrument

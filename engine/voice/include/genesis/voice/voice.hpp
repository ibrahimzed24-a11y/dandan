// A playable voice: the oscillator stack, the filter, the two envelopes and the
// modulation matrix, wired together and running.
//
// Signal order is the one a subtractive voice has had for fifty years: oscillators
// into the filter, the filter into the amplifier, the amplifier into the pan. The
// amplifier envelope is envelope 1; envelope 2 is the filter's by default, and the
// matrix can send either envelope, either LFO, velocity, key, the mod wheel, a
// per-note random value or a constant to any of seven destinations.
//
// Rate discipline: envelopes, LFOs, the matrix, cutoff and level run per sample.
// Pitch modulation is applied once per block, because moving the oscillators means
// recomputing their detune ratios and doing that per sample would cost more than the
// oscillators themselves. That is a control-rate pitch, which is what most hardware
// does for vibrato anyway, and it is written down rather than glossed over.
#pragma once

#include "genesis/oscillator/oscillator.hpp"
#include "genesis/voice/envelope.hpp"
#include "genesis/voice/filter.hpp"
#include "genesis/voice/mod_matrix.hpp"

#include <string>
#include <vector>

namespace genesis::voice {

inline constexpr int kMaxBlockFrames = 1024;

struct VoiceSettings {
    oscillator::StackSettings stack{};
    EnvelopeSettings amp_envelope{};
    EnvelopeSettings filter_envelope{};
    FilterSettings filter{};
    LfoSettings lfo1{};
    LfoSettings lfo2{};
    ModMatrix matrix{};
    bool validate(std::string* error) const;
};

class Voice {
public:
    // Allocates its scratch buffers here and nowhere else.
    void prepare(const VoiceSettings& settings, const oscillator::Wavetable* table);
    void set_settings(const VoiceSettings& settings);
    void set_table(const oscillator::Wavetable* table) noexcept;

    void note_on(int midi_note, double velocity01) noexcept;
    void note_off() noexcept;
    void reset() noexcept;
    void set_mod_wheel(double value01) noexcept;
    void set_pitch_bend(double semitones) noexcept;

    bool active() const noexcept { return amp_.active(); }
    double amp_level() const noexcept { return amp_.level(); }
    // What the voice is actually putting out: the envelope times the velocity. This
    // is the level a stealing rule should look at, because two voices at the same
    // envelope level can be very different in the mix.
    double output_level() const noexcept { return amp_.level() * velocity_; }
    double filter_cutoff_hz() const noexcept { return filter_left_.cutoff_hz(); }
    int midi_note() const noexcept { return note_; }
    double frequency_hz() const noexcept { return frequency_hz_; }
    const ModOutputs& modulation() const noexcept { return mod_; }
    const VoiceSettings& settings() const noexcept { return settings_; }

    // Adds into the two buffers. Allocates nothing; blocks over kMaxBlockFrames are
    // split rather than refused.
    void render(double* left, double* right, int frames) noexcept;

private:
    void render_block(double* left, double* right, int frames) noexcept;

    VoiceSettings settings_{};
    const oscillator::Wavetable* table_ = nullptr;
    oscillator::OscillatorStack stack_{};
    Filter filter_left_{};
    Filter filter_right_{};
    Envelope amp_{};
    Envelope filter_env_{};
    Lfo lfo1_{};
    Lfo lfo2_{};
    std::vector<double> scratch_left_;
    std::vector<double> scratch_right_;
    ModOutputs mod_{};
    double sample_rate_ = 48000.0;
    double frequency_hz_ = 440.0;
    double velocity_ = 1.0;
    double mod_wheel_ = 0.0;
    double bend_semitones_ = 0.0;
    double note_random_ = 0.0;
    double last_drive_ = -1.0;
    int note_ = -1;
};

}  // namespace genesis::voice

// The voice filter: one resonant two-pole section, in the topology-preserving
// transform form (Zavalishin's SVF).
//
// Why this form: the coefficients are exact at the cutoff they were computed for,
// the structure stays stable when the cutoff is moved quickly (a filter envelope or
// an LFO will move it every sample), and low-pass, high-pass, band-pass and notch
// all come out of the same three lines of arithmetic.
//
// Cutoff is not just a number: `modulated_cutoff` adds the envelope's share and the
// note's share (key tracking), which is what makes a filter feel like it belongs to
// the note rather than to the patch.
#pragma once

#include <string>
#include <string_view>

namespace genesis::voice {

enum class FilterMode { LowPass = 0, HighPass, BandPass, Notch };
std::string filter_mode_name(FilterMode mode);
bool parse_filter_mode(std::string_view name, FilterMode* out);

struct FilterSettings {
    FilterMode mode = FilterMode::LowPass;
    double cutoff_hz = 2000.0;
    double resonance = 0.0;      // 0..1; 0 is Butterworth-ish, 1 is on the edge of self-oscillation
    double drive = 0.0;          // 0..1 input saturation
    double env_amount_hz = 0.0;  // cutoff added at full envelope, -12000..12000
    double keytrack = 0.0;       // 0..1; 1 follows the note exactly
    bool validate(double sample_rate, std::string* error) const;
};

// Cutoff after the envelope and the note have their say, clamped to what the filter
// can actually do at this sample rate.
double modulated_cutoff(const FilterSettings& settings, double envelope01, int midi_note,
                        double sample_rate) noexcept;

class Filter {
public:
    void prepare(double sample_rate) noexcept;
    void set_settings(const FilterSettings& settings) noexcept;

    // The cutoff the filter is actually running at, in hertz. Cheap enough to call
    // per sample; the coefficients are only recomputed when the value changes.
    void set_cutoff_hz(double hz) noexcept;
    double cutoff_hz() const noexcept { return cutoff_hz_; }

    void reset() noexcept;
    double process(double input) noexcept;   // one sample in, one out; allocation free

    const FilterSettings& settings() const noexcept { return settings_; }

private:
    void update_coefficients() noexcept;

    FilterSettings settings_{};
    double sample_rate_ = 48000.0;
    double cutoff_hz_ = 2000.0;
    double g_ = 0.0;
    double k_ = 2.0;
    double a1_ = 0.0;
    double a2_ = 0.0;
    double a3_ = 0.0;
    double ic1_ = 0.0;
    double ic2_ = 0.0;
};

}  // namespace genesis::voice

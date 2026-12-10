#include "genesis/voice/filter.hpp"

#include <cmath>
#include <string>

namespace genesis::voice {
namespace {

constexpr double kPi = 3.141592653589793238462643383279;
constexpr double kMaxCutoffFraction = 0.45;   // of the sample rate
constexpr double kMinCutoffHz = 20.0;

}  // namespace

std::string filter_mode_name(FilterMode mode) {
    switch (mode) {
        case FilterMode::LowPass: return "lowpass";
        case FilterMode::HighPass: return "highpass";
        case FilterMode::BandPass: return "bandpass";
        case FilterMode::Notch: return "notch";
    }
    return "lowpass";
}

bool parse_filter_mode(std::string_view name, FilterMode* out) {
    if (out == nullptr) return false;
    if (name == "lowpass") { *out = FilterMode::LowPass; return true; }
    if (name == "highpass") { *out = FilterMode::HighPass; return true; }
    if (name == "bandpass") { *out = FilterMode::BandPass; return true; }
    if (name == "notch") { *out = FilterMode::Notch; return true; }
    return false;
}

bool FilterSettings::validate(double sample_rate, std::string* error) const {
    if (!(sample_rate > 0.0)) {
        if (error != nullptr) *error = "sample rate must be positive";
        return false;
    }
    if (!(cutoff_hz >= kMinCutoffHz) || cutoff_hz > sample_rate * kMaxCutoffFraction) {
        if (error != nullptr) {
            *error = "cutoff must be between 20 Hz and " + std::to_string(sample_rate * kMaxCutoffFraction) + " Hz";
        }
        return false;
    }
    if (!(resonance >= 0.0) || resonance > 1.0) {
        if (error != nullptr) *error = "resonance must be between 0 and 1";
        return false;
    }
    if (!(drive >= 0.0) || drive > 1.0) {
        if (error != nullptr) *error = "drive must be between 0 and 1";
        return false;
    }
    if (!(env_amount_hz >= -12000.0) || env_amount_hz > 12000.0) {
        if (error != nullptr) *error = "envelope amount must be between -12000 and 12000 Hz";
        return false;
    }
    if (!(keytrack >= 0.0) || keytrack > 1.0) {
        if (error != nullptr) *error = "key tracking must be between 0 and 1";
        return false;
    }
    return true;
}

double modulated_cutoff(const FilterSettings& settings, double envelope01, int midi_note,
                        double sample_rate) noexcept {
    double cutoff = settings.cutoff_hz;
    // Key tracking: full tracking moves the cutoff by the interval from middle C.
    if (settings.keytrack > 0.0) {
        const double semitones = (static_cast<double>(midi_note) - 60.0) * settings.keytrack;
        cutoff *= std::pow(2.0, semitones / 12.0);
    }
    const double envelope = envelope01 < 0.0 ? 0.0 : (envelope01 > 1.0 ? 1.0 : envelope01);
    cutoff += settings.env_amount_hz * envelope;
    const double maximum = sample_rate * kMaxCutoffFraction;
    if (!(cutoff >= kMinCutoffHz)) cutoff = kMinCutoffHz;
    if (cutoff > maximum) cutoff = maximum;
    return cutoff;
}

void Filter::prepare(double sample_rate) noexcept {
    sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
    reset();
    set_cutoff_hz(settings_.cutoff_hz);
}

void Filter::set_settings(const FilterSettings& settings) noexcept {
    settings_ = settings;
    set_cutoff_hz(settings_.cutoff_hz);
}

void Filter::set_cutoff_hz(double hz) noexcept {
    const double maximum = sample_rate_ * kMaxCutoffFraction;
    double cutoff = hz;
    if (!(cutoff >= kMinCutoffHz)) cutoff = kMinCutoffHz;
    if (cutoff > maximum) cutoff = maximum;
    if (cutoff == cutoff_hz_ && g_ > 0.0) return;
    cutoff_hz_ = cutoff;
    update_coefficients();
}

void Filter::update_coefficients() noexcept {
    // Q is 0.707 (Butterworth, -3 dB at the corner) with no resonance and 12 at full
    // resonance: past that the section rings for so long that it is a synth in its own
    // right, which is a different feature.
    const double q = 0.7071 + settings_.resonance * 11.3;
    k_ = 1.0 / q;
    g_ = std::tan(kPi * cutoff_hz_ / sample_rate_);
    a1_ = 1.0 / (1.0 + g_ * (g_ + k_));
    a2_ = g_ * a1_;
    a3_ = g_ * a2_;
}

void Filter::reset() noexcept {
    ic1_ = 0.0;
    ic2_ = 0.0;
}

double Filter::process(double input) noexcept {
    double x = input;
    if (settings_.drive > 0.0) {
        // Soft saturation before the section; the extra gain is what makes drive bite.
        x = std::tanh(x * (1.0 + 8.0 * settings_.drive));
    }
    const double v3 = x - ic2_;
    const double v1 = a1_ * ic1_ + a2_ * v3;
    const double v2 = ic2_ + a2_ * ic1_ + a3_ * v3;
    ic1_ = 2.0 * v1 - ic1_;
    ic2_ = 2.0 * v2 - ic2_;

    switch (settings_.mode) {
        case FilterMode::LowPass: return v2;
        case FilterMode::HighPass: return x - k_ * v1 - v2;
        case FilterMode::BandPass: return v1;
        case FilterMode::Notch: return x - k_ * v1;
    }
    return v2;
}

}  // namespace genesis::voice

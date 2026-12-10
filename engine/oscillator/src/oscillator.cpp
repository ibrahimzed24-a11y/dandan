#include "genesis/oscillator/oscillator.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace genesis::oscillator {
namespace {

constexpr double kPi = 3.141592653589793238462643383279;
constexpr int kDriftBlock = 64;      // samples between drift updates
constexpr double kMaxIncrement = 0.45;

double clamp01(double value) { return value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value); }

// polyBLEP correction around a unit step. t is the phase (0..1) relative to the
// step, dt the phase increment.
double poly_blep(double t, double dt) {
    if (dt <= 0.0) return 0.0;
    if (t < dt) {
        const double x = t / dt;
        return x + x - x * x - 1.0;
    }
    if (t > 1.0 - dt) {
        const double x = (t - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

double wrap01(double value) {
    double out = value - std::floor(value);
    if (!(out >= 0.0) || out >= 1.0) out = 0.0;
    return out;
}

std::uint32_t next_value(std::uint32_t& state) noexcept {
    state = state * 1664525u + 1013904223u;
    return state;
}

}  // namespace

double midi_note_frequency(int note) noexcept {
    return 440.0 * std::pow(2.0, (static_cast<double>(note) - 69.0) / 12.0);
}

std::string scan_mode_name(ScanMode mode) {
    switch (mode) {
        case ScanMode::Static: return "static";
        case ScanMode::Forward: return "forward";
        case ScanMode::PingPong: return "pingpong";
        case ScanMode::Random: return "random";
    }
    return "static";
}

bool parse_scan_mode(std::string_view name, ScanMode* out) {
    if (out == nullptr) return false;
    if (name == "static") { *out = ScanMode::Static; return true; }
    if (name == "forward") { *out = ScanMode::Forward; return true; }
    if (name == "pingpong") { *out = ScanMode::PingPong; return true; }
    if (name == "random") { *out = ScanMode::Random; return true; }
    return false;
}

std::string analog_shape_name(AnalogShape shape) {
    switch (shape) {
        case AnalogShape::Saw: return "saw";
        case AnalogShape::Square: return "square";
        case AnalogShape::Pulse: return "pulse";
        case AnalogShape::Triangle: return "triangle";
    }
    return "saw";
}

bool parse_analog_shape(std::string_view name, AnalogShape* out) {
    if (out == nullptr) return false;
    if (name == "saw") { *out = AnalogShape::Saw; return true; }
    if (name == "square") { *out = AnalogShape::Square; return true; }
    if (name == "pulse") { *out = AnalogShape::Pulse; return true; }
    if (name == "triangle") { *out = AnalogShape::Triangle; return true; }
    return false;
}

bool ScanSettings::validate(std::string* error) const {
    if (!(rate_hz > 0.0) || rate_hz > 100.0) {
        if (error != nullptr) *error = "scan rate must be above 0 and at most 100 Hz";
        return false;
    }
    if (!(depth >= 0.0) || depth > 1.0) {
        if (error != nullptr) *error = "scan depth must be between 0 and 1";
        return false;
    }
    if (!(position >= 0.0) || position > 1.0) {
        if (error != nullptr) *error = "scan position must be between 0 and 1";
        return false;
    }
    return true;
}

// --- WavetableOscillator -------------------------------------------------------

void WavetableOscillator::prepare(double sample_rate) noexcept {
    sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
    update_increment();
    scan_increment_ = scan_.rate_hz / sample_rate_;
    position_ = clamp01(scan_.position);
}

void WavetableOscillator::set_table(const Wavetable* table) noexcept { table_ = table; }

void WavetableOscillator::set_frequency(double hz) noexcept {
    frequency_hz_ = hz;
    update_increment();
}

void WavetableOscillator::set_scan(const ScanSettings& scan) noexcept {
    scan_ = scan;
    scan_increment_ = scan_.rate_hz / sample_rate_;
    position_ = clamp01(scan_.position);
}

void WavetableOscillator::note_on(double phase01) noexcept {
    phase_ = wrap01(phase01);
    scan_phase_ = 0.0;
    held_value_ = static_cast<double>(next_value(random_) >> 8) / 16777216.0;
}

void WavetableOscillator::reset() noexcept {
    phase_ = 0.0;
    scan_phase_ = 0.0;
    position_ = clamp01(scan_.position);
    held_value_ = 0.0;
    random_ = 0x9E3779B9u;
}

void WavetableOscillator::update_increment() noexcept {
    double increment = frequency_hz_ / sample_rate_;
    if (!(increment > 0.0)) increment = 0.0;
    if (increment > kMaxIncrement) increment = kMaxIncrement;
    increment_ = increment;
    mip_level_ = Wavetable::mip_level_for(increment_);
}

double WavetableOscillator::process() noexcept {
    if (table_ == nullptr || table_->empty()) return 0.0;

    if (scan_.mode != ScanMode::Static) {
        scan_phase_ += scan_increment_;
        if (scan_phase_ >= 1.0) {
            scan_phase_ -= std::floor(scan_phase_);
            if (scan_.mode == ScanMode::Random) {
                held_value_ = static_cast<double>(next_value(random_) >> 8) / 16777216.0;
            }
        }
        double sweep = 0.0;
        switch (scan_.mode) {
            case ScanMode::Static: break;
            case ScanMode::Forward: sweep = scan_phase_; break;
            case ScanMode::PingPong:
                sweep = scan_phase_ < 0.5 ? scan_phase_ * 2.0 : 2.0 - scan_phase_ * 2.0;
                break;
            case ScanMode::Random: sweep = held_value_; break;
        }
        position_ = clamp01(scan_.position + scan_.depth * sweep);
    } else {
        position_ = clamp01(scan_.position);
    }

    const double value = table_->sample(phase_, position_, mip_level_);
    phase_ += increment_;
    if (phase_ >= 1.0) phase_ -= std::floor(phase_);
    return value;
}

// --- AnalogOscillator ----------------------------------------------------------

void AnalogOscillator::prepare(double sample_rate) noexcept {
    sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
    set_frequency(frequency_hz_);
}

void AnalogOscillator::set_frequency(double hz) noexcept {
    frequency_hz_ = hz;
    double increment = hz / sample_rate_;
    if (!(increment > 0.0)) increment = 0.0;
    if (increment > kMaxIncrement) increment = kMaxIncrement;
    increment_ = increment;
}

void AnalogOscillator::set_shape(AnalogShape shape) noexcept { shape_ = shape; }

void AnalogOscillator::set_pulse_width(double width) noexcept {
    pulse_width_ = width < 0.05 ? 0.05 : (width > 0.95 ? 0.95 : width);
}

void AnalogOscillator::reset() noexcept {
    phase_ = 0.0;
    triangle_state_ = 0.0;
}

double AnalogOscillator::process() noexcept {
    const double dt = increment_;
    const double t = phase_;
    double value = 0.0;

    switch (shape_) {
        case AnalogShape::Saw:
            value = 2.0 * t - 1.0 - poly_blep(t, dt);
            break;
        case AnalogShape::Square:
        case AnalogShape::Pulse: {
            const double width = shape_ == AnalogShape::Square ? 0.5 : pulse_width_;
            value = t < width ? 1.0 : -1.0;
            value += poly_blep(t, dt);
            const double falling = t - width < 0.0 ? t - width + 1.0 : t - width;
            value -= poly_blep(falling, dt);
            break;
        }
        case AnalogShape::Triangle: {
            // Integrate the band-limited square; the leak is what stops the
            // integrator walking away with DC.
            double square = t < 0.5 ? 1.0 : -1.0;
            square += poly_blep(t, dt);
            const double falling = t - 0.5 < 0.0 ? t + 0.5 : t - 0.5;
            square -= poly_blep(falling, dt);
            // The leak is three times the increment, which lands the integrated
            // square at unit peak around 500 Hz and keeps DC from accumulating.
            triangle_state_ = triangle_state_ + 4.0 * dt * square;
            triangle_state_ *= (1.0 - 3.0 * dt);
            value = triangle_state_;
            break;
        }
    }

    phase_ += dt;
    if (phase_ >= 1.0) phase_ -= std::floor(phase_);
    return value;
}

// --- StackSettings ------------------------------------------------------------

bool StackSettings::validate(std::string* error) const {
    if (!(sample_rate > 0.0)) {
        if (error != nullptr) *error = "sample rate must be positive";
        return false;
    }
    if (unison < 1 || unison > kMaxUnison) {
        if (error != nullptr) *error = "unison must be between 1 and " + std::to_string(kMaxUnison);
        return false;
    }
    if (!(unison_detune_cents >= 0.0) || unison_detune_cents > 100.0) {
        if (error != nullptr) *error = "unison detune must be between 0 and 100 cents";
        return false;
    }
    if (!(unison_spread >= 0.0) || unison_spread > 1.0) {
        if (error != nullptr) *error = "unison spread must be between 0 and 1";
        return false;
    }
    if (!(wavetable_level >= 0.0) || wavetable_level > 2.0 || !(analog_level >= 0.0) ||
        analog_level > 2.0 || !(sub_level >= 0.0) || sub_level > 2.0 || !(noise_level >= 0.0) ||
        noise_level > 2.0) {
        if (error != nullptr) *error = "layer levels must be between 0 and 2";
        return false;
    }
    if (!(drift_cents >= 0.0) || drift_cents > 50.0) {
        if (error != nullptr) *error = "drift must be between 0 and 50 cents";
        return false;
    }
    if (analog_pulse_width < 0.05 || analog_pulse_width > 0.95) {
        if (error != nullptr) *error = "pulse width must be between 0.05 and 0.95";
        return false;
    }
    return scan.validate(error);
}

// --- OscillatorStack ----------------------------------------------------------

double OscillatorStack::detune_ratio(double cents) noexcept {
    return std::pow(2.0, cents / 1200.0);
}

double OscillatorStack::next_random_unit() noexcept {
    return static_cast<double>(next_value(random_) >> 8) / 16777216.0;
}

void OscillatorStack::prepare(const StackSettings& settings, const Wavetable* table) noexcept {
    settings_ = settings;
    table_ = table;
    random_ = settings.seed == 0u ? 1u : settings.seed;

    const double sample_rate = settings_.sample_rate > 0.0 ? settings_.sample_rate : 48000.0;
    const int count = std::clamp(settings_.unison, 1, kMaxUnison);

    // Equal-power pan across the spread, and a per-voice gain that keeps the
    // section's level roughly steady as the voice count changes.
    voice_gain_ = settings_.wavetable_level / std::sqrt(static_cast<double>(count));
    for (int voice = 0; voice < kMaxUnison; ++voice) {
        const double place = count > 1 ? static_cast<double>(voice) / static_cast<double>(count - 1) : 0.5;
        const double pan = 0.5 + (place - 0.5) * settings_.unison_spread;
        pan_left_[voice] = std::cos(pan * kPi * 0.5);
        pan_right_[voice] = std::sin(pan * kPi * 0.5);
        drift_ratio_[voice] = 1.0;

        unison_[voice].prepare(sample_rate);
        unison_[voice].set_table(table_);
        unison_[voice].set_scan(settings_.scan);
    }

    analog_.prepare(sample_rate);
    analog_.set_shape(settings_.analog_shape);
    analog_.set_pulse_width(settings_.analog_pulse_width);
    sub_.prepare(sample_rate);
    sub_.set_shape(AnalogShape::Square);

    drift_countdown_ = 0;
    peak_ = 0.0;
    apply_frequencies();
}

void OscillatorStack::set_table(const Wavetable* table) noexcept {
    table_ = table;
    for (auto& oscillator : unison_) oscillator.set_table(table_);
}

void OscillatorStack::set_frequency(double hz) noexcept {
    frequency_hz_ = hz;
    apply_frequencies();
}

void OscillatorStack::set_scan(const ScanSettings& scan) noexcept {
    settings_.scan = scan;
    for (auto& oscillator : unison_) oscillator.set_scan(scan);
}

void OscillatorStack::apply_frequencies() noexcept {
    const int count = std::clamp(settings_.unison, 1, kMaxUnison);
    for (int voice = 0; voice < count; ++voice) {
        const double place = count > 1 ? static_cast<double>(voice) / static_cast<double>(count - 1) : 0.5;
        const double cents = (place - 0.5) * 2.0 * settings_.unison_detune_cents;
        unison_[voice].set_frequency(frequency_hz_ * detune_ratio(cents) * drift_ratio_[voice]);
    }
    analog_.set_frequency(frequency_hz_ * detune_ratio(settings_.analog_detune_cents) * drift_ratio_[0]);
    sub_.set_frequency(frequency_hz_ * 0.5);
}

void OscillatorStack::update_drift() noexcept {
    if (settings_.drift_cents <= 0.0) {
        for (double& ratio : drift_ratio_) ratio = 1.0;
    } else {
        for (double& ratio : drift_ratio_) {
            const double offset = (next_random_unit() * 2.0 - 1.0) * settings_.drift_cents;
            ratio = detune_ratio(offset);
        }
    }
    apply_frequencies();
}

void OscillatorStack::note_on(double frequency_hz, double velocity01, bool random_phase) noexcept {
    frequency_hz_ = frequency_hz;
    velocity_ = clamp01(velocity01);
    const int count = std::clamp(settings_.unison, 1, kMaxUnison);
    for (int voice = 0; voice < count; ++voice) {
        unison_[voice].note_on(random_phase ? next_random_unit() : 0.0);
    }
    analog_.reset();
    sub_.reset();
    drift_countdown_ = 0;
    apply_frequencies();
}

void OscillatorStack::reset() noexcept {
    for (auto& oscillator : unison_) oscillator.reset();
    analog_.reset();
    sub_.reset();
    peak_ = 0.0;
    for (double& ratio : drift_ratio_) ratio = 1.0;
    drift_countdown_ = 0;
    random_ = settings_.seed == 0u ? 1u : settings_.seed;
}

void OscillatorStack::render(double* left, double* right, int frames) noexcept {
    if (left == nullptr || right == nullptr || frames <= 0) return;
    const int count = std::clamp(settings_.unison, 1, kMaxUnison);
    const bool wavetable_on = settings_.wavetable_on && table_ != nullptr && !table_->empty();
    const double center_gain = 0.70710678118654752;

    for (int frame = 0; frame < frames; ++frame) {
        if (drift_countdown_ <= 0) {
            update_drift();
            drift_countdown_ = kDriftBlock;
        }
        --drift_countdown_;

        double left_sum = 0.0;
        double right_sum = 0.0;

        if (wavetable_on) {
            for (int voice = 0; voice < count; ++voice) {
                const double sample = unison_[voice].process() * voice_gain_;
                left_sum += sample * pan_left_[voice];
                right_sum += sample * pan_right_[voice];
            }
        }

        if (settings_.analog_on) {
            const double sample = analog_.process() * settings_.analog_level * center_gain;
            left_sum += sample;
            right_sum += sample;
        }

        if (settings_.sub_on) {
            const double sample = sub_.process() * settings_.sub_level * center_gain;
            left_sum += sample;
            right_sum += sample;
        }

        if (settings_.noise_on) {
            const double noise_left = next_random_unit() * 2.0 - 1.0;
            const double noise_right = next_random_unit() * 2.0 - 1.0;
            left_sum += noise_left * settings_.noise_level * center_gain;
            right_sum += noise_right * settings_.noise_level * center_gain;
        }

        const double out_left = left_sum * velocity_;
        const double out_right = right_sum * velocity_;
        left[frame] += out_left;
        right[frame] += out_right;

        const double magnitude = std::max(std::fabs(out_left), std::fabs(out_right));
        if (magnitude > peak_) peak_ = magnitude;
    }
}

}  // namespace genesis::oscillator

#include "genesis/dsp/dynamics.hpp"

#include <algorithm>

namespace genesis::dsp {
namespace {

double db_to_linear(double db) noexcept { return std::pow(10.0, db / 20.0); }
double linear_to_db(double value) noexcept { return 20.0 * std::log10(std::max(value, 1e-12)); }

// One-pole coefficient for a time constant in milliseconds.
double time_coefficient(double milliseconds, double sample_rate) noexcept {
    if (milliseconds <= 0.0) {
        return 0.0;   // instant
    }
    return std::exp(-1.0 / (0.001 * milliseconds * sample_rate));
}

bool check_rate(double sample_rate, std::string* error) {
    if (sample_rate < 8000.0 || sample_rate > 384000.0) {
        if (error != nullptr) {
            *error = "sample rate out of range";
        }
        return false;
    }
    return true;
}

}  // namespace

// ------------------------------------------------------------------ compressor

bool CompressorSettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (threshold_db < -80.0 || threshold_db > 0.0) return fail("compressor threshold must be in [-80, 0] dB");
    if (!(ratio >= 1.0) || ratio > 20.0) return fail("compressor ratio must be in [1, 20]");
    if (!(attack_ms >= 0.0) || attack_ms > 500.0) return fail("compressor attack must be in [0, 500] ms");
    if (!(release_ms >= 0.0) || release_ms > 5000.0) return fail("compressor release must be in [0, 5000] ms");
    if (knee_db < 0.0 || knee_db > 40.0) return fail("compressor knee must be in [0, 40] dB");
    if (makeup_db < -40.0 || makeup_db > 40.0) return fail("compressor makeup must be in [-40, 40] dB");
    return true;
}

bool Compressor::configure(const CompressorSettings& settings, double sample_rate, std::string* error) {
    if (!check_rate(sample_rate, error) || !settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    sample_rate_ = sample_rate;
    attack_coefficient_ = time_coefficient(settings.attack_ms, sample_rate);
    release_coefficient_ = time_coefficient(settings.release_ms, sample_rate);
    reset();
    return true;
}

void Compressor::reset() noexcept {
    envelope_db_ = -120.0;
    current_gain_db_ = 0.0;
    gain_reduction_db_ = 0.0;
}

double Compressor::compute_target_db(double input_db) const noexcept {
    const double threshold = settings_.threshold_db;
    const double over = input_db - threshold;
    if (over <= -settings_.knee_db * 0.5) {
        return 0.0;
    }
    if (settings_.knee_db > 0.0 && over < settings_.knee_db * 0.5) {
        // Soft knee: quadratic interpolation between unity and the full ratio.
        const double x = over + settings_.knee_db * 0.5;
        const double compressed = x * x / (2.0 * settings_.knee_db);
        return -(compressed * (1.0 - 1.0 / settings_.ratio));
    }
    return -(over * (1.0 - 1.0 / settings_.ratio));
}

double Compressor::process(double& left, double& right) noexcept {
    const double level = std::max(std::fabs(left), std::fabs(right));
    return process_with_detector(left, right, level);
}

double Compressor::process_with_detector(double& left, double& right, double detector_level) noexcept {
    const double level = std::fabs(detector_level);
    const double level_db = linear_to_db(level);
    // Detector: fast on the way up, slow on the way down.
    const double coefficient = level_db > envelope_db_ ? attack_coefficient_ : release_coefficient_;
    envelope_db_ = coefficient * envelope_db_ + (1.0 - coefficient) * level_db;

    const double target_db = compute_target_db(envelope_db_);
    const double smooth = target_db < current_gain_db_ ? attack_coefficient_ : release_coefficient_;
    current_gain_db_ = smooth * current_gain_db_ + (1.0 - smooth) * target_db;
    gain_reduction_db_ = -current_gain_db_;

    const double gain = db_to_linear(current_gain_db_ + settings_.makeup_db);
    left *= gain;
    right *= gain;
    return gain;
}

// ------------------------------------------------------------------------ gate

bool GateSettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (threshold_db < -100.0 || threshold_db > 0.0) return fail("gate threshold must be in [-100, 0] dB");
    if (attack_ms < 0.0 || attack_ms > 500.0) return fail("gate attack must be in [0, 500] ms");
    if (release_ms < 0.0 || release_ms > 5000.0) return fail("gate release must be in [0, 5000] ms");
    if (range_db < -120.0 || range_db > 0.0) return fail("gate range must be in [-120, 0] dB");
    return true;
}

bool Gate::configure(const GateSettings& settings, double sample_rate, std::string* error) {
    if (!check_rate(sample_rate, error) || !settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    sample_rate_ = sample_rate;
    attack_coefficient_ = time_coefficient(settings.attack_ms, sample_rate);
    release_coefficient_ = time_coefficient(settings.release_ms, sample_rate);
    reset();
    return true;
}

void Gate::reset() noexcept {
    gain_db_ = settings_.range_db;
    open_ = false;
}

double Gate::process(double& left, double& right) noexcept {
    const double level = std::max(std::fabs(left), std::fabs(right));
    const double level_db = linear_to_db(level);
    // A little hysteresis so a signal sitting on the threshold does not chatter.
    if (!open_ && level_db > settings_.threshold_db) {
        open_ = true;
    } else if (open_ && level_db < settings_.threshold_db - 3.0) {
        open_ = false;
    }
    const double target = open_ ? 0.0 : settings_.range_db;
    const double coefficient = target > gain_db_ ? attack_coefficient_ : release_coefficient_;
    gain_db_ = coefficient * gain_db_ + (1.0 - coefficient) * target;
    const double gain = db_to_linear(gain_db_);
    left *= gain;
    right *= gain;
    return gain;
}

// --------------------------------------------------------------------- limiter

bool LimiterSettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ceiling_db < -30.0 || ceiling_db > 0.0) return fail("limiter ceiling must be in [-30, 0] dB");
    if (lookahead_ms < 0.0 || lookahead_ms > 20.0) return fail("limiter lookahead must be in [0, 20] ms");
    if (release_ms < 1.0 || release_ms > 2000.0) return fail("limiter release must be in [1, 2000] ms");
    return true;
}

bool Limiter::configure(const LimiterSettings& settings, double sample_rate, std::string* error) {
    if (!check_rate(sample_rate, error) || !settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    sample_rate_ = sample_rate;
    ceiling_ = db_to_linear(settings.ceiling_db);
    release_coefficient_ = time_coefficient(settings.release_ms, sample_rate);
    const std::size_t frames = static_cast<std::size_t>(std::max(1.0, settings.lookahead_ms * 0.001 * sample_rate));
    delay_left_.assign(frames, 0.0);
    delay_right_.assign(frames, 0.0);
    reset();
    return true;
}

void Limiter::reset() noexcept {
    std::fill(delay_left_.begin(), delay_left_.end(), 0.0);
    std::fill(delay_right_.begin(), delay_right_.end(), 0.0);
    write_ = 0;
    gain_ = 1.0;
    gain_reduction_db_ = 0.0;
}

void Limiter::process(double& left, double& right) noexcept {
    if (delay_left_.empty()) {
        return;
    }
    const double incoming = std::max(std::fabs(left), std::fabs(right));
    const double required = incoming > ceiling_ ? ceiling_ / incoming : 1.0;
    // Attack is the lookahead itself: the gain is pulled down immediately, which
    // is safe because the peak is still in the delay line. Release is slow.
    if (required < gain_) {
        gain_ = required;
    } else {
        gain_ = release_coefficient_ * gain_ + (1.0 - release_coefficient_) * required;
    }
    gain_ = std::min(gain_, 1.0);
    gain_reduction_db_ = -linear_to_db(gain_);

    delay_left_[write_] = left;
    delay_right_[write_] = right;
    left = delay_left_[write_] * gain_;
    right = delay_right_[write_] * gain_;
    write_ = (write_ + 1) % delay_left_.size();
}

// --------------------------------------------------------------------- clipper

bool ClipperSettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (drive_db < 0.0 || drive_db > 36.0) return fail("clipper drive must be in [0, 36] dB");
    if (ceiling_db < -30.0 || ceiling_db > 0.0) return fail("clipper ceiling must be in [-30, 0] dB");
    return true;
}

bool Clipper::configure(const ClipperSettings& settings, std::string* error) {
    if (!settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    drive_ = db_to_linear(settings.drive_db);
    ceiling_ = db_to_linear(settings.ceiling_db);
    reset();
    return true;
}

void Clipper::reset() noexcept { clipped_samples_ = 0; }

double Clipper::shape(double value) const noexcept {
    const double driven = value * drive_;
    if (settings_.kind == ClipKind::Hard) {
        return std::clamp(driven, -ceiling_, ceiling_);
    }
    // Soft: tanh saturates smoothly and never exceeds the ceiling.
    return ceiling_ * std::tanh(driven / ceiling_);
}

void Clipper::process(double& left, double& right) noexcept {
    const double before_left = std::fabs(left * drive_);
    const double before_right = std::fabs(right * drive_);
    left = shape(left);
    right = shape(right);
    if (before_left > ceiling_ || before_right > ceiling_) {
        ++clipped_samples_;
    }
}

}  // namespace genesis::dsp

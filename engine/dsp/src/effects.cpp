#include "genesis/dsp/effects.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::dsp {
namespace {

constexpr double kTwoPi = 6.28318530717958647692;

bool check_rate(double sample_rate, std::string* error) {
    if (sample_rate < 8000.0 || sample_rate > 384000.0) {
        if (error != nullptr) {
            *error = "sample rate out of range";
        }
        return false;
    }
    return true;
}

double db_to_linear(double db) noexcept { return std::pow(10.0, db / 20.0); }

}  // namespace

// -------------------------------------------------------------------- tremolo

bool TremoloSettings::validate(std::string* error) const {
    if (!(rate_hz >= 0.0) || rate_hz > 40.0) {
        if (error != nullptr) {
            *error = "tremolo rate must be in [0, 40] Hz";
        }
        return false;
    }
    if (depth < 0.0 || depth > 1.0) {
        if (error != nullptr) {
            *error = "tremolo depth must be in [0, 1]";
        }
        return false;
    }
    return true;
}

bool Tremolo::configure(const TremoloSettings& settings, double sample_rate, std::string* error) {
    if (!check_rate(sample_rate, error) || !settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    sample_rate_ = sample_rate;
    reset();
    return true;
}

void Tremolo::reset() noexcept {
    phase_ = settings_.phase;
    gain_ = 1.0;
}

void Tremolo::process(double& left, double& right) noexcept {
    const double lfo = 0.5 + 0.5 * std::sin(phase_);
    gain_ = 1.0 - settings_.depth + settings_.depth * lfo;
    left *= gain_;
    right *= gain_;
    phase_ += kTwoPi * settings_.rate_hz / sample_rate_;
    if (phase_ > kTwoPi) {
        phase_ -= kTwoPi;
    }
}

// ------------------------------------------------------- chorus and flanger

bool ModulationSettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (!(rate_hz >= 0.0) || rate_hz > 20.0) return fail("modulation rate must be in [0, 20] Hz");
    if (!(depth_ms > 0.0) || depth_ms > 40.0) return fail("modulation depth must be in (0, 40] ms");
    if (base_ms < 0.0 || base_ms > 100.0) return fail("modulation base delay must be in [0, 100] ms");
    if (feedback < -0.95 || feedback > 0.95) return fail("modulation feedback must be in [-0.95, 0.95]");
    if (wet < 0.0 || wet > 1.0) return fail("modulation wet must be in [0, 1]");
    return true;
}

bool Modulation::configure(const ModulationSettings& settings, double sample_rate, std::string* error) {
    if (!check_rate(sample_rate, error) || !settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    sample_rate_ = sample_rate;
    const double max_ms = settings.base_ms + settings.depth_ms + 2.0;
    const std::size_t frames = static_cast<std::size_t>(std::max(4.0, max_ms * 0.001 * sample_rate));
    line_left_.assign(frames, 0.0);
    line_right_.assign(frames, 0.0);
    min_frames_ = std::max(1.0, (settings.base_ms - settings.depth_ms) * 0.001 * sample_rate);
    span_frames_ = std::max(1.0, 2.0 * settings.depth_ms * 0.001 * sample_rate);
    reset();
    return true;
}

void Modulation::reset() noexcept {
    std::fill(line_left_.begin(), line_left_.end(), 0.0);
    std::fill(line_right_.begin(), line_right_.end(), 0.0);
    write_ = 0;
    phase_ = 0.0;
}

void Modulation::process(double& left, double& right) noexcept {
    if (line_left_.empty()) {
        return;
    }
    const double lfo = 0.5 + 0.5 * std::sin(phase_);
    phase_ += kTwoPi * settings_.rate_hz / sample_rate_;
    if (phase_ > kTwoPi) {
        phase_ -= kTwoPi;
    }
    const double delay = min_frames_ + span_frames_ * lfo;
    const std::size_t size = line_left_.size();
    auto tap = [&](const std::vector<double>& line) {
        const double read_position = static_cast<double>(write_) - delay;
        double wrapped = std::fmod(read_position, static_cast<double>(size));
        if (wrapped < 0.0) {
            wrapped += static_cast<double>(size);
        }
        const std::size_t index = static_cast<std::size_t>(wrapped);
        const std::size_t next = (index + 1) % size;
        const double frac = wrapped - static_cast<double>(index);
        return line[index] * (1.0 - frac) + line[next] * frac;
    };
    const double wet_left = tap(line_left_);
    const double wet_right = tap(line_right_);
    const double dry_left = left;
    const double dry_right = right;
    line_left_[write_] = dry_left + wet_left * settings_.feedback;
    line_right_[write_] = dry_right + wet_right * settings_.feedback;
    write_ = (write_ + 1) % size;
    left = dry_left * (1.0 - settings_.wet) + wet_left * settings_.wet;
    right = dry_right * (1.0 - settings_.wet) + wet_right * settings_.wet;
}

// --------------------------------------------------------------------- phaser

bool PhaserSettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (!(rate_hz >= 0.0) || rate_hz > 20.0) return fail("phaser rate must be in [0, 20] Hz");
    if (stages != 4 && stages != 6 && stages != 8) return fail("phaser stages must be 4, 6 or 8");
    if (depth < 0.0 || depth > 1.0) return fail("phaser depth must be in [0, 1]");
    if (!(centre_hz > 20.0) || centre_hz > 8000.0) return fail("phaser centre must be in (20, 8000] Hz");
    if (feedback < 0.0 || feedback > 0.95) return fail("phaser feedback must be in [0, 0.95]");
    if (wet < 0.0 || wet > 1.0) return fail("phaser wet must be in [0, 1]");
    return true;
}

bool Phaser::configure(const PhaserSettings& settings, double sample_rate, std::string* error) {
    if (!check_rate(sample_rate, error) || !settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    sample_rate_ = sample_rate;
    reset();
    return true;
}

void Phaser::reset() noexcept {
    phase_ = 0.0;
    centre_hz_ = settings_.centre_hz;
    for (auto& coefficient : coefficients_) {
        coefficient[0] = 0.0;
        coefficient[1] = 0.0;
    }
    for (double& value : state_left_) {
        value = 0.0;
    }
    for (double& value : state_right_) {
        value = 0.0;
    }
    feedback_left_ = 0.0;
    feedback_right_ = 0.0;
}

void Phaser::process(double& left, double& right) noexcept {
    // The LFO sweeps the allpass corner across a two-octave span around the
    // centre, which is what makes the notches move.
    const double lfo = 0.5 + 0.5 * std::sin(phase_);
    phase_ += kTwoPi * settings_.rate_hz / sample_rate_;
    if (phase_ > kTwoPi) {
        phase_ -= kTwoPi;
    }
    centre_hz_ = settings_.centre_hz * std::pow(2.0, (lfo * 2.0 - 1.0) * settings_.depth);

    // First-order allpass coefficient for that corner.
    const double tan_value = std::tan(3.14159265358979323846 * std::min(centre_hz_, sample_rate_ * 0.45) / sample_rate_);
    const double a = (tan_value - 1.0) / (tan_value + 1.0);

    double left_value = left + feedback_left_ * settings_.feedback;
    double right_value = right + feedback_right_ * settings_.feedback;
    for (int i = 0; i < settings_.stages; ++i) {
        const double out_left = a * left_value + state_left_[i];
        state_left_[i] = left_value - a * out_left;
        left_value = out_left;
        const double out_right = a * right_value + state_right_[i];
        state_right_[i] = right_value - a * out_right;
        right_value = out_right;
    }
    feedback_left_ = left_value;
    feedback_right_ = right_value;
    // The notch comes from summing the allpass output with the dry signal: where
    // the allpass has turned the phase by 180 degrees the two cancel. A phaser
    // that output the allpass alone would have a flat magnitude and no notches.
    const double notched_left = 0.5 * (left + left_value);
    const double notched_right = 0.5 * (right + right_value);
    left = left * (1.0 - settings_.wet) + notched_left * settings_.wet;
    right = right * (1.0 - settings_.wet) + notched_right * settings_.wet;
}

// ---------------------------------------------------------------- saturation

bool SaturationSettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (drive_db < 0.0 || drive_db > 36.0) return fail("saturation drive must be in [0, 36] dB");
    if (!(tone_hz > 0.0)) return fail("saturation tone must be positive");
    if (mix < 0.0 || mix > 1.0) return fail("saturation mix must be in [0, 1]");
    return true;
}

bool Saturation::configure(const SaturationSettings& settings, double sample_rate, std::string* error) {
    if (!check_rate(sample_rate, error) || !settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    drive_ = db_to_linear(settings.drive_db);
    BiquadSettings tone;
    tone.kind = FilterKind::LowPass;
    tone.frequency_hz = std::min(settings.tone_hz, sample_rate * 0.45);
    tone.q = 0.707;
    if (!tone_left_.configure(tone, sample_rate, error) || !tone_right_.configure(tone, sample_rate, error)) {
        return false;
    }
    reset();
    return true;
}

void Saturation::reset() noexcept {
    tone_left_.reset();
    tone_right_.reset();
}

void Saturation::process(double& left, double& right) noexcept {
    const double dry_left = left;
    const double dry_right = right;
    // tanh is the soft saturator: it bends the top and bottom without a hard
    // corner, so the harmonics it adds are odd and it never exceeds the input.
    const double wet_left = tone_left_.process(std::tanh(dry_left * drive_));
    const double wet_right = tone_right_.process(std::tanh(dry_right * drive_));
    left = dry_left * (1.0 - settings_.mix) + wet_left * settings_.mix;
    right = dry_right * (1.0 - settings_.mix) + wet_right * settings_.mix;
}

// ---------------------------------------------------------------- bitcrusher

bool BitcrusherSettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (bits < 1 || bits > 16) return fail("bitcrusher bits must be in [1, 16]");
    if (downsample < 1 || downsample > 64) return fail("bitcrusher downsample must be in [1, 64]");
    if (mix < 0.0 || mix > 1.0) return fail("bitcrusher mix must be in [0, 1]");
    return true;
}

bool Bitcrusher::configure(const BitcrusherSettings& settings, std::string* error) {
    if (!settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    step_ = 2.0 / std::pow(2.0, static_cast<double>(settings.bits));
    reset();
    return true;
}

void Bitcrusher::reset() noexcept {
    counter_ = 0;
    held_left_ = 0.0;
    held_right_ = 0.0;
}

void Bitcrusher::process(double& left, double& right) noexcept {
    if (counter_ == 0) {
        auto quantise = [this](double value) {
            const double clamped = std::clamp(value, -1.0, 1.0);
            return std::round(clamped / step_) * step_;
        };
        held_left_ = quantise(left);
        held_right_ = quantise(right);
    }
    counter_ = (counter_ + 1) % settings_.downsample;
    left = left * (1.0 - settings_.mix) + held_left_ * settings_.mix;
    right = right * (1.0 - settings_.mix) + held_right_ * settings_.mix;
}

// -------------------------------------------------------------- stereo width

bool StereoWidthSettings::validate(std::string* error) const {
    if (width < 0.0 || width > 4.0) {
        if (error != nullptr) {
            *error = "stereo width must be in [0, 4]";
        }
        return false;
    }
    return true;
}

bool StereoWidth::configure(const StereoWidthSettings& settings, std::string* error) {
    if (!settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    return true;
}

void StereoWidth::process(double& left, double& right) const noexcept {
    if (settings_.mono || settings_.width == 0.0) {
        const double mono = 0.5 * (left + right);
        left = mono;
        right = mono;
    } else {
        const double mid = 0.5 * (left + right);
        const double side = 0.5 * (left - right) * settings_.width;
        left = mid + side;
        right = mid - side;
    }
    if (settings_.invert_left) {
        left = -left;
    }
    if (settings_.invert_right) {
        right = -right;
    }
}

double StereoWidth::correlation(const std::vector<double>& left, const std::vector<double>& right) {
    const std::size_t count = std::min(left.size(), right.size());
    if (count == 0) {
        return 0.0;
    }
    double sum_left = 0.0;
    double sum_right = 0.0;
    double sum_both = 0.0;
    for (std::size_t i = 0; i < count; ++i) {
        sum_left += left[i] * left[i];
        sum_right += right[i] * right[i];
        sum_both += left[i] * right[i];
    }
    const double denominator = std::sqrt(sum_left * sum_right);
    return denominator > 0.0 ? sum_both / denominator : 0.0;
}

}  // namespace genesis::dsp

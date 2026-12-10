#include "genesis/dsp/delay.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::dsp {
namespace {

constexpr double kPi = 3.14159265358979323846;

bool check_rate(double sample_rate, std::string* error) {
    if (sample_rate < 8000.0 || sample_rate > 384000.0) {
        if (error != nullptr) {
            *error = "sample rate out of range";
        }
        return false;
    }
    return true;
}

std::size_t frames_for(double milliseconds, double sample_rate) {
    return static_cast<std::size_t>(std::max(1.0, std::round(milliseconds * 0.001 * sample_rate)));
}

}  // namespace

double synced_ms(double bpm, int division, bool dotted, bool triplet) {
    if (bpm <= 0.0 || division <= 0) {
        return 0.0;
    }
    const double beat_ms = 60000.0 / bpm;
    double value = beat_ms * 4.0 / static_cast<double>(division);
    if (dotted) {
        value *= 1.5;
    }
    if (triplet) {
        value *= 2.0 / 3.0;
    }
    return value;
}

bool DelaySettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (left_ms <= 0.0 || left_ms > 5000.0) return fail("delay left time must be in (0, 5000] ms");
    if (right_ms <= 0.0 || right_ms > 5000.0) return fail("delay right time must be in (0, 5000] ms");
    if (feedback < 0.0 || feedback > 0.95) return fail("delay feedback must be in [0, 0.95]");
    if (wet < 0.0 || wet > 1.0) return fail("delay wet must be in [0, 1]");
    if (!(damping_hz > 0.0)) return fail("delay damping must be positive");
    return true;
}

bool StereoDelay::configure(const DelaySettings& settings, double sample_rate, std::string* error) {
    if (!check_rate(sample_rate, error) || !settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    left_frames_ = frames_for(settings.left_ms, sample_rate);
    right_frames_ = frames_for(settings.right_ms, sample_rate);
    left_.assign(left_frames_, 0.0);
    right_.assign(right_frames_, 0.0);

    BiquadSettings damp;
    damp.kind = FilterKind::LowPass;
    damp.frequency_hz = std::min(settings.damping_hz, sample_rate * 0.45);
    damp.q = 0.707;
    if (!damp_left_.configure(damp, sample_rate, error) || !damp_right_.configure(damp, sample_rate, error)) {
        return false;
    }
    reset();
    return true;
}

void StereoDelay::reset() noexcept {
    std::fill(left_.begin(), left_.end(), 0.0);
    std::fill(right_.begin(), right_.end(), 0.0);
    write_ = 0;
    damp_left_.reset();
    damp_right_.reset();
}

void StereoDelay::process(double& left, double& right) noexcept {
    if (left_.empty() || right_.empty()) {
        return;
    }
    const std::size_t left_read = (write_ + left_.size() - left_frames_ % left_.size()) % left_.size();
    const std::size_t right_read = (write_ + right_.size() - right_frames_ % right_.size()) % right_.size();
    const double left_tap = left_[left_read];
    const double right_tap = right_[right_read];

    const double dry_left = left;
    const double dry_right = right;

    if (settings_.mode == DelayMode::PingPong) {
        // Each side feeds the other, so the echoes alternate across the stereo
        // field instead of repeating in place.
        left_[write_] = damp_left_.process(dry_left + right_tap * settings_.feedback);
        right_[write_] = damp_right_.process(dry_right + left_tap * settings_.feedback);
        // The taps cross over, so the first echo of a left-hand signal is heard
        // on the right.
        left = dry_left * (1.0 - settings_.wet) + right_tap * settings_.wet;
        right = dry_right * (1.0 - settings_.wet) + left_tap * settings_.wet;
    } else {
        left_[write_] = damp_left_.process(dry_left + left_tap * settings_.feedback);
        right_[write_] = damp_right_.process(dry_right + right_tap * settings_.feedback);
        left = dry_left * (1.0 - settings_.wet) + left_tap * settings_.wet;
        right = dry_right * (1.0 - settings_.wet) + right_tap * settings_.wet;
    }
    write_ = (write_ + 1) % left_.size();
    if (write_ >= right_.size()) {
        write_ = 0;
    }
}

bool ReverbSettings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (pre_delay_ms < 0.0 || pre_delay_ms > 200.0) return fail("reverb pre-delay must be in [0, 200] ms");
    if (!(decay_seconds > 0.05) || decay_seconds > 20.0) return fail("reverb decay must be in (0.05, 20] s");
    if (size < 0.0 || size > 1.0) return fail("reverb size must be in [0, 1]");
    if (!(damping_hz > 0.0)) return fail("reverb damping must be positive");
    if (diffusion < 0.0 || diffusion > 1.0) return fail("reverb diffusion must be in [0, 1]");
    if (wet < 0.0 || wet > 1.0) return fail("reverb wet must be in [0, 1]");
    return true;
}

bool Reverb::configure(const ReverbSettings& settings, double sample_rate, std::string* error) {
    if (!check_rate(sample_rate, error) || !settings.validate(error)) {
        return false;
    }
    settings_ = settings;
    sample_rate_ = sample_rate;

    // Four prime-ish lengths spread across the spectrum, scaled by size. A larger
    // size means longer lines, which is what makes a hall out of a room.
    const double scale = 0.4 + 0.6 * settings.size;
    const double base_ms[4] = {29.7, 37.1, 41.3, 47.9};
    for (int i = 0; i < 4; ++i) {
        const std::size_t length = frames_for(base_ms[i] * scale * 4.0, sample_rate);
        lengths_[i] = length;
        lines_[i].assign(length, 0.0);
        write_[i] = 0;
        // Feedback from the requested RT60: g = 10^(-3 * length / (RT60 * fs)).
        const double loop_seconds = static_cast<double>(length) / sample_rate;
        feedback_[i] = std::pow(10.0, -3.0 * loop_seconds / settings.decay_seconds);
        feedback_[i] = std::min(feedback_[i], 0.995);

        BiquadSettings damp;
        damp.kind = FilterKind::LowPass;
        damp.frequency_hz = std::min(settings.damping_hz, sample_rate * 0.45);
        damp.q = 0.707;
        if (!damp_[i].configure(damp, sample_rate, error)) {
            return false;
        }
    }
    allpass_gain_ = std::clamp(settings.diffusion * 0.7, 0.0, 0.7);
    pre_left_.assign(frames_for(settings.pre_delay_ms, sample_rate), 0.0);
    pre_right_.assign(frames_for(settings.pre_delay_ms, sample_rate), 0.0);
    reset();
    return true;
}

void Reverb::reset() noexcept {
    for (int i = 0; i < 4; ++i) {
        std::fill(lines_[i].begin(), lines_[i].end(), 0.0);
        write_[i] = 0;
        damp_[i].reset();
    }
    std::fill(pre_left_.begin(), pre_left_.end(), 0.0);
    std::fill(pre_right_.begin(), pre_right_.end(), 0.0);
    pre_write_ = 0;
    allpass_state_[0] = 0.0;
    allpass_state_[1] = 0.0;
}

std::size_t Reverb::tail_frames() const noexcept {
    return static_cast<std::size_t>(settings_.decay_seconds * sample_rate_);
}

void Reverb::process(double& left, double& right) noexcept {
    if (lines_[0].empty()) {
        return;
    }
    const double dry_left = left;
    const double dry_right = right;

    // Pre-delay first, so the early reflections arrive late enough to read as a
    // space rather than as part of the attack.
    double delayed_left = dry_left;
    double delayed_right = dry_right;
    if (!pre_left_.empty()) {
        delayed_left = pre_left_[pre_write_];
        delayed_right = pre_right_[pre_write_];
        pre_left_[pre_write_] = dry_left;
        pre_right_[pre_write_] = dry_right;
        pre_write_ = (pre_write_ + 1) % pre_left_.size();
    }

    // Simple diffusion on the input, then the feedback network.
    const double diffused_left = delayed_left + allpass_gain_ * allpass_state_[0];
    allpass_state_[0] = delayed_left - allpass_gain_ * diffused_left;
    const double diffused_right = delayed_right + allpass_gain_ * allpass_state_[1];
    allpass_state_[1] = delayed_right - allpass_gain_ * diffused_right;

    double taps[4];
    for (int i = 0; i < 4; ++i) {
        taps[i] = lines_[i][write_[i]];
    }
    // A Hadamard mix keeps the four lines from decaying as four separate echoes.
    const double mixed[4] = {(taps[0] + taps[1] + taps[2] + taps[3]) * 0.5,
                             (taps[0] - taps[1] + taps[2] - taps[3]) * 0.5,
                             (taps[0] + taps[1] - taps[2] - taps[3]) * 0.5,
                             (taps[0] - taps[1] - taps[2] + taps[3]) * 0.5};
    for (int i = 0; i < 4; ++i) {
        const double input = (i < 2 ? diffused_left : diffused_right);
        lines_[i][write_[i]] = damp_[i].process(input * 0.5 + mixed[i] * feedback_[i]);
        write_[i] = (write_[i] + 1) % lengths_[i];
    }

    const double wet_left = (taps[0] + taps[2]) * 0.5;
    const double wet_right = (taps[1] + taps[3]) * 0.5;
    left = dry_left * (1.0 - settings_.wet) + wet_left * settings_.wet;
    right = dry_right * (1.0 - settings_.wet) + wet_right * settings_.wet;
}

}  // namespace genesis::dsp

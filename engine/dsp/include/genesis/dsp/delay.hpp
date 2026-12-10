// Time-based effects: a stereo delay with tempo sync and a reverb built from a
// feedback delay network.
//
// Both are delay lines at heart, so they share the same rule: the buffer is
// allocated when the effect is configured and never touched again, which keeps
// the sample path free of allocation.
#pragma once

#include "genesis/dsp/biquad.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace genesis::dsp {

enum class DelayMode { Stereo = 0, PingPong };

struct DelaySettings {
    DelayMode mode = DelayMode::Stereo;
    double left_ms = 250.0;
    double right_ms = 375.0;
    double feedback = 0.35;      // 0..0.95
    double wet = 0.3;            // 0..1
    double damping_hz = 8000.0;  // low-pass in the feedback path, tape-style
    bool validate(std::string* error) const;
};

// Tempo sync: a note division as a multiple of a beat. 4 = quarter note,
// 8 = eighth, 8 with dotted, 3 = triplet eighth.
double synced_ms(double bpm, int division, bool dotted, bool triplet);

class StereoDelay {
public:
    bool configure(const DelaySettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    void process(double& left, double& right) noexcept;
    std::size_t left_frames() const noexcept { return left_.size(); }
    std::size_t right_frames() const noexcept { return right_.size(); }

private:
    DelaySettings settings_;

public:
    const DelaySettings& settings() const noexcept { return settings_; }

private:
    std::vector<double> left_;
    std::vector<double> right_;
    std::size_t write_ = 0;
    std::size_t left_frames_ = 0;
    std::size_t right_frames_ = 0;
    Biquad damp_left_;
    Biquad damp_right_;
};

struct ReverbSettings {
    double pre_delay_ms = 10.0;
    double decay_seconds = 1.8;   // time to fall 60 dB
    double size = 0.6;            // 0..1, scales the delay lengths
    double damping_hz = 6000.0;   // high-frequency absorption
    double diffusion = 0.7;       // 0..1, allpass gain
    double wet = 0.25;
    bool validate(std::string* error) const;
};

// A four-line feedback delay network with damping and allpass diffusion. One
// algorithm, three settings: a small room, a long hall and a plate differ in
// size, decay and damping rather than in a separate code path.
class Reverb {
public:
    bool configure(const ReverbSettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    void process(double& left, double& right) noexcept;
    std::size_t tail_frames() const noexcept;

private:
    ReverbSettings settings_;

public:
    const ReverbSettings& settings() const noexcept { return settings_; }

private:
    double sample_rate_ = 48000.0;
    std::vector<double> lines_[4];
    std::size_t lengths_[4] = {0, 0, 0, 0};
    std::size_t write_[4] = {0, 0, 0, 0};
    double feedback_[4] = {0.0, 0.0, 0.0, 0.0};
    Biquad damp_[4];
    std::vector<double> pre_left_;
    std::vector<double> pre_right_;
    std::size_t pre_write_ = 0;
    double allpass_state_[2] = {0.0, 0.0};
    double allpass_gain_ = 0.5;
};

}  // namespace genesis::dsp

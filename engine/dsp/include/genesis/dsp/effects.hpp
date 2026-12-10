// Modulation, saturation and stereo utility.
//
// Every effect here is one small fixed-cost processor with the same shape:
// configure() off the sample path, process() on it, and no allocation once
// configured. Rate-based effects take their LFO rate in Hz so they can be
// tempo-synced by the caller.
#pragma once

#include "genesis/dsp/biquad.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace genesis::dsp {

struct TremoloSettings {
    double rate_hz = 4.0;
    double depth = 0.5;      // 0..1
    double phase = 0.0;      // radians, for a stereo pair in quadrature
    bool validate(std::string* error) const;
};

class Tremolo {
public:
    bool configure(const TremoloSettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    void process(double& left, double& right) noexcept;
    double current_gain() const noexcept { return gain_; }

private:
    TremoloSettings settings_;

public:
    const TremoloSettings& settings() const noexcept { return settings_; }

private:
    double sample_rate_ = 48000.0;
    double phase_ = 0.0;
    double gain_ = 1.0;
};

enum class ModulationKind { Chorus = 0, Flanger };

struct ModulationSettings {
    ModulationKind kind = ModulationKind::Chorus;
    double rate_hz = 0.6;
    double depth_ms = 3.0;
    double base_ms = 12.0;   // chorus sits later than a flanger
    double feedback = 0.0;
    double wet = 0.5;
    bool validate(std::string* error) const;
};

// Chorus and flanger are the same delay line with a different base delay and
// feedback, which is why they share one class.
class Modulation {
public:
    bool configure(const ModulationSettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    void process(double& left, double& right) noexcept;

private:
    ModulationSettings settings_;

public:
    const ModulationSettings& settings() const noexcept { return settings_; }

private:
    double sample_rate_ = 48000.0;
    double phase_ = 0.0;
    std::vector<double> line_left_;
    std::vector<double> line_right_;
    std::size_t write_ = 0;
    double min_frames_ = 1.0;
    double span_frames_ = 1.0;
};

struct PhaserSettings {
    double rate_hz = 0.4;
    int stages = 4;         // 4 or 6 allpass stages
    double depth = 0.7;     // how far the notch sweeps
    double centre_hz = 600.0;
    double feedback = 0.2;
    double wet = 0.5;
    bool validate(std::string* error) const;
};

class Phaser {
public:
    bool configure(const PhaserSettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    void process(double& left, double& right) noexcept;
    // Where the notches are right now, for a display or a test.
    double current_centre_hz() const noexcept { return centre_hz_; }

private:
    PhaserSettings settings_;

public:
    const PhaserSettings& settings() const noexcept { return settings_; }

private:
    double sample_rate_ = 48000.0;
    double phase_ = 0.0;
    double centre_hz_ = 600.0;
    double coefficients_[8][2] = {{0.0, 0.0}};
    double state_left_[8] = {0.0};
    double state_right_[8] = {0.0};
    double feedback_left_ = 0.0;
    double feedback_right_ = 0.0;
};

struct SaturationSettings {
    double drive_db = 6.0;
    double tone_hz = 12000.0;   // post-saturation low-pass
    double mix = 1.0;
    bool validate(std::string* error) const;
};

class Saturation {
public:
    bool configure(const SaturationSettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    void process(double& left, double& right) noexcept;

private:
    SaturationSettings settings_;

public:
    const SaturationSettings& settings() const noexcept { return settings_; }

private:
    double drive_ = 1.0;
    Biquad tone_left_;
    Biquad tone_right_;
};

struct BitcrusherSettings {
    int bits = 8;         // 1..16
    int downsample = 2;   // hold each sample this many frames
    double mix = 1.0;
    bool validate(std::string* error) const;
};

class Bitcrusher {
public:
    bool configure(const BitcrusherSettings& settings, std::string* error = nullptr);
    void reset() noexcept;
    void process(double& left, double& right) noexcept;

private:
    BitcrusherSettings settings_;

public:
    const BitcrusherSettings& settings() const noexcept { return settings_; }

private:
    double step_ = 1.0;
    int counter_ = 0;
    double held_left_ = 0.0;
    double held_right_ = 0.0;
};

// Mid/side utility: width, mono sum and polarity. One place, because every one
// of them is a different mix of mid and side.
struct StereoWidthSettings {
    double width = 1.0;      // 0 = mono, 1 = as recorded, 2 = wide
    bool invert_left = false;
    bool invert_right = false;
    bool mono = false;
    bool validate(std::string* error) const;
};

class StereoWidth {
public:
    bool configure(const StereoWidthSettings& settings, std::string* error = nullptr);
    void process(double& left, double& right) const noexcept;
    // Correlation of the two channels: +1 mono, 0 uncorrelated, -1 anti-phase.
    static double correlation(const std::vector<double>& left, const std::vector<double>& right);

private:
    StereoWidthSettings settings_;
};

}  // namespace genesis::dsp

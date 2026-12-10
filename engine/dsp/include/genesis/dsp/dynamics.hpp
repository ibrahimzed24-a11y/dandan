// Dynamics: compressor, gate, limiter and clipper.
//
// All of them work on linear gain, not on the audio, so the same detector code
// serves mono and stereo and the two channels keep their stereo image: the
// detector reads the louder channel and one gain is applied to both.
//
// Attack and release are one-pole time constants in milliseconds, which is what
// a knob says; the tests measure how long the gain actually takes to move.
#pragma once

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace genesis::dsp {

struct CompressorSettings {
    double threshold_db = -18.0;
    double ratio = 4.0;         // 1..20, 1 = no compression
    double attack_ms = 10.0;
    double release_ms = 120.0;
    double knee_db = 6.0;       // soft knee width, 0 = hard knee
    double makeup_db = 0.0;
    bool validate(std::string* error) const;
};

class Compressor {
public:
    bool configure(const CompressorSettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    // Processes one frame; returns the gain applied so a caller can meter it.
    double process(double& left, double& right) noexcept;

    // The same compressor with its detector reading a different signal, which is
    // what a sidechain is: the gain follows the key input, not the audio it is
    // applied to. `detector_level` is the key's level for this frame.
    double process_with_detector(double& left, double& right, double detector_level) noexcept;
    double gain_reduction_db() const noexcept { return gain_reduction_db_; }
    const CompressorSettings& settings() const noexcept { return settings_; }

private:
    double compute_target_db(double input_db) const noexcept;
    CompressorSettings settings_;
    double sample_rate_ = 48000.0;
    double attack_coefficient_ = 0.0;
    double release_coefficient_ = 0.0;
    double envelope_db_ = 0.0;      // detected level, dB
    double current_gain_db_ = 0.0;  // applied gain, dB
    double gain_reduction_db_ = 0.0;
};

struct GateSettings {
    double threshold_db = -50.0;
    double attack_ms = 1.0;
    double release_ms = 120.0;
    double range_db = -60.0;    // how far below unity a closed gate sits
    bool validate(std::string* error) const;
};

class Gate {
public:
    bool configure(const GateSettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    double process(double& left, double& right) noexcept;
    bool is_open() const noexcept { return open_; }
    double gain_db() const noexcept { return gain_db_; }
    const GateSettings& settings() const noexcept { return settings_; }

private:
    GateSettings settings_;
    double sample_rate_ = 48000.0;
    double attack_coefficient_ = 0.0;
    double release_coefficient_ = 0.0;
    double gain_db_ = 0.0;
    bool open_ = false;
};

struct LimiterSettings {
    double ceiling_db = -0.3;
    double lookahead_ms = 2.0;
    double release_ms = 80.0;
    bool validate(std::string* error) const;
};

// A lookahead peak limiter: the delay line lets the gain come down before the
// peak arrives, so the ceiling is actually held instead of being overshot.
class Limiter {
public:
    bool configure(const LimiterSettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    void process(double& left, double& right) noexcept;
    double gain_reduction_db() const noexcept { return gain_reduction_db_; }
    std::size_t lookahead_frames() const noexcept { return delay_left_.size(); }
    const LimiterSettings& settings() const noexcept { return settings_; }

private:
    LimiterSettings settings_;
    double sample_rate_ = 48000.0;
    double ceiling_ = 1.0;
    double release_coefficient_ = 0.0;
    double gain_ = 1.0;
    double gain_reduction_db_ = 0.0;
    std::vector<double> delay_left_;
    std::vector<double> delay_right_;
    std::size_t write_ = 0;
};

enum class ClipKind { Hard = 0, Soft };

struct ClipperSettings {
    ClipKind kind = ClipKind::Soft;
    double drive_db = 0.0;
    double ceiling_db = -0.3;
    bool validate(std::string* error) const;
};

class Clipper {
public:
    bool configure(const ClipperSettings& settings, std::string* error = nullptr);
    void reset() noexcept;
    void process(double& left, double& right) noexcept;
    std::size_t clipped_samples() const noexcept { return clipped_samples_; }
    const ClipperSettings& settings() const noexcept { return settings_; }

private:
    double shape(double value) const noexcept;
    ClipperSettings settings_;
    double drive_ = 1.0;
    double ceiling_ = 1.0;
    std::size_t clipped_samples_ = 0;
};

}  // namespace genesis::dsp

// Loudness measurement to the standard broadcasters and mastering rooms use:
// ITU-R BS.1770 / EBU R128.
//
// The signal is K-weighted (a high shelf and a high pass, which is the ear's
// sensitivity approximated by two biquads), squared and averaged over 400 ms blocks
// with 75% overlap, and the integrated loudness gates out quiet blocks the way the
// standard does: anything under -70 LUFS is ignored, and anything more than 10 LU
// below the ungated mean is ignored as well. The result is LUFS, where a full-scale
// 1 kHz sine reads -3.01.
//
// The biquads are the published K-weighting shapes approximated with RBJ sections at
// 1681.97 Hz (shelf, +4 dB) and 38.13 Hz (high pass). That is the standard recipe, and
// the test measures a 1 kHz sine at 0 dBFS against the standard's -3.01 LUFS.
#pragma once

#include <cmath>
#include <cstddef>

#include <cstddef>
#include <string>
#include <vector>

namespace genesis::dsp {

// One K-weighting section, direct form I.
struct KSection {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    void reset() noexcept { x1 = x2 = y1 = y2 = 0.0; }
    double process(double x) noexcept;
};

class LoudnessMeter {
public:
    bool configure(double sample_rate, std::string* error = nullptr);
    void reset() noexcept;

    // Feeds interleaved-free mono frames. Channels are summed with equal weight, which
    // is what the standard does for stereo.
    void process(const float* left, const float* right, std::size_t frames) noexcept;
    void process(const double* left, const double* right, std::size_t frames) noexcept;

    // Momentary loudness of the most recent complete block, in LUFS.
    double momentary_lufs() const noexcept;

    // Integrated loudness of everything fed since reset, gated as the standard says.
    // Returns -inf when every block was gated out (nothing loud enough was played).
    double integrated_lufs() const noexcept;

    std::size_t blocks() const noexcept { return blocks_; }

private:
    void finish_block() noexcept;

    // One filter state per channel: interleaving both channels through one state would
    // filter a different signal than either channel carries.
    KSection shelf_[2];
    KSection high_pass_[2];
    double sample_rate_ = 48000.0;
    std::size_t block_frames_ = 19200;   // 400 ms
    std::size_t hop_frames_ = 4800;      // 100 ms: 75% overlap
    std::vector<double> ring_;         // the last 400 ms of weighted samples
    std::size_t ring_pos_ = 0;
    std::size_t since_block_ = 0;
    double last_block_lufs_ = -1000.0;
    std::size_t blocks_ = 0;
    std::vector<double> block_loudness_;   // one entry per completed block, in LUFS
    bool ready_ = false;
};

// LUFS from a mean-square value: -0.691 + 10 * log10(mean_square).
double lufs_from_mean_square(double mean_square) noexcept;

}  // namespace genesis::dsp

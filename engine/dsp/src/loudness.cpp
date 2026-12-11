#include "genesis/dsp/loudness.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::dsp {

namespace {

bool fail(std::string* error, const std::string& message) {
    if (error != nullptr) *error = message;
    return false;
}

}  // namespace

double KSection::process(double x) noexcept {
    const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1;
    x1 = x;
    y2 = y1;
    y1 = y;
    return y;
}

double lufs_from_mean_square(double mean_square) noexcept {
    if (!(mean_square > 0.0)) return -1000.0;
    return -0.691 + 10.0 * std::log10(mean_square);
}

bool LoudnessMeter::configure(double sample_rate, std::string* error) {
    ready_ = false;
    if (sample_rate < 8000.0 || sample_rate > 384000.0) {
        return fail(error, "loudness sample rate must be 8..384 kHz");
    }
    sample_rate_ = sample_rate;
    block_frames_ = static_cast<std::size_t>(std::llround(sample_rate * 0.4));
    hop_frames_ = static_cast<std::size_t>(std::llround(sample_rate * 0.1));
    if (block_frames_ == 0 || hop_frames_ == 0) {
        return fail(error, "loudness block size came out zero");
    }
    if (std::abs(sample_rate - 48000.0) > 1e-6) {
        return fail(error, "loudness: only 48 kHz is calibrated; the BS.1770 coefficients here are 48 kHz");
    }
    for (int channel = 0; channel < 2; ++channel) {
        shelf_[channel] = KSection{1.53512485958697, -2.69169618940638, 1.19839281085285,
                                   -1.69065929318241, 0.73248077421585};
        high_pass_[channel] = KSection{1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621};
    }
    ring_.assign(block_frames_, 0.0);
    reset();
    ready_ = true;
    return true;
}

void LoudnessMeter::reset() noexcept {
    for (int channel = 0; channel < 2; ++channel) {
        shelf_[channel].reset();
        high_pass_[channel].reset();
    }
    std::fill(ring_.begin(), ring_.end(), 0.0);
    ring_pos_ = 0;
    since_block_ = 0;
    last_block_lufs_ = -1000.0;
    blocks_ = 0;
    block_loudness_.clear();
}

void LoudnessMeter::finish_block() noexcept {
    // The block is the whole ring: the last 400 ms, evaluated every 100 ms. Each ring
    // entry is already the sample's energy (both channels), so it is summed, not squared
    // again.
    double sum = 0.0;
    for (const double energy : ring_) sum += energy;
    last_block_lufs_ = lufs_from_mean_square(sum / static_cast<double>(ring_.size()));
    block_loudness_.push_back(last_block_lufs_);
    ++blocks_;
}

void LoudnessMeter::process(const float* left, const float* right, std::size_t frames) noexcept {
    if (!ready_ || frames == 0) return;
    for (std::size_t i = 0; i < frames; ++i) {
        const double l = left != nullptr ? static_cast<double>(left[i]) : 0.0;
        const double r = right != nullptr ? static_cast<double>(right[i]) : 0.0;
        // The standard sums the channels' mean squares, not their samples: adding the
        // signals first and squaring after would count a shared sine twice.
        const double wl = high_pass_[0].process(shelf_[0].process(l));
        const double wr = high_pass_[1].process(shelf_[1].process(r));
        ring_[ring_pos_] = wl * wl + wr * wr;
        ring_pos_ = (ring_pos_ + 1) % ring_.size();
        ++since_block_;
        if (since_block_ >= hop_frames_) {
            since_block_ = 0;
            finish_block();
        }
    }
}

void LoudnessMeter::process(const double* left, const double* right, std::size_t frames) noexcept {
    if (!ready_ || frames == 0) return;
    for (std::size_t i = 0; i < frames; ++i) {
        const double l = left != nullptr ? left[i] : 0.0;
        const double r = right != nullptr ? right[i] : 0.0;
        const double wl = high_pass_[0].process(shelf_[0].process(l));
        const double wr = high_pass_[1].process(shelf_[1].process(r));
        ring_[ring_pos_] = wl * wl + wr * wr;
        ring_pos_ = (ring_pos_ + 1) % ring_.size();
        ++since_block_;
        if (since_block_ >= hop_frames_) {
            since_block_ = 0;
            finish_block();
        }
    }
}

double LoudnessMeter::momentary_lufs() const noexcept {
    return last_block_lufs_;
}

double LoudnessMeter::integrated_lufs() const noexcept {
    if (block_loudness_.empty()) return -1000.0;
    // Gate 1: absolute, -70 LUFS.
    double sum = 0.0;
    std::size_t counted = 0;
    for (const double value : block_loudness_) {
        if (value <= -70.0) continue;
        sum += std::pow(10.0, (value + 0.691) / 10.0);
        ++counted;
    }
    if (counted == 0) return -1000.0;
    const double ungated = lufs_from_mean_square(sum / static_cast<double>(counted));
    // Gate 2: relative, 10 LU below the ungated loudness.
    const double threshold = ungated - 10.0;
    sum = 0.0;
    counted = 0;
    for (const double value : block_loudness_) {
        if (value <= -70.0 || value <= threshold) continue;
        sum += std::pow(10.0, (value + 0.691) / 10.0);
        ++counted;
    }
    if (counted == 0) return -1000.0;
    return lufs_from_mean_square(sum / static_cast<double>(counted));
}

}  // namespace genesis::dsp

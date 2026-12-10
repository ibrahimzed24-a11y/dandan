#include "genesis/dsp/chain.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::dsp {
namespace {

void apply(Effect& effect, double& left, double& right) {
    std::visit(
        [&](auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Biquad>) {
                left = value.process(left);
                right = value.process(right);
            } else if constexpr (std::is_same_v<T, FilterCascade>) {
                left = value.process(left);
                right = value.process(right);
            } else if constexpr (std::is_same_v<T, StereoWidth>) {
                value.process(left, right);
            } else {
                value.process(left, right);
            }
        },
        effect);
}

}  // namespace

void run_effect(Effect& effect, double& left, double& right) noexcept { apply(effect, left, right); }

void run_effect_with_detector(Effect& effect, double& left, double& right, double detector_level) noexcept {
    std::visit(
        [&](auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Compressor>) {
                value.process_with_detector(left, right, detector_level);
            } else {
                apply(effect, left, right);
            }
        },
        effect);
}

bool Chain::move(std::size_t from, std::size_t to) {
    if (from >= slots_.size() || to >= slots_.size()) {
        return false;
    }
    if (from == to) {
        return true;
    }
    Slot moved = std::move(slots_[from]);
    slots_.erase(slots_.begin() + static_cast<std::ptrdiff_t>(from));
    slots_.insert(slots_.begin() + static_cast<std::ptrdiff_t>(to), std::move(moved));
    return true;
}

bool Chain::remove(std::size_t index) {
    if (index >= slots_.size()) {
        return false;
    }
    slots_.erase(slots_.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

void Chain::process(double& left, double& right) noexcept {
    for (auto& slot : slots_) {
        if (slot.bypassed) {
            continue;
        }
        apply(slot.effect, left, right);
    }
}

void Chain::reset() noexcept {
    for (auto& slot : slots_) {
        std::visit(
            [](auto& value) {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, StereoWidth>) {
                    (void)value;
                } else {
                    value.reset();
                }
            },
            slot.effect);
    }
}

void Meter::reset() noexcept {
    peak_ = 0.0;
    sum_squares_ = 0.0;
    sum_both_ = 0.0;
    sum_left_ = 0.0;
    sum_right_ = 0.0;
    frames_ = 0;
    clip_count_ = 0;
}

void Meter::process(double left, double right) noexcept {
    const double level = std::max(std::fabs(left), std::fabs(right));
    peak_ = std::max(peak_, level);
    sum_squares_ += 0.5 * (left * left + right * right);
    sum_both_ += left * right;
    sum_left_ += left * left;
    sum_right_ += right * right;
    ++frames_;
    if (level > 1.0) {
        ++clip_count_;
    }
}

void Meter::process(const std::vector<double>& left, const std::vector<double>& right) noexcept {
    const std::size_t count = std::min(left.size(), right.size());
    for (std::size_t i = 0; i < count; ++i) {
        process(left[i], right[i]);
    }
}

double Meter::peak_db() const noexcept { return 20.0 * std::log10(std::max(peak_, 1e-12)); }

double Meter::rms_db() const noexcept {
    if (frames_ == 0) {
        return -240.0;
    }
    const double mean = sum_squares_ / static_cast<double>(frames_);
    return 10.0 * std::log10(std::max(mean, 1e-24));
}

double Meter::correlation() const noexcept {
    const double denominator = std::sqrt(sum_left_ * sum_right_);
    return denominator > 0.0 ? sum_both_ / denominator : 0.0;
}

}  // namespace genesis::dsp

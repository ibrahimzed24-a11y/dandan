#include "genesis/dsp/true_peak.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace genesis::dsp {

namespace {

constexpr int kHalfTaps = 12;   // 24 taps around each interpolated point
constexpr int kPhases = 4;      // 4x oversampling

double sinc(double x) {
    if (std::abs(x) < 1e-12) return 1.0;
    const double pi_x = 3.14159265358979323846 * x;
    return std::sin(pi_x) / pi_x;
}

// Hann-windowed sinc evaluated at one fractional offset, normalised so a constant
// signal interpolates to itself.
struct PhaseKernel {
    double taps[2 * kHalfTaps + 1]{};
    void build(int phase) {
        const double frac = static_cast<double>(phase) / static_cast<double>(kPhases);
        double sum = 0.0;
        for (int k = -kHalfTaps; k <= kHalfTaps; ++k) {
            const double distance = static_cast<double>(k) - frac;
            const double window = 0.5 + 0.5 * std::cos(3.14159265358979323846 * distance /
                                                         static_cast<double>(kHalfTaps + 1));
            const double value = sinc(distance) * window;
            taps[k + kHalfTaps] = value;
            sum += value;
        }
        if (std::abs(sum) > 1e-12) {
            for (double& tap : taps) tap /= sum;
        }
    }
};

const std::vector<PhaseKernel>& kernels() {
    static const std::vector<PhaseKernel> built = [] {
        std::vector<PhaseKernel> out(kPhases);
        for (int p = 1; p < kPhases; ++p) out[static_cast<std::size_t>(p)].build(p);
        return out;
    }();
    return built;
}

template <typename Sample>
TruePeakReading measure(const Sample* left, const Sample* right, std::size_t frames) {
    TruePeakReading reading;
    if (frames == 0) return reading;
    const auto& phase_kernels = kernels();
    for (int channel = 0; channel < 2; ++channel) {
        const Sample* buffer = channel == 0 ? left : right;
        if (buffer == nullptr) continue;
        for (std::size_t n = 0; n < frames; ++n) {
            reading.sample_peak = std::max(reading.sample_peak, std::abs(static_cast<double>(buffer[n])));
        }
        for (std::size_t n = 0; n < frames; ++n) {
            for (int phase = 1; phase < kPhases; ++phase) {
                const PhaseKernel& kernel = phase_kernels[static_cast<std::size_t>(phase)];
                double value = 0.0;
                for (int k = -kHalfTaps; k <= kHalfTaps; ++k) {
                    const long index = static_cast<long>(n) + k;
                    if (index < 0 || index >= static_cast<long>(frames)) continue;
                    value += static_cast<double>(buffer[index]) * kernel.taps[k + kHalfTaps];
                }
                reading.true_peak = std::max(reading.true_peak, std::abs(value));
            }
        }
    }
    reading.true_peak = std::max(reading.true_peak, reading.sample_peak);
    return reading;
}

}  // namespace

double TruePeakReading::overshoot_db() const noexcept {
    if (sample_peak <= 0.0 || true_peak <= 0.0) return 0.0;
    return 20.0 * std::log10(true_peak / sample_peak);
}

double db_from_linear(double linear) noexcept {
    return 20.0 * std::log10(std::max(linear, 1e-10));
}

TruePeakReading true_peak(const float* left, const float* right, std::size_t frames) {
    return measure(left, right, frames);
}

TruePeakReading true_peak(const double* left, const double* right, std::size_t frames) {
    return measure(left, right, frames);
}

}  // namespace genesis::dsp

#include "genesis/oscillator/wavetable.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace genesis::oscillator {
namespace {

constexpr double kTwoPi = 6.283185307179586476925286766559;

bool is_power_of_two(int value) { return value > 0 && (value & (value - 1)) == 0; }

// In-place iterative radix-2 complex FFT. Only used when a table is imported, so
// it never runs on the audio path.
void fft(std::vector<double>& re, std::vector<double>& im) {
    const std::size_t n = re.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double angle = -kTwoPi / static_cast<double>(len);
        const double wr = std::cos(angle);
        const double wi = std::sin(angle);
        const std::size_t half = len >> 1;
        for (std::size_t start = 0; start < n; start += len) {
            double cr = 1.0;
            double ci = 0.0;
            for (std::size_t k = 0; k < half; ++k) {
                const std::size_t a = start + k;
                const std::size_t b = a + half;
                const double vr = re[b] * cr - im[b] * ci;
                const double vi = re[b] * ci + im[b] * cr;
                re[b] = re[a] - vr;
                im[b] = im[a] - vi;
                re[a] += vr;
                im[a] += vi;
                const double ncr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = ncr;
            }
        }
    }
}

// One cycle of the fundamental, so building a harmonic sum is a table lookup
// instead of a sin() call per harmonic per sample.
struct SineCycle {
    double values[kTableSize];
    SineCycle() {
        for (int i = 0; i < kTableSize; ++i) {
            values[i] = std::sin(kTwoPi * static_cast<double>(i) / static_cast<double>(kTableSize));
        }
    }
    const double* get() const { return values; }
};

const SineCycle& sine_cycle() {
    static const SineCycle cycle;
    return cycle;
}

double clamp01(double value) { return value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value); }

}  // namespace

std::vector<double> harmonic_amplitudes(const float* cycle, int size) {
    std::vector<double> amplitudes;
    if (cycle == nullptr || !is_power_of_two(size) || size < 8) return amplitudes;
    std::vector<double> re(static_cast<std::size_t>(size));
    std::vector<double> im(static_cast<std::size_t>(size), 0.0);
    for (int i = 0; i < size; ++i) re[static_cast<std::size_t>(i)] = static_cast<double>(cycle[i]);
    fft(re, im);
    const int count = size / 2;
    amplitudes.resize(static_cast<std::size_t>(count));
    const double scale = 2.0 / static_cast<double>(size);
    for (int n = 1; n <= count; ++n) {
        const double magnitude =
            std::sqrt(re[static_cast<std::size_t>(n)] * re[static_cast<std::size_t>(n)] +
                      im[static_cast<std::size_t>(n)] * im[static_cast<std::size_t>(n)]);
        amplitudes[static_cast<std::size_t>(n - 1)] = magnitude * scale;
    }
    return amplitudes;
}

int Wavetable::mip_level_for(double phase_increment) noexcept {
    if (!(phase_increment > 0.0)) return 0;
    const double max_harmonic = 0.5 / phase_increment;
    for (int level = 0; level < kMipLevels; ++level) {
        if (static_cast<double>(harmonics(level)) <= max_harmonic) return level;
    }
    return kMipLevels - 1;
}

Wavetable Wavetable::from_harmonics(const std::vector<std::vector<double>>& frames, std::string* error) {
    Wavetable table;
    if (frames.empty()) {
        if (error != nullptr) *error = "a wavetable needs at least one frame";
        return table;
    }
    if (static_cast<int>(frames.size()) > kMaxFrames) {
        if (error != nullptr) *error = "a wavetable holds at most " + std::to_string(kMaxFrames) + " frames";
        return table;
    }
    for (const auto& frame : frames) {
        if (static_cast<int>(frame.size()) > kMaxHarmonics) {
            if (error != nullptr) {
                *error = "a frame holds at most " + std::to_string(kMaxHarmonics) + " harmonics";
            }
            return table;
        }
    }

    table.frames_ = static_cast<int>(frames.size());
    table.harmonics_ = frames;
    table.data_.assign(static_cast<std::size_t>(table.frames_) * kMipLevels * kTableSize, 0.0f);
    const double* sine = sine_cycle().get();

    for (int frame = 0; frame < table.frames_; ++frame) {
        const std::vector<double>& source = frames[static_cast<std::size_t>(frame)];
        int count = static_cast<int>(source.size());
        while (count > 0 && source[static_cast<std::size_t>(count - 1)] == 0.0) --count;

        for (int level = 0; level < kMipLevels; ++level) {
            const int kept = std::min(count, harmonics(level));
            float* target = table.data_.data() + table.offset(frame, level);
            for (int i = 0; i < kTableSize; ++i) {
                double sum = 0.0;
                for (int n = 1; n <= kept; ++n) {
                    const double amplitude = source[static_cast<std::size_t>(n - 1)];
                    if (amplitude == 0.0) continue;
                    const int index = (n * i) & (kTableSize - 1);
                    sum += amplitude * sine[index];
                }
                target[i] = static_cast<float>(sum);
            }
        }

        // Normalise every level of this frame to a peak of 1. Each level is normalised
        // on its own because truncating the harmonic series moves the peak a little:
        // normalising the full-bandwidth copy and copying that gain upward would leave
        // the low-harmonic levels a few percent quieter than the rest.
        for (int level = 0; level < kMipLevels; ++level) {
            float* target = table.data_.data() + table.offset(frame, level);
            float peak = 0.0f;
            for (int i = 0; i < kTableSize; ++i) peak = std::max(peak, std::fabs(target[i]));
            if (peak > 0.0f) {
                const float gain = 1.0f / peak;
                for (int i = 0; i < kTableSize; ++i) target[i] *= gain;
            }
        }
    }
    return table;
}

Wavetable Wavetable::from_cycle_samples(const std::vector<std::vector<float>>& frames, std::string* error) {
    std::vector<std::vector<double>> spectra;
    spectra.reserve(frames.size());
    for (const auto& frame : frames) {
        if (!is_power_of_two(static_cast<int>(frame.size())) || frame.size() < 8) {
            if (error != nullptr) *error = "a cycle must be a power-of-two number of samples, at least 8";
            return Wavetable{};
        }
        std::vector<double> spectrum = harmonic_amplitudes(frame.data(), static_cast<int>(frame.size()));
        if (spectrum.empty()) {
            if (error != nullptr) *error = "could not read a spectrum from the cycle";
            return Wavetable{};
        }
        spectra.push_back(std::move(spectrum));
    }
    return from_harmonics(spectra, error);
}

Wavetable Wavetable::preset(std::string_view name) {
    std::vector<std::vector<double>> frames;
    if (name == "sine") {
        frames.push_back({1.0});
    } else if (name == "saw") {
        std::vector<double> frame(static_cast<std::size_t>(64));
        for (int n = 1; n <= 64; ++n) frame[static_cast<std::size_t>(n - 1)] = 1.0 / n;
        frames.push_back(std::move(frame));
    } else if (name == "square") {
        std::vector<double> frame(static_cast<std::size_t>(64), 0.0);
        for (int n = 1; n <= 64; n += 2) frame[static_cast<std::size_t>(n - 1)] = 1.0 / n;
        frames.push_back(std::move(frame));
    } else if (name == "triangle") {
        std::vector<double> frame(static_cast<std::size_t>(64), 0.0);
        for (int n = 1; n <= 64; n += 2) {
            const int k = (n - 1) / 2;
            const double sign = (k % 2 == 0) ? 1.0 : -1.0;
            frame[static_cast<std::size_t>(n - 1)] = sign / (static_cast<double>(n) * n);
        }
        frames.push_back(std::move(frame));
    } else if (name == "pulse_sweep") {
        const double widths[5] = {0.5, 0.35, 0.25, 0.15, 0.05};
        for (double width : widths) {
            std::vector<double> frame(static_cast<std::size_t>(64), 0.0);
            for (int n = 1; n <= 64; ++n) {
                const double angle = kTwoPi * 0.5 * static_cast<double>(n) * width;
                frame[static_cast<std::size_t>(n - 1)] = 2.0 * std::sin(angle) / (kTwoPi * 0.5 * static_cast<double>(n));
            }
            frames.push_back(std::move(frame));
        }
    } else if (name == "basic") {
        Wavetable sine = preset("sine");
        Wavetable triangle = preset("triangle");
        Wavetable saw = preset("saw");
        Wavetable square = preset("square");
        frames.push_back(sine.harmonics_.front());
        frames.push_back(triangle.harmonics_.front());
        frames.push_back(saw.harmonics_.front());
        frames.push_back(square.harmonics_.front());
    } else if (name == "bell") {
        const double partials[8] = {1.0, 0.62, 0.34, 0.24, 0.13, 0.09, 0.05, 0.03};
        std::vector<double> frame(partials, partials + 8);
        frames.push_back(std::move(frame));
    } else {
        return Wavetable{};
    }
    Wavetable table = from_harmonics(frames, nullptr);
    table.name_ = std::string(name);
    return table;
}

std::vector<std::string> Wavetable::preset_names() {
    return {"sine", "saw", "square", "triangle", "pulse_sweep", "basic", "bell"};
}

double Wavetable::sample(double phase01, double position01, int mip_level) const noexcept {
    if (frames_ == 0) return 0.0;
    double phase = phase01 - std::floor(phase01);
    if (!(phase >= 0.0) || phase >= 1.0) phase = 0.0;   // also catches NaN
    const double position = clamp01(position01);
    const double frame_position = position * static_cast<double>(frames_ - 1);
    const int frame_a = static_cast<int>(frame_position);
    const double frame_frac = frame_position - static_cast<double>(frame_a);
    const int frame_b = (frame_a + 1 < frames_) ? frame_a + 1 : frame_a;
    const int level = mip_level < 0 ? 0 : (mip_level >= kMipLevels ? kMipLevels - 1 : mip_level);

    const double x = phase * static_cast<double>(kTableSize);
    int index = static_cast<int>(x);
    if (index >= kTableSize) index = kTableSize - 1;
    const double frac = x - static_cast<double>(index);
    const int next = (index + 1) & (kTableSize - 1);

    const float* a = data_.data() + offset(frame_a, level);
    const float* b = data_.data() + offset(frame_b, level);
    const double value_a = static_cast<double>(a[index]) + (static_cast<double>(a[next]) - static_cast<double>(a[index])) * frac;
    const double value_b = static_cast<double>(b[index]) + (static_cast<double>(b[next]) - static_cast<double>(b[index])) * frac;
    return value_a + (value_b - value_a) * frame_frac;
}

double Wavetable::peak() const noexcept {
    double peak = 0.0;
    for (float value : data_) {
        const double magnitude = std::fabs(static_cast<double>(value));
        if (magnitude > peak) peak = magnitude;
    }
    return peak;
}

double Wavetable::harmonic(int frame, int harmonic_index) const noexcept {
    if (frame < 0 || frame >= frames_ || harmonic_index < 0) return 0.0;
    const auto& source = harmonics_[static_cast<std::size_t>(frame)];
    if (harmonic_index >= static_cast<int>(source.size())) return 0.0;
    return source[static_cast<std::size_t>(harmonic_index)];
}

}  // namespace genesis::oscillator

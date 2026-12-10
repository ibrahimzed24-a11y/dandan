// Biquad filters: the building block of the equaliser.
//
// Every filter here is one RBJ audio-EQ-cookbook biquad in transposed direct
// form II, which is the numerically well-behaved form for a coefficient set that
// is recomputed while audio is running. Coefficients are computed once from the
// settings and the sample rate; the sample path is four multiplies and no
// branches, so it can run in a real-time callback.
#pragma once

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace genesis::dsp {

enum class FilterKind { Peak = 0, LowShelf, HighShelf, HighPass, LowPass };

std::string filter_kind_name(FilterKind kind);

struct BiquadSettings {
    FilterKind kind = FilterKind::Peak;
    double frequency_hz = 1000.0;
    double q = 0.707;
    double gain_db = 0.0;   // only used by Peak, LowShelf and HighShelf
    bool validate(double sample_rate, std::string* error) const;
};

class Biquad {
public:
    bool configure(const BiquadSettings& settings, double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    double process(double input) noexcept;

    // The magnitude response in dB at a frequency, computed from the coefficients.
    // This is the filter's own answer, not a measurement of rendered audio; the
    // tests check it against a rendered sine.
    double magnitude_db(double frequency_hz, double sample_rate) const noexcept;

    double b0() const noexcept { return b0_; }
    double b1() const noexcept { return b1_; }
    double b2() const noexcept { return b2_; }
    double a1() const noexcept { return a1_; }
    double a2() const noexcept { return a2_; }

    // The settings the coefficients were computed from, so a configured filter can
    // be written to a project and configured again from the same numbers.
    const BiquadSettings& settings() const noexcept { return settings_; }

private:
    BiquadSettings settings_{};
    double b0_ = 1.0;
    double b1_ = 0.0;
    double b2_ = 0.0;
    double a1_ = 0.0;
    double a2_ = 0.0;
    double z1_ = 0.0;
    double z2_ = 0.0;
};

// Two or more biquads in series, for the steeper slopes an EQ offers.
class FilterCascade {
public:
    bool configure(FilterKind kind, double frequency_hz, double q, double gain_db, int stages,
                   double sample_rate, std::string* error = nullptr);
    void reset() noexcept;
    double process(double input) noexcept;
    double magnitude_db(double frequency_hz, double sample_rate) const noexcept;
    int stages() const noexcept { return static_cast<int>(stages_.size()); }

    // The settings the cascade was built from.
    FilterKind kind() const noexcept { return kind_; }
    double frequency_hz() const noexcept { return frequency_hz_; }
    double q() const noexcept { return q_; }
    double gain_db() const noexcept { return gain_db_; }

private:
    FilterKind kind_ = FilterKind::Peak;
    double frequency_hz_ = 1000.0;
    double q_ = 0.707;
    double gain_db_ = 0.0;
    std::vector<Biquad> stages_;
};

}  // namespace genesis::dsp

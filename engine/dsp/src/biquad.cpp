#include "genesis/dsp/biquad.hpp"

#include <algorithm>
#include <complex>

namespace genesis::dsp {

std::string filter_kind_name(FilterKind kind) {
    switch (kind) {
        case FilterKind::Peak: return "peak";
        case FilterKind::LowShelf: return "low_shelf";
        case FilterKind::HighShelf: return "high_shelf";
        case FilterKind::HighPass: return "high_pass";
        case FilterKind::LowPass: return "low_pass";
    }
    return "peak";
}

bool BiquadSettings::validate(double sample_rate, std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (sample_rate < 8000.0 || sample_rate > 384000.0) return fail("biquad sample rate out of range");
    const double nyquist = sample_rate * 0.5;
    if (!(frequency_hz > 0.0) || frequency_hz >= nyquist) return fail("biquad frequency must be inside the band");
    if (!(q > 0.0) || q > 40.0) return fail("biquad Q must be in (0, 40]");
    if (!std::isfinite(gain_db) || gain_db < -40.0 || gain_db > 40.0) return fail("biquad gain must be in [-40, 40] dB");
    return true;
}

bool Biquad::configure(const BiquadSettings& settings, double sample_rate, std::string* error) {
    if (!settings.validate(sample_rate, error)) {
        return false;
    }
    settings_ = settings;
    const double w0 = 2.0 * 3.14159265358979323846 * settings.frequency_hz / sample_rate;
    const double cos_w0 = std::cos(w0);
    const double sin_w0 = std::sin(w0);
    const double alpha = sin_w0 / (2.0 * settings.q);
    const double a = std::pow(10.0, settings.gain_db / 40.0);
    const double sqrt_a = std::sqrt(a);

    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a0 = 1.0;
    double a1 = 0.0;
    double a2 = 0.0;
    switch (settings.kind) {
        case FilterKind::Peak:
            b0 = 1.0 + alpha * a;
            b1 = -2.0 * cos_w0;
            b2 = 1.0 - alpha * a;
            a0 = 1.0 + alpha / a;
            a1 = -2.0 * cos_w0;
            a2 = 1.0 - alpha / a;
            break;
        case FilterKind::LowShelf:
            b0 = a * ((a + 1.0) - (a - 1.0) * cos_w0 + 2.0 * sqrt_a * alpha);
            b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * cos_w0);
            b2 = a * ((a + 1.0) - (a - 1.0) * cos_w0 - 2.0 * sqrt_a * alpha);
            a0 = (a + 1.0) + (a - 1.0) * cos_w0 + 2.0 * sqrt_a * alpha;
            a1 = -2.0 * ((a - 1.0) + (a + 1.0) * cos_w0);
            a2 = (a + 1.0) + (a - 1.0) * cos_w0 - 2.0 * sqrt_a * alpha;
            break;
        case FilterKind::HighShelf:
            b0 = a * ((a + 1.0) + (a - 1.0) * cos_w0 + 2.0 * sqrt_a * alpha);
            b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cos_w0);
            b2 = a * ((a + 1.0) + (a - 1.0) * cos_w0 - 2.0 * sqrt_a * alpha);
            a0 = (a + 1.0) - (a - 1.0) * cos_w0 + 2.0 * sqrt_a * alpha;
            a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cos_w0);
            a2 = (a + 1.0) - (a - 1.0) * cos_w0 - 2.0 * sqrt_a * alpha;
            break;
        case FilterKind::HighPass:
            b0 = (1.0 + cos_w0) / 2.0;
            b1 = -(1.0 + cos_w0);
            b2 = (1.0 + cos_w0) / 2.0;
            a0 = 1.0 + alpha;
            a1 = -2.0 * cos_w0;
            a2 = 1.0 - alpha;
            break;
        case FilterKind::LowPass:
            b0 = (1.0 - cos_w0) / 2.0;
            b1 = 1.0 - cos_w0;
            b2 = (1.0 - cos_w0) / 2.0;
            a0 = 1.0 + alpha;
            a1 = -2.0 * cos_w0;
            a2 = 1.0 - alpha;
            break;
    }
    b0_ = b0 / a0;
    b1_ = b1 / a0;
    b2_ = b2 / a0;
    a1_ = a1 / a0;
    a2_ = a2 / a0;
    if (!std::isfinite(b0_) || !std::isfinite(b1_) || !std::isfinite(b2_) || !std::isfinite(a1_) ||
        !std::isfinite(a2_)) {
        if (error != nullptr) {
            *error = "biquad coefficients are not finite";
        }
        return false;
    }
    return true;
}

void Biquad::reset() noexcept {
    z1_ = 0.0;
    z2_ = 0.0;
}

double Biquad::process(double input) noexcept {
    const double output = b0_ * input + z1_;
    z1_ = b1_ * input - a1_ * output + z2_;
    z2_ = b2_ * input - a2_ * output;
    return output;
}

double Biquad::magnitude_db(double frequency_hz, double sample_rate) const noexcept {
    if (sample_rate <= 0.0) {
        return 0.0;
    }
    const double w = 2.0 * 3.14159265358979323846 * frequency_hz / sample_rate;
    const std::complex<double> z1 = std::polar(1.0, -w);
    const std::complex<double> z2 = std::polar(1.0, -2.0 * w);
    const std::complex<double> numerator = b0_ + b1_ * z1 + b2_ * z2;
    const std::complex<double> denominator = 1.0 + a1_ * z1 + a2_ * z2;
    const double magnitude = std::abs(numerator) / std::abs(denominator);
    return 20.0 * std::log10(std::max(magnitude, 1e-12));
}

bool FilterCascade::configure(FilterKind kind, double frequency_hz, double q, double gain_db, int stages,
                              double sample_rate, std::string* error) {
    if (stages < 1 || stages > 4) {
        if (error != nullptr) {
            *error = "cascade stages must be 1..4";
        }
        return false;
    }
    kind_ = kind;
    frequency_hz_ = frequency_hz;
    q_ = q;
    gain_db_ = gain_db;
    stages_.assign(static_cast<std::size_t>(stages), Biquad{});
    for (auto& stage : stages_) {
        BiquadSettings settings;
        settings.kind = kind;
        settings.frequency_hz = frequency_hz;
        settings.q = q;
        settings.gain_db = gain_db;
        if (!stage.configure(settings, sample_rate, error)) {
            return false;
        }
    }
    return true;
}

void FilterCascade::reset() noexcept {
    for (auto& stage : stages_) {
        stage.reset();
    }
}

double FilterCascade::process(double input) noexcept {
    double value = input;
    for (auto& stage : stages_) {
        value = stage.process(value);
    }
    return value;
}

double FilterCascade::magnitude_db(double frequency_hz, double sample_rate) const noexcept {
    double total = 0.0;
    for (const auto& stage : stages_) {
        total += stage.magnitude_db(frequency_hz, sample_rate);
    }
    return total;
}

}  // namespace genesis::dsp

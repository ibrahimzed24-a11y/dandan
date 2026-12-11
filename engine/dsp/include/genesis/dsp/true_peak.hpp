// True-peak measurement.
//
// A sample peak meter misses what happens between samples: a signal can sit at -3 dBFS on
// every sample and still reach full scale a quarter of a sample later. True peak is the
// peak of the reconstructed waveform, which is what a converter and a lossy codec actually
// see, and it is what a true-peak limiter has to hold down.
//
// The reconstruction here is a windowed-sinc interpolation at four points per sample
// interval (the 4x oversampling BS.1770-4 asks for), evaluated directly rather than by
// upsampling a whole buffer.
#pragma once

#include <cstddef>

namespace genesis::dsp {

struct TruePeakReading {
    double sample_peak = 0.0;   // the largest absolute sample, linear
    double true_peak = 0.0;     // the largest absolute reconstructed value, linear
    double overshoot_db() const noexcept;   // 20*log10(true/sample), 0 when nothing was seen
};

// Measures both channels. A null pointer is treated as silence.
TruePeakReading true_peak(const float* left, const float* right, std::size_t frames);
TruePeakReading true_peak(const double* left, const double* right, std::size_t frames);

// 20*log10 of a linear value, floored at -200 dB so silence reports a number.
double db_from_linear(double linear) noexcept;

}  // namespace genesis::dsp

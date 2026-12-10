// Wavetables: a stack of single-cycle frames with band-limited copies.
//
// A wavetable is the shape a wavetable oscillator plays. It is a stack of frames
// (up to 64), each a single cycle, and "scanning" means moving the read position
// through the stack while the oscillator runs: the sound morphs from one frame to
// the next.
//
// The reason this file is longer than "one table of 2048 floats" is aliasing. A
// table played at 5 kHz has to give up its upper harmonics, so each frame is stored
// once per octave, each copy band-limited to what Nyquist allows at that octave
// (mip level 0 keeps harmonics up to 1024, level 1 up to 512, and so on down to a
// pure sine at level 10). The oscillator picks the level from its phase increment,
// so the table never plays a harmonic that would fold back into the audible band.
//
// Two ways in, both deterministic:
//   * from_harmonics - give each frame a list of harmonic amplitudes. This is how
//     the built-in shapes are made and it is exact: no filter, no FFT, no ringing.
//   * from_cycle_samples - give each frame raw samples of one cycle. A radix-2 DFT
//     recovers the harmonic magnitudes, and the table is rebuilt from them. The
//     original phase is discarded (frames are rebuilt in sine phase), which is the
//     one thing importing a table this way loses.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace genesis::oscillator {

inline constexpr int kTableSize = 2048;      // samples per frame per mip level
inline constexpr int kTableBits = 11;
inline constexpr int kMaxHarmonics = kTableSize / 2;
inline constexpr int kMaxFrames = 64;
inline constexpr int kMipLevels = 11;        // level L keeps harmonics 1..(1024 >> L)

class Wavetable {
public:
    // Each frame is a list of harmonic amplitudes, index 0 = fundamental.
    static Wavetable from_harmonics(const std::vector<std::vector<double>>& frames,
                                    std::string* error = nullptr);

    // Each frame is one cycle of raw samples. Harmonic magnitudes are recovered by
    // DFT; phase is discarded.
    static Wavetable from_cycle_samples(const std::vector<std::vector<float>>& frames,
                                        std::string* error = nullptr);

    // Built-in tables: "sine", "saw", "square", "triangle", "pulse_sweep",
    // "basic" (sine -> triangle -> saw -> square, the classic scan),
    // "bell". An unknown name returns an empty table.
    static Wavetable preset(std::string_view name);
    static std::vector<std::string> preset_names();

    bool empty() const noexcept { return frames_ == 0; }
    int frame_count() const noexcept { return frames_; }
    static int harmonics(int mip_level) noexcept {
        return kMaxHarmonics >> (mip_level < 0 ? 0 : (mip_level >= kMipLevels ? kMipLevels - 1 : mip_level));
    }

    // The mip level to read at a phase increment given in cycles per sample: the
    // lowest level whose highest harmonic still fits under Nyquist.
    static int mip_level_for(double phase_increment) noexcept;

    // Reads the table at `phase01` (0..1, may exceed 1) and `position01` (0..1 across
    // the frame stack), interpolating linearly within the frame and between frames.
    double sample(double phase01, double position01, int mip_level) const noexcept;

    // Peak absolute value across every frame and level. 1.0 for every built-in table.
    double peak() const noexcept;

    // Harmonic amplitude of a frame at a given index, as built (0 when out of range).
    double harmonic(int frame, int harmonic_index) const noexcept;

    const std::string& name() const noexcept { return name_; }
    void set_name(std::string name) { name_ = std::move(name); }

private:
    friend class WavetableBuilder;

    std::size_t offset(int frame, int mip_level) const noexcept {
        return (static_cast<std::size_t>(frame) * kMipLevels + static_cast<std::size_t>(mip_level)) *
               static_cast<std::size_t>(kTableSize);
    }

    std::vector<float> data_;
    std::vector<std::vector<double>> harmonics_;   // as built, for inspection
    int frames_ = 0;
    std::string name_ = "table";
};

// Radix-2 DFT magnitude spectrum of one cycle: harmonic_amplitudes[i] is the peak
// amplitude of harmonic i+1. Exposed because importing a table and measuring a
// rendered tone both need it.
std::vector<double> harmonic_amplitudes(const float* cycle, int size);

}  // namespace genesis::oscillator

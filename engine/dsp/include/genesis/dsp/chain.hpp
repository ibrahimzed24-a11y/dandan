// An insert chain and a meter: the two pieces a mixer channel needs from the DSP
// side.
//
// A chain is an ordered list of slots, each holding one configured effect, each
// bypassable on its own. The slots are a variant rather than a polymorphic base
// class so that nothing allocates per sample and nothing needs a virtual call in
// the sample loop.
#pragma once

#include "genesis/dsp/biquad.hpp"
#include "genesis/dsp/delay.hpp"
#include "genesis/dsp/dynamics.hpp"
#include "genesis/dsp/effects.hpp"

#include <cstddef>
#include <string>
#include <variant>
#include <vector>

namespace genesis::dsp {

using Effect = std::variant<Biquad, FilterCascade, Compressor, Gate, Limiter, Clipper, StereoDelay, Reverb, Tremolo,
                            Modulation, Phaser, Saturation, Bitcrusher>;

struct Slot {
    std::string name;
    bool bypassed = false;
    Effect effect;
};

// Runs one effect on one frame. Exposed so a mixer channel can apply per-insert
// rules (parallel blend, sidechain) around it without a second implementation.
void run_effect(Effect& effect, double& left, double& right) noexcept;
void run_effect_with_detector(Effect& effect, double& left, double& right, double detector_level) noexcept;

class Chain {
public:
    // Adds an effect and configures it in one step, so a chain cannot hold an
    // unconfigured effect. Returns false and leaves the chain unchanged if the
    // effect refuses its settings.
    template <typename T, typename Settings>
    bool add(const std::string& name, const Settings& settings, double sample_rate, std::string* error = nullptr) {
        T effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        slots_.push_back(Slot{name, false, std::move(effect)});
        return true;
    }

    std::size_t size() const noexcept { return slots_.size(); }
    std::vector<Slot>& slots() noexcept { return slots_; }
    const std::vector<Slot>& slots() const noexcept { return slots_; }
    const Slot& slot(std::size_t index) const { return slots_[index]; }
    Slot& mutable_slot(std::size_t index) { return slots_[index]; }
    void clear() noexcept { slots_.clear(); }
    bool move(std::size_t from, std::size_t to);
    bool remove(std::size_t index);

    void process(double& left, double& right) noexcept;
    void reset() noexcept;

private:
    std::vector<Slot> slots_;
};

// Peak, RMS, clipping and stereo correlation, accumulated as audio goes past.
// This is a meter of what actually happened, not of what was asked for.
class Meter {
public:
    void reset() noexcept;
    void process(double left, double right) noexcept;
    void process(const std::vector<double>& left, const std::vector<double>& right) noexcept;

    double peak_db() const noexcept;
    double rms_db() const noexcept;
    std::size_t clip_count() const noexcept { return clip_count_; }
    double correlation() const noexcept;
    std::size_t frames() const noexcept { return frames_; }

private:
    double peak_ = 0.0;
    double sum_squares_ = 0.0;
    double sum_both_ = 0.0;
    double sum_left_ = 0.0;
    double sum_right_ = 0.0;
    std::size_t frames_ = 0;
    std::size_t clip_count_ = 0;
};

}  // namespace genesis::dsp

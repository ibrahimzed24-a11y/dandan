// The envelope that shapes a voice: attack, decay, sustain, release.
//
// Stage 3 starts here. This is the amplitude (and, with a different target, the
// filter) shape for the oscillator stack built in stage 2.
//
// Two curves. Linear is exact and easy to assert; exponential is what a hardware
// envelope sounds like. Both are computed from the segment's start level, end level
// and duration rather than by accumulating a multiplier, so a segment always ends on
// exactly the level it promised at exactly the sample it promised - which is what
// makes "release reaches silence, and silence means zero" testable.
//
// The exponential shape is (1 - exp(-k p)) / (1 - exp(-k)) with k = 5: at p = 1 it
// is within 0.7% of the target, and the segment is then snapped to the target.
#pragma once

#include <string>

namespace genesis::voice {

enum class EnvelopeStage { Idle = 0, Attack, Decay, Sustain, Release };
std::string stage_name(EnvelopeStage stage);

enum class Curve { Linear = 0, Exponential };
std::string curve_name(Curve curve);
bool parse_curve(std::string_view name, Curve* out);

struct EnvelopeSettings {
    double attack_s = 0.005;
    double decay_s = 0.08;
    double sustain = 0.7;    // level, 0..1
    double release_s = 0.12;
    Curve curve = Curve::Exponential;
    bool validate(std::string* error) const;
};

class Envelope {
public:
    void prepare(double sample_rate) noexcept;
    void set_settings(const EnvelopeSettings& settings) noexcept;
    const EnvelopeSettings& settings() const noexcept { return settings_; }

    // Retriggering from inside a release starts at the current level instead of
    // jumping to zero, so a repeated note does not click.
    void note_on() noexcept;
    void note_off() noexcept;
    void reset() noexcept;

    // One sample of the envelope, 0..1. Allocation free.
    double process() noexcept;

    double level() const noexcept { return level_; }
    EnvelopeStage stage() const noexcept { return stage_; }
    bool active() const noexcept { return stage_ != EnvelopeStage::Idle; }

private:
    void begin_stage(EnvelopeStage stage) noexcept;
    double shape(double progress) const noexcept;

    EnvelopeSettings settings_{};
    double sample_rate_ = 48000.0;
    double level_ = 0.0;
    double start_level_ = 0.0;
    double end_level_ = 0.0;
    double position_ = 0.0;      // samples into the current segment
    double duration_ = 0.0;      // samples in the current segment
    EnvelopeStage stage_ = EnvelopeStage::Idle;
};

}  // namespace genesis::voice

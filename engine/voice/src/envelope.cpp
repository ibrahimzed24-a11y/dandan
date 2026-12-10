#include "genesis/voice/envelope.hpp"

#include <cmath>
#include <string_view>

namespace genesis::voice {
namespace {

constexpr double kCurveShape = 5.0;

double clamp01(double value) { return value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value); }

}  // namespace

std::string stage_name(EnvelopeStage stage) {
    switch (stage) {
        case EnvelopeStage::Idle: return "idle";
        case EnvelopeStage::Attack: return "attack";
        case EnvelopeStage::Decay: return "decay";
        case EnvelopeStage::Sustain: return "sustain";
        case EnvelopeStage::Release: return "release";
    }
    return "idle";
}

std::string curve_name(Curve curve) {
    return curve == Curve::Linear ? "linear" : "exponential";
}

bool parse_curve(std::string_view name, Curve* out) {
    if (out == nullptr) return false;
    if (name == "linear") { *out = Curve::Linear; return true; }
    if (name == "exponential") { *out = Curve::Exponential; return true; }
    return false;
}

bool EnvelopeSettings::validate(std::string* error) const {
    if (!(attack_s >= 0.0) || attack_s > 60.0 || !(decay_s >= 0.0) || decay_s > 60.0 || !(release_s >= 0.0) ||
        release_s > 60.0) {
        if (error != nullptr) *error = "envelope times must be between 0 and 60 seconds";
        return false;
    }
    if (!(sustain >= 0.0) || sustain > 1.0) {
        if (error != nullptr) *error = "sustain must be between 0 and 1";
        return false;
    }
    return true;
}

void Envelope::prepare(double sample_rate) noexcept {
    sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
    reset();
}

void Envelope::set_settings(const EnvelopeSettings& settings) noexcept {
    settings_ = settings;
    settings_.sustain = clamp01(settings_.sustain);
    if (settings_.attack_s < 0.0) settings_.attack_s = 0.0;
    if (settings_.decay_s < 0.0) settings_.decay_s = 0.0;
    if (settings_.release_s < 0.0) settings_.release_s = 0.0;
}

void Envelope::reset() noexcept {
    level_ = 0.0;
    start_level_ = 0.0;
    end_level_ = 0.0;
    position_ = 0.0;
    duration_ = 0.0;
    stage_ = EnvelopeStage::Idle;
}

void Envelope::begin_stage(EnvelopeStage stage) noexcept {
    stage_ = stage;
    position_ = 0.0;
    start_level_ = level_;
    switch (stage) {
        case EnvelopeStage::Idle:
            end_level_ = 0.0;
            duration_ = 0.0;
            break;
        case EnvelopeStage::Attack:
            end_level_ = 1.0;
            duration_ = settings_.attack_s * sample_rate_;
            break;
        case EnvelopeStage::Decay:
            end_level_ = settings_.sustain;
            duration_ = settings_.decay_s * sample_rate_;
            break;
        case EnvelopeStage::Sustain:
            end_level_ = settings_.sustain;
            duration_ = 0.0;
            break;
        case EnvelopeStage::Release:
            end_level_ = 0.0;
            duration_ = settings_.release_s * sample_rate_;
            break;
    }
    if (duration_ <= 0.0) {
        // A zero-length segment lands on its end level immediately, except sustain,
        // which simply holds.
        level_ = stage_ == EnvelopeStage::Sustain ? settings_.sustain : end_level_;
        if (stage_ == EnvelopeStage::Attack) {
            begin_stage(EnvelopeStage::Decay);
        } else if (stage_ == EnvelopeStage::Decay) {
            begin_stage(EnvelopeStage::Sustain);
        } else if (stage_ == EnvelopeStage::Release) {
            level_ = 0.0;
            stage_ = EnvelopeStage::Idle;
        }
    }
}

void Envelope::note_on() noexcept {
    // From a release (or from silence) the attack starts where the voice is now.
    if (stage_ == EnvelopeStage::Idle) level_ = 0.0;
    begin_stage(EnvelopeStage::Attack);
}

void Envelope::note_off() noexcept {
    if (stage_ == EnvelopeStage::Idle) return;
    begin_stage(EnvelopeStage::Release);
}

double Envelope::shape(double progress) const noexcept {
    const double p = progress < 0.0 ? 0.0 : (progress > 1.0 ? 1.0 : progress);
    if (settings_.curve == Curve::Linear) return p;
    const double denominator = 1.0 - std::exp(-kCurveShape);
    return (1.0 - std::exp(-kCurveShape * p)) / denominator;
}

double Envelope::process() noexcept {
    switch (stage_) {
        case EnvelopeStage::Idle:
            level_ = 0.0;
            return 0.0;
        case EnvelopeStage::Sustain:
            level_ = settings_.sustain;
            return level_;
        case EnvelopeStage::Attack:
        case EnvelopeStage::Decay:
        case EnvelopeStage::Release:
            break;
    }

    const double shaped = shape(position_ / duration_);
    level_ = start_level_ + (end_level_ - start_level_) * shaped;
    ++position_;
    if (position_ >= duration_) {
        level_ = end_level_;
        switch (stage_) {
            case EnvelopeStage::Attack: begin_stage(EnvelopeStage::Decay); break;
            case EnvelopeStage::Decay: begin_stage(EnvelopeStage::Sustain); break;
            case EnvelopeStage::Release:
                level_ = 0.0;
                stage_ = EnvelopeStage::Idle;
                break;
            default: break;
        }
    }
    if (level_ < 1e-12) level_ = 0.0;   // exact silence, and no denormals
    return level_;
}

}  // namespace genesis::voice

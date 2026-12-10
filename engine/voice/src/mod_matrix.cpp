#include "genesis/voice/mod_matrix.hpp"

#include <cmath>
#include <string>

namespace genesis::voice {
namespace {

constexpr double kPi = 3.141592653589793238462643383279;

double clamp(double value, double low, double high) { return value < low ? low : (value > high ? high : value); }

std::uint32_t next_value(std::uint32_t& state) noexcept {
    state = state * 1664525u + 1013904223u;
    return state;
}

}  // namespace

std::string lfo_shape_name(LfoShape shape) {
    switch (shape) {
        case LfoShape::Sine: return "sine";
        case LfoShape::Triangle: return "triangle";
        case LfoShape::Saw: return "saw";
        case LfoShape::Square: return "square";
        case LfoShape::SampleHold: return "sample_hold";
    }
    return "sine";
}

bool parse_lfo_shape(std::string_view name, LfoShape* out) {
    if (out == nullptr) return false;
    if (name == "sine") { *out = LfoShape::Sine; return true; }
    if (name == "triangle") { *out = LfoShape::Triangle; return true; }
    if (name == "saw") { *out = LfoShape::Saw; return true; }
    if (name == "square") { *out = LfoShape::Square; return true; }
    if (name == "sample_hold") { *out = LfoShape::SampleHold; return true; }
    return false;
}

bool LfoSettings::validate(std::string* error) const {
    if (!(rate_hz > 0.0) || rate_hz > 100.0) {
        if (error != nullptr) *error = "LFO rate must be above 0 and at most 100 Hz";
        return false;
    }
    if (!(phase >= 0.0) || phase > 1.0) {
        if (error != nullptr) *error = "LFO phase must be between 0 and 1";
        return false;
    }
    if (!(depth >= 0.0) || depth > 1.0) {
        if (error != nullptr) *error = "LFO depth must be between 0 and 1";
        return false;
    }
    return true;
}

void Lfo::prepare(double sample_rate) noexcept {
    sample_rate_ = sample_rate > 0.0 ? sample_rate : 48000.0;
    reset();
    set_settings(settings_);
}

void Lfo::set_settings(const LfoSettings& settings) noexcept {
    settings_ = settings;
    increment_ = settings_.rate_hz / sample_rate_;
    phase_ = clamp(settings_.phase, 0.0, 0.999999);
}

void Lfo::note_on(double phase01) noexcept {
    phase_ = clamp(phase01, 0.0, 0.999999);
    held_ = static_cast<double>(next_value(random_) >> 8) / 8388608.0 - 1.0;
}

void Lfo::reset() noexcept {
    phase_ = clamp(settings_.phase, 0.0, 0.999999);
    held_ = 0.0;
    value_ = 0.0;
    random_ = 0x2545F491u;
}

double Lfo::process() noexcept {
    double shaped = 0.0;
    switch (settings_.shape) {
        case LfoShape::Sine: shaped = std::sin(2.0 * kPi * phase_); break;
        case LfoShape::Triangle:
            shaped = phase_ < 0.5 ? (4.0 * phase_ - 1.0) : (3.0 - 4.0 * phase_);
            break;
        case LfoShape::Saw: shaped = 2.0 * phase_ - 1.0; break;
        case LfoShape::Square: shaped = phase_ < 0.5 ? 1.0 : -1.0; break;
        case LfoShape::SampleHold: shaped = held_; break;
    }
    phase_ += increment_;
    if (phase_ >= 1.0) {
        phase_ -= std::floor(phase_);
        if (settings_.shape == LfoShape::SampleHold) {
            held_ = static_cast<double>(next_value(random_) >> 8) / 8388608.0 - 1.0;
        }
    }
    value_ = shaped * settings_.depth;
    return value_;
}

std::string mod_source_name(ModSource source) {
    switch (source) {
        case ModSource::Envelope1: return "env1";
        case ModSource::Envelope2: return "env2";
        case ModSource::Lfo1: return "lfo1";
        case ModSource::Lfo2: return "lfo2";
        case ModSource::Velocity: return "velocity";
        case ModSource::Key: return "key";
        case ModSource::ModWheel: return "mod_wheel";
        case ModSource::Random: return "random";
        case ModSource::Constant: return "constant";
    }
    return "env1";
}

bool parse_mod_source(std::string_view name, ModSource* out) {
    if (out == nullptr) return false;
    if (name == "env1") { *out = ModSource::Envelope1; return true; }
    if (name == "env2") { *out = ModSource::Envelope2; return true; }
    if (name == "lfo1") { *out = ModSource::Lfo1; return true; }
    if (name == "lfo2") { *out = ModSource::Lfo2; return true; }
    if (name == "velocity") { *out = ModSource::Velocity; return true; }
    if (name == "key") { *out = ModSource::Key; return true; }
    if (name == "mod_wheel") { *out = ModSource::ModWheel; return true; }
    if (name == "random") { *out = ModSource::Random; return true; }
    if (name == "constant") { *out = ModSource::Constant; return true; }
    return false;
}

std::string mod_dest_name(ModDest dest) {
    switch (dest) {
        case ModDest::PitchCents: return "pitch_cents";
        case ModDest::CutoffHz: return "cutoff_hz";
        case ModDest::Resonance: return "resonance";
        case ModDest::Level: return "level";
        case ModDest::ScanPosition: return "scan_position";
        case ModDest::Pan: return "pan";
        case ModDest::Drive: return "drive";
    }
    return "cutoff_hz";
}

bool parse_mod_dest(std::string_view name, ModDest* out) {
    if (out == nullptr) return false;
    if (name == "pitch_cents") { *out = ModDest::PitchCents; return true; }
    if (name == "cutoff_hz") { *out = ModDest::CutoffHz; return true; }
    if (name == "resonance") { *out = ModDest::Resonance; return true; }
    if (name == "level") { *out = ModDest::Level; return true; }
    if (name == "scan_position") { *out = ModDest::ScanPosition; return true; }
    if (name == "pan") { *out = ModDest::Pan; return true; }
    if (name == "drive") { *out = ModDest::Drive; return true; }
    return false;
}

bool ModMatrix::add_route(const ModRoute& route, std::string* error) {
    if (count_ >= kMaxRoutes) {
        if (error != nullptr) *error = "the matrix holds at most " + std::to_string(kMaxRoutes) + " routes";
        return false;
    }
    if (!std::isfinite(route.depth)) {
        if (error != nullptr) *error = "a route depth must be a number";
        return false;
    }
    routes_[count_++] = route;
    return true;
}

void ModMatrix::set_route(int index, const ModRoute& route) {
    if (index < 0 || index >= count_) return;
    routes_[index] = route;
}

void ModMatrix::clear() noexcept { count_ = 0; }

bool ModMatrix::validate(std::string* error) const {
    for (int i = 0; i < count_; ++i) {
        if (!std::isfinite(routes_[i].depth)) {
            if (error != nullptr) *error = "route " + std::to_string(i) + " has no usable depth";
            return false;
        }
    }
    return true;
}

ModOutputs ModMatrix::evaluate(const ModInputs& inputs) const noexcept {
    ModOutputs outputs;
    double level = 1.0;
    for (int i = 0; i < count_; ++i) {
        const ModRoute& route = routes_[i];
        if (route.depth == 0.0) continue;
        double source = 0.0;
        switch (route.source) {
            case ModSource::Envelope1: source = inputs.envelope1; break;
            case ModSource::Envelope2: source = inputs.envelope2; break;
            case ModSource::Lfo1: source = inputs.lfo1; break;
            case ModSource::Lfo2: source = inputs.lfo2; break;
            case ModSource::Velocity: source = inputs.velocity; break;
            case ModSource::Key: source = inputs.key; break;
            case ModSource::ModWheel: source = inputs.mod_wheel; break;
            case ModSource::Random: source = inputs.random; break;
            case ModSource::Constant: source = inputs.constant; break;
        }
        const double amount = source * route.depth;
        switch (route.dest) {
            case ModDest::PitchCents: outputs.pitch_cents += amount; break;
            case ModDest::CutoffHz: outputs.cutoff_hz += amount; break;
            case ModDest::Resonance: outputs.resonance += amount; break;
            case ModDest::Level: level += amount; break;
            case ModDest::ScanPosition: outputs.scan_position += amount; break;
            case ModDest::Pan: outputs.pan += amount; break;
            case ModDest::Drive: outputs.drive += amount; break;
        }
    }
    outputs.level = level < 0.0 ? 0.0 : level;
    outputs.resonance = clamp(outputs.resonance, -1.0, 1.0);
    outputs.pan = clamp(outputs.pan, -1.0, 1.0);
    outputs.drive = clamp(outputs.drive, 0.0, 1.0);
    return outputs;
}

}  // namespace genesis::voice

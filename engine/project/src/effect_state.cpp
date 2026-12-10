// Effect state in a project file: which effect is in a slot and the settings it
// was configured with.
//
// The settings are the numbers, not the DSP state: a filter's coefficients are
// derived from its cutoff, Q and gain, so storing those and configuring again on
// load gives the same filter. Nothing here stores a delay line or an envelope.
#include "genesis/dsp/chain.hpp"
#include "genesis/project/session.hpp"

#include <string>

namespace genesis::project {
namespace {

using genesis::json::Value;

Value text(const std::string& value) {
    return Value::string(value);
}

template <typename... Ts>
struct Overloaded : Ts... {
    using Ts::operator()...;
};
template <typename... Ts>
Overloaded(Ts...) -> Overloaded<Ts...>;

std::string filter_kind_text(dsp::FilterKind kind) {
    return dsp::filter_kind_name(kind);
}

bool parse_filter_kind(const std::string& text_value, dsp::FilterKind& out) {
    for (const dsp::FilterKind kind : {dsp::FilterKind::Peak, dsp::FilterKind::LowShelf, dsp::FilterKind::HighShelf,
                                       dsp::FilterKind::HighPass, dsp::FilterKind::LowPass}) {
        if (dsp::filter_kind_name(kind) == text_value) {
            out = kind;
            return true;
        }
    }
    return false;
}

std::string delay_mode_text(dsp::DelayMode mode) {
    return mode == dsp::DelayMode::PingPong ? "ping_pong" : "stereo";
}

bool parse_delay_mode(const std::string& text_value, dsp::DelayMode& out) {
    if (text_value == "ping_pong") {
        out = dsp::DelayMode::PingPong;
        return true;
    }
    if (text_value == "stereo") {
        out = dsp::DelayMode::Stereo;
        return true;
    }
    return false;
}

std::string modulation_kind_text(dsp::ModulationKind kind) {
    return kind == dsp::ModulationKind::Flanger ? "flanger" : "chorus";
}

bool parse_modulation_kind(const std::string& text_value, dsp::ModulationKind& out) {
    if (text_value == "flanger") {
        out = dsp::ModulationKind::Flanger;
        return true;
    }
    if (text_value == "chorus") {
        out = dsp::ModulationKind::Chorus;
        return true;
    }
    return false;
}

std::string clip_kind_text(dsp::ClipKind kind) {
    return kind == dsp::ClipKind::Hard ? "hard" : "soft";
}

bool parse_clip_kind(const std::string& text_value, dsp::ClipKind& out) {
    if (text_value == "hard") {
        out = dsp::ClipKind::Hard;
        return true;
    }
    if (text_value == "soft") {
        out = dsp::ClipKind::Soft;
        return true;
    }
    return false;
}

bool fail(std::string* error, const std::string& message) {
    if (error != nullptr) {
        *error = message;
    }
    return false;
}

double read_number(const Value& object, const char* key, double fallback) {
    if (const Value* value = object.find(key)) {
        return value->as_double(fallback);
    }
    return fallback;
}

int read_int(const Value& object, const char* key, int fallback) {
    if (const Value* value = object.find(key)) {
        return value->as_int(fallback);
    }
    return fallback;
}

bool read_bool(const Value& object, const char* key, bool fallback) {
    if (const Value* value = object.find(key)) {
        return value->as_bool(fallback);
    }
    return fallback;
}

}  // namespace

Value effect_to_json(const dsp::Effect& effect) {
    Value out = Value::object();
    std::visit(Overloaded{
                   [&](const dsp::Biquad& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("biquad"));
                       out.set("kind", text(filter_kind_text(settings.kind)));
                       out.set("frequency_hz", Value::number(settings.frequency_hz));
                       out.set("q", Value::number(settings.q));
                       out.set("gain_db", Value::number(settings.gain_db));
                   },
                   [&](const dsp::FilterCascade& typed) {
                       out.set("type", text("filter_cascade"));
                       out.set("kind", text(filter_kind_text(typed.kind())));
                       out.set("frequency_hz", Value::number(typed.frequency_hz()));
                       out.set("q", Value::number(typed.q()));
                       out.set("gain_db", Value::number(typed.gain_db()));
                       out.set("stages", Value::integer(typed.stages()));
                   },
                   [&](const dsp::Compressor& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("compressor"));
                       out.set("threshold_db", Value::number(settings.threshold_db));
                       out.set("ratio", Value::number(settings.ratio));
                       out.set("attack_ms", Value::number(settings.attack_ms));
                       out.set("release_ms", Value::number(settings.release_ms));
                       out.set("knee_db", Value::number(settings.knee_db));
                       out.set("makeup_db", Value::number(settings.makeup_db));
                   },
                   [&](const dsp::Gate& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("gate"));
                       out.set("threshold_db", Value::number(settings.threshold_db));
                       out.set("attack_ms", Value::number(settings.attack_ms));
                       out.set("release_ms", Value::number(settings.release_ms));
                       out.set("range_db", Value::number(settings.range_db));
                   },
                   [&](const dsp::Limiter& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("limiter"));
                       out.set("ceiling_db", Value::number(settings.ceiling_db));
                       out.set("lookahead_ms", Value::number(settings.lookahead_ms));
                       out.set("release_ms", Value::number(settings.release_ms));
                   },
                   [&](const dsp::Clipper& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("clipper"));
                       out.set("kind", text(clip_kind_text(settings.kind)));
                       out.set("drive_db", Value::number(settings.drive_db));
                       out.set("ceiling_db", Value::number(settings.ceiling_db));
                   },
                   [&](const dsp::StereoDelay& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("stereo_delay"));
                       out.set("mode", text(delay_mode_text(settings.mode)));
                       out.set("left_ms", Value::number(settings.left_ms));
                       out.set("right_ms", Value::number(settings.right_ms));
                       out.set("feedback", Value::number(settings.feedback));
                       out.set("wet", Value::number(settings.wet));
                       out.set("damping_hz", Value::number(settings.damping_hz));
                   },
                   [&](const dsp::Reverb& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("reverb"));
                       out.set("pre_delay_ms", Value::number(settings.pre_delay_ms));
                       out.set("decay_seconds", Value::number(settings.decay_seconds));
                       out.set("size", Value::number(settings.size));
                       out.set("damping_hz", Value::number(settings.damping_hz));
                       out.set("diffusion", Value::number(settings.diffusion));
                       out.set("wet", Value::number(settings.wet));
                   },
                   [&](const dsp::Tremolo& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("tremolo"));
                       out.set("rate_hz", Value::number(settings.rate_hz));
                       out.set("depth", Value::number(settings.depth));
                       out.set("phase", Value::number(settings.phase));
                   },
                   [&](const dsp::Modulation& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("modulation"));
                       out.set("kind", text(modulation_kind_text(settings.kind)));
                       out.set("rate_hz", Value::number(settings.rate_hz));
                       out.set("depth_ms", Value::number(settings.depth_ms));
                       out.set("base_ms", Value::number(settings.base_ms));
                       out.set("feedback", Value::number(settings.feedback));
                       out.set("wet", Value::number(settings.wet));
                   },
                   [&](const dsp::Phaser& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("phaser"));
                       out.set("rate_hz", Value::number(settings.rate_hz));
                       out.set("stages", Value::integer(settings.stages));
                       out.set("depth", Value::number(settings.depth));
                       out.set("centre_hz", Value::number(settings.centre_hz));
                       out.set("feedback", Value::number(settings.feedback));
                       out.set("wet", Value::number(settings.wet));
                   },
                   [&](const dsp::Saturation& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("saturation"));
                       out.set("drive_db", Value::number(settings.drive_db));
                       out.set("tone_hz", Value::number(settings.tone_hz));
                       out.set("mix", Value::number(settings.mix));
                   },
                   [&](const dsp::Bitcrusher& typed) {
                       const auto& settings = typed.settings();
                       out.set("type", text("bitcrusher"));
                       out.set("bits", Value::integer(settings.bits));
                       out.set("downsample", Value::integer(settings.downsample));
                       out.set("mix", Value::number(settings.mix));
                   },
               },
               effect);
    return out;
}

bool effect_from_json(const Value& value, double sample_rate, dsp::Effect& out, std::string* error) {
    if (!value.is_object()) {
        return fail(error, "effect state is not an object");
    }
    const Value* type_value = value.find("type");
    if (type_value == nullptr) {
        return fail(error, "effect state has no type");
    }
    const std::string type = type_value->as_string();
    if (type == "biquad") {
        dsp::BiquadSettings settings;
        const Value* kind = value.find("kind");
        if (kind != nullptr && !parse_filter_kind(kind->as_string(), settings.kind)) {
            return fail(error, "effect state has an unknown filter kind");
        }
        settings.frequency_hz = read_number(value, "frequency_hz", settings.frequency_hz);
        settings.q = read_number(value, "q", settings.q);
        settings.gain_db = read_number(value, "gain_db", settings.gain_db);
        dsp::Biquad effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "filter_cascade") {
        dsp::FilterKind kind = dsp::FilterKind::Peak;
        const Value* kind_value = value.find("kind");
        if (kind_value != nullptr && !parse_filter_kind(kind_value->as_string(), kind)) {
            return fail(error, "effect state has an unknown filter kind");
        }
        dsp::FilterCascade effect;
        if (!effect.configure(kind, read_number(value, "frequency_hz", 1000.0), read_number(value, "q", 0.707),
                              read_number(value, "gain_db", 0.0), read_int(value, "stages", 2), sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "compressor") {
        dsp::CompressorSettings settings;
        settings.threshold_db = read_number(value, "threshold_db", settings.threshold_db);
        settings.ratio = read_number(value, "ratio", settings.ratio);
        settings.attack_ms = read_number(value, "attack_ms", settings.attack_ms);
        settings.release_ms = read_number(value, "release_ms", settings.release_ms);
        settings.knee_db = read_number(value, "knee_db", settings.knee_db);
        settings.makeup_db = read_number(value, "makeup_db", settings.makeup_db);
        dsp::Compressor effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "gate") {
        dsp::GateSettings settings;
        settings.threshold_db = read_number(value, "threshold_db", settings.threshold_db);
        settings.attack_ms = read_number(value, "attack_ms", settings.attack_ms);
        settings.release_ms = read_number(value, "release_ms", settings.release_ms);
        settings.range_db = read_number(value, "range_db", settings.range_db);
        dsp::Gate effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "limiter") {
        dsp::LimiterSettings settings;
        settings.ceiling_db = read_number(value, "ceiling_db", settings.ceiling_db);
        settings.lookahead_ms = read_number(value, "lookahead_ms", settings.lookahead_ms);
        settings.release_ms = read_number(value, "release_ms", settings.release_ms);
        dsp::Limiter effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "clipper") {
        dsp::ClipperSettings settings;
        const Value* kind = value.find("kind");
        if (kind != nullptr && !parse_clip_kind(kind->as_string(), settings.kind)) {
            return fail(error, "effect state has an unknown clip kind");
        }
        settings.drive_db = read_number(value, "drive_db", settings.drive_db);
        settings.ceiling_db = read_number(value, "ceiling_db", settings.ceiling_db);
        dsp::Clipper effect;
        if (!effect.configure(settings, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "stereo_delay") {
        dsp::DelaySettings settings;
        const Value* mode = value.find("mode");
        if (mode != nullptr && !parse_delay_mode(mode->as_string(), settings.mode)) {
            return fail(error, "effect state has an unknown delay mode");
        }
        settings.left_ms = read_number(value, "left_ms", settings.left_ms);
        settings.right_ms = read_number(value, "right_ms", settings.right_ms);
        settings.feedback = read_number(value, "feedback", settings.feedback);
        settings.wet = read_number(value, "wet", settings.wet);
        settings.damping_hz = read_number(value, "damping_hz", settings.damping_hz);
        dsp::StereoDelay effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "reverb") {
        dsp::ReverbSettings settings;
        settings.pre_delay_ms = read_number(value, "pre_delay_ms", settings.pre_delay_ms);
        settings.decay_seconds = read_number(value, "decay_seconds", settings.decay_seconds);
        settings.size = read_number(value, "size", settings.size);
        settings.damping_hz = read_number(value, "damping_hz", settings.damping_hz);
        settings.diffusion = read_number(value, "diffusion", settings.diffusion);
        settings.wet = read_number(value, "wet", settings.wet);
        dsp::Reverb effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "tremolo") {
        dsp::TremoloSettings settings;
        settings.rate_hz = read_number(value, "rate_hz", settings.rate_hz);
        settings.depth = read_number(value, "depth", settings.depth);
        settings.phase = read_number(value, "phase", settings.phase);
        dsp::Tremolo effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "modulation") {
        dsp::ModulationSettings settings;
        const Value* kind = value.find("kind");
        if (kind != nullptr && !parse_modulation_kind(kind->as_string(), settings.kind)) {
            return fail(error, "effect state has an unknown modulation kind");
        }
        settings.rate_hz = read_number(value, "rate_hz", settings.rate_hz);
        settings.depth_ms = read_number(value, "depth_ms", settings.depth_ms);
        settings.base_ms = read_number(value, "base_ms", settings.base_ms);
        settings.feedback = read_number(value, "feedback", settings.feedback);
        settings.wet = read_number(value, "wet", settings.wet);
        dsp::Modulation effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "phaser") {
        dsp::PhaserSettings settings;
        settings.rate_hz = read_number(value, "rate_hz", settings.rate_hz);
        settings.stages = read_int(value, "stages", settings.stages);
        settings.depth = read_number(value, "depth", settings.depth);
        settings.centre_hz = read_number(value, "centre_hz", settings.centre_hz);
        settings.feedback = read_number(value, "feedback", settings.feedback);
        settings.wet = read_number(value, "wet", settings.wet);
        dsp::Phaser effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "saturation") {
        dsp::SaturationSettings settings;
        settings.drive_db = read_number(value, "drive_db", settings.drive_db);
        settings.tone_hz = read_number(value, "tone_hz", settings.tone_hz);
        settings.mix = read_number(value, "mix", settings.mix);
        dsp::Saturation effect;
        if (!effect.configure(settings, sample_rate, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    if (type == "bitcrusher") {
        dsp::BitcrusherSettings settings;
        settings.bits = read_int(value, "bits", settings.bits);
        settings.downsample = read_int(value, "downsample", settings.downsample);
        settings.mix = read_number(value, "mix", settings.mix);
        dsp::Bitcrusher effect;
        if (!effect.configure(settings, error)) {
            return false;
        }
        out = std::move(effect);
        return true;
    }
    (void)read_bool;
    return fail(error, "effect state names an effect this build does not have: " + type);
}

}  // namespace genesis::project

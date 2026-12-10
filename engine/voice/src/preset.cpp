#include "genesis/voice/preset.hpp"

#include <string>
#include <vector>

namespace genesis::voice {
namespace {

PolySettings base() {
    PolySettings settings;
    settings.max_voices = 8;
    settings.stealing = Stealing::Quietest;
    settings.table = "saw";
    settings.voice.stack.sample_rate = 48000.0;
    settings.voice.stack.unison = 1;
    settings.voice.stack.unison_detune_cents = 0.0;
    settings.voice.stack.unison_spread = 0.0;
    settings.voice.stack.wavetable_level = 0.7;
    settings.voice.stack.drift_cents = 0.0;
    settings.voice.stack.seed = 1u;
    settings.voice.stack.scan.mode = oscillator::ScanMode::Static;
    settings.voice.stack.scan.rate_hz = 0.5;
    settings.voice.stack.scan.depth = 0.0;
    settings.voice.stack.scan.position = 0.0;
    settings.voice.amp_envelope.attack_s = 0.005;
    settings.voice.amp_envelope.decay_s = 0.1;
    settings.voice.amp_envelope.sustain = 0.8;
    settings.voice.amp_envelope.release_s = 0.15;
    settings.voice.amp_envelope.curve = Curve::Exponential;
    settings.voice.filter_envelope.attack_s = 0.005;
    settings.voice.filter_envelope.decay_s = 0.2;
    settings.voice.filter_envelope.sustain = 0.0;
    settings.voice.filter_envelope.release_s = 0.2;
    settings.voice.filter_envelope.curve = Curve::Exponential;
    settings.voice.filter.mode = FilterMode::LowPass;
    settings.voice.filter.cutoff_hz = 6000.0;
    settings.voice.filter.resonance = 0.0;
    settings.voice.filter.env_amount_hz = 0.0;
    settings.voice.filter.keytrack = 0.0;
    settings.voice.lfo1.shape = LfoShape::Sine;
    settings.voice.lfo1.rate_hz = 1.0;
    settings.voice.lfo1.depth = 1.0;
    settings.voice.lfo2.shape = LfoShape::Triangle;
    settings.voice.lfo2.rate_hz = 0.25;
    settings.voice.lfo2.depth = 1.0;
    return settings;
}

void route(PolySettings& settings, ModSource source, ModDest dest, double depth) {
    settings.voice.matrix.add_route({source, dest, depth}, nullptr);
}

VoicePreset make_init() {
    VoicePreset preset;
    preset.name = "init";
    preset.description = "One saw, filter open, short envelope: the blank starting point.";
    preset.settings = base();
    return preset;
}

VoicePreset make_warm_pad() {
    VoicePreset preset;
    preset.name = "warm_pad";
    preset.description = "Four detuned voices scanning a sine-to-square table, slow swell, filter breathing.";
    preset.settings = base();
    PolySettings& settings = preset.settings;
    settings.table = "basic";
    settings.max_voices = 8;
    settings.voice.stack.unison = 4;
    settings.voice.stack.unison_detune_cents = 14.0;
    settings.voice.stack.unison_spread = 0.9;
    settings.voice.stack.wavetable_level = 0.5;
    settings.voice.stack.drift_cents = 4.0;
    settings.voice.stack.scan.mode = oscillator::ScanMode::PingPong;
    settings.voice.stack.scan.rate_hz = 0.12;
    settings.voice.stack.scan.depth = 0.6;
    settings.voice.stack.scan.position = 0.2;
    settings.voice.amp_envelope.attack_s = 0.6;
    settings.voice.amp_envelope.decay_s = 0.8;
    settings.voice.amp_envelope.sustain = 0.7;
    settings.voice.amp_envelope.release_s = 1.2;
    settings.voice.filter_envelope.attack_s = 0.9;
    settings.voice.filter_envelope.decay_s = 1.5;
    settings.voice.filter_envelope.sustain = 0.4;
    settings.voice.filter_envelope.release_s = 1.2;
    settings.voice.filter.cutoff_hz = 700.0;
    settings.voice.filter.resonance = 0.15;
    settings.voice.filter.env_amount_hz = 2200.0;
    settings.voice.lfo1.rate_hz = 0.18;
    settings.voice.lfo2.rate_hz = 0.11;
    route(settings, ModSource::Lfo1, ModDest::CutoffHz, 700.0);
    route(settings, ModSource::Lfo2, ModDest::Pan, 0.35);
    return preset;
}

VoicePreset make_glass_bell() {
    VoicePreset preset;
    preset.name = "glass_bell";
    preset.description = "A struck bell: fast attack, long decay, no sustain, the cutoff following the note.";
    preset.settings = base();
    PolySettings& settings = preset.settings;
    settings.table = "bell";
    settings.voice.stack.unison = 2;
    settings.voice.stack.unison_detune_cents = 5.0;
    settings.voice.stack.unison_spread = 0.5;
    settings.voice.amp_envelope.attack_s = 0.002;
    settings.voice.amp_envelope.decay_s = 1.6;
    settings.voice.amp_envelope.sustain = 0.0;
    settings.voice.amp_envelope.release_s = 0.9;
    settings.voice.filter_envelope.attack_s = 0.001;
    settings.voice.filter_envelope.decay_s = 0.8;
    settings.voice.filter_envelope.sustain = 0.0;
    settings.voice.filter.cutoff_hz = 4000.0;
    settings.voice.filter.env_amount_hz = 6000.0;
    settings.voice.filter.keytrack = 0.5;
    return preset;
}

VoicePreset make_acid_bass() {
    VoicePreset preset;
    preset.name = "acid_bass";
    preset.description = "One saw through a resonant filter with a fast envelope: the classic squelch.";
    preset.settings = base();
    PolySettings& settings = preset.settings;
    settings.max_voices = 1;
    settings.stealing = Stealing::Oldest;
    settings.table = "saw";
    settings.voice.stack.wavetable_level = 0.8;
    settings.voice.amp_envelope.attack_s = 0.002;
    settings.voice.amp_envelope.decay_s = 0.18;
    settings.voice.amp_envelope.sustain = 0.55;
    settings.voice.amp_envelope.release_s = 0.08;
    settings.voice.filter_envelope.attack_s = 0.001;
    settings.voice.filter_envelope.decay_s = 0.22;
    settings.voice.filter_envelope.sustain = 0.05;
    settings.voice.filter_envelope.release_s = 0.1;
    settings.voice.filter.cutoff_hz = 260.0;
    settings.voice.filter.resonance = 0.72;
    settings.voice.filter.env_amount_hz = 3200.0;
    settings.voice.filter.keytrack = 0.3;
    return preset;
}

VoicePreset make_pluck() {
    VoicePreset preset;
    preset.name = "pluck";
    preset.description = "A short pulse-width sweep with a quick filter drop: a plucked string, roughly.";
    preset.settings = base();
    PolySettings& settings = preset.settings;
    settings.table = "pulse_sweep";
    settings.max_voices = 8;
    settings.voice.stack.unison = 2;
    settings.voice.stack.unison_detune_cents = 7.0;
    settings.voice.stack.unison_spread = 0.6;
    settings.voice.stack.scan.mode = oscillator::ScanMode::PingPong;
    settings.voice.stack.scan.rate_hz = 3.0;
    settings.voice.stack.scan.depth = 0.8;
    settings.voice.amp_envelope.attack_s = 0.002;
    settings.voice.amp_envelope.decay_s = 0.35;
    settings.voice.amp_envelope.sustain = 0.0;
    settings.voice.amp_envelope.release_s = 0.3;
    settings.voice.filter_envelope.attack_s = 0.001;
    settings.voice.filter_envelope.decay_s = 0.18;
    settings.voice.filter_envelope.sustain = 0.0;
    settings.voice.filter.cutoff_hz = 900.0;
    settings.voice.filter.resonance = 0.3;
    settings.voice.filter.env_amount_hz = 5000.0;
    settings.voice.filter.keytrack = 0.4;
    return preset;
}

VoicePreset make_drone() {
    VoicePreset preset;
    preset.name = "drone";
    preset.description = "Six voices drifting through a slow scan, filter barely moving: a bed, not a lead.";
    preset.settings = base();
    PolySettings& settings = preset.settings;
    settings.table = "basic";
    settings.max_voices = 6;
    settings.stealing = Stealing::Oldest;
    settings.voice.stack.unison = 6;
    settings.voice.stack.unison_detune_cents = 22.0;
    settings.voice.stack.unison_spread = 1.0;
    settings.voice.stack.wavetable_level = 0.35;
    settings.voice.stack.drift_cents = 8.0;
    settings.voice.stack.scan.mode = oscillator::ScanMode::Forward;
    settings.voice.stack.scan.rate_hz = 0.05;
    settings.voice.stack.scan.depth = 1.0;
    settings.voice.stack.noise_on = true;
    settings.voice.stack.noise_level = 0.02;
    settings.voice.amp_envelope.attack_s = 1.5;
    settings.voice.amp_envelope.decay_s = 1.0;
    settings.voice.amp_envelope.sustain = 0.9;
    settings.voice.amp_envelope.release_s = 2.5;
    settings.voice.filter.cutoff_hz = 1100.0;
    settings.voice.filter.resonance = 0.1;
    settings.voice.filter.env_amount_hz = 800.0;
    settings.voice.lfo1.rate_hz = 0.07;
    route(settings, ModSource::Lfo1, ModDest::CutoffHz, 500.0);
    return preset;
}

VoicePreset make_perc() {
    VoicePreset preset;
    preset.name = "perc";
    preset.description = "A hit, not a note: noise and a click through a filter that shuts fast, the cutoff following the pad.";
    preset.settings = base();
    PolySettings& settings = preset.settings;
    settings.table = "saw";
    settings.max_voices = kMaxPoolVoices;
    settings.stealing = Stealing::Oldest;
    settings.voice.stack.unison = 1;
    settings.voice.stack.wavetable_level = 0.2;
    settings.voice.stack.analog_on = true;
    settings.voice.stack.analog_shape = oscillator::AnalogShape::Square;
    settings.voice.stack.analog_level = 0.45;
    settings.voice.stack.noise_on = true;
    settings.voice.stack.noise_level = 0.55;
    settings.voice.stack.drift_cents = 0.0;
    settings.voice.amp_envelope.attack_s = 0.0005;
    settings.voice.amp_envelope.decay_s = 0.25;
    settings.voice.amp_envelope.sustain = 0.0;
    settings.voice.amp_envelope.release_s = 0.06;
    settings.voice.filter_envelope.attack_s = 0.0005;
    settings.voice.filter_envelope.decay_s = 0.05;
    settings.voice.filter_envelope.sustain = 0.0;
    settings.voice.filter_envelope.release_s = 0.02;
    settings.voice.filter.cutoff_hz = 700.0;
    settings.voice.filter.resonance = 0.25;
    settings.voice.filter.env_amount_hz = 6000.0;
    settings.voice.filter.keytrack = 1.0;
    return preset;
}

}  // namespace

std::vector<std::string> preset_names() {
    return {"init", "warm_pad", "glass_bell", "acid_bass", "pluck", "drone", "perc"};
}

bool find_preset(std::string_view name, VoicePreset* out) {
    if (out == nullptr) return false;
    VoicePreset preset;
    if (name == "init") {
        preset = make_init();
    } else if (name == "warm_pad") {
        preset = make_warm_pad();
    } else if (name == "glass_bell") {
        preset = make_glass_bell();
    } else if (name == "acid_bass") {
        preset = make_acid_bass();
    } else if (name == "pluck") {
        preset = make_pluck();
    } else if (name == "drone") {
        preset = make_drone();
    } else if (name == "perc") {
        preset = make_perc();
    } else {
        return false;
    }
    *out = std::move(preset);
    return true;
}

std::string default_preset_name() { return "init"; }

}  // namespace genesis::voice

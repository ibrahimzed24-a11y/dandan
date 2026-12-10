// The voice in a project file.
//
// What is stored is the settings, never the running state: a voice is rebuilt from
// its numbers when a project opens, exactly as the effects are. The wavetable travels
// by name, because a table cannot be saved yet (KNOWN_ISSUES 73), and the preset name
// is kept only as a label - the settings are authoritative, so a project saved from a
// tweaked preset reopens as the tweak, not as the preset.
#include "genesis/project/project.hpp"
#include "genesis/voice/preset.hpp"

#include <string>
#include <vector>

namespace genesis::project {
namespace {

using genesis::json::Value;

void collect_unknown(const Value& object, const std::vector<std::string>& known, const std::string& prefix,
                     std::vector<std::string>* warnings) {
    if (warnings == nullptr) return;
    for (const auto& member : object.members()) {
        bool found = false;
        for (const auto& name : known) {
            if (member.first == name) {
                found = true;
                break;
            }
        }
        if (!found) warnings->push_back(prefix + member.first + " is not understood by this build");
    }
}

void read_double(const Value& object, const std::string& key, double& out) {
    if (const Value* value = object.find(key); value != nullptr && value->is_number()) out = value->as_double();
}

void read_int(const Value& object, const std::string& key, int& out) {
    if (const Value* value = object.find(key); value != nullptr && value->is_number()) out = static_cast<int>(value->as_int());
}

void read_bool(const Value& object, const std::string& key, bool& out) {
    if (const Value* value = object.find(key); value != nullptr && value->is_bool()) out = value->as_bool();
}

void read_string(const Value& object, const std::string& key, std::string& out) {
    if (const Value* value = object.find(key); value != nullptr && value->is_string()) out = value->as_string();
}

Value envelope_to_json(const voice::EnvelopeSettings& envelope) {
    Value object = Value::object();
    object.set("attack_s", Value::number(envelope.attack_s));
    object.set("decay_s", Value::number(envelope.decay_s));
    object.set("sustain", Value::number(envelope.sustain));
    object.set("release_s", Value::number(envelope.release_s));
    object.set("curve", Value::string(voice::curve_name(envelope.curve)));
    return object;
}

void envelope_from_json(const Value& object, voice::EnvelopeSettings& envelope) {
    read_double(object, "attack_s", envelope.attack_s);
    read_double(object, "decay_s", envelope.decay_s);
    read_double(object, "sustain", envelope.sustain);
    read_double(object, "release_s", envelope.release_s);
    if (const Value* curve = object.find("curve"); curve != nullptr && curve->is_string()) {
        voice::Curve parsed = envelope.curve;
        if (voice::parse_curve(curve->as_string(), &parsed)) envelope.curve = parsed;
    }
}

Value lfo_to_json(const voice::LfoSettings& lfo) {
    Value object = Value::object();
    object.set("shape", Value::string(voice::lfo_shape_name(lfo.shape)));
    object.set("rate_hz", Value::number(lfo.rate_hz));
    object.set("phase", Value::number(lfo.phase));
    object.set("depth", Value::number(lfo.depth));
    return object;
}

void lfo_from_json(const Value& object, voice::LfoSettings& lfo) {
    if (const Value* shape = object.find("shape"); shape != nullptr && shape->is_string()) {
        voice::LfoShape parsed = lfo.shape;
        if (voice::parse_lfo_shape(shape->as_string(), &parsed)) lfo.shape = parsed;
    }
    read_double(object, "rate_hz", lfo.rate_hz);
    read_double(object, "phase", lfo.phase);
    read_double(object, "depth", lfo.depth);
}

}  // namespace

Value voice_parts_to_json(const std::vector<Project::PartVoice>& parts);
void voice_parts_from_json(const Value& array, std::vector<Project::PartVoice>& out,
                           std::vector<std::string>* warnings);

Value voice_to_json(const voice::PolySettings& settings, const std::string& preset_name,
                    const std::vector<Project::PartVoice>& parts) {
    const voice::VoiceSettings& v = settings.voice;

    Value stack = Value::object();
    stack.set("unison", Value::integer(v.stack.unison));
    stack.set("unison_detune_cents", Value::number(v.stack.unison_detune_cents));
    stack.set("unison_spread", Value::number(v.stack.unison_spread));
    stack.set("wavetable_level", Value::number(v.stack.wavetable_level));
    stack.set("analog_on", Value::boolean(v.stack.analog_on));
    stack.set("analog_shape", Value::string(oscillator::analog_shape_name(v.stack.analog_shape)));
    stack.set("analog_level", Value::number(v.stack.analog_level));
    stack.set("analog_pulse_width", Value::number(v.stack.analog_pulse_width));
    stack.set("analog_detune_cents", Value::number(v.stack.analog_detune_cents));
    stack.set("sub_on", Value::boolean(v.stack.sub_on));
    stack.set("sub_level", Value::number(v.stack.sub_level));
    stack.set("noise_on", Value::boolean(v.stack.noise_on));
    stack.set("noise_level", Value::number(v.stack.noise_level));
    stack.set("drift_cents", Value::number(v.stack.drift_cents));
    stack.set("seed", Value::unsigned_integer(v.stack.seed));

    Value scan = Value::object();
    scan.set("mode", Value::string(oscillator::scan_mode_name(v.stack.scan.mode)));
    scan.set("rate_hz", Value::number(v.stack.scan.rate_hz));
    scan.set("depth", Value::number(v.stack.scan.depth));
    scan.set("position", Value::number(v.stack.scan.position));
    stack.set("scan", std::move(scan));

    Value filter = Value::object();
    filter.set("mode", Value::string(voice::filter_mode_name(v.filter.mode)));
    filter.set("cutoff_hz", Value::number(v.filter.cutoff_hz));
    filter.set("resonance", Value::number(v.filter.resonance));
    filter.set("drive", Value::number(v.filter.drive));
    filter.set("env_amount_hz", Value::number(v.filter.env_amount_hz));
    filter.set("keytrack", Value::number(v.filter.keytrack));

    Value matrix = Value::array();
    for (int i = 0; i < v.matrix.route_count(); ++i) {
        const voice::ModRoute& route = v.matrix.route(i);
        Value entry = Value::object();
        entry.set("source", Value::string(voice::mod_source_name(route.source)));
        entry.set("dest", Value::string(voice::mod_dest_name(route.dest)));
        entry.set("depth", Value::number(route.depth));
        matrix.push(std::move(entry));
    }

    Value object = Value::object();
    object.set("preset", Value::string(preset_name));
    object.set("table", Value::string(settings.table));
    object.set("max_voices", Value::integer(settings.max_voices));
    object.set("stealing", Value::string(voice::stealing_name(settings.stealing)));
    object.set("stack", std::move(stack));
    object.set("amp_envelope", envelope_to_json(v.amp_envelope));
    object.set("filter_envelope", envelope_to_json(v.filter_envelope));
    object.set("filter", std::move(filter));
    object.set("lfo1", lfo_to_json(v.lfo1));
    object.set("lfo2", lfo_to_json(v.lfo2));
    object.set("matrix", std::move(matrix));
    object.set("parts", voice_parts_to_json(parts));
    return object;
}

Value voice_parts_to_json(const std::vector<Project::PartVoice>& parts) {
    Value array = Value::array();
    for (const auto& part : parts) {
        Value entry = Value::object();
        entry.set("part", Value::string(part.part));
        entry.set("preset", Value::string(part.preset));
        entry.set("settings", voice_to_json(part.settings, part.preset));
        array.push(std::move(entry));
    }
    return array;
}

void voice_parts_from_json(const Value& array, std::vector<Project::PartVoice>& out,
                           std::vector<std::string>* warnings) {
    out.clear();
    if (!array.is_array()) {
        if (warnings != nullptr) warnings->push_back("voice.parts is not an array and was ignored");
        return;
    }
    int index = 0;
    for (const Value& entry : array.elements()) {
        const std::string prefix = "voice.parts[" + std::to_string(index) + "].";
        ++index;
        if (!entry.is_object()) {
            if (warnings != nullptr) warnings->push_back(prefix + " is not an object and was ignored");
            continue;
        }
        collect_unknown(entry, {"part", "preset", "settings"}, prefix, warnings);
        Project::PartVoice part;
        read_string(entry, "part", part.part);
        read_string(entry, "preset", part.preset);
        if (const Value* settings = entry.find("settings"); settings != nullptr && settings->is_object()) {
            std::string preset_name = part.preset;
            voice_from_json(*settings, part.settings, preset_name, warnings);
            if (part.preset.empty()) part.preset = preset_name;
        }
        if (part.part.empty()) continue;
        out.push_back(std::move(part));
    }
}

bool voice_from_json(const Value& object, voice::PolySettings& out, std::string& preset_name,
                     std::vector<std::string>* warnings, std::vector<Project::PartVoice>* parts_out) {
    if (!object.is_object()) {
        if (warnings != nullptr) warnings->push_back("voice is not an object and was ignored");
        return true;
    }
    collect_unknown(object,
                    {"preset", "table", "max_voices", "stealing", "stack", "amp_envelope", "filter_envelope", "filter",
                     "lfo1", "lfo2", "matrix", "parts"},
                    "voice.", warnings);

    // A preset name seeds the settings; anything stored explicitly then wins, so a
    // project saved from a tweaked preset reopens as the tweak.
    std::string name = preset_name;
    read_string(object, "preset", name);
    voice::VoicePreset preset;
    if (voice::find_preset(name, &preset)) {
        out = preset.settings;
        preset_name = name;
    }

    read_string(object, "table", out.table);
    read_int(object, "max_voices", out.max_voices);
    if (const Value* stealing = object.find("stealing"); stealing != nullptr && stealing->is_string()) {
        voice::Stealing parsed = out.stealing;
        if (voice::parse_stealing(stealing->as_string(), &parsed)) out.stealing = parsed;
    }

    voice::VoiceSettings& v = out.voice;
    if (const Value* stack = object.find("stack"); stack != nullptr && stack->is_object()) {
        collect_unknown(*stack,
                        {"unison", "unison_detune_cents", "unison_spread", "wavetable_level", "analog_on",
                         "analog_shape", "analog_level", "analog_pulse_width", "analog_detune_cents", "sub_on",
                         "sub_level", "noise_on", "noise_level", "drift_cents", "seed", "scan"},
                        "voice.stack.", warnings);
        read_int(*stack, "unison", v.stack.unison);
        read_double(*stack, "unison_detune_cents", v.stack.unison_detune_cents);
        read_double(*stack, "unison_spread", v.stack.unison_spread);
        read_double(*stack, "wavetable_level", v.stack.wavetable_level);
        read_bool(*stack, "analog_on", v.stack.analog_on);
        read_double(*stack, "analog_level", v.stack.analog_level);
        read_double(*stack, "analog_pulse_width", v.stack.analog_pulse_width);
        read_double(*stack, "analog_detune_cents", v.stack.analog_detune_cents);
        read_bool(*stack, "sub_on", v.stack.sub_on);
        read_double(*stack, "sub_level", v.stack.sub_level);
        read_bool(*stack, "noise_on", v.stack.noise_on);
        read_double(*stack, "noise_level", v.stack.noise_level);
        read_double(*stack, "drift_cents", v.stack.drift_cents);
        if (const Value* seed = stack->find("seed"); seed != nullptr && seed->is_number()) {
            v.stack.seed = static_cast<std::uint32_t>(seed->as_int());
        }
        if (const Value* shape = stack->find("analog_shape"); shape != nullptr && shape->is_string()) {
            oscillator::AnalogShape parsed = v.stack.analog_shape;
            if (oscillator::parse_analog_shape(shape->as_string(), &parsed)) v.stack.analog_shape = parsed;
        }
        if (const Value* scan = stack->find("scan"); scan != nullptr && scan->is_object()) {
            collect_unknown(*scan, {"mode", "rate_hz", "depth", "position"}, "voice.stack.scan.", warnings);
            if (const Value* mode = scan->find("mode"); mode != nullptr && mode->is_string()) {
                oscillator::ScanMode parsed = v.stack.scan.mode;
                if (oscillator::parse_scan_mode(mode->as_string(), &parsed)) v.stack.scan.mode = parsed;
            }
            read_double(*scan, "rate_hz", v.stack.scan.rate_hz);
            read_double(*scan, "depth", v.stack.scan.depth);
            read_double(*scan, "position", v.stack.scan.position);
        }
    }

    if (const Value* envelope = object.find("amp_envelope"); envelope != nullptr && envelope->is_object()) {
        collect_unknown(*envelope, {"attack_s", "decay_s", "sustain", "release_s", "curve"},
                        "voice.amp_envelope.", warnings);
        envelope_from_json(*envelope, v.amp_envelope);
    }
    if (const Value* envelope = object.find("filter_envelope"); envelope != nullptr && envelope->is_object()) {
        collect_unknown(*envelope, {"attack_s", "decay_s", "sustain", "release_s", "curve"},
                        "voice.filter_envelope.", warnings);
        envelope_from_json(*envelope, v.filter_envelope);
    }

    if (const Value* filter = object.find("filter"); filter != nullptr && filter->is_object()) {
        collect_unknown(*filter, {"mode", "cutoff_hz", "resonance", "drive", "env_amount_hz", "keytrack"},
                        "voice.filter.", warnings);
        if (const Value* mode = filter->find("mode"); mode != nullptr && mode->is_string()) {
            voice::FilterMode parsed = v.filter.mode;
            if (voice::parse_filter_mode(mode->as_string(), &parsed)) v.filter.mode = parsed;
        }
        read_double(*filter, "cutoff_hz", v.filter.cutoff_hz);
        read_double(*filter, "resonance", v.filter.resonance);
        read_double(*filter, "drive", v.filter.drive);
        read_double(*filter, "env_amount_hz", v.filter.env_amount_hz);
        read_double(*filter, "keytrack", v.filter.keytrack);
    }

    if (const Value* lfo = object.find("lfo1"); lfo != nullptr && lfo->is_object()) {
        collect_unknown(*lfo, {"shape", "rate_hz", "phase", "depth"}, "voice.lfo1.", warnings);
        lfo_from_json(*lfo, v.lfo1);
    }
    if (const Value* lfo = object.find("lfo2"); lfo != nullptr && lfo->is_object()) {
        collect_unknown(*lfo, {"shape", "rate_hz", "phase", "depth"}, "voice.lfo2.", warnings);
        lfo_from_json(*lfo, v.lfo2);
    }

    if (const Value* matrix = object.find("matrix"); matrix != nullptr && matrix->is_array()) {
        v.matrix.clear();
        for (const Value& entry : matrix->elements()) {
            if (!entry.is_object()) continue;
            voice::ModRoute route;
            if (const Value* source = entry.find("source"); source != nullptr && source->is_string()) {
                voice::parse_mod_source(source->as_string(), &route.source);
            }
            if (const Value* dest = entry.find("dest"); dest != nullptr && dest->is_string()) {
                voice::parse_mod_dest(dest->as_string(), &route.dest);
            }
            read_double(entry, "depth", route.depth);
            v.matrix.add_route(route, nullptr);
        }
    }

    if (parts_out != nullptr) {
        if (const Value* parts = object.find("parts"); parts != nullptr) {
            voice_parts_from_json(*parts, *parts_out, warnings);
        } else {
            parts_out->clear();
        }
    }
    return true;
}

}  // namespace genesis::project

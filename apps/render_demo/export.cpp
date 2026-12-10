#include "export.hpp"

#include "genesis/midi/writer.hpp"
#include "genesis/project/json.hpp"

#include <fstream>

namespace genesis::app {
namespace {

json::Value string_value(const std::string& text) {
    return json::Value::string(text);
}

json::Value note_array(const pattern::Pattern& pattern) {
    json::Value notes = json::Value::array();
    for (const auto& note : pattern.notes) {
        json::Value item = json::Value::object();
        item.set("pitch", json::Value::integer(note.pitch));
        item.set("start", json::Value::integer(note.start));
        item.set("length", json::Value::integer(note.duration));
        item.set("velocity", json::Value::integer(note.velocity));
        item.set("channel", json::Value::integer(note.channel));
        notes.push(std::move(item));
    }
    return notes;
}

json::Value drum_channels(const drums::Pattern& pattern) {
    json::Value channels = json::Value::array();
    for (const auto& channel : pattern.channels) {
        json::Value item = json::Value::object();
        item.set("instrument", string_value(drums::instrument_name(channel.instrument)));
        item.set("name", string_value(channel.name));
        item.set("midi_note", json::Value::integer(channel.midi_note));
        item.set("mute", json::Value::boolean(channel.mute));
        item.set("solo", json::Value::boolean(channel.solo));
        json::Value steps = json::Value::array();
        for (const auto& step : channel.steps) {
            json::Value entry = json::Value::object();
            entry.set("on", json::Value::boolean(step.on));
            entry.set("velocity", json::Value::integer(step.velocity));
            entry.set("probability", json::Value::number(step.probability));
            entry.set("offset_ticks", json::Value::integer(step.offset_ticks));
            entry.set("accent", json::Value::boolean(step.accent));
            entry.set("ghost", json::Value::boolean(step.ghost));
            entry.set("ratchet", json::Value::integer(step.ratchet));
            steps.push(std::move(entry));
        }
        item.set("steps", std::move(steps));
        channels.push(std::move(item));
    }
    return channels;
}

json::Value progression_array(const harmony::Progression& progression) {
    json::Value chords = json::Value::array();
    for (const auto& span : progression.chords) {
        json::Value item = json::Value::object();
        item.set("degree", json::Value::integer(span.degree));
        item.set("root_pc", json::Value::integer(span.chord.root_pc));
        item.set("intervals", [&] {
            json::Value list = json::Value::array();
            for (const int interval : span.chord.intervals) {
                list.push(json::Value::integer(interval));
            }
            return list;
        }());
        item.set("voicing", [&] {
            json::Value list = json::Value::array();
            for (const int pitch : span.voicing) {
                list.push(json::Value::integer(pitch));
            }
            return list;
        }());
        item.set("start", json::Value::integer(span.start));
        item.set("duration", json::Value::integer(span.duration));
        chords.push(std::move(item));
    }
    return chords;
}

json::Value insert_array(const std::vector<mixer::Insert>& inserts) {
    json::Value list = json::Value::array();
    for (const auto& insert : inserts) {
        json::Value item = json::Value::object();
        item.set("plugin", string_value(insert.plugin));
        item.set("bypassed", json::Value::boolean(insert.bypassed));
        item.set("wet", json::Value::number(insert.wet));
        item.set("parallel", json::Value::boolean(insert.parallel));
        item.set("sidechain", json::Value::integer(insert.sidechain));
        list.push(std::move(item));
    }
    return list;
}

json::Value meter_object(const MeterReading& reading) {
    json::Value item = json::Value::object();
    item.set("peak_db", json::Value::number(reading.peak_db));
    item.set("rms_db", json::Value::number(reading.rms_db));
    item.set("clip_count", json::Value::integer(static_cast<std::int64_t>(reading.clips)));
    item.set("correlation", json::Value::number(reading.correlation));
    return item;
}

bool write_json(const std::string& path, const json::Value& value, std::string* error) {
    std::ofstream file(path);
    if (!file) {
        if (error != nullptr) {
            *error = "cannot open " + path;
        }
        return false;
    }
    file << value.dump() << "\n";
    if (!file) {
        if (error != nullptr) {
            *error = "cannot write " + path;
        }
        return false;
    }
    return true;
}

}  // namespace

bool write_viz_bundle(VizBundle& bundle, std::string* error) {
    if (bundle.mixer == nullptr) {
        if (error != nullptr) {
            *error = "no mixer to export";
        }
        return false;
    }

    // ---- patterns ----------------------------------------------------------
    json::Value patterns = json::Value::object();
    patterns.set("source", string_value("genesis_render, from the engine's own model"));
    patterns.set("seed", json::Value::integer(static_cast<std::int64_t>(bundle.seed)));
    patterns.set("bpm", json::Value::number(bundle.bpm));
    patterns.set("bars", json::Value::integer(bundle.bars));
    patterns.set("ppq", json::Value::integer(bundle.ppq));
    // Spell the grid out rather than leaving a reader to divide: one 4/4 bar is
    // beats_per_bar quarter notes, and a step is ppq / steps-per-beat.
    const int beats_per_bar = bundle.groove != nullptr ? bundle.groove->beats_per_bar : 4;
    const int steps_per_beat = bundle.groove != nullptr ? bundle.groove->drums.resolution : 4;
    patterns.set("ticks_per_bar", json::Value::integer(static_cast<std::int64_t>(bundle.ppq) * beats_per_bar));
    patterns.set("ticks_per_beat", json::Value::integer(bundle.ppq));
    patterns.set("ticks_per_step",
                 json::Value::integer(steps_per_beat > 0 ? bundle.ppq / steps_per_beat : bundle.ppq));
    patterns.set("key", string_value(bundle.key_name));
    patterns.set("scale", string_value(bundle.scale_name));
    patterns.set("sample_rate", json::Value::number(bundle.sample_rate));
    patterns.set("frames", json::Value::integer(static_cast<std::int64_t>(bundle.frames)));
    if (bundle.groove != nullptr) {
        const groove::Groove& groove = *bundle.groove;
        patterns.set("beats_per_bar", json::Value::integer(groove.beats_per_bar));
        patterns.set("beat_unit", json::Value::integer(groove.beat_unit));
        patterns.set("swing", json::Value::number(groove.swing));
        patterns.set("drums", [&] {
            json::Value item = json::Value::object();
            item.set("generator", string_value("drums::generate (groove layer)"));
            item.set("resolution", json::Value::integer(groove.drums.resolution));
            item.set("step_count", json::Value::integer(groove.drums.step_count()));
            item.set("midi_channel", json::Value::integer(groove.drums.midi_channel));
            item.set("channels", drum_channels(groove.drums));
            return item;
        }());
        patterns.set("bass", [&] {
            json::Value item = json::Value::object();
            item.set("generator", string_value("bassline::generate, type " + bundle.bass_type));
            item.set("notes", note_array(groove.bass));
            return item;
        }());
        patterns.set("arp", [&] {
            json::Value item = json::Value::object();
            item.set("generator", string_value("arpeggiator::generate (UpDown, 1 octave)"));
            item.set("notes", note_array(groove.arp));
            return item;
        }());
        patterns.set("progression", [&] {
            json::Value item = json::Value::object();
            item.set("generator", string_value("harmony::generate, degrees 0-5-3-4"));
            item.set("chords", progression_array(groove.progression));
            return item;
        }());
    }
    const std::string patterns_path = bundle.out_dir + "/" + bundle.file_prefix + "-patterns.json";
    if (!write_json(patterns_path, patterns, error)) {
        return false;
    }
    bundle.written.push_back(patterns_path);

    // ---- mixer and meters --------------------------------------------------
    json::Value mixer_json = json::Value::object();
    mixer_json.set("source", string_value("the mixer session that rendered the WAV, plus the meters measured on it"));
    json::Value channels = json::Value::array();
    const auto& mixer = *bundle.mixer;
    for (int i = 0; i < mixer.channel_count(); ++i) {
        const mixer::Channel& channel = mixer.channel(i);
        json::Value item = json::Value::object();
        item.set("index", json::Value::integer(i));
        item.set("name", string_value(channel.name));
        item.set("kind", string_value(mixer::kind_name(channel.kind)));
        item.set("volume_db", json::Value::number(channel.volume_db));
        item.set("pan", json::Value::number(channel.pan));
        item.set("mute", json::Value::boolean(channel.mute));
        item.set("solo", json::Value::boolean(channel.solo));
        item.set("output", json::Value::integer(channel.output));
        item.set("inserts", insert_array(channel.inserts));
        item.set("sends", [&] {
            json::Value sends = json::Value::array();
            for (const auto& send : channel.sends) {
                json::Value entry = json::Value::object();
                entry.set("destination", json::Value::integer(send.destination));
                entry.set("level", json::Value::number(send.level));
                entry.set("pre_fader", json::Value::boolean(send.pre_fader));
                sends.push(std::move(entry));
            }
            return sends;
        }());
        const mixer::Gain gain = mixer.output_gain(i);
        json::Value gains = json::Value::object();
        gains.set("audible", json::Value::boolean(gain.audible));
        gains.set("left", json::Value::number(gain.left));
        gains.set("right", json::Value::number(gain.right));
        item.set("output_gain", std::move(gains));
        if (i < static_cast<int>(bundle.channel_meters.size())) {
            item.set("meter", meter_object(bundle.channel_meters[static_cast<std::size_t>(i)]));
        }
        channels.push(std::move(item));
    }
    mixer_json.set("channels", std::move(channels));
    json::Value master = json::Value::object();
    master.set("volume_db", json::Value::number(mixer.master_volume_db()));
    master.set("monitor_bypass", json::Value::boolean(mixer.master_monitor_bypass()));
    master.set("inserts", insert_array(mixer.master_inserts()));
    master.set("meter", meter_object(bundle.master));
    mixer_json.set("master", std::move(master));
    mixer_json.set("automation", [&] {
        json::Value lanes = json::Value::array();
        for (const auto& lane : bundle.lanes) {
            json::Value item = json::Value::object();
            item.set("target", string_value(mixer::automation_target_name(lane.target)));
            item.set("mode", string_value(mixer::automation_mode_name(lane.mode)));
            item.set("channel", json::Value::integer(lane.channel));
            item.set("send", json::Value::integer(lane.send));
            item.set("points", [&] {
                json::Value points = json::Value::array();
                for (const auto& point : lane.points) {
                    json::Value entry = json::Value::object();
                    entry.set("tick", json::Value::integer(point.tick));
                    entry.set("value", json::Value::number(point.value));
                    points.push(std::move(entry));
                }
                return points;
            }());
            lanes.push(std::move(item));
        }
        return lanes;
    }());
    mixer_json.set("meter_note",
                   string_value("peak, rms, clip count and correlation measured on the rendered audio of that "
                                "channel over the whole file; peak and rms are dBFS"));
    const std::string mixer_path = bundle.out_dir + "/" + bundle.file_prefix + "-mixer.json";
    if (!write_json(mixer_path, mixer_json, error)) {
        return false;
    }
    bundle.written.push_back(mixer_path);

    // ---- effect settings ---------------------------------------------------
    json::Value effects = json::Value::object();
    effects.set("source", string_value("the configured settings the render ran with, not measurements"));
    json::Value limiter = json::Value::object();
    limiter.set("ceiling_db", json::Value::number(bundle.limiter.ceiling_db));
    limiter.set("release_ms", json::Value::number(bundle.limiter.release_ms));
    limiter.set("lookahead_ms", json::Value::number(bundle.limiter.lookahead_ms));
    limiter.set("where", string_value("master insert 0"));
    effects.set("limiter", std::move(limiter));
    if (bundle.has_compressor) {
        json::Value compressor = json::Value::object();
        compressor.set("threshold_db", json::Value::number(bundle.compressor.threshold_db));
        compressor.set("ratio", json::Value::number(bundle.compressor.ratio));
        compressor.set("attack_ms", json::Value::number(bundle.compressor.attack_ms));
        compressor.set("release_ms", json::Value::number(bundle.compressor.release_ms));
        compressor.set("knee_db", json::Value::number(bundle.compressor.knee_db));
        compressor.set("makeup_db", json::Value::number(bundle.compressor.makeup_db));
        compressor.set("where", string_value("drums channel insert 0"));
        effects.set("compressor", std::move(compressor));
    } else {
        effects.set("compressor", json::Value::null_value());
    }
    // The session has no high-pass filter; saying so is better than inventing one.
    effects.set("highpass", json::Value::null_value());
    effects.set("highpass_note",
                string_value("this session has no high-pass insert; the synth voice's low-pass is below"));
    auto voice = [](const instrument::Settings& settings, const char* waveform, const char* where) {
        json::Value item = json::Value::object();
        item.set("where", string_value(where));
        item.set("waveform", string_value(waveform));
        json::Value adsr = json::Value::object();
        adsr.set("attack_s", json::Value::number(settings.adsr.attack));
        adsr.set("decay_s", json::Value::number(settings.adsr.decay));
        adsr.set("sustain", json::Value::number(settings.adsr.sustain));
        adsr.set("release_s", json::Value::number(settings.adsr.release));
        item.set("adsr", std::move(adsr));
        json::Value filter = json::Value::object();
        filter.set("kind", string_value("state variable low-pass"));
        filter.set("cutoff_hz", json::Value::number(settings.filter.cutoff_hz));
        filter.set("resonance", json::Value::number(settings.filter.resonance));
        filter.set("env_amount_hz", json::Value::number(settings.filter.env_amount));
        item.set("filter", std::move(filter));
        item.set("per_voice_gain", json::Value::number(settings.gain));
        return item;
    };
    effects.set("tonal_voice", voice(bundle.tonal, "saw", "bass and arp"));
    effects.set("drum_voice", voice(bundle.drums, "noise", "drums"));
    const std::string effects_path = bundle.out_dir + "/" + bundle.file_prefix + "-effects.json";
    if (!write_json(effects_path, effects, error)) {
        return false;
    }
    bundle.written.push_back(effects_path);

    // ---- MIDI --------------------------------------------------------------
    if (bundle.sequence != nullptr) {
        const std::string midi_path = bundle.out_dir + "/" + bundle.file_prefix + ".mid";
        const bool ok = bundle.tempo != nullptr
                            ? midi::write_smf_file(*bundle.sequence, *bundle.tempo, midi_path, error)
                            : midi::write_smf_file(*bundle.sequence, midi_path, error);
        if (!ok) {
            return false;
        }
        bundle.written.push_back(midi_path);
    }
    return true;
}

}  // namespace genesis::app

#include "genesis/project/project.hpp"

#include "genesis/project/json.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace genesis::project {
namespace {

using json::Value;

json::Value note_to_json(const pattern::Note& note) {
    Value out = Value::object();
    out.set("start", Value::integer(note.start));
    out.set("duration", Value::integer(note.duration));
    out.set("pitch", Value::integer(note.pitch));
    out.set("velocity", Value::integer(note.velocity));
    out.set("channel", Value::integer(note.channel));
    out.set("locked", Value::boolean(note.locked));
    out.set("id", Value::integer(note.id));
    return out;
}

json::Value pattern_to_json(const pattern::Pattern& pattern) {
    Value out = Value::object();
    out.set("name", Value::string(pattern.name));
    out.set("track", Value::integer(pattern.track));
    out.set("ppq", Value::integer(pattern.ppq));
    out.set("bars", Value::integer(pattern.bars));
    out.set("beats_per_bar", Value::integer(pattern.beats_per_bar));
    out.set("beat_unit", Value::integer(pattern.beat_unit));
    Value notes = Value::array();
    for (const auto& note : pattern.notes) {
        notes.push(note_to_json(note));
    }
    out.set("notes", std::move(notes));
    return out;
}

json::Value melody_to_json(const melody::Settings& settings) {
    Value out = Value::object();
    out.set("ppq", Value::integer(settings.ppq));
    out.set("bars", Value::integer(settings.bars));
    out.set("beats_per_bar", Value::integer(settings.beats_per_bar));
    out.set("beat_unit", Value::integer(settings.beat_unit));
    out.set("subdivisions_per_beat", Value::integer(settings.subdivisions_per_beat));
    out.set("low_pitch", Value::integer(settings.low_pitch));
    out.set("high_pitch", Value::integer(settings.high_pitch));
    out.set("density", Value::number(settings.density));
    out.set("note_probability", Value::number(settings.note_probability));
    out.set("rest_probability", Value::number(settings.rest_probability));
    out.set("contour", Value::string(melody::contour_name(settings.contour)));
    out.set("step_bias", Value::number(settings.step_bias));
    out.set("max_leap_steps", Value::integer(settings.max_leap_steps));
    out.set("phrase_bars", Value::integer(settings.phrase_bars));
    out.set("motif_repeat", Value::number(settings.motif_repeat));
    out.set("humanize_timing", Value::number(settings.humanize_timing));
    out.set("humanize_velocity", Value::number(settings.humanize_velocity));
    out.set("base_velocity", Value::integer(settings.base_velocity));
    out.set("velocity_range", Value::integer(settings.velocity_range));
    out.set("channel", Value::integer(settings.channel));
    return out;
}

json::Value harmony_to_json(const harmony::Settings& settings) {
    Value out = Value::object();
    out.set("ppq", Value::integer(settings.ppq));
    out.set("bars", Value::integer(settings.bars));
    out.set("beats_per_bar", Value::integer(settings.beats_per_bar));
    out.set("beat_unit", Value::integer(settings.beat_unit));
    Value progression = Value::array();
    for (int degree : settings.progression) {
        progression.push(Value::integer(degree));
    }
    out.set("progression", std::move(progression));
    out.set("beats_per_chord", Value::integer(settings.beats_per_chord));
    out.set("voices", Value::integer(settings.voices));
    out.set("seventh_probability", Value::number(settings.seventh_probability));
    out.set("low_pitch", Value::integer(settings.low_pitch));
    out.set("high_pitch", Value::integer(settings.high_pitch));
    out.set("voice_leading", Value::boolean(settings.voice_leading));
    out.set("inversion_probability", Value::number(settings.inversion_probability));
    out.set("channel", Value::integer(settings.channel));
    out.set("velocity", Value::integer(settings.velocity));
    return out;
}

bool read_int(const Value& object, const char* key, int& out) {
    const Value* member = object.find(key);
    if (member == nullptr || !member->is_number()) {
        return false;
    }
    out = member->as_int(out);
    return true;
}

bool read_i64(const Value& object, const char* key, std::int64_t& out) {
    const Value* member = object.find(key);
    if (member == nullptr || !member->is_number()) {
        return false;
    }
    out = member->as_int64(out);
    return true;
}

bool read_double(const Value& object, const char* key, double& out) {
    const Value* member = object.find(key);
    if (member == nullptr || !member->is_number()) {
        return false;
    }
    out = member->as_double(out);
    return true;
}

bool read_bool(const Value& object, const char* key, bool& out) {
    const Value* member = object.find(key);
    if (member == nullptr || !member->is_bool()) {
        return false;
    }
    out = member->as_bool(out);
    return true;
}

void collect_unknown(const Value& object, const std::vector<std::string>& known, const std::string& path,
                     std::vector<std::string>* warnings) {
    if (warnings == nullptr || !object.is_object()) {
        return;
    }
    for (const auto& member : object.members()) {
        if (std::find(known.begin(), known.end(), member.first) == known.end()) {
            warnings->push_back("unknown project key '" + path + member.first + "' ignored");
        }
    }
}

bool notes_from_json(const Value& array, pattern::Pattern& pattern, std::string* error) {
    if (!array.is_array()) {
        if (error != nullptr) {
            *error = "pattern notes must be an array";
        }
        return false;
    }
    for (const auto& element : array.elements()) {
        if (!element.is_object()) {
            if (error != nullptr) {
                *error = "pattern note must be an object";
            }
            return false;
        }
        pattern::Note note;
        std::int64_t start = 0;
        std::int64_t duration = 0;
        read_i64(element, "start", start);
        read_i64(element, "duration", duration);
        note.start = start;
        note.duration = duration;
        read_int(element, "pitch", note.pitch);
        read_int(element, "velocity", note.velocity);
        read_int(element, "channel", note.channel);
        read_bool(element, "locked", note.locked);
        int id = 0;
        if (read_int(element, "id", id)) {
            note.id = id;
        }
        pattern.add(note);
    }
    return true;
}

void merge_locked(pattern::Pattern& generated, const std::vector<pattern::Pattern>& existing, TrackId track) {
    std::vector<pattern::Note> locked;
    for (const auto& pattern : existing) {
        if (pattern.track != track) {
            continue;
        }
        for (const auto& note : pattern.notes) {
            if (note.locked) {
                locked.push_back(note);
            }
        }
    }
    if (locked.empty()) {
        return;
    }
    std::vector<pattern::Note> kept;
    kept.reserve(generated.notes.size() + locked.size());
    for (const auto& note : generated.notes) {
        bool overlaps = false;
        for (const auto& lock : locked) {
            if (note.start < lock.end() && note.end() > lock.start) {
                overlaps = true;
                break;
            }
        }
        if (!overlaps) {
            kept.push_back(note);
        }
    }
    for (auto note : locked) {
        kept.push_back(note);
    }
    std::sort(kept.begin(), kept.end(), [](const pattern::Note& a, const pattern::Note& b) {
        if (a.start != b.start) return a.start < b.start;
        if (a.pitch != b.pitch) return a.pitch < b.pitch;
        return a.id < b.id;
    });
    generated.notes = std::move(kept);
    // Re-number so ids stay unique after the merge; the locked flag is what
    // survives regeneration, not the numeric id.
    for (std::size_t i = 0; i < generated.notes.size(); ++i) {
        generated.notes[i].id = static_cast<std::int32_t>(i + 1);
    }
}

}  // namespace

GenerationResult generate(const Project& project) {
    GenerationResult result;
    Rng melody_rng(project.seed);
    melody::Settings melody_settings = project.melody;
    melody_settings.ppq = project.ppq;
    melody_settings.bars = project.melody.bars;
    melody_settings.beats_per_bar = project.beats_per_bar;
    melody_settings.beat_unit = project.beat_unit;
    result.melody = melody::generate(project.key, melody_settings, melody_rng);

    // The harmony engine draws from the same seed but its own stream position,
    // so changing the melody settings cannot silently change the chords.
    Rng harmony_rng(project.seed ^ 0x9E3779B97F4A7C15ULL);
    harmony::Settings harmony_settings = project.harmony;
    harmony_settings.ppq = project.ppq;
    harmony_settings.beats_per_bar = project.beats_per_bar;
    harmony_settings.beat_unit = project.beat_unit;
    result.progression = harmony::generate(project.key, harmony_settings, harmony_rng);
    result.harmony = result.progression.pattern;

    result.melody.track = 0;
    result.harmony.track = 1;
    return result;
}

void regenerate(Project& project) {
    const GenerationResult generated = generate(project);
    pattern::Pattern melody_pattern = generated.melody;
    pattern::Pattern harmony_pattern = generated.harmony;
    merge_locked(melody_pattern, project.patterns, 0);
    merge_locked(harmony_pattern, project.patterns, 1);

    project.patterns.clear();
    project.patterns.push_back(melody_pattern);
    project.patterns.push_back(harmony_pattern);
}

midi::MidiSequence build_sequence(const Project& project) {
    midi::MidiSequence sequence;
    sequence.ppq = project.ppq;
    sequence.bpm = project.bpm;
    sequence.beats_per_bar = project.beats_per_bar;
    sequence.beat_unit = project.beat_unit;

    std::size_t index = 0;
    for (const auto& pattern : project.patterns) {
        midi::CompileOptions options;
        options.ppq = project.ppq;
        options.track = pattern.track;
        options.name = pattern.name;
        if (index < 2) {
            options.name = pattern.name;
        }
        sequence.tracks.push_back(midi::compile_pattern(pattern, options));
        ++index;
    }
    return sequence;
}

bool set_key(Project& project, int tonic_pc, std::string_view scale_name, std::string* error) {
    const theory::Scale* scale = theory::find_scale(scale_name);
    if (scale == nullptr) {
        if (error != nullptr) {
            *error = "unknown scale '" + std::string(scale_name) + "'";
        }
        return false;
    }
    project.key = theory::Key(tonic_pc, *scale);
    return true;
}

std::string to_json(const Project& project) {
    Value root = Value::object();
    root.set("format", Value::string(Project::kFormatId));
    root.set("version", Value::integer(project.version));
    root.set("name", Value::string(project.name));

    Value tempo = Value::object();
    tempo.set("bpm", Value::number(project.bpm));
    tempo.set("ppq", Value::integer(project.ppq));
    root.set("tempo", std::move(tempo));

    Value meter = Value::object();
    meter.set("beats_per_bar", Value::integer(project.beats_per_bar));
    meter.set("beat_unit", Value::integer(project.beat_unit));
    root.set("meter", std::move(meter));

    Value key = Value::object();
    key.set("tonic_pc", Value::integer(project.key.tonic_pc));
    key.set("scale", Value::string(project.key.scale.name));
    Value degrees = Value::array();
    for (int degree : project.key.scale.degrees) {
        degrees.push(Value::integer(degree));
    }
    key.set("degrees", std::move(degrees));
    root.set("key", std::move(key));

    root.set("seed", Value::unsigned_integer(project.seed));

    Value engines = Value::object();
    engines.set("melody", melody_to_json(project.melody));
    engines.set("harmony", harmony_to_json(project.harmony));
    root.set("engines", std::move(engines));

    Value patterns = Value::array();
    for (const auto& pattern : project.patterns) {
        patterns.push(pattern_to_json(pattern));
    }
    root.set("patterns", std::move(patterns));

    return root.dump(2) + "\n";
}

bool from_json(std::string_view text, Project& out, std::string* error, std::vector<std::string>* warnings) {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    std::string parse_error;
    const auto parsed = json::Value::parse(text, &parse_error);
    if (!parsed.has_value()) {
        return fail("invalid JSON: " + parse_error);
    }
    const Value& root = *parsed;
    if (!root.is_object()) {
        return fail("project root must be an object");
    }
    const Value* format = root.find("format");
    if (format == nullptr || !format->is_string() || format->as_string() != Project::kFormatId) {
        return fail("not a GENESIS project file (missing or wrong 'format')");
    }

    Project project;
    const int version = root.find("version") != nullptr ? root.find("version")->as_int(Project::kCurrentVersion)
                                                        : Project::kCurrentVersion;
    if (version > Project::kCurrentVersion) {
        return fail("project version " + std::to_string(version) + " is newer than this build supports (" +
                    std::to_string(Project::kCurrentVersion) +
                    "); open it with a newer GENESIS build rather than risking data loss");
    }
    project.version = version;

    collect_unknown(root,
                    {"format", "version", "name", "tempo", "meter", "key", "seed", "engines", "patterns"},
                    "", warnings);

    if (const Value* name = root.find("name"); name != nullptr && name->is_string()) {
        project.name = name->as_string();
    }

    if (const Value* tempo = root.find("tempo"); tempo != nullptr && tempo->is_object()) {
        read_double(*tempo, "bpm", project.bpm);
        read_int(*tempo, "ppq", project.ppq);
        collect_unknown(*tempo, {"bpm", "ppq"}, "tempo.", warnings);
    }
    if (const Value* meter = root.find("meter"); meter != nullptr && meter->is_object()) {
        read_int(*meter, "beats_per_bar", project.beats_per_bar);
        read_int(*meter, "beat_unit", project.beat_unit);
        collect_unknown(*meter, {"beats_per_bar", "beat_unit"}, "meter.", warnings);
    }
    if (const Value* key = root.find("key"); key != nullptr && key->is_object()) {
        int tonic = project.key.tonic_pc;
        read_int(*key, "tonic_pc", tonic);
        std::string scale_name = project.key.scale.name;
        if (const Value* scale = key->find("scale"); scale != nullptr && scale->is_string()) {
            scale_name = scale->as_string();
        }
        std::vector<int> degrees;
        if (const Value* list = key->find("degrees"); list != nullptr && list->is_array()) {
            for (const auto& element : list->elements()) {
                degrees.push_back(element.as_int());
            }
        }
        collect_unknown(*key, {"tonic_pc", "scale", "degrees"}, "key.", warnings);
        if (!theory::valid_degrees(degrees)) {
            return fail("project key has invalid scale degrees");
        }
        try {
            project.key = theory::Key(tonic, theory::make_scale(scale_name, degrees));
        } catch (const std::exception& exception) {
            return fail(std::string("project key is invalid: ") + exception.what());
        }
    }

    if (const Value* seed = root.find("seed"); seed != nullptr && seed->is_number()) {
        project.seed = seed->as_uint64(project.seed);
    }

    if (const Value* engines = root.find("engines"); engines != nullptr && engines->is_object()) {
        if (const Value* melody = engines->find("melody"); melody != nullptr && melody->is_object()) {
            auto& s = project.melody;
            read_int(*melody, "ppq", s.ppq);
            read_int(*melody, "bars", s.bars);
            read_int(*melody, "beats_per_bar", s.beats_per_bar);
            read_int(*melody, "beat_unit", s.beat_unit);
            read_int(*melody, "subdivisions_per_beat", s.subdivisions_per_beat);
            read_int(*melody, "low_pitch", s.low_pitch);
            read_int(*melody, "high_pitch", s.high_pitch);
            read_double(*melody, "density", s.density);
            read_double(*melody, "note_probability", s.note_probability);
            read_double(*melody, "rest_probability", s.rest_probability);
            if (const Value* contour = melody->find("contour"); contour != nullptr && contour->is_string()) {
                if (const auto parsed_contour = melody::parse_contour(contour->as_string())) {
                    s.contour = *parsed_contour;
                } else if (warnings != nullptr) {
                    warnings->push_back("unknown melody contour '" + contour->as_string() + "' ignored");
                }
            }
            read_double(*melody, "step_bias", s.step_bias);
            read_int(*melody, "max_leap_steps", s.max_leap_steps);
            read_int(*melody, "phrase_bars", s.phrase_bars);
            read_double(*melody, "motif_repeat", s.motif_repeat);
            read_double(*melody, "humanize_timing", s.humanize_timing);
            read_double(*melody, "humanize_velocity", s.humanize_velocity);
            read_int(*melody, "base_velocity", s.base_velocity);
            read_int(*melody, "velocity_range", s.velocity_range);
            read_int(*melody, "channel", s.channel);
            collect_unknown(*melody,
                            {"ppq", "bars", "beats_per_bar", "beat_unit", "subdivisions_per_beat", "low_pitch",
                             "high_pitch", "density", "note_probability", "rest_probability", "contour",
                             "step_bias", "max_leap_steps", "phrase_bars", "motif_repeat", "humanize_timing",
                             "humanize_velocity", "base_velocity", "velocity_range", "channel"},
                            "engines.melody.", warnings);
        }
        if (const Value* harmony = engines->find("harmony"); harmony != nullptr && harmony->is_object()) {
            auto& s = project.harmony;
            read_int(*harmony, "ppq", s.ppq);
            read_int(*harmony, "bars", s.bars);
            read_int(*harmony, "beats_per_bar", s.beats_per_bar);
            read_int(*harmony, "beat_unit", s.beat_unit);
            if (const Value* progression = harmony->find("progression");
                progression != nullptr && progression->is_array()) {
                s.progression.clear();
                for (const auto& element : progression->elements()) {
                    s.progression.push_back(element.as_int());
                }
            }
            read_int(*harmony, "beats_per_chord", s.beats_per_chord);
            read_int(*harmony, "voices", s.voices);
            read_double(*harmony, "seventh_probability", s.seventh_probability);
            read_int(*harmony, "low_pitch", s.low_pitch);
            read_int(*harmony, "high_pitch", s.high_pitch);
            read_bool(*harmony, "voice_leading", s.voice_leading);
            read_double(*harmony, "inversion_probability", s.inversion_probability);
            read_int(*harmony, "channel", s.channel);
            read_int(*harmony, "velocity", s.velocity);
            collect_unknown(*harmony,
                            {"ppq", "bars", "beats_per_bar", "beat_unit", "progression", "beats_per_chord",
                             "voices", "seventh_probability", "low_pitch", "high_pitch", "voice_leading",
                             "inversion_probability", "channel", "velocity"},
                            "engines.harmony.", warnings);
        }
        collect_unknown(*engines, {"melody", "harmony"}, "engines.", warnings);
    }

    if (const Value* patterns = root.find("patterns"); patterns != nullptr && patterns->is_array()) {
        for (const auto& element : patterns->elements()) {
            if (!element.is_object()) {
                return fail("pattern entry must be an object");
            }
            pattern::Pattern pattern;
            if (const Value* name = element.find("name"); name != nullptr && name->is_string()) {
                pattern.name = name->as_string();
            }
            read_int(element, "track", pattern.track);
            read_int(element, "ppq", pattern.ppq);
            read_int(element, "bars", pattern.bars);
            read_int(element, "beats_per_bar", pattern.beats_per_bar);
            read_int(element, "beat_unit", pattern.beat_unit);
            if (const Value* notes = element.find("notes"); notes != nullptr) {
                if (!notes_from_json(*notes, pattern, error)) {
                    return false;
                }
            }
            project.patterns.push_back(std::move(pattern));
        }
    }

    out = std::move(project);
    return true;
}

bool save_project(const Project& project, const std::string& path, std::string* error) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        if (error != nullptr) {
            *error = "cannot open '" + path + "' for writing";
        }
        return false;
    }
    const std::string text = to_json(project);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file) {
        if (error != nullptr) {
            *error = "failed while writing '" + path + "'";
        }
        return false;
    }
    return true;
}

bool load_project(const std::string& path, Project& out, std::string* error,
                  std::vector<std::string>* warnings) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (error != nullptr) {
            *error = "cannot open '" + path + "' for reading";
        }
        return false;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return from_json(buffer.str(), out, error, warnings);
}

}  // namespace genesis::project

#include "genesis/project/project.hpp"

#include "genesis/evolution/evolution.hpp"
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

json::Value rhythm_to_json(const rhythm::Settings& settings) {
    Value out = Value::object();
    out.set("ppq", Value::integer(settings.ppq));
    out.set("bars", Value::integer(settings.bars));
    out.set("beats_per_bar", Value::integer(settings.beats_per_bar));
    out.set("beat_unit", Value::integer(settings.beat_unit));
    out.set("swing", Value::number(settings.swing));
    Value lanes = Value::array();
    for (const auto& lane : settings.lanes) {
        Value item = Value::object();
        item.set("name", Value::string(lane.name));
        item.set("mode", Value::string(rhythm::lane_mode_name(lane.mode)));
        item.set("steps", Value::integer(lane.steps));
        item.set("pulses", Value::integer(lane.pulses));
        item.set("rotation", Value::integer(lane.rotation));
        item.set("density", Value::number(lane.density));
        item.set("pitch", Value::integer(lane.pitch));
        item.set("channel", Value::integer(lane.channel));
        item.set("velocity", Value::integer(lane.velocity));
        item.set("accent", Value::number(lane.accent));
        item.set("ratchet_probability", Value::number(lane.ratchet_probability));
        item.set("ghost_probability", Value::number(lane.ghost_probability));
        item.set("active", Value::boolean(lane.active));
        lanes.push(std::move(item));
    }
    out.set("lanes", std::move(lanes));
    return out;
}

json::Value arpeggiator_to_json(const arpeggiator::Settings& settings) {
    Value out = Value::object();
    out.set("ppq", Value::integer(settings.ppq));
    out.set("bars", Value::integer(settings.bars));
    out.set("beats_per_bar", Value::integer(settings.beats_per_bar));
    out.set("beat_unit", Value::integer(settings.beat_unit));
    out.set("order", Value::string(arpeggiator::order_name(settings.order)));
    out.set("octaves", Value::integer(settings.octaves));
    out.set("division", Value::integer(settings.division));
    out.set("gate", Value::number(settings.gate));
    out.set("note_probability", Value::number(settings.note_probability));
    out.set("accent", Value::number(settings.accent));
    out.set("velocity", Value::integer(settings.velocity));
    out.set("channel", Value::integer(settings.channel));
    Value custom = Value::array();
    for (int index : settings.custom_order) {
        custom.push(Value::integer(index));
    }
    out.set("custom_order", std::move(custom));
    out.set("division_kind", Value::string(arpeggiator::division_name(settings.division_kind)));
    Value steps = Value::array();
    for (const auto step : settings.steps) {
        steps.push(Value::integer(static_cast<std::int64_t>(step)));
    }
    out.set("steps", std::move(steps));
    Value velocities = Value::array();
    for (int value : settings.velocity_steps) {
        velocities.push(Value::integer(value));
    }
    out.set("velocity_steps", std::move(velocities));
    out.set("ratchet", Value::integer(settings.ratchet));
    return out;
}

json::Value bassline_to_json(const bassline::Settings& settings) {
    Value out = Value::object();
    out.set("ppq", Value::integer(settings.ppq));
    out.set("bars", Value::integer(settings.bars));
    out.set("beats_per_bar", Value::integer(settings.beats_per_bar));
    out.set("beat_unit", Value::integer(settings.beat_unit));
    out.set("octave", Value::integer(settings.octave));
    out.set("division", Value::integer(settings.division));
    out.set("density", Value::number(settings.density));
    out.set("gate", Value::number(settings.gate));
    out.set("syncopation", Value::number(settings.syncopation));
    out.set("octave_probability", Value::number(settings.octave_probability));
    out.set("fifth_probability", Value::number(settings.fifth_probability));
    out.set("passing_probability", Value::number(settings.passing_probability));
    out.set("kick_avoidance", Value::boolean(settings.kick_avoidance));
    out.set("velocity", Value::integer(settings.velocity));
    out.set("accent", Value::number(settings.accent));
    out.set("channel", Value::integer(settings.channel));
    out.set("type", Value::string(bassline::bass_type_name(settings.type)));
    out.set("octave_low", Value::integer(settings.octave_low));
    out.set("octave_high", Value::integer(settings.octave_high));
    out.set("rest_probability", Value::number(settings.rest_probability));
    out.set("offbeats_only", Value::boolean(settings.offbeats_only));
    out.set("phrase_bars", Value::integer(settings.phrase_bars));
    out.set("motif_repeat", Value::number(settings.motif_repeat));
    out.set("mutation", Value::number(settings.mutation));
    out.set("swing", Value::number(settings.swing));
    return out;
}

json::Value drums_to_json(const drums::Settings& settings) {
    Value out = Value::object();
    out.set("ppq", Value::integer(settings.ppq));
    out.set("bars", Value::integer(settings.bars));
    out.set("beats_per_bar", Value::integer(settings.beats_per_bar));
    out.set("beat_unit", Value::integer(settings.beat_unit));
    out.set("resolution", Value::integer(settings.resolution));
    out.set("swing", Value::number(settings.swing));
    out.set("kick_feel", Value::string(drums::kick_feel_name(settings.kick_feel)));
    out.set("kick_pulses", Value::integer(settings.kick_pulses));
    out.set("hat_pulses", Value::integer(settings.hat_pulses));
    out.set("shaker_pulses", Value::integer(settings.shaker_pulses));
    out.set("open_hat_every", Value::integer(settings.open_hat_every));
    out.set("snare_pulses", Value::integer(settings.snare_pulses));
    out.set("clap_pulses", Value::integer(settings.clap_pulses));
    out.set("tom_pulses", Value::integer(settings.tom_pulses));
    out.set("conga_pulses", Value::integer(settings.conga_pulses));
    out.set("ghost_probability", Value::number(settings.ghost_probability));
    out.set("step_probability", Value::number(settings.step_probability));
    out.set("accent", Value::number(settings.accent));
    out.set("velocity", Value::integer(settings.velocity));
    out.set("ratchet", Value::integer(settings.ratchet));
    out.set("fill_last_bar", Value::boolean(settings.fill_last_bar));
    out.set("polyrhythm_steps", Value::integer(settings.polyrhythm_steps));
    return out;
}

json::Value intelligence_to_json(const intelligence::Settings& settings) {
    Value out = Value::object();
    out.set("enabled", Value::boolean(settings.enabled));
    out.set("allow_prepared_suspensions", Value::boolean(settings.allow_prepared_suspensions));
    out.set("max_snap_semitones", Value::integer(settings.max_snap_semitones));
    out.set("strong_beats_only", Value::boolean(settings.strong_beats_only));
    out.set("own_the_register", Value::boolean(settings.own_the_register));
    out.set("register_low_pitch", Value::integer(settings.register_low_pitch));
    out.set("register_high_pitch", Value::integer(settings.register_high_pitch));
    out.set("register_octaves", Value::integer(settings.register_octaves));
    return out;
}

bool read_double(const Value& object, const char* key, double& out);

json::Value rate_to_json(const modulation::Rate& rate) {
    Value out = Value::object();
    out.set("value", Value::number(rate.value));
    out.set("unit", Value::string(modulation::rate_unit_name(rate.unit)));
    return out;
}

void rate_from_json(const Value& object, modulation::Rate& rate) {
    read_double(object, "value", rate.value);
    if (const Value* unit = object.find("unit"); unit != nullptr && unit->is_string()) {
        modulation::RateUnit parsed = rate.unit;
        if (modulation::parse_rate_unit(unit->as_string(), &parsed)) {
            rate.unit = parsed;
        }
    }
}

json::Value modulation_to_json(const modulation::Settings& settings) {
    Value out = Value::object();
    out.set("ppq", Value::integer(settings.ppq));
    out.set("bpm", Value::number(settings.bpm));
    out.set("beats_per_bar", Value::integer(settings.beats_per_bar));
    out.set("beat_unit", Value::integer(settings.beat_unit));
    out.set("resolution_per_beat", Value::integer(settings.resolution_per_beat));
    Value lfos = Value::array();
    for (const auto& lfo : settings.lfos) {
        Value item = Value::object();
        item.set("name", Value::string(lfo.name));
        item.set("wave", Value::string(modulation::wave_name(lfo.wave)));
        item.set("rate", rate_to_json(lfo.rate));
        item.set("depth", Value::number(lfo.depth));
        item.set("offset", Value::number(lfo.offset));
        item.set("phase", Value::number(lfo.phase));
        lfos.push(std::move(item));
    }
    out.set("lfos", std::move(lfos));
    Value steps = Value::array();
    for (const auto& sequence : settings.steps) {
        Value item = Value::object();
        item.set("name", Value::string(sequence.name));
        Value values = Value::array();
        for (double step : sequence.steps) {
            values.push(Value::number(step));
        }
        item.set("steps", std::move(values));
        item.set("rate", rate_to_json(sequence.rate));
        item.set("smooth", Value::boolean(sequence.smooth));
        steps.push(std::move(item));
    }
    out.set("steps", std::move(steps));
    Value macros = Value::array();
    for (const auto& macro : settings.macros) {
        Value item = Value::object();
        item.set("name", Value::string(macro.name));
        item.set("value", Value::number(macro.value));
        macros.push(std::move(item));
    }
    out.set("macros", std::move(macros));
    Value routes = Value::array();
    for (const auto& route : settings.routes) {
        Value item = Value::object();
        item.set("source", Value::string(route.source));
        item.set("destination", Value::string(route.destination == modulation::Destination::Cc ? "cc" : "parameter"));
        item.set("cc", Value::integer(route.cc));
        item.set("channel", Value::integer(route.channel));
        item.set("parameter", Value::string(route.parameter));
        item.set("depth", Value::number(route.depth));
        item.set("minimum", Value::number(route.minimum));
        item.set("maximum", Value::number(route.maximum));
        routes.push(std::move(item));
    }
    out.set("routes", std::move(routes));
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

midi::TempoMap tempo_map_of(const Project& project) {
    midi::TempoMap map;
    if (project.tempo.empty()) {
        map.set_constant(project.bpm > 0.0 ? project.bpm : 120.0);
        return map;
    }
    std::string error;
    if (!map.set(project.tempo, &error)) {
        map.set_constant(project.bpm > 0.0 ? project.bpm : 120.0);
    }
    return map;
}

GenerationResult generate(const Project& project) {
    GenerationResult result;
    // Modulation reaches the generators here: one value per bar for the
    // parameters a route targets. With no routes the multipliers are all 1.0 and
    // generation is bit-identical to a project without modulation.
    modulation::Engine modulation_engine;
    modulation_engine.configure(project.modulation, project.seed);
    const Tick bar_ticks = genesis::ticks_per_bar(project.ppq, project.beats_per_bar, project.beat_unit);
    auto per_bar = [&](const char* parameter, int bars) {
        std::vector<double> values;
        const int count = std::max(1, bars);
        values.reserve(static_cast<std::size_t>(count));
        for (int b = 0; b < count; ++b) {
            values.push_back(modulation_engine.parameter(parameter, bar_ticks * static_cast<Tick>(b), 1.0));
        }
        return values;
    };
    const std::vector<double> melody_density = per_bar("melody.density", project.melody.bars);
    const std::vector<double> bass_density = per_bar("bass.density", project.bassline.bars);
    const std::vector<double> arp_gate = per_bar("arp.gate", project.arpeggiator.bars);

    // Harmony first: the melody asks the shared context for its register window when
    // the project says the context owns it, and the context needs the chords. Each
    // engine draws from its own stream, so the order they are generated in cannot
    // change either one.
    Rng harmony_rng(project.seed ^ 0x9E3779B97F4A7C15ULL);
    harmony::Settings harmony_settings = project.harmony;
    harmony_settings.ppq = project.ppq;
    harmony_settings.beats_per_bar = project.beats_per_bar;
    harmony_settings.beat_unit = project.beat_unit;
    result.progression = harmony::generate(project.key, harmony_settings, harmony_rng);
    result.harmony = result.progression.pattern;

    Rng melody_rng(project.seed);
    melody::Settings melody_settings = project.melody;
    melody_settings.ppq = project.ppq;
    melody_settings.bars = project.melody.bars;
    melody_settings.beats_per_bar = project.beats_per_bar;
    melody_settings.beat_unit = project.beat_unit;
    if (project.intelligence.enabled && project.intelligence.own_the_register) {
        intelligence::ContextSettings context_settings;
        context_settings.ppq = project.ppq;
        context_settings.beats_per_bar = project.beats_per_bar;
        context_settings.beat_unit = project.beat_unit;
        context_settings.phrase_bars = project.melody.phrase_bars;
        context_settings.low_pitch = project.intelligence.register_low_pitch;
        context_settings.high_pitch = project.intelligence.register_high_pitch;
        intelligence::MusicalContext context;
        if (context.prepare(project.key, result.progression, context_settings, nullptr)) {
            const intelligence::PartRegister window =
                context.register_for(melody_settings.low_pitch, melody_settings.high_pitch,
                                     project.intelligence.register_octaves);
            melody_settings.low_pitch = window.low_pitch;
            melody_settings.high_pitch = window.high_pitch;
        }
    }
    result.melody = melody::generate(project.key, melody_settings, melody_rng, &melody_density);

    // The Musical Intelligence Layer runs on the melody once the harmony is
    // known, so a strong-beat melody note agrees with the chord under it. It is
    // off unless the project turns it on, which keeps older files reproducible.
    if (project.intelligence.enabled) {
        result.intelligence = intelligence::apply(result.melody, project.key, result.progression,
                                                  project.intelligence);
    }

    // Each engine draws from the project seed through its own stream, so the
    // engines are independent: changing the melody cannot move the drums.
    Rng rhythm_rng(project.seed ^ 0x517CC1B727220A95ULL);
    rhythm::Settings rhythm_settings = project.rhythm;
    rhythm_settings.ppq = project.ppq;
    rhythm_settings.beats_per_bar = project.beats_per_bar;
    rhythm_settings.beat_unit = project.beat_unit;
    result.rhythm = rhythm::generate(rhythm_settings, rhythm_rng).pattern;

    Rng arp_rng(project.seed ^ 0x2545F4914F6CDD1DULL);
    arpeggiator::Settings arp_settings = project.arpeggiator;
    arp_settings.ppq = project.ppq;
    arp_settings.beats_per_bar = project.beats_per_bar;
    arp_settings.beat_unit = project.beat_unit;
    result.arpeggio = arpeggiator::generate_progression(result.progression, arp_settings, arp_rng, &arp_gate);

    Rng bass_rng(project.seed ^ 0x9FB21C651E98DF25ULL);
    bassline::Settings bass_settings = project.bassline;
    bass_settings.ppq = project.ppq;
    bass_settings.beats_per_bar = project.beats_per_bar;
    bass_settings.beat_unit = project.beat_unit;
    result.bass = bassline::generate(project.key, result.progression, bass_settings, bass_rng, &bass_density);

    Rng drums_rng(project.seed ^ 0x5DEECE66D5C0FFEEULL);
    drums::Settings drum_settings = project.drums;
    drum_settings.ppq = project.ppq;
    drum_settings.beats_per_bar = project.beats_per_bar;
    drum_settings.beat_unit = project.beat_unit;
    result.drums = drums::generate(drum_settings, drums_rng);

    result.melody.track = 0;
    result.harmony.track = 1;
    result.rhythm.track = 2;
    result.arpeggio.track = 3;
    result.bass.track = 4;
    return result;
}

void regenerate(Project& project) {
    const GenerationResult generated = generate(project);
    pattern::Pattern melody_pattern = generated.melody;
    pattern::Pattern harmony_pattern = generated.harmony;
    pattern::Pattern rhythm_pattern = generated.rhythm;
    pattern::Pattern arp_pattern = generated.arpeggio;
    pattern::Pattern bass_pattern = generated.bass;
    pattern::Pattern drum_pattern = generated.drums.to_pattern();
    drum_pattern.name = "Drums";
    drum_pattern.track = 5;
    merge_locked(melody_pattern, project.patterns, 0);
    merge_locked(harmony_pattern, project.patterns, 1);
    merge_locked(rhythm_pattern, project.patterns, 2);
    merge_locked(arp_pattern, project.patterns, 3);
    merge_locked(bass_pattern, project.patterns, 4);

    project.patterns.clear();
    project.patterns.push_back(melody_pattern);
    project.patterns.push_back(harmony_pattern);
    project.patterns.push_back(rhythm_pattern);
    project.patterns.push_back(arp_pattern);
    project.patterns.push_back(bass_pattern);
    project.patterns.push_back(drum_pattern);
}

std::string engine_name(Engine engine) {
    switch (engine) {
        case Engine::Melody: return "melody";
        case Engine::Harmony: return "harmony";
        case Engine::Rhythm: return "rhythm";
        case Engine::Arpeggio: return "arpeggio";
        case Engine::Bassline: return "bassline";
        case Engine::Drums: return "drums";
    }
    return "unknown";
}

std::optional<Engine> parse_engine(std::string_view name) {
    for (const Engine engine : {Engine::Melody, Engine::Harmony, Engine::Rhythm, Engine::Arpeggio, Engine::Bassline,
                                Engine::Drums}) {
        if (engine_name(engine) == name) {
            return engine;
        }
    }
    return std::nullopt;
}

int engine_pattern_index(Engine engine) {
    return static_cast<int>(engine);
}

Candidate candidate_for(const Project& project, Engine engine, std::uint64_t seed_offset) {
    // The candidate is what that engine would produce with the seed moved on. A
    // copy of the project, not the project itself: a proposal must not change
    // anything until it is kept.
    Project scratch = project;
    scratch.seed = project.seed + seed_offset;
    const GenerationResult generated = generate(scratch);
    Candidate candidate;
    candidate.engine = engine;
    candidate.seed_offset = seed_offset;
    switch (engine) {
        case Engine::Melody: candidate.pattern = generated.melody; break;
        case Engine::Harmony: candidate.pattern = generated.harmony; break;
        case Engine::Rhythm: candidate.pattern = generated.rhythm; break;
        case Engine::Arpeggio: candidate.pattern = generated.arpeggio; break;
        case Engine::Bassline: candidate.pattern = generated.bass; break;
        case Engine::Drums:
            candidate.pattern = generated.drums.to_pattern();
            candidate.pattern.name = "Drums";
            break;
    }
    // Keep the identity the pattern already had, so a kept candidate does not
    // rename or re-track the part it replaces.
    const int index = engine_pattern_index(engine);
    if (index >= 0 && index < static_cast<int>(project.patterns.size())) {
        candidate.pattern.name = project.patterns[static_cast<std::size_t>(index)].name;
        candidate.pattern.track = project.patterns[static_cast<std::size_t>(index)].track;
    }
    return candidate;
}

Comparison compare_patterns(const pattern::Pattern& a, const pattern::Pattern& b) {
    const evolution::Comparison measured = evolution::compare(a, b);
    Comparison out;
    out.notes_a = static_cast<int>(a.note_count());
    out.notes_b = static_cast<int>(b.note_count());
    out.distance = measured.score;
    out.identical = measured.score <= 0.0 && a.note_count() == b.note_count();
    return out;
}

void keep(Project& project, const Candidate& candidate) {
    const int index = engine_pattern_index(candidate.engine);
    if (index < 0 || index >= static_cast<int>(project.patterns.size())) {
        return;
    }
    pattern::Pattern placed = candidate.pattern;
    // The locked notes the user kept stay: that is what locking means.
    merge_locked(placed, project.patterns, index);
    project.patterns[static_cast<std::size_t>(index)] = std::move(placed);
}

bool regenerate_engine(Project& project, Engine engine, std::uint64_t seed_offset) {
    const int index = engine_pattern_index(engine);
    if (index < 0 || index >= static_cast<int>(project.patterns.size())) {
        return false;
    }
    keep(project, candidate_for(project, engine, seed_offset));
    return true;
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

    // Automation goes last, so the note tracks keep their positions and an
    // existing project's note data does not move when routes are added.
    if (!project.modulation.routes.empty()) {
        modulation::Engine automation;
        automation.configure(project.modulation, project.seed);
        automation.add_to_sequence(sequence, sequence.length_ticks());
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
    if (!project.tempo.empty()) {
        Value map = Value::array();
        for (const auto& point : project.tempo) {
            Value item = Value::object();
            item.set("tick", Value::integer(static_cast<std::int64_t>(point.tick)));
            item.set("bpm", Value::number(point.bpm));
            item.set("ramp", Value::boolean(point.ramp));
            map.push(std::move(item));
        }
        tempo.set("map", std::move(map));
    }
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
    engines.set("rhythm", rhythm_to_json(project.rhythm));
    engines.set("arpeggiator", arpeggiator_to_json(project.arpeggiator));
    engines.set("bassline", bassline_to_json(project.bassline));
    engines.set("drums", drums_to_json(project.drums));
    engines.set("intelligence", intelligence_to_json(project.intelligence));
    engines.set("modulation", modulation_to_json(project.modulation));
    root.set("engines", std::move(engines));

    Value patterns = Value::array();
    for (const auto& pattern : project.patterns) {
        patterns.push(pattern_to_json(pattern));
    }
    root.set("patterns", std::move(patterns));
    root.set("session", session_to_json(project.session));
    root.set("voice", voice_to_json(project.voice, project.voice_preset, project.voice_parts));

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
                    {"format", "version", "name", "tempo", "meter", "key", "seed", "engines", "patterns",
                     "session", "voice"},
                    "", warnings);

    if (const Value* name = root.find("name"); name != nullptr && name->is_string()) {
        project.name = name->as_string();
    }

    if (const Value* tempo = root.find("tempo"); tempo != nullptr && tempo->is_object()) {
        read_double(*tempo, "bpm", project.bpm);
        read_int(*tempo, "ppq", project.ppq);
        if (const Value* map = tempo->find("map"); map != nullptr && map->is_array()) {
            std::vector<midi::TempoPoint> points;
            for (const auto& item : map->elements()) {
                if (!item.is_object()) {
                    if (error != nullptr) *error = "tempo map entry is not an object";
                    return false;
                }
                midi::TempoPoint point;
                double bpm = project.bpm;
                std::int64_t tick = 0;
                bool ramp = false;
                if (const Value* value = item.find("tick"); value != nullptr && value->is_number()) {
                    tick = value->as_int64();
                }
                if (const Value* value = item.find("bpm"); value != nullptr && value->is_number()) {
                    bpm = value->as_double();
                }
                if (const Value* value = item.find("ramp"); value != nullptr && value->is_bool()) {
                    ramp = value->as_bool();
                }
                point.tick = static_cast<Tick>(tick);
                point.bpm = bpm;
                point.ramp = ramp;
                points.push_back(point);
            }
            midi::TempoMap check;
            std::string map_error;
            if (!points.empty() && !check.set(points, &map_error)) {
                if (error != nullptr) *error = "tempo map: " + map_error;
                return false;
            }
            project.tempo = std::move(points);
        }
        collect_unknown(*tempo, {"bpm", "ppq", "map"}, "tempo.", warnings);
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
        if (const Value* rhythm = engines->find("rhythm"); rhythm != nullptr && rhythm->is_object()) {
            auto& s = project.rhythm;
            read_int(*rhythm, "ppq", s.ppq);
            read_int(*rhythm, "bars", s.bars);
            read_int(*rhythm, "beats_per_bar", s.beats_per_bar);
            read_int(*rhythm, "beat_unit", s.beat_unit);
            read_double(*rhythm, "swing", s.swing);
            if (const Value* lanes = rhythm->find("lanes"); lanes != nullptr && lanes->is_array()) {
                s.lanes.clear();
                for (const auto& element : lanes->elements()) {
                    if (!element.is_object()) {
                        continue;
                    }
                    rhythm::Lane lane;
                    if (const Value* name = element.find("name"); name != nullptr && name->is_string()) {
                        lane.name = name->as_string();
                    }
                    if (const Value* mode = element.find("mode"); mode != nullptr && mode->is_string()) {
                        if (mode->as_string() == "euclidean") lane.mode = rhythm::LaneMode::Euclidean;
                        else if (mode->as_string() == "polyrhythm") lane.mode = rhythm::LaneMode::Polyrhythm;
                        else lane.mode = rhythm::LaneMode::Grid;
                    }
                    read_int(element, "steps", lane.steps);
                    read_int(element, "pulses", lane.pulses);
                    read_int(element, "rotation", lane.rotation);
                    read_double(element, "density", lane.density);
                    read_int(element, "pitch", lane.pitch);
                    read_int(element, "channel", lane.channel);
                    read_int(element, "velocity", lane.velocity);
                    read_double(element, "accent", lane.accent);
                    read_double(element, "ratchet_probability", lane.ratchet_probability);
                    read_double(element, "ghost_probability", lane.ghost_probability);
                    read_bool(element, "active", lane.active);
                    s.lanes.push_back(std::move(lane));
                }
            }
            collect_unknown(*rhythm, {"ppq", "bars", "beats_per_bar", "beat_unit", "swing", "lanes"},
                            "engines.rhythm.", warnings);
        }
        if (const Value* arp = engines->find("arpeggiator"); arp != nullptr && arp->is_object()) {
            auto& s = project.arpeggiator;
            read_int(*arp, "ppq", s.ppq);
            read_int(*arp, "bars", s.bars);
            read_int(*arp, "beats_per_bar", s.beats_per_bar);
            read_int(*arp, "beat_unit", s.beat_unit);
            if (const Value* order = arp->find("order"); order != nullptr && order->is_string()) {
                if (const auto parsed_order = arpeggiator::parse_order(order->as_string())) {
                    s.order = *parsed_order;
                } else if (warnings != nullptr) {
                    warnings->push_back("unknown arpeggiator order '" + order->as_string() + "' ignored");
                }
            }
            read_int(*arp, "octaves", s.octaves);
            read_int(*arp, "division", s.division);
            read_double(*arp, "gate", s.gate);
            read_double(*arp, "note_probability", s.note_probability);
            read_double(*arp, "accent", s.accent);
            read_int(*arp, "velocity", s.velocity);
            read_int(*arp, "channel", s.channel);
            if (const Value* custom = arp->find("custom_order"); custom != nullptr && custom->is_array()) {
                s.custom_order.clear();
                for (const auto& element : custom->elements()) {
                    s.custom_order.push_back(element.as_int());
                }
            }
            if (const Value* kind = arp->find("division_kind"); kind != nullptr && kind->is_string()) {
                if (const auto parsed_kind = arpeggiator::parse_division(kind->as_string())) {
                    s.division_kind = *parsed_kind;
                } else if (warnings != nullptr) {
                    warnings->push_back("unknown arpeggiator division '" + kind->as_string() + "' ignored");
                }
            }
            if (const Value* steps = arp->find("steps"); steps != nullptr && steps->is_array()) {
                s.steps.clear();
                for (const auto& element : steps->elements()) {
                    s.steps.push_back(static_cast<arpeggiator::StepKind>(element.as_int()));
                }
            }
            if (const Value* velocities = arp->find("velocity_steps"); velocities != nullptr && velocities->is_array()) {
                s.velocity_steps.clear();
                for (const auto& element : velocities->elements()) {
                    s.velocity_steps.push_back(element.as_int());
                }
            }
            read_int(*arp, "ratchet", s.ratchet);
            collect_unknown(*arp,
                            {"ppq", "bars", "beats_per_bar", "beat_unit", "order", "octaves", "division",
                             "gate", "note_probability", "accent", "velocity", "channel", "custom_order",
                             "division_kind", "steps", "velocity_steps", "ratchet"},
                            "engines.arpeggiator.", warnings);
        }
        if (const Value* bass = engines->find("bassline"); bass != nullptr && bass->is_object()) {
            auto& s = project.bassline;
            read_int(*bass, "ppq", s.ppq);
            read_int(*bass, "bars", s.bars);
            read_int(*bass, "beats_per_bar", s.beats_per_bar);
            read_int(*bass, "beat_unit", s.beat_unit);
            read_int(*bass, "octave", s.octave);
            read_int(*bass, "division", s.division);
            read_double(*bass, "density", s.density);
            read_double(*bass, "gate", s.gate);
            read_double(*bass, "syncopation", s.syncopation);
            read_double(*bass, "octave_probability", s.octave_probability);
            read_double(*bass, "fifth_probability", s.fifth_probability);
            read_double(*bass, "passing_probability", s.passing_probability);
            read_bool(*bass, "kick_avoidance", s.kick_avoidance);
            read_int(*bass, "velocity", s.velocity);
            read_double(*bass, "accent", s.accent);
            read_int(*bass, "channel", s.channel);
            if (const Value* type = bass->find("type"); type != nullptr && type->is_string()) {
                if (const auto found_type = bassline::parse_bass_type(type->as_string()); found_type.has_value()) {
                    s.type = *found_type;
                } else {
                    warnings->push_back("engines.bassline.type: unknown bass type \"" + type->as_string() + "\"");
                }
            }
            read_int(*bass, "octave_low", s.octave_low);
            read_int(*bass, "octave_high", s.octave_high);
            read_double(*bass, "rest_probability", s.rest_probability);
            read_bool(*bass, "offbeats_only", s.offbeats_only);
            read_int(*bass, "phrase_bars", s.phrase_bars);
            read_double(*bass, "motif_repeat", s.motif_repeat);
            read_double(*bass, "mutation", s.mutation);
            read_double(*bass, "swing", s.swing);
            collect_unknown(*bass,
                            {"ppq", "bars", "beats_per_bar", "beat_unit", "octave", "division", "density",
                             "gate", "syncopation", "octave_probability", "fifth_probability",
                             "passing_probability", "kick_avoidance", "velocity", "accent", "channel",
                             "type", "octave_low", "octave_high", "rest_probability", "offbeats_only",
                             "phrase_bars", "motif_repeat", "mutation", "swing"},
                            "engines.bassline.", warnings);
        }
        if (const Value* drum = engines->find("drums"); drum != nullptr && drum->is_object()) {
            auto& s = project.drums;
            read_int(*drum, "ppq", s.ppq);
            read_int(*drum, "bars", s.bars);
            read_int(*drum, "beats_per_bar", s.beats_per_bar);
            read_int(*drum, "beat_unit", s.beat_unit);
            read_int(*drum, "resolution", s.resolution);
            read_double(*drum, "swing", s.swing);
            if (const Value* feel = drum->find("kick_feel"); feel != nullptr && feel->is_string()) {
                if (const auto found_feel = drums::parse_kick_feel(feel->as_string()); found_feel.has_value()) {
                    s.kick_feel = *found_feel;
                } else {
                    warnings->push_back("engines.drums.kick_feel: unknown kick feel \"" + feel->as_string() + "\"");
                }
            }
            read_int(*drum, "kick_pulses", s.kick_pulses);
            read_int(*drum, "hat_pulses", s.hat_pulses);
            read_int(*drum, "shaker_pulses", s.shaker_pulses);
            read_int(*drum, "open_hat_every", s.open_hat_every);
            read_int(*drum, "snare_pulses", s.snare_pulses);
            read_int(*drum, "clap_pulses", s.clap_pulses);
            read_int(*drum, "tom_pulses", s.tom_pulses);
            read_int(*drum, "conga_pulses", s.conga_pulses);
            read_double(*drum, "ghost_probability", s.ghost_probability);
            read_double(*drum, "step_probability", s.step_probability);
            read_double(*drum, "accent", s.accent);
            read_int(*drum, "velocity", s.velocity);
            read_int(*drum, "ratchet", s.ratchet);
            read_bool(*drum, "fill_last_bar", s.fill_last_bar);
            read_int(*drum, "polyrhythm_steps", s.polyrhythm_steps);
            collect_unknown(*drum,
                            {"ppq", "bars", "beats_per_bar", "beat_unit", "resolution", "swing", "kick_feel",
                             "kick_pulses", "hat_pulses", "shaker_pulses", "open_hat_every", "snare_pulses",
                             "clap_pulses", "tom_pulses", "conga_pulses", "ghost_probability",
                             "step_probability", "accent", "velocity", "ratchet", "fill_last_bar",
                             "polyrhythm_steps"},
                            "engines.drums.", warnings);
        }
        if (const Value* intelligence = engines->find("intelligence");
            intelligence != nullptr && intelligence->is_object()) {
            auto& s = project.intelligence;
            read_bool(*intelligence, "enabled", s.enabled);
            read_bool(*intelligence, "allow_prepared_suspensions", s.allow_prepared_suspensions);
            read_int(*intelligence, "max_snap_semitones", s.max_snap_semitones);
            read_bool(*intelligence, "strong_beats_only", s.strong_beats_only);
            read_bool(*intelligence, "own_the_register", s.own_the_register);
            read_int(*intelligence, "register_low_pitch", s.register_low_pitch);
            read_int(*intelligence, "register_high_pitch", s.register_high_pitch);
            read_int(*intelligence, "register_octaves", s.register_octaves);
            collect_unknown(*intelligence,
                            {"enabled", "allow_prepared_suspensions", "max_snap_semitones",
                             "strong_beats_only", "own_the_register", "register_low_pitch",
                             "register_high_pitch", "register_octaves"},
                            "engines.intelligence.", warnings);
        }
        if (const Value* modulation = engines->find("modulation");
            modulation != nullptr && modulation->is_object()) {
            auto& s = project.modulation;
            read_int(*modulation, "ppq", s.ppq);
            read_double(*modulation, "bpm", s.bpm);
            read_int(*modulation, "beats_per_bar", s.beats_per_bar);
            read_int(*modulation, "beat_unit", s.beat_unit);
            read_int(*modulation, "resolution_per_beat", s.resolution_per_beat);
            if (const Value* lfos = modulation->find("lfos"); lfos != nullptr && lfos->is_array()) {
                s.lfos.clear();
                for (const auto& element : lfos->elements()) {
                    if (!element.is_object()) {
                        continue;
                    }
                    modulation::Lfo lfo;
                    if (const Value* name = element.find("name"); name != nullptr && name->is_string()) {
                        lfo.name = name->as_string();
                    }
                    if (const Value* wave = element.find("wave"); wave != nullptr && wave->is_string()) {
                        modulation::Wave parsed_wave = lfo.wave;
                        if (modulation::parse_wave(wave->as_string(), &parsed_wave)) {
                            lfo.wave = parsed_wave;
                        } else if (warnings != nullptr) {
                            warnings->push_back("unknown LFO wave '" + wave->as_string() + "' ignored");
                        }
                    }
                    if (const Value* rate = element.find("rate"); rate != nullptr && rate->is_object()) {
                        rate_from_json(*rate, lfo.rate);
                    }
                    read_double(element, "depth", lfo.depth);
                    read_double(element, "offset", lfo.offset);
                    read_double(element, "phase", lfo.phase);
                    s.lfos.push_back(std::move(lfo));
                }
            }
            if (const Value* steps = modulation->find("steps"); steps != nullptr && steps->is_array()) {
                s.steps.clear();
                for (const auto& element : steps->elements()) {
                    if (!element.is_object()) {
                        continue;
                    }
                    modulation::StepSequence sequence;
                    if (const Value* name = element.find("name"); name != nullptr && name->is_string()) {
                        sequence.name = name->as_string();
                    }
                    if (const Value* values = element.find("steps"); values != nullptr && values->is_array()) {
                        sequence.steps.clear();
                        for (const auto& value : values->elements()) {
                            sequence.steps.push_back(value.as_double(0.0));
                        }
                    }
                    if (const Value* rate = element.find("rate"); rate != nullptr && rate->is_object()) {
                        rate_from_json(*rate, sequence.rate);
                    }
                    read_bool(element, "smooth", sequence.smooth);
                    s.steps.push_back(std::move(sequence));
                }
            }
            if (const Value* macros = modulation->find("macros"); macros != nullptr && macros->is_array()) {
                s.macros.clear();
                for (const auto& element : macros->elements()) {
                    if (!element.is_object()) {
                        continue;
                    }
                    modulation::Macro macro;
                    if (const Value* name = element.find("name"); name != nullptr && name->is_string()) {
                        macro.name = name->as_string();
                    }
                    read_double(element, "value", macro.value);
                    s.macros.push_back(std::move(macro));
                }
            }
            if (const Value* routes = modulation->find("routes"); routes != nullptr && routes->is_array()) {
                s.routes.clear();
                for (const auto& element : routes->elements()) {
                    if (!element.is_object()) {
                        continue;
                    }
                    modulation::Route route;
                    if (const Value* source = element.find("source"); source != nullptr && source->is_string()) {
                        route.source = source->as_string();
                    }
                    if (const Value* destination = element.find("destination");
                        destination != nullptr && destination->is_string()) {
                        route.destination = destination->as_string() == "parameter"
                            ? modulation::Destination::Parameter
                            : modulation::Destination::Cc;
                    }
                    read_int(element, "cc", route.cc);
                    read_int(element, "channel", route.channel);
                    if (const Value* parameter = element.find("parameter");
                        parameter != nullptr && parameter->is_string()) {
                        route.parameter = parameter->as_string();
                    }
                    read_double(element, "depth", route.depth);
                    read_double(element, "minimum", route.minimum);
                    read_double(element, "maximum", route.maximum);
                    s.routes.push_back(std::move(route));
                }
            }
            collect_unknown(*modulation,
                            {"ppq", "bpm", "beats_per_bar", "beat_unit", "resolution_per_beat", "lfos",
                             "steps", "macros", "routes"},
                            "engines.modulation.", warnings);
        }
        collect_unknown(*engines,
                        {"melody", "harmony", "rhythm", "arpeggiator", "bassline", "drums", "intelligence", "modulation"},
                        "engines.", warnings);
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

    if (const Value* session = root.find("session"); session != nullptr) {
        if (!session_from_json(*session, project.session, error, warnings)) {
            return false;
        }
    }

    if (const Value* voice_object = root.find("voice"); voice_object != nullptr) {
        if (!voice_from_json(*voice_object, project.voice, project.voice_preset, warnings,
                             &project.voice_parts)) {
            return false;
        }
    }

    out = std::move(project);
    return true;
}

const voice::PolySettings& Project::voice_for_part(const std::string& part_name) const {
    for (const auto& part : voice_parts) {
        if (part.part == part_name) return part.settings;
    }
    return voice;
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

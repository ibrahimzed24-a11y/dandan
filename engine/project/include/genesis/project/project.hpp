// The project: everything needed to reproduce a piece of generated music.
//
// A project stores the musical context (tempo, meter, key, scale), the seed,
// the full settings of each engine, and the resulting patterns. Loading and
// regenerating from a project produces byte-identical MIDI, which is the
// property the QA table calls "state restoration" and "reproducibility".
//
// Serialisation is versioned JSON. A file from a newer version is refused with
// an explicit migration error instead of being half-read, and unknown keys are
// reported to the caller as warnings rather than silently dropped.
#pragma once

#include "genesis/arpeggiator/arpeggiator.hpp"
#include "genesis/bassline/bassline.hpp"
#include "genesis/drums/drums.hpp"
#include "genesis/core/types.hpp"
#include "genesis/harmony/harmony.hpp"
#include "genesis/intelligence/intelligence.hpp"
#include "genesis/melody/melody.hpp"
#include "genesis/midi/sequence.hpp"
#include "genesis/midi/tempo_map.hpp"
#include "genesis/modulation/modulation.hpp"
#include "genesis/pattern/pattern.hpp"

#include <optional>
#include "genesis/project/session.hpp"
#include "genesis/voice/polyphony.hpp"
#include "genesis/rhythm/rhythm.hpp"
#include "genesis/theory/key.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace genesis::project {

struct Project {
    static constexpr int kCurrentVersion = 1;
    static constexpr const char* kFormatId = "genesis.project";

    std::string name = "Untitled";
    int version = kCurrentVersion;
    double bpm = 128.0;
    int ppq = kDefaultPpq;
    int beats_per_bar = 4;
    int beat_unit = 4;
    theory::Key key;
    std::uint64_t seed = 1;

    // Tempo over the piece. Empty means one tempo, `bpm`, for the whole thing; with
    // points in it, the piece follows them, ramps included. Saved with the project, so
    // a saved piece can carry a tempo map instead of a single number.
    std::vector<midi::TempoPoint> tempo;

    melody::Settings melody;
    harmony::Settings harmony;
    rhythm::Settings rhythm;
    arpeggiator::Settings arpeggiator;
    bassline::Settings bassline;
    drums::Settings drums;
    intelligence::Settings intelligence;
    modulation::Settings modulation;

    std::vector<pattern::Pattern> patterns;

    // The mixer, the plugins that were scanned and the instances this project
    // depends on. Musical generation does not read it; it is here so a project
    // reopens as it was closed.
    Session session;

    // The sound: the voice pool's settings, and the preset name it started from.
    // The settings are what a render uses; the name is a label, so a project saved
    // from a tweaked preset reopens as the tweak.
    voice::PolySettings voice;
    std::string voice_preset = "init";

    // A preset per part. The voice above is the default; an entry here says "the
    // bass is played with this". Kept in a vector so the order in the file is the
    // order the parts were written, which is what keeps a round trip byte-identical.
    struct PartVoice {
        std::string part;
        std::string preset;
        voice::PolySettings settings;
    };
    std::vector<PartVoice> voice_parts;

    // The settings a part plays with: its own entry if it has one, the default voice
    // otherwise.
    const voice::PolySettings& voice_for_part(const std::string& part_name) const;
};

struct GenerationResult {
    pattern::Pattern melody;
    pattern::Pattern harmony;
    pattern::Pattern rhythm;
    pattern::Pattern arpeggio;
    pattern::Pattern bass;
    // The drum machine's grid, exported to notes so it travels with the project
    // and through the MIDI writer like every other part.
    drums::Pattern drums;
    intelligence::Report intelligence;
    // Chord spans with their degrees, voicings and positions. The harmony
    // editor needs these, and the demo prints the progression from them rather
    // than guessing the root back out of the notes.
    harmony::Progression progression;
};

// Deterministic: the same project fields always produce the same patterns.
GenerationResult generate(const Project& project);

// The project's tempo as a map the scheduler and the MIDI export take. With no points
// it is one constant tempo at `project.bpm`; with points it is exactly those points.
midi::TempoMap tempo_map_of(const Project& project);

// Regenerates the melody and harmony patterns and stores them in the project.
// Locked notes from the existing patterns are preserved: a generated note that
// overlaps a locked note is dropped, so motif locking survives regeneration.
void regenerate(Project& project);

// Which engine's pattern an A/B or a single-track regeneration works on. The
// index is the pattern's position in Project::patterns.
enum class Engine { Melody = 0, Harmony, Rhythm, Arpeggio, Bassline, Drums };

std::string engine_name(Engine engine);

// Parses an engine name, so a command line can say "bassline" instead of 4.
std::optional<Engine> parse_engine(std::string_view name);
int engine_pattern_index(Engine engine);

// One candidate for one engine: the pattern that engine would produce with the
// project's settings and the seed moved by `seed_offset`. Deterministic, and it
// does not touch the project - a candidate is only a proposal until `keep`.
struct Candidate {
    Engine engine = Engine::Melody;
    std::uint64_t seed_offset = 0;
    pattern::Pattern pattern;
};

Candidate candidate_for(const Project& project, Engine engine, std::uint64_t seed_offset);

// How two patterns differ: note counts and the evolution engine's own distance,
// so "is B better" has a number behind it rather than a feeling.
struct Comparison {
    int notes_a = 0;
    int notes_b = 0;
    double distance = 0.0;      // 0 = identical, 1 = as different as the metric gets
    bool identical = false;
};

Comparison compare_patterns(const pattern::Pattern& a, const pattern::Pattern& b);

// Replaces one engine's pattern with a candidate, keeping the locked notes that
// were already in that pattern. Every other pattern is left exactly as it was.
void keep(Project& project, const Candidate& candidate);

// Regenerates one engine only, which is the per-track regenerate that locking is
// for. Returns false when the engine is not one this build has.
bool regenerate_engine(Project& project, Engine engine, std::uint64_t seed_offset);

// Compiled, paired MIDI events for the project's patterns.
midi::MidiSequence build_sequence(const Project& project);

// Convenience: sets a key from a tonic pitch class and a scale name.
bool set_key(Project& project, int tonic_pc, std::string_view scale_name, std::string* error);

std::string to_json(const Project& project);

// The voice half of a project file. Exposed so a command line can print or check a
// voice without writing a whole project.
json::Value voice_to_json(const voice::PolySettings& settings, const std::string& preset_name,
                          const std::vector<Project::PartVoice>& parts = {});
bool voice_from_json(const json::Value& object, voice::PolySettings& out, std::string& preset_name,
                     std::vector<std::string>* warnings,
                     std::vector<Project::PartVoice>* parts_out = nullptr);
bool from_json(std::string_view text, Project& out, std::string* error,
               std::vector<std::string>* warnings = nullptr);

bool save_project(const Project& project, const std::string& path, std::string* error);
bool load_project(const std::string& path, Project& out, std::string* error,
                  std::vector<std::string>* warnings = nullptr);

}  // namespace genesis::project

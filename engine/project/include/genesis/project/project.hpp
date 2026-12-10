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
#include "genesis/modulation/modulation.hpp"
#include "genesis/pattern/pattern.hpp"
#include "genesis/project/session.hpp"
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

// Regenerates the melody and harmony patterns and stores them in the project.
// Locked notes from the existing patterns are preserved: a generated note that
// overlaps a locked note is dropped, so motif locking survives regeneration.
void regenerate(Project& project);

// Compiled, paired MIDI events for the project's patterns.
midi::MidiSequence build_sequence(const Project& project);

// Convenience: sets a key from a tonic pitch class and a scale name.
bool set_key(Project& project, int tonic_pc, std::string_view scale_name, std::string* error);

std::string to_json(const Project& project);
bool from_json(std::string_view text, Project& out, std::string* error,
               std::vector<std::string>* warnings = nullptr);

bool save_project(const Project& project, const std::string& path, std::string* error);
bool load_project(const std::string& path, Project& out, std::string* error,
                  std::vector<std::string>* warnings = nullptr);

}  // namespace genesis::project

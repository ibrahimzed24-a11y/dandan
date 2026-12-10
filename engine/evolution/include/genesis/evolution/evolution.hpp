// The Evolution engine.
//
// Every other engine generates a pattern. This one changes a pattern over time,
// which is what makes the instrument generative rather than a randomiser: you
// press play, and the same four bars keep moving.
//
// The model is mutation with locks. Each evolution step walks the notes and, per
// note, decides whether to move its pitch, its timing or its velocity, or to drop
// it; a separate pass can thin or thicken the pattern. A locked note is never
// touched, never moved and never removed, so a motif survives every step. All of
// it is driven by the seeded RNG, so a piece evolves the same way every time.
//
// Sections give the evolution shape: each section has its own length, mutation
// rate and seed offset, so a piece can mutate slowly for eight bars, then turn
// over quickly, then settle.
#pragma once

#include "genesis/core/rng.hpp"
#include "genesis/pattern/pattern.hpp"
#include "genesis/theory/key.hpp"

#include <string>
#include <vector>

namespace genesis::evolution {

struct Section {
    std::string name = "A";
    int bars = 8;
    double mutation = 0.12;       // per-note mutation rate inside this section
    double removal = 0.0;         // chance an unlocked note is dropped
    double addition = 0.0;        // chance an empty grid slot gains a note
    double velocity_drift = 0.0;  // added to the generator's velocity each step
    int seed_offset = 0;          // separates this section's stream from the others
    bool repeat_previous = false; // keep the previous section's notes unchanged

    // Phrase-level operations, applied to the unlocked notes once when the section
    // starts. Note-local mutation changes one note; these change the shape of the whole
    // phrase, which is what a motif transposed up a third or turned upside down is.
    int transpose_degrees = 0;    // scale degrees the phrase moves, 0 = no transposition
    bool invert = false;          // mirror the contour around the first unlocked note
};

struct Settings {
    bool enabled = false;
    double note_mutation = 0.10;     // pitch change per note per step
    double rhythm_mutation = 0.06;   // timing change per note per step
    double velocity_mutation = 0.08; // velocity change per note per step
    int max_pitch_step = 2;          // scale steps a mutated note may travel
    int max_timing_shift = 120;      // ticks of timing jitter
    int max_velocity_shift = 10;
    bool respect_locks = true;
    int steps_per_section = 1;       // evolution passes applied per section
    std::vector<Section> sections;

    bool validate(std::string* error) const;
};

struct StepResult {
    int notes_considered = 0;
    int notes_mutated = 0;
    int notes_locked = 0;
    int notes_removed = 0;
    int notes_added = 0;
    int notes_out_of_key = 0;  // should always be 0: mutation snaps to the key
};

// One mutation pass over one section's worth of pattern.
StepResult mutate(pattern::Pattern& pattern, const theory::Key& key, const Settings& settings,
                  const Section& section, Rng& rng);

// How different two patterns are. 0 means identical, 1 means nothing in common.
struct Comparison {
    double note_overlap = 1.0;    // share of notes found in both, by pitch and tick
    double pitch_distance = 0.0;  // mean absolute pitch difference of matched notes
    double start_distance = 0.0;  // mean absolute start difference of matched notes
    double score = 0.0;           // combined 0..1 distance
};

Comparison compare(const pattern::Pattern& a, const pattern::Pattern& b);

// Phrase-level operations. Both leave locked notes exactly as they were and keep every
// note in the key, and both return how many notes they moved. `transpose_phrase` moves
// the whole phrase by `degrees` scale degrees, clamped to the MIDI range.
int transpose_phrase(pattern::Pattern& pattern, const theory::Key& key, int degrees,
                     bool respect_locks = true);

// Mirrors the contour around the first unlocked note: every interval flips sign, so a
// rising figure becomes a falling one. The axis note itself does not move.
int invert_phrase(pattern::Pattern& pattern, const theory::Key& key, bool respect_locks = true);

struct EvolutionResult {
    pattern::Pattern pattern;               // the whole timeline
    std::vector<StepResult> steps;          // one entry per section
    std::vector<Tick> section_starts;       // where each section begins
    std::vector<int> section_notes;         // note count in each section
};

// Evolves `seed` across the configured sections and returns one long pattern.
// Notes are copied section by section and mutated between copies, so the same
// material keeps developing instead of restarting.
EvolutionResult evolve(const pattern::Pattern& seed, const theory::Key& key, const Settings& settings,
                       Rng& rng);

// The default four-section shape: settle, develop, turn over, return.
std::vector<Section> default_sections();

}  // namespace genesis::evolution

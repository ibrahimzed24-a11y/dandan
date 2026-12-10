// Bassline engine (ENGINE 05), first working slice.
//
// Follows the harmony rather than generating independently: every bass note is
// chosen against the chord that is sounding at that tick, so the bass cannot
// disagree with the progression. Kick avoidance keeps non-root notes off the
// beat-one and beat-three downbeats where the kick lives.
//
// Implemented here: chord-root following, eighth/sixteenth grid, density,
// octave and fifth leaps, in-key passing tones, syncopation, kick avoidance,
// accents, deterministic seeding.
// Not implemented yet: sliding/glide, note-length patterns per style, sub-bass
// splitting, sidechain-shaped velocity curves.
#pragma once

#include "genesis/core/rng.hpp"
#include "genesis/harmony/harmony.hpp"
#include "genesis/pattern/pattern.hpp"
#include "genesis/theory/key.hpp"

#include <string>
#include <vector>

namespace genesis::bassline {

struct Settings {
    int ppq = kDefaultPpq;
    int bars = 4;
    int beats_per_bar = 4;
    int beat_unit = 4;

    int octave = 2;      // register: octave 2 puts a C root at MIDI 36
    int division = 2;    // notes per beat: 2 = eighths
    double density = 0.6;
    double gate = 0.6;

    double syncopation = 0.0;       // chance an off-beat note is pushed a sixteenth late
    double octave_probability = 0.12;
    double fifth_probability = 0.12;
    double passing_probability = 0.18;  // in-key tone between chord roots on off-beats
    bool kick_avoidance = true;         // only the chord root may land on a kick

    int velocity = 104;
    double accent = 0.2;
    int channel = 4;

    bool validate(std::string* error) const;
};

// `density_per_bar` (optional) scales the density bar by bar, so a modulated
// bass density reaches the generator. nullptr keeps the setting as given.
pattern::Pattern generate(const theory::Key& key, const harmony::Progression& progression,
                          const Settings& settings, Rng& rng,
                          const std::vector<double>* density_per_bar = nullptr);

}  // namespace genesis::bassline

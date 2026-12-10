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

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace genesis::bassline {

// The bassline types the specification names. A type is a set of starting
// values for the controls below, not a hidden mode: everything it sets can be
// changed afterwards, and the generator reads the settings, never the type.
enum class BassType : std::uint8_t {
    Sub = 0,
    Deep,
    Rolling,
    Offbeat,
    Pulsating,
    Syncopated,
    Acid,
    Melodic,
    Arpeggiated,
    PsyRolling
};

std::string bass_type_name(BassType type);
std::optional<BassType> parse_bass_type(std::string_view name);
std::vector<BassType> all_bass_types();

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

    // --- the type controls ------------------------------------------------
    BassType type = BassType::Rolling;
    // Octave range the line may use, in octaves from MIDI 12. The root sits at
    // the bottom of the range and leaps stay inside it.
    int octave_low = 2;
    int octave_high = 3;
    double rest_probability = 0.0;   // chance a slot is left silent
    bool offbeats_only = false;      // only slots between the beats sound

    // --- motif and phrase ------------------------------------------------
    int phrase_bars = 1;          // 1..32, the length of one motif
    double motif_repeat = 0.0;    // chance a phrase repeats the first one
    double mutation = 0.0;        // chance a repeated note is changed
    double swing = 0.0;           // 0..0.75, delays every second slot

    bool validate(std::string* error) const;
};

// Starting values for a type. Key, tempo, meter, channel and ppq are left at
// their defaults, because those belong to the project.
Settings preset(BassType type);

// `density_per_bar` (optional) scales the density bar by bar, so a modulated
// bass density reaches the generator. nullptr keeps the setting as given.
pattern::Pattern generate(const theory::Key& key, const harmony::Progression& progression,
                          const Settings& settings, Rng& rng,
                          const std::vector<double>* density_per_bar = nullptr);

// Regenerating with locks: a locked slot keeps the note the previous pattern had
// there, everything else is generated again. `locked_steps` is indexed by slot
// (one entry per step of the grid); an empty or null mask locks nothing.
pattern::Pattern generate_locked(const theory::Key& key, const harmony::Progression& progression,
                                 const Settings& settings, Rng& rng,
                                 const pattern::Pattern& previous,
                                 const std::vector<bool>& locked_steps,
                                 const std::vector<double>* density_per_bar = nullptr);

}  // namespace genesis::bassline

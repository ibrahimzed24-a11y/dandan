// Melody engine (ENGINE 01), first working slice.
//
// Everything is generated in scale-degree space, so a note can only leave the
// key if the caller asks for a pitch outside the configured register. That makes
// "scale compliance" a structural property rather than a post-generation filter
// that can be forgotten.
//
// Implemented here: monophonic generation, register and density control,
// contours (ascending, descending, alternating, random, arch), stepwise motion
// with controlled leaps, phrase lengths, motif repetition across phrases,
// probability, humanised timing and velocity, deterministic seeding.
// Not implemented yet: polyphonic melody, explicit tension/resolution curve,
// per-note locking inside the generator (locking is applied by the project
// layer, which preserves locked notes across regeneration).
#pragma once

#include "genesis/core/rng.hpp"
#include "genesis/theory/key.hpp"
#include "genesis/pattern/pattern.hpp"

#include <optional>
#include <string>
#include <vector>

namespace genesis::melody {

enum class Contour { Ascending = 0, Descending, Alternating, Random, Arch };

std::string contour_name(Contour contour);
std::optional<Contour> parse_contour(std::string_view name);

struct Settings {
    int ppq = kDefaultPpq;
    int bars = 4;
    int beats_per_bar = 4;
    int beat_unit = 4;
    int subdivisions_per_beat = 4;  // 4 = sixteenth grid

    int low_pitch = 60;
    int high_pitch = 84;

    double density = 0.6;      // share of the grid that carries a note
    double note_probability = 1.0;
    double rest_probability = 0.0;

    Contour contour = Contour::Alternating;
    double step_bias = 0.75;  // chance of moving by one scale step
    int max_leap_steps = 3;   // largest leap in scale steps

    int phrase_bars = 2;
    double motif_repeat = 0.6;  // chance a later phrase reuses the first one

    double humanize_timing = 0.0;    // ticks of jitter on note starts
    double humanize_velocity = 0.0;  // velocity units of jitter

    int base_velocity = 96;
    int velocity_range = 20;
    int channel = 1;

    bool validate(std::string* error) const;
};

// `density_per_bar` (optional) scales the density bar by bar, which is how a
// modulated melody density reaches the generator. nullptr keeps the setting as
// given, so existing callers and files are unaffected.
pattern::Pattern generate(const theory::Key& key, const Settings& settings, Rng& rng,
                          const std::vector<double>* density_per_bar = nullptr);

}  // namespace genesis::melody

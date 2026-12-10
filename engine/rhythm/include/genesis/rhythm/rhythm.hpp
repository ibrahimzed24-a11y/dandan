// Rhythm engine (ENGINE 03), first working slice.
//
// A rhythm is one or more lanes. Each lane spreads its own step count across the
// pattern, so a 16-step lane against a 12-step lane is a real polymeter rather
// than a quantised approximation. Lane patterns come from a probability grid or
// from a Euclidean distribution (the same formula most drum machines use), with
// rotation, swing, accents, ratchets and ghost notes on top.
//
// Not implemented yet: per-step editing UI hooks (the pattern model already
// carries every step as a note, so editing works, but there is no lane object in
// the pattern), velocity lanes, and groove templates from audio.
#pragma once

#include "genesis/core/rng.hpp"
#include "genesis/pattern/pattern.hpp"

#include <string>
#include <vector>

namespace genesis::rhythm {

enum class LaneMode { Grid = 0, Euclidean, Polyrhythm };

std::string lane_mode_name(LaneMode mode);

// Euclidean distribution: `pulses` onsets spread as evenly as possible over
// `steps` steps, rotated by `rotation`. E(3,8) gives steps 0, 3, 6.
std::vector<int> euclidean_pattern(int steps, int pulses, int rotation = 0);

struct Lane {
    std::string name = "Lane";
    LaneMode mode = LaneMode::Grid;
    int steps = 16;            // steps this lane spans across the whole pattern
    int pulses = 4;            // Euclidean mode only
    int rotation = 0;
    double density = 0.5;      // Grid mode: probability per step
    int pitch = 36;            // MIDI note this lane plays
    int channel = 10;          // channel 10 is percussion in General MIDI
    int velocity = 100;
    double accent = 0.25;          // extra velocity on the first step of a beat
    double ratchet_probability = 0.0;  // split a step into two hits
    double ghost_probability = 0.0;    // quiet extra hit on an empty step
    bool active = true;
};

struct Settings {
    int ppq = kDefaultPpq;
    int bars = 2;
    int beats_per_bar = 4;
    int beat_unit = 4;
    double swing = 0.0;   // 0..0.75, delays every second step
    std::vector<Lane> lanes;

    bool validate(std::string* error) const;
};

struct Result {
    pattern::Pattern pattern;
    std::vector<std::vector<int>> lane_steps;  // resolved on/off per lane, for tests and the UI
};

Result generate(const Settings& settings, Rng& rng);

}  // namespace genesis::rhythm

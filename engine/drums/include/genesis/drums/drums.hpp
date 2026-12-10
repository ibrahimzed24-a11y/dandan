// The drum machine: independent channels of steps, generated or edited.
//
// A pattern is a grid of steps per channel, each step carrying a velocity, a
// probability and a timing offset, which is what the specification asks for and
// what a step sequencer edits. Generation fills that grid deterministically from
// a seed, using Euclidean distribution, polyrhythm channel lengths, ghost notes,
// accents, ratchets and an end-of-phrase fill.
#pragma once

#include "genesis/core/rng.hpp"
#include "genesis/core/types.hpp"
#include "genesis/pattern/pattern.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace genesis::drums {

enum class Instrument : std::uint8_t {
    Kick = 0,
    Snare,
    Clap,
    ClosedHat,
    OpenHat,
    Ride,
    Crash,
    Shaker,
    Tom,
    Conga,
    Percussion,
    User
};

std::string instrument_name(Instrument instrument);
int default_midi_note(Instrument instrument);

struct Step {
    bool on = false;
    int velocity = 100;
    double probability = 1.0;   // chance the step sounds, checked per seed
    int offset_ticks = 0;       // timing offset, positive is late
    bool accent = false;
    bool ghost = false;
    int ratchet = 1;            // 1..4 repeats inside the step
};

struct Channel {
    Instrument instrument = Instrument::Kick;
    std::string name;
    int midi_note = 36;
    bool mute = false;
    bool solo = false;
    std::vector<Step> steps;    // 16, 32 or 64
};

struct Pattern {
    int ppq = kDefaultPpq;
    int bars = 2;
    int beats_per_bar = 4;
    int beat_unit = 4;
    int resolution = 4;         // steps per beat: 4 = sixteenths
    double swing = 0.0;         // 0..0.75, delays every second step
    int midi_channel = 10;      // GM percussion
    std::vector<Channel> channels;

    Tick length_ticks() const noexcept;
    Tick step_duration() const noexcept;
    int step_count() const noexcept;   // the longest channel
    bool valid(std::string* error) const;
    // Notes for the channels that are audible under mute and solo.
    pattern::Pattern to_pattern() const;
};

enum class KickFeel : std::uint8_t { FourOnFloor = 0, Offbeat, Broken, HalfTime, DoubleTime };

std::string kick_feel_name(KickFeel feel);
std::optional<KickFeel> parse_kick_feel(std::string_view name);

struct Settings {
    int ppq = kDefaultPpq;
    int bars = 2;
    int beats_per_bar = 4;
    int beat_unit = 4;
    int resolution = 4;
    double swing = 0.0;

    KickFeel kick_feel = KickFeel::FourOnFloor;
    int kick_pulses = 4;          // Euclidean pulses for the kick when not four-on-floor
    int hat_pulses = 8;           // Euclidean pulses for the closed hat
    int shaker_pulses = 5;
    int open_hat_every = 4;       // an open hat every N steps, 0 disables
    int snare_pulses = 2;
    int clap_pulses = 2;
    int tom_pulses = 0;
    int conga_pulses = 3;
    double ghost_probability = 0.2;   // extra quiet hat steps between the main ones
    double step_probability = 1.0;    // per-step chance a step survives
    double accent = 0.25;             // velocity lift on the first step of a beat
    int velocity = 104;
    int ratchet = 1;                  // 1..4
    bool fill_last_bar = true;        // extra percussion in the final bar
    int polyrhythm_steps = 0;         // >0 gives the shaker its own step count
};

bool validate(const Settings& settings, std::string* error);

// Deterministic: the same settings and seed always produce the same pattern.
//
// `density_per_bar` is an optional per-bar multiplier on the step and ghost
// probabilities, the same shape the bassline and arpeggiator take, so a shared
// context can ask a tense bar for more percussion. Null means no multiplier at
// all, and the pattern is exactly what the settings alone produce.
Pattern generate(const Settings& settings, Rng& rng, const std::vector<double>* density_per_bar = nullptr);

}  // namespace genesis::drums

// Modulation: the engine that moves parameters over time.
//
// Four sources, one router:
//   * LFOs with six waveforms, free-running in hertz or synced to beats or bars;
//   * step sequences, which hold a value for one synced step at a time;
//   * random steps (an LFO on the sample-and-hold waveform), seeded so a run
//     reproduces;
//   * macros, which are plain 0..1 controls that several routes can read.
//
// A route takes one source, maps it through depth and a minimum/maximum range,
// and sends it either to a MIDI CC (so a renderer or a synth hears it) or to a
// named engine parameter (so the generators can read it).
//
// Everything is a function of the tick, so modulation is deterministic, seekable
// and identical in playback and in export.
#pragma once

#include "genesis/core/rng.hpp"
#include "genesis/core/types.hpp"
#include "genesis/midi/event.hpp"
#include "genesis/midi/sequence.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace genesis::modulation {

enum class Wave { Sine = 0, Triangle, Saw, Square, SampleHold, Step };
std::string wave_name(Wave wave);
bool parse_wave(std::string_view name, Wave* out);

// A rate is either free-running in hertz or synced to the grid.
enum class RateUnit { Hertz = 0, Beats, Bars };
std::string rate_unit_name(RateUnit unit);
bool parse_rate_unit(std::string_view name, RateUnit* out);

struct Rate {
    double value = 1.0;
    RateUnit unit = RateUnit::Hertz;
};

struct Lfo {
    std::string name = "lfo1";
    Wave wave = Wave::Sine;
    Rate rate;
    double depth = 1.0;    // how much of the 0..1 swing reaches the route
    double offset = 0.0;   // added after the wave, before depth
    double phase = 0.0;    // 0..1 starting phase
};

struct StepSequence {
    std::string name = "steps";
    std::vector<double> steps{0.0, 1.0};  // values in 0..1
    Rate rate{1.0, RateUnit::Bars};       // one step per unit
    bool smooth = false;                  // interpolate towards the next step
};

struct Macro {
    std::string name = "macro1";
    double value = 0.5;
};

enum class Destination { Cc = 0, Parameter };

struct Route {
    std::string source;          // LFO, step sequence or macro name
    Destination destination = Destination::Cc;
    int cc = 1;                  // 0..127, used when destination == Cc
    int channel = 1;
    std::string parameter;       // used when destination == Parameter
    double depth = 1.0;
    double minimum = 0.0;        // output range before clamping to 0..1
    double maximum = 1.0;
};

struct Settings {
    int ppq = kDefaultPpq;
    int beats_per_bar = 4;
    int beat_unit = 4;
    double bpm = 120.0;
    int resolution_per_beat = 4;  // CC events per beat
    std::vector<Lfo> lfos;
    std::vector<StepSequence> steps;
    std::vector<Macro> macros;
    std::vector<Route> routes;

    bool validate(std::string* error) const;
};

class Engine {
public:
    // Seeds the random sources; everything else is a pure function of the tick.
    void configure(const Settings& settings, std::uint64_t seed);

    const Settings& settings() const noexcept { return settings_; }

    // Raw source value in 0..1 at a tick. Unknown names return 0.
    double source_value(std::string_view name, Tick tick) const;

    // Source through the route's depth and range, clamped to 0..1.
    double route_value(const Route& route, Tick tick) const;

    // The routed value of a named engine parameter at a tick, or `fallback` when
    // no parameter route targets it. This is how a generator reads modulation.
    double parameter(std::string_view name, Tick tick, double fallback = 1.0) const;

    // Route value as a MIDI CC number, 0..127.
    int cc_value(const Route& route, Tick tick) const;

    // CC automation for the whole timeline, as a track of controller events.
    // Values that do not change are skipped, so a slow LFO does not bloat a file.
    midi::MidiTrack cc_track(Tick length, const std::string& name = "Automation") const;

    // Appends the automation track to a sequence, if any route targets a CC.
    bool add_to_sequence(midi::MidiSequence& sequence, Tick length) const;

private:
    const Lfo* find_lfo(std::string_view name) const;
    const StepSequence* find_steps(std::string_view name) const;
    const Macro* find_macro(std::string_view name) const;
    double lfo_value(const Lfo& lfo, Tick tick) const;
    double step_value(const StepSequence& steps, Tick tick) const;
    Tick rate_ticks(const Rate& rate) const;  // ticks per cycle (or per step)
    double hold_random(std::string_view name, std::uint64_t cycle) const;

    Settings settings_{};
    std::uint64_t seed_ = 0;
};

}  // namespace genesis::modulation

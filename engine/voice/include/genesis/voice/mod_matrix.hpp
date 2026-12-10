// The modulation matrix, and the LFOs that feed it.
//
// A route is one source sent to one destination with a depth. Sources are the two
// envelopes, two per-voice LFOs, velocity, key position, the mod wheel, a seeded
// random value and a constant. Destinations are pitch, filter cutoff, resonance,
// level, the wavetable scan position, pan and drive.
//
// Every destination is an offset except level, which is a scale: a voice's level
// starts at 1 and a route that reaches 1 at full depth doubles it. The matrix only
// adds up numbers; applying them to an oscillator stack or a filter is the caller's
// job, which keeps this file testable without audio.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace genesis::voice {

enum class LfoShape { Sine = 0, Triangle, Saw, Square, SampleHold };
std::string lfo_shape_name(LfoShape shape);
bool parse_lfo_shape(std::string_view name, LfoShape* out);

struct LfoSettings {
    LfoShape shape = LfoShape::Sine;
    double rate_hz = 1.0;
    double phase = 0.0;   // 0..1 starting phase
    double depth = 1.0;   // 0..1, scales the -1..1 output
    bool validate(std::string* error) const;
};

// One LFO running per sample. Free-running unless note_on restarts it.
class Lfo {
public:
    void prepare(double sample_rate) noexcept;
    void set_settings(const LfoSettings& settings) noexcept;
    void note_on(double phase01) noexcept;   // restart at a phase
    void reset() noexcept;
    double process() noexcept;               // -1..1 times depth
    double value() const noexcept { return value_; }

private:
    LfoSettings settings_{};
    double sample_rate_ = 48000.0;
    double phase_ = 0.0;
    double increment_ = 0.0;
    double held_ = 0.0;
    double value_ = 0.0;
    std::uint32_t random_ = 0x2545F491u;
};

enum class ModSource { Envelope1 = 0, Envelope2, Lfo1, Lfo2, Velocity, Key, ModWheel, Random, Constant };
std::string mod_source_name(ModSource source);
bool parse_mod_source(std::string_view name, ModSource* out);

enum class ModDest { PitchCents = 0, CutoffHz, Resonance, Level, ScanPosition, Pan, Drive };
std::string mod_dest_name(ModDest dest);
bool parse_mod_dest(std::string_view name, ModDest* out);

struct ModRoute {
    ModSource source = ModSource::Envelope1;
    ModDest dest = ModDest::CutoffHz;
    double depth = 0.0;   // in the destination's own units
};

// What the voice knows at this sample.
struct ModInputs {
    double envelope1 = 0.0;   // 0..1
    double envelope2 = 0.0;   // 0..1
    double lfo1 = 0.0;        // -1..1
    double lfo2 = 0.0;        // -1..1
    double velocity = 1.0;    // 0..1
    double key = 0.5;         // 0..1 across the keyboard
    double mod_wheel = 0.0;   // 0..1
    double random = 0.0;      // -1..1, one value per note
    double constant = 1.0;
};

// What the routes add up to. Offsets in destination units; level is a scale.
struct ModOutputs {
    double pitch_cents = 0.0;
    double cutoff_hz = 0.0;
    double resonance = 0.0;
    double level = 1.0;
    double scan_position = 0.0;
    double pan = 0.0;
    double drive = 0.0;
};

class ModMatrix {
public:
    static constexpr int kMaxRoutes = 16;

    bool add_route(const ModRoute& route, std::string* error);
    void set_route(int index, const ModRoute& route);
    void clear() noexcept;
    int route_count() const noexcept { return count_; }
    const ModRoute& route(int index) const noexcept { return routes_[index]; }

    ModOutputs evaluate(const ModInputs& inputs) const noexcept;
    bool validate(std::string* error) const;

private:
    ModRoute routes_[kMaxRoutes]{};
    int count_ = 0;
};

}  // namespace genesis::voice

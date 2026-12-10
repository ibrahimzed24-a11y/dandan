#include "genesis/modulation/modulation.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::modulation {

std::string wave_name(Wave wave) {
    switch (wave) {
        case Wave::Sine: return "sine";
        case Wave::Triangle: return "triangle";
        case Wave::Saw: return "saw";
        case Wave::Square: return "square";
        case Wave::SampleHold: return "sample_hold";
        case Wave::Step: return "step";
    }
    return "sine";
}

bool parse_wave(std::string_view name, Wave* out) {
    if (out == nullptr) {
        return false;
    }
    if (name == "sine") *out = Wave::Sine;
    else if (name == "triangle") *out = Wave::Triangle;
    else if (name == "saw") *out = Wave::Saw;
    else if (name == "square") *out = Wave::Square;
    else if (name == "sample_hold" || name == "sample_and_hold") *out = Wave::SampleHold;
    else if (name == "step") *out = Wave::Step;
    else return false;
    return true;
}

bool parse_rate_unit(std::string_view name, RateUnit* out) {
    if (out == nullptr) {
        return false;
    }
    if (name == "hz" || name == "hertz") *out = RateUnit::Hertz;
    else if (name == "beats" || name == "beat") *out = RateUnit::Beats;
    else if (name == "bars" || name == "bar") *out = RateUnit::Bars;
    else return false;
    return true;
}

std::string rate_unit_name(RateUnit unit) {
    switch (unit) {
        case RateUnit::Hertz: return "hz";
        case RateUnit::Beats: return "beats";
        case RateUnit::Bars: return "bars";
    }
    return "hz";
}

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) return fail("modulation ppq out of range");
    if (beats_per_bar <= 0 || beat_unit <= 0) return fail("modulation meter must be positive");
    if (!(bpm > 0.0)) return fail("modulation bpm must be positive");
    if (resolution_per_beat < 1 || resolution_per_beat > 16) {
        return fail("resolution_per_beat must be 1..16");
    }
    for (const auto& lfo : lfos) {
        if (lfo.name.empty()) return fail("an LFO needs a name");
        if (!(lfo.rate.value > 0.0)) return fail("LFO rate must be positive");
        if (lfo.wave == Wave::Step && steps.empty()) return fail("a step LFO needs a step sequence");
    }
    for (const auto& sequence : steps) {
        if (sequence.name.empty()) return fail("a step sequence needs a name");
        if (sequence.steps.empty()) return fail("a step sequence needs at least one step");
        if (!(sequence.rate.value > 0.0)) return fail("step rate must be positive");
        for (double step : sequence.steps) {
            if (step < 0.0 || step > 1.0) return fail("step values must be in [0,1]");
        }
    }
    for (const auto& macro : macros) {
        if (macro.name.empty()) return fail("a macro needs a name");
        if (macro.value < 0.0 || macro.value > 1.0) return fail("macro values must be in [0,1]");
    }
    for (const auto& route : routes) {
        const bool known = std::any_of(lfos.begin(), lfos.end(), [&](const Lfo& l) { return l.name == route.source; }) ||
                           std::any_of(steps.begin(), steps.end(), [&](const StepSequence& s) { return s.name == route.source; }) ||
                           std::any_of(macros.begin(), macros.end(), [&](const Macro& m) { return m.name == route.source; });
        if (!known) return fail("route source '" + route.source + "' does not exist");
        if (route.destination == Destination::Cc) {
            if (route.cc < 0 || route.cc > 127) return fail("CC number must be 0..127");
            if (route.channel < kMinMidiChannel || route.channel > kMaxMidiChannel) {
                return fail("route channel out of range");
            }
        } else if (route.parameter.empty()) {
            return fail("a parameter route needs a parameter name");
        }
        if (route.maximum < route.minimum) return fail("route maximum must not be below minimum");
    }
    return true;
}

void Engine::configure(const Settings& settings, std::uint64_t seed) {
    settings_ = settings;
    seed_ = seed;
}

const Lfo* Engine::find_lfo(std::string_view name) const {
    for (const auto& lfo : settings_.lfos) {
        if (lfo.name == name) {
            return &lfo;
        }
    }
    return nullptr;
}

const StepSequence* Engine::find_steps(std::string_view name) const {
    for (const auto& sequence : settings_.steps) {
        if (sequence.name == name) {
            return &sequence;
        }
    }
    return nullptr;
}

const Macro* Engine::find_macro(std::string_view name) const {
    for (const auto& macro : settings_.macros) {
        if (macro.name == name) {
            return &macro;
        }
    }
    return nullptr;
}

Tick Engine::rate_ticks(const Rate& rate) const {
    const Tick beat = genesis::ticks_per_beat(settings_.ppq, settings_.beat_unit);
    const Tick bar = genesis::ticks_per_bar(settings_.ppq, settings_.beats_per_bar, settings_.beat_unit);
    const double value = rate.value > 0.0 ? rate.value : 1.0;
    double ticks = 1.0;
    switch (rate.unit) {
        case RateUnit::Hertz: {
            const double ticks_per_second = (settings_.bpm / 60.0) * static_cast<double>(settings_.ppq);
            ticks = ticks_per_second / value;
            break;
        }
        case RateUnit::Beats:
            ticks = static_cast<double>(beat) / value;
            break;
        case RateUnit::Bars:
            ticks = static_cast<double>(bar) / value;
            break;
    }
    if (ticks < 1.0) {
        ticks = 1.0;
    }
    return static_cast<Tick>(std::llround(ticks));
}

double Engine::hold_random(std::string_view name, std::uint64_t cycle) const {
    // A hash, not a stream: the value for a given cycle does not depend on how
    // many times it was asked for, so seeking does not change the modulation.
    std::uint64_t hash = seed_ ^ 0xCBF29CE484222325ULL;
    for (char c : name) {
        hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(c));
        hash *= 0x100000001B3ULL;
    }
    hash ^= cycle + 0x9E3779B97F4A7C15ULL;
    hash *= 0xBF58476D1CE4E5B9ULL;
    hash ^= hash >> 31;
    hash *= 0x94D049BB133111EBULL;
    hash ^= hash >> 29;
    return static_cast<double>(hash >> 11) / static_cast<double>(1ULL << 53);
}

double Engine::lfo_value(const Lfo& lfo, Tick tick) const {
    const Tick period = rate_ticks(lfo.rate);
    const double position = static_cast<double>(tick) / static_cast<double>(period) + lfo.phase;
    const double cycle = std::floor(position);
    const double phase = position - cycle;
    double value = 0.0;
    switch (lfo.wave) {
        case Wave::Sine:
            value = 0.5 + 0.5 * std::sin(2.0 * 3.14159265358979323846 * phase);
            break;
        case Wave::Triangle:
            value = 1.0 - std::fabs(2.0 * phase - 1.0);
            break;
        case Wave::Saw:
            value = phase;
            break;
        case Wave::Square:
            value = phase < 0.5 ? 1.0 : 0.0;
            break;
        case Wave::SampleHold:
            value = hold_random(lfo.name, static_cast<std::uint64_t>(cycle));
            break;
        case Wave::Step: {
            const auto* sequence = find_steps(lfo.name);
            value = sequence != nullptr ? step_value(*sequence, tick) : 0.0;
            break;
        }
    }
    const double shaped = std::clamp(value * lfo.depth + lfo.offset, 0.0, 1.0);
    return shaped;
}

double Engine::step_value(const StepSequence& steps, Tick tick) const {
    if (steps.steps.empty()) {
        return 0.0;
    }
    const Tick step_ticks = rate_ticks(steps.rate);
    const double position = static_cast<double>(tick) / static_cast<double>(step_ticks);
    const std::size_t index = static_cast<std::size_t>(std::floor(position)) % steps.steps.size();
    double value = steps.steps[index];
    if (steps.smooth) {
        const double fraction = position - std::floor(position);
        const std::size_t next = (index + 1) % steps.steps.size();
        value += (steps.steps[next] - value) * fraction;
    }
    return std::clamp(value, 0.0, 1.0);
}

double Engine::source_value(std::string_view name, Tick tick) const {
    if (const Lfo* lfo = find_lfo(name); lfo != nullptr) {
        return lfo_value(*lfo, tick);
    }
    if (const StepSequence* sequence = find_steps(name); sequence != nullptr) {
        return step_value(*sequence, tick);
    }
    if (const Macro* macro = find_macro(name); macro != nullptr) {
        return macro->value;
    }
    return 0.0;
}

double Engine::route_value(const Route& route, Tick tick) const {
    const double source = source_value(route.source, tick);
    const double scaled = source * route.depth;
    const double mapped = route.minimum + (route.maximum - route.minimum) * scaled;
    return std::clamp(mapped, 0.0, 1.0);
}

double Engine::parameter(std::string_view name, Tick tick, double fallback) const {
    double value = fallback;
    for (const auto& route : settings_.routes) {
        if (route.destination == Destination::Parameter && route.parameter == name) {
            value = route_value(route, tick);
        }
    }
    return value;
}

int Engine::cc_value(const Route& route, Tick tick) const {
    return std::clamp(static_cast<int>(std::llround(route_value(route, tick) * 127.0)), 0, 127);
}

midi::MidiTrack Engine::cc_track(Tick length, const std::string& name) const {
    midi::MidiTrack track;
    track.name = name;
    if (length <= 0) {
        return track;
    }
    const Tick beat = genesis::ticks_per_beat(settings_.ppq, settings_.beat_unit);
    const Tick step = std::max<Tick>(1, beat / std::max(1, settings_.resolution_per_beat));
    for (std::size_t r = 0; r < settings_.routes.size(); ++r) {
        const Route& route = settings_.routes[r];
        if (route.destination != Destination::Cc) {
            continue;
        }
        int last = -1;
        for (Tick tick = 0; tick < length; tick += step) {
            const int value = cc_value(route, tick);
            if (value == last) {
                continue;
            }
            last = value;
            midi::MidiEvent event;
            event.type = midi::MidiEventType::ControlChange;
            event.tick = tick;
            event.channel = route.channel;
            event.controller = route.cc;
            event.value = value;
            event.priority = midi::kPriorityController;
            event.track = static_cast<TrackId>(r + 1);
            track.events.push_back(event);
        }
    }
    std::stable_sort(track.events.begin(), track.events.end(), midi::event_less);
    return track;
}

bool Engine::add_to_sequence(midi::MidiSequence& sequence, Tick length) const {
    const bool has_cc = std::any_of(settings_.routes.begin(), settings_.routes.end(),
                                    [](const Route& route) { return route.destination == Destination::Cc; });
    if (!has_cc) {
        return false;
    }
    sequence.tracks.push_back(cc_track(length));
    return true;
}

}  // namespace genesis::modulation

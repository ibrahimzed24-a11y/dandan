#include "genesis/intelligence/context.hpp"

#include <algorithm>
#include <cstdlib>

#include "genesis/intelligence/intelligence.hpp"

namespace genesis::intelligence {
namespace {

bool fail(std::string* error, const std::string& message) {
    if (error != nullptr) *error = message;
    return false;
}

}  // namespace

bool ContextSettings::validate(std::string* error) const {
    if (ppq <= 0) return fail(error, "context ppq must be positive");
    if (beats_per_bar < 1 || beats_per_bar > 32) return fail(error, "context beats_per_bar must be 1..32");
    if (beat_unit != 2 && beat_unit != 4 && beat_unit != 8 && beat_unit != 16) {
        return fail(error, "context beat_unit must be 2, 4, 8 or 16");
    }
    if (phrase_bars < 1) return fail(error, "context phrase_bars must be at least 1");
    if (low_pitch < 0 || low_pitch > 127) return fail(error, "context low_pitch must be 0..127");
    if (high_pitch < 0 || high_pitch > 127) return fail(error, "context high_pitch must be 0..127");
    if (high_pitch < low_pitch) return fail(error, "context high_pitch must not be below low_pitch");
    if (density < 0.0 || density > 1.0) return fail(error, "context density must be in [0,1]");
    if (tension_lift < 0.0 || tension_lift > 1.0) return fail(error, "context tension_lift must be in [0,1]");
    return true;
}

double MusicalContext::tension_of(const theory::Key& key, const theory::Chord& chord) {
    const theory::Chord tonic = key.diatonic_chord(0, 3);
    int outside = 0;
    for (const int pitch_class : chord.pitch_classes()) {
        if (!tonic.contains_pitch_class(pitch_class)) ++outside;
    }
    const double ratio = chord.size() > 0 ? static_cast<double>(outside) / static_cast<double>(chord.size()) : 0.0;
    bool tritone = false;
    for (std::size_t i = 0; i < chord.intervals.size() && !tritone; ++i) {
        for (std::size_t j = i + 1; j < chord.intervals.size(); ++j) {
            if (std::abs(chord.intervals[i] - chord.intervals[j]) % 12 == 6) {
                tritone = true;
                break;
            }
        }
    }
    return std::clamp(0.7 * ratio + (tritone ? 0.3 : 0.0), 0.0, 1.0);
}

bool MusicalContext::prepare(const theory::Key& key, const harmony::Progression& progression,
                             const ContextSettings& settings, std::string* error) {
    ready_ = false;
    if (!settings.validate(error)) return false;
    key_ = key;
    progression_ = progression;
    settings_ = settings;
    ready_ = true;
    return true;
}

Moment MusicalContext::at(Tick tick) const {
    Moment moment;
    moment.tick = tick;
    const Tick beat_ticks = genesis::ticks_per_beat(settings_.ppq, settings_.beat_unit);
    if (beat_ticks > 0) {
        const Tick beat_index = tick / beat_ticks;
        moment.bar = static_cast<int>(beat_index / settings_.beats_per_bar);
        moment.beat = static_cast<int>(beat_index % settings_.beats_per_bar);
        const Tick beats_per_phrase = static_cast<Tick>(settings_.beats_per_bar) * settings_.phrase_bars;
        moment.phrase = beats_per_phrase > 0 ? static_cast<int>(beat_index / beats_per_phrase) : 0;
        moment.beat_in_phrase = beats_per_phrase > 0 ? static_cast<int>(beat_index % beats_per_phrase) : 0;
    }
    if (ready_) {
        moment.chord = chord_at(progression_, tick);
        if (moment.chord != nullptr) {
            moment.tension = tension_of(key_, moment.chord->chord);
            moment.bass_root = theory::root_midi_at_or_above(moment.chord->chord, settings_.low_pitch);
        }
    }
    moment.density = std::clamp(settings_.density * (1.0 + settings_.tension_lift * moment.tension), 0.0, 1.0);
    return moment;
}

double MusicalContext::density_multiplier(int bar) const {
    if (settings_.tension_lift <= 0.0) {
        return 1.0;
    }
    const Tick bar_ticks = genesis::ticks_per_bar(settings_.ppq, settings_.beats_per_bar, settings_.beat_unit);
    const Tick tick = bar_ticks > 0 ? static_cast<Tick>(bar) * bar_ticks : 0;
    return std::clamp(1.0 + settings_.tension_lift * at(tick).tension, 0.25, 2.0);
}

std::vector<double> MusicalContext::density_curve(int bars) const {
    std::vector<double> curve;
    if (bars <= 0) {
        return curve;
    }
    curve.reserve(static_cast<std::size_t>(bars));
    for (int bar = 0; bar < bars; ++bar) {
        curve.push_back(density_multiplier(bar));
    }
    return curve;
}

PartRegister MusicalContext::register_for(int low_pitch, int high_pitch, int octave_offset) const {
    const int shift = 12 * octave_offset;
    PartRegister window;
    window.low_pitch = std::clamp(low_pitch + shift, settings_.low_pitch, settings_.high_pitch);
    window.high_pitch = std::clamp(high_pitch + shift, settings_.low_pitch, settings_.high_pitch);
    if (window.high_pitch < window.low_pitch) {
        window.high_pitch = window.low_pitch;
    }
    return window;
}

}  // namespace genesis::intelligence

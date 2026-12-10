#include "genesis/rhythm/rhythm.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::rhythm {

std::string lane_mode_name(LaneMode mode) {
    switch (mode) {
        case LaneMode::Grid: return "grid";
        case LaneMode::Euclidean: return "euclidean";
        case LaneMode::Polyrhythm: return "polyrhythm";
    }
    return "grid";
}

std::vector<int> euclidean_pattern(int steps, int pulses, int rotation) {
    std::vector<int> pattern;
    if (steps <= 0) {
        return pattern;
    }
    pattern.assign(static_cast<std::size_t>(steps), 0);
    const int clamped = std::clamp(pulses, 0, steps);
    for (int i = 0; i < steps; ++i) {
        // (i * pulses) mod steps < pulses is the compact form of the same
        // distribution Bjorklund's algorithm produces, and it starts on a pulse.
        pattern[static_cast<std::size_t>(i)] =
            ((i * clamped) % steps) < clamped ? 1 : 0;
    }
    if (rotation != 0 && steps > 0) {
        const int shift = ((rotation % steps) + steps) % steps;
        std::rotate(pattern.begin(), pattern.begin() + shift, pattern.end());
    }
    return pattern;
}

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) return fail("rhythm ppq out of range");
    if (bars <= 0) return fail("rhythm bars must be positive");
    if (beats_per_bar <= 0 || beat_unit <= 0) return fail("rhythm meter must be positive");
    if (swing < 0.0 || swing > 0.75) return fail("rhythm swing must be in [0, 0.75]");
    for (const auto& lane : lanes) {
        if (lane.steps <= 0 || lane.steps > 64) return fail("lane steps must be 1..64");
        if (lane.density < 0.0 || lane.density > 1.0) return fail("lane density must be in [0,1]");
        if (lane.pitch < kMinMidiNote || lane.pitch > kMaxMidiNote) return fail("lane pitch out of range");
        if (lane.channel < kMinMidiChannel || lane.channel > kMaxMidiChannel) return fail("lane channel out of range");
        if (lane.velocity < kMinVelocity || lane.velocity > kMaxVelocity) return fail("lane velocity out of range");
        if (lane.accent < 0.0) return fail("lane accent must not be negative");
        if (lane.ratchet_probability < 0.0 || lane.ratchet_probability > 1.0) {
            return fail("lane ratchet_probability must be in [0,1]");
        }
        if (lane.ghost_probability < 0.0 || lane.ghost_probability > 1.0) {
            return fail("lane ghost_probability must be in [0,1]");
        }
    }
    return true;
}

Result generate(const Settings& settings, Rng& rng) {
    Result result;
    pattern::Pattern& pattern = result.pattern;
    pattern.name = "Rhythm";
    pattern.ppq = settings.ppq;
    pattern.bars = settings.bars;
    pattern.beats_per_bar = settings.beats_per_bar;
    pattern.beat_unit = settings.beat_unit;
    pattern.track = 2;

    const Tick length = pattern.length_ticks();
    if (length <= 0) {
        return result;
    }
    const double swing = std::clamp(settings.swing, 0.0, 0.75);

    // One step is a sixteenth. A lane's step count is its loop length, so a
    // 16-step lane repeats every bar and a 12-step lane repeats every three
    // beats: that difference is what makes it a polymeter.
    const Tick step_ticks = std::max<Tick>(1, genesis::ticks_per_beat(settings.ppq, settings.beat_unit) / 4);
    const int total_steps = static_cast<int>(length / step_ticks);

    for (const auto& lane : settings.lanes) {
        std::vector<int> steps;
        if (!lane.active || lane.steps <= 0 || total_steps <= 0) {
            result.lane_steps.push_back(steps);
            continue;
        }
        if (lane.mode == LaneMode::Grid) {
            steps.reserve(static_cast<std::size_t>(lane.steps));
            for (int i = 0; i < lane.steps; ++i) {
                steps.push_back(rng.chance(lane.density) ? 1 : 0);
            }
        } else {
            steps = euclidean_pattern(lane.steps, lane.pulses, lane.rotation);
        }
        result.lane_steps.push_back(steps);

        for (int g = 0; g < total_steps; ++g) {
            const int i = g % lane.steps;
            const bool on = steps[static_cast<std::size_t>(i)] != 0;
            double start = static_cast<double>(g) * static_cast<double>(step_ticks);
            // Swing delays every second sixteenth, like a shuffled pair of eighths.
            if (g % 2 == 1) {
                start += swing * static_cast<double>(step_ticks) * 0.5;
            }
            const Tick tick = std::clamp<Tick>(static_cast<Tick>(std::llround(start)), 0, length - 1);
            const double available = static_cast<double>(step_ticks) * (1.0 - 0.5 * swing);
            const Tick duration = std::max<Tick>(1, static_cast<Tick>(std::llround(available * 0.9)));
            const bool on_beat = (g % 4) == 0;  // sixteenths: four per beat

            if (on) {
                int velocity = lane.velocity;
                if (on_beat) {
                    velocity += static_cast<int>(std::llround(lane.accent * static_cast<double>(127 - lane.velocity)));
                }
                pattern::Note note;
                note.start = tick;
                note.duration = duration;
                note.pitch = lane.pitch;
                note.velocity = std::clamp(velocity, kMinVelocity, kMaxVelocity);
                note.channel = lane.channel;
                pattern.add(note);

                if (rng.chance(lane.ratchet_probability)) {
                    pattern::Note second = note;
                    second.start = tick + duration / 2;
                    second.duration = std::max<Tick>(1, duration / 2);
                    second.id = 0;
                    pattern.add(second);
                }
            } else if (rng.chance(lane.ghost_probability)) {
                pattern::Note ghost;
                ghost.start = tick;
                ghost.duration = duration;
                ghost.pitch = lane.pitch;
                ghost.velocity = std::clamp(lane.velocity / 3, kMinVelocity, kMaxVelocity);
                ghost.channel = lane.channel;
                pattern.add(ghost);
            }
        }
    }

    pattern.sort_notes();
    return result;
}

}  // namespace genesis::rhythm

#include "genesis/melody/melody.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace genesis::melody {

namespace {

// Bar-by-bar density multiplier from a modulation route, 1.0 when there is none.
double bar_density_scale(const std::vector<double>* per_bar, Tick tick, const Settings& settings) {
    if (per_bar == nullptr || per_bar->empty()) {
        return 1.0;
    }
    const Tick bar = genesis::ticks_per_bar(settings.ppq, settings.beats_per_bar, settings.beat_unit);
    if (bar <= 0) {
        return 1.0;
    }
    const std::size_t index = static_cast<std::size_t>(tick / bar);
    return (*per_bar)[std::min(index, per_bar->size() - 1)];
}

}  // namespace
namespace {

struct Step {
    Tick start = 0;
    int degree = 0;
    bool from_motif = false;
};

int reflect_index(int index, int size) {
    if (size <= 1) {
        return 0;
    }
    const int span = size - 1;
    while (index < 0 || index > span) {
        if (index < 0) {
            index = -index;
        } else {
            index = 2 * span - index;
        }
    }
    return index;
}

std::vector<int> degree_pool(const theory::Key& key, const Settings& settings) {
    std::vector<int> pool;
    const int tonic = key.tonic_midi(4);
    for (int degree = -21; degree <= 35; ++degree) {
        const int pitch = theory::pitch_at_degree(key.scale, tonic, degree);
        if (pitch >= settings.low_pitch && pitch <= settings.high_pitch) {
            pool.push_back(degree);
        }
    }
    if (pool.empty()) {
        // Register narrower than one scale step: fall back to the degrees
        // nearest the requested centre rather than returning silence.
        const int centre = (settings.low_pitch + settings.high_pitch) / 2;
        const int nearest = theory::scale_degree(key.scale, key.tonic_midi(4), key.snap(centre));
        pool.push_back(nearest);
    }
    return pool;
}

}  // namespace

std::string contour_name(Contour contour) {
    switch (contour) {
        case Contour::Ascending: return "ascending";
        case Contour::Descending: return "descending";
        case Contour::Alternating: return "alternating";
        case Contour::Random: return "random";
        case Contour::Arch: return "arch";
    }
    return "alternating";
}

std::optional<Contour> parse_contour(std::string_view name) {
    for (Contour contour : {Contour::Ascending, Contour::Descending, Contour::Alternating, Contour::Random,
                            Contour::Arch}) {
        if (contour_name(contour) == name) {
            return contour;
        }
    }
    return std::nullopt;
}

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) return fail("melody ppq out of range");
    if (bars <= 0) return fail("melody bars must be positive");
    if (beats_per_bar <= 0 || beat_unit <= 0) return fail("melody meter must be positive");
    if (subdivisions_per_beat <= 0) return fail("melody subdivisions must be positive");
    if (low_pitch < kMinMidiNote || high_pitch > kMaxMidiNote || low_pitch >= high_pitch) {
        return fail("melody register must satisfy 0 <= low < high <= 127");
    }
    if (density < 0.0 || density > 1.0) return fail("melody density must be in [0,1]");
    if (note_probability < 0.0 || note_probability > 1.0) return fail("melody note_probability must be in [0,1]");
    if (rest_probability < 0.0 || rest_probability > 1.0) return fail("melody rest_probability must be in [0,1]");
    if (step_bias < 0.0 || step_bias > 1.0) return fail("melody step_bias must be in [0,1]");
    if (max_leap_steps < 1) return fail("melody max_leap_steps must be at least 1");
    if (phrase_bars <= 0) return fail("melody phrase_bars must be positive");
    if (motif_repeat < 0.0 || motif_repeat > 1.0) return fail("melody motif_repeat must be in [0,1]");
    if (humanize_timing < 0.0) return fail("melody humanize_timing must not be negative");
    if (humanize_velocity < 0.0) return fail("melody humanize_velocity must not be negative");
    if (channel < kMinMidiChannel || channel > kMaxMidiChannel) return fail("melody channel out of range");
    return true;
}

pattern::Pattern generate(const theory::Key& key, const Settings& settings, Rng& rng,
                          const std::vector<double>* density_per_bar) {
    pattern::Pattern out;
    out.name = "Melody";
    out.ppq = settings.ppq;
    out.bars = settings.bars;
    out.beats_per_bar = settings.beats_per_bar;
    out.beat_unit = settings.beat_unit;
    out.track = 0;

    const Tick beat = out.ticks_per_beat();
    const Tick slot = std::max<Tick>(1, beat / settings.subdivisions_per_beat);
    const Tick length = out.length_ticks();
    const int slots_per_bar = static_cast<int>(out.ticks_per_bar() / slot);
    const int slots_per_phrase = std::max(1, slots_per_bar * settings.phrase_bars);
    const int phrase_count = std::max(1, (settings.bars + settings.phrase_bars - 1) / settings.phrase_bars);

    const std::vector<int> pool = degree_pool(key, settings);
    const int pool_size = static_cast<int>(pool.size());
    const int lowest_degree = pool.front();
    const int highest_degree = pool.back();

    int index = pool_size / 2;
    int direction = 1;
    bool have_previous = false;

    std::vector<Step> steps;
    steps.reserve(static_cast<std::size_t>(slots_per_phrase * phrase_count));

    std::vector<Step> first_phrase;

    for (int phrase = 0; phrase < phrase_count; ++phrase) {
        const int phrase_start_slot = phrase * slots_per_phrase;
        const bool reuse = phrase > 0 && !first_phrase.empty() && rng.chance(settings.motif_repeat);
        if (reuse) {
            // Diatonic transposition of the motif keeps every note in the key.
            const int shift = rng.next_int(-2, 2);
            for (const auto& step : first_phrase) {
                Step copy = step;
                copy.start = step.start + static_cast<Tick>(phrase_start_slot) * slot;
                // Transposition must not leave the configured register, which is
                // what the degree pool encodes.
                copy.degree = std::clamp(step.degree + shift, lowest_degree, highest_degree);
                copy.from_motif = true;
                if (copy.start >= length) {
                    break;
                }
                steps.push_back(copy);
            }
            if (rng.chance(0.25) && !steps.empty()) {
                // Small variation: nudge one motif note by a scale step.
                const std::size_t last = steps.size() - 1;
                const std::size_t first_of_phrase =
                    static_cast<std::size_t>(first_phrase.empty() ? 0 : steps.size() - first_phrase.size());
                if (last > first_of_phrase) {
                    const std::size_t target = first_of_phrase + rng.pick_index(last - first_of_phrase + 1);
                    const int nudge = rng.chance(0.5) ? 1 : -1;
                    steps[target].degree = std::clamp(steps[target].degree + nudge, lowest_degree, highest_degree);
                }
            }
            continue;
        }

        for (int local = 0; local < slots_per_phrase; ++local) {
            const int slot_index = phrase_start_slot + local;
            const Tick start = static_cast<Tick>(slot_index) * slot;
            if (start >= length) {
                break;
            }
            const double density = settings.density * bar_density_scale(density_per_bar, start, settings);
            if (!rng.chance(std::clamp(density, 0.0, 1.0) * settings.note_probability)) {
                continue;
            }
            if (rng.chance(settings.rest_probability)) {
                continue;
            }

            if (!have_previous) {
                index = reflect_index(pool_size / 2 + rng.next_int(-2, 2), pool_size);
                have_previous = true;
            } else {
                int dir = 1;
                switch (settings.contour) {
                    case Contour::Ascending:
                        dir = 1;
                        break;
                    case Contour::Descending:
                        dir = -1;
                        break;
                    case Contour::Alternating:
                        dir = direction;
                        direction = -direction;
                        break;
                    case Contour::Random:
                        dir = rng.chance(0.5) ? 1 : -1;
                        break;
                    case Contour::Arch:
                        dir = (local < slots_per_phrase / 2) ? 1 : -1;
                        break;
                }
                int step = 1;
                if (!rng.chance(settings.step_bias)) {
                    step = rng.next_int(2, std::max(2, settings.max_leap_steps));
                }
                index = reflect_index(index + dir * step, pool_size);
            }

            Step step;
            step.start = start;
            step.degree = pool[static_cast<std::size_t>(index)];
            steps.push_back(step);
            if (phrase == 0) {
                first_phrase.push_back(step);
            }
        }
    }

    if (steps.empty()) {
        return out;  // silence is a valid result for density 0
    }

    std::sort(steps.begin(), steps.end(), [](const Step& a, const Step& b) { return a.start < b.start; });

    // Humanise starts without letting a note cross the previous one.
    if (settings.humanize_timing > 0.0) {
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const Tick jitter = static_cast<Tick>(std::llround(rng.jitter(settings.humanize_timing)));
            Tick start = steps[i].start + jitter;
            const Tick floor_start = (i == 0) ? 0 : steps[i - 1].start + 1;
            const Tick ceiling = (i + 1 < steps.size()) ? steps[i + 1].start : length;
            start = std::clamp(start, std::max<Tick>(0, floor_start), std::max<Tick>(floor_start, ceiling - 1));
            steps[i].start = start;
        }
    }

    const int tonic = key.tonic_midi(4);
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const Tick start = std::clamp<Tick>(steps[i].start, 0, length - 1);
        const Tick next = (i + 1 < steps.size()) ? steps[i + 1].start : length;
        const Tick gap = std::max<Tick>(1, next - start);
        // 90 percent gate: monophonic by construction, and audible as separate
        // notes rather than one long smear.
        const Tick duration = std::max<Tick>(1, gap * 9 / 10);

        int velocity = settings.base_velocity + rng.next_int(-settings.velocity_range / 2, settings.velocity_range / 2);
        if (settings.humanize_velocity > 0.0) {
            velocity += static_cast<int>(std::llround(rng.jitter(settings.humanize_velocity)));
        }
        velocity = std::clamp(velocity, kMinVelocity, kMaxVelocity);

        pattern::Note note;
        note.start = start;
        note.duration = std::min(duration, length - start);
        note.pitch = theory::pitch_at_degree(key.scale, tonic, steps[i].degree);
        note.velocity = velocity;
        note.channel = settings.channel;
        out.add(note);
    }
    out.sort_notes();
    return out;
}

}  // namespace genesis::melody

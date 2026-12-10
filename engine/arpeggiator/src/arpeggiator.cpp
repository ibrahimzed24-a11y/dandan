#include "genesis/arpeggiator/arpeggiator.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::arpeggiator {

std::string order_name(Order order) {
    switch (order) {
        case Order::Up: return "up";
        case Order::Down: return "down";
        case Order::UpDown: return "up_down";
        case Order::DownUp: return "down_up";
        case Order::Random: return "random";
        case Order::Custom: return "custom";
        case Order::AsPlayed: return "as_played";
    }
    return "up";
}

std::optional<Order> parse_order(std::string_view name) {
    if (name == "up") return Order::Up;
    if (name == "down") return Order::Down;
    if (name == "up_down" || name == "updown") return Order::UpDown;
    if (name == "down_up" || name == "downup") return Order::DownUp;
    if (name == "random") return Order::Random;
    if (name == "custom") return Order::Custom;
    if (name == "as_played" || name == "asplayed") return Order::AsPlayed;
    return std::nullopt;
}

std::string division_name(DivisionKind kind) {
    switch (kind) {
        case DivisionKind::Straight: return "straight";
        case DivisionKind::Triplet: return "triplet";
        case DivisionKind::Dotted: return "dotted";
    }
    return "straight";
}

std::optional<DivisionKind> parse_division(std::string_view name) {
    if (name == "straight") return DivisionKind::Straight;
    if (name == "triplet" || name == "triplets") return DivisionKind::Triplet;
    if (name == "dotted" || name == "dot") return DivisionKind::Dotted;
    return std::nullopt;
}

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) return fail("arpeggiator ppq out of range");
    if (bars <= 0) return fail("arpeggiator bars must be positive");
    if (beats_per_bar <= 0 || beat_unit <= 0) return fail("arpeggiator meter must be positive");
    if (octaves < 1 || octaves > 4) return fail("arpeggiator octaves must be 1..4");
    if (division < 1 || division > 16) return fail("arpeggiator division must be 1..16");
    if (gate <= 0.0 || gate > 1.0) return fail("arpeggiator gate must be in (0, 1]");
    if (note_probability < 0.0 || note_probability > 1.0) {
        return fail("arpeggiator note_probability must be in [0,1]");
    }
    if (velocity < kMinVelocity || velocity > kMaxVelocity) return fail("arpeggiator velocity out of range");
    if (channel < kMinMidiChannel || channel > kMaxMidiChannel) return fail("arpeggiator channel out of range");
    if (steps.size() > 64) return fail("arpeggiator step pattern is limited to 64 steps");
    for (const StepKind step : steps) {
        if (step != StepKind::Rest && step != StepKind::Note && step != StepKind::Tie) {
            return fail("arpeggiator step pattern has an unknown step kind");
        }
    }
    if (!steps.empty() && steps.front() == StepKind::Tie) {
        return fail("arpeggiator step pattern cannot start with a tie");
    }
    if (velocity_steps.size() > 64) return fail("arpeggiator velocity pattern is limited to 64 steps");
    for (int value : velocity_steps) {
        if (value < kMinVelocity || value > kMaxVelocity) {
            return fail("arpeggiator velocity pattern value out of range");
        }
    }
    if (ratchet < 1 || ratchet > 4) return fail("arpeggiator ratchet must be 1..4");
    for (int index : custom_order) {
        if (index < 1) return fail("arpeggiator custom_order entries are 1-based and must be positive");
    }
    return true;
}

std::vector<int> expand_order(const std::vector<int>& voicing, Order order, int octaves,
                              const std::vector<int>& custom_order) {
    std::vector<int> ascending;
    if (voicing.empty()) {
        return ascending;
    }
    std::vector<int> base = voicing;
    std::sort(base.begin(), base.end());
    const int oct = std::clamp(octaves, 1, 4);
    for (int o = 0; o < oct; ++o) {
        for (int pitch : base) {
            const int shifted = pitch + 12 * o;
            if (shifted <= kMaxMidiNote) {
                ascending.push_back(shifted);
            }
        }
    }
    if (ascending.empty()) {
        return ascending;
    }
    if (order == Order::AsPlayed) {
        // As played keeps the order the notes were given in, then repeats that
        // order an octave up for each extra octave.
        std::vector<int> played;
        for (int o = 0; o < oct; ++o) {
            for (int pitch : voicing) {
                const int shifted = pitch + 12 * o;
                if (shifted <= kMaxMidiNote) {
                    played.push_back(shifted);
                }
            }
        }
        return played;
    }

    std::vector<int> result;
    switch (order) {
        case Order::Up:
            result = ascending;
            break;
        case Order::Down:
            result.assign(ascending.rbegin(), ascending.rend());
            break;
        case Order::UpDown:
            result = ascending;
            // Drop both endpoints on the way back so the turn does not repeat them.
            for (std::size_t i = ascending.size() > 1 ? ascending.size() - 1 : 0; i-- > 0;) {
                if (i == 0) break;
                result.push_back(ascending[i]);
            }
            break;
        case Order::DownUp: {
            std::vector<int> descending(ascending.rbegin(), ascending.rend());
            result = descending;
            for (std::size_t i = 1; i + 1 < descending.size(); ++i) {
                result.push_back(descending[i]);
            }
            break;
        }
        case Order::Random:
            result = ascending;  // the caller picks per step
            break;
        case Order::AsPlayed:
            result = ascending;   // handled above; kept so the switch is exhaustive
            break;
        case Order::Custom: {
            const std::vector<int> order_indices = custom_order.empty()
                ? std::vector<int>{}
                : custom_order;
            if (order_indices.empty()) {
                result = ascending;
                break;
            }
            for (int index : order_indices) {
                const std::size_t slot = static_cast<std::size_t>(index - 1) % ascending.size();
                result.push_back(ascending[slot]);
            }
            break;
        }
    }
    return result;
}

namespace {

pattern::Pattern make_shell(const Settings& settings, const char* name, TrackId track) {
    pattern::Pattern shell;
    shell.name = name;
    shell.ppq = settings.ppq;
    shell.bars = settings.bars;
    shell.beats_per_bar = settings.beats_per_bar;
    shell.beat_unit = settings.beat_unit;
    shell.track = track;
    return shell;
}

// One arpeggio cycle over [span_start, span_end).
void arpeggiate_span(const std::vector<int>& voicing, const Settings& settings, Rng& rng,
                     Tick span_start, Tick span_end, pattern::Pattern& out,
                     const std::vector<double>* gate_per_bar = nullptr) {
    const std::vector<int> cycle = expand_order(voicing, settings.order, settings.octaves,
                                                settings.custom_order);
    if (cycle.empty() || span_end <= span_start) {
        return;
    }
    const Tick span = span_end - span_start;
    Tick step_ticks = std::max<Tick>(1, genesis::ticks_per_beat(settings.ppq, settings.beat_unit) / settings.division);
    // A triplet step is two thirds of a straight one, a dotted step three halves.
    if (settings.division_kind == DivisionKind::Triplet) {
        step_ticks = std::max<Tick>(1, (step_ticks * 2) / 3);
    } else if (settings.division_kind == DivisionKind::Dotted) {
        step_ticks = std::max<Tick>(1, (step_ticks * 3) / 2);
    }
    const int steps = static_cast<int>(span / step_ticks);
    const Tick bar_ticks = genesis::ticks_per_bar(settings.ppq, settings.beats_per_bar, settings.beat_unit);
    int last_added = -1;   // index into out's notes, for ties
    for (int i = 0; i < steps; ++i) {
        const std::size_t pattern_index = settings.steps.empty()
            ? 0
            : static_cast<std::size_t>(i) % settings.steps.size();
        const StepKind kind = settings.steps.empty() ? StepKind::Note : settings.steps[pattern_index];
        const Tick step_start = span_start + static_cast<Tick>(i) * step_ticks;
        if (kind == StepKind::Rest) {
            continue;
        }
        if (kind == StepKind::Tie) {
            // Extend the note before it by this whole step instead of starting one.
            if (last_added >= 0) {
                out.notes[static_cast<std::size_t>(last_added)].duration += step_ticks;
            }
            continue;
        }
        if (!rng.chance(settings.note_probability)) {
            continue;
        }
        const std::size_t index = settings.order == Order::Random
            ? rng.pick_index(cycle.size())
            : static_cast<std::size_t>(i) % cycle.size();
        double gate = settings.gate;
        if (gate_per_bar != nullptr && !gate_per_bar->empty() && bar_ticks > 0) {
            const std::size_t bar_index = static_cast<std::size_t>(step_start / bar_ticks);
            gate *= (*gate_per_bar)[std::min(bar_index, gate_per_bar->size() - 1)];
        }
        gate = std::clamp(gate, 0.02, 1.0);
        int velocity = settings.velocity;
        if (!settings.velocity_steps.empty()) {
            velocity = settings.velocity_steps[static_cast<std::size_t>(i) % settings.velocity_steps.size()];
        } else if ((i % settings.division) == 0) {
            velocity += static_cast<int>(std::llround(settings.accent * static_cast<double>(127 - settings.velocity)));
        }
        velocity = std::clamp(velocity, kMinVelocity, kMaxVelocity);

        const int ratchet = std::clamp(settings.ratchet, 1, 4);
        const Tick ratchet_ticks = std::max<Tick>(1, step_ticks / ratchet);
        const Tick note_ticks = std::max<Tick>(1, static_cast<Tick>(std::llround(static_cast<double>(ratchet_ticks) * gate)));
        for (int repeat = 0; repeat < ratchet; ++repeat) {
            pattern::Note note;
            note.start = step_start + static_cast<Tick>(repeat) * ratchet_ticks;
            note.duration = note_ticks;
            note.pitch = cycle[index];
            note.velocity = velocity;
            note.channel = settings.channel;
            out.add(note);
            last_added = static_cast<int>(out.notes.size()) - 1;
        }
    }
}

}  // namespace

pattern::Pattern generate(const std::vector<int>& voicing, const Settings& settings, Rng& rng) {
    pattern::Pattern out = make_shell(settings, "Arpeggio", 4);
    arpeggiate_span(voicing, settings, rng, 0, out.length_ticks(), out);
    out.sort_notes();
    return out;
}

pattern::Pattern generate_progression(const harmony::Progression& progression,
                                      const Settings& settings, Rng& rng,
                                      const std::vector<double>* gate_per_bar) {
    pattern::Pattern out = make_shell(settings, "Arpeggio", 4);
    const Tick length = out.length_ticks();
    for (const auto& span : progression.chords) {
        const Tick start = std::clamp<Tick>(span.start, 0, length);
        const Tick end = std::clamp<Tick>(span.start + span.duration, 0, length);
        if (end <= start) {
            continue;
        }
        arpeggiate_span(span.voicing, settings, rng, start, end, out, gate_per_bar);
    }
    out.sort_notes();
    return out;
}

}  // namespace genesis::arpeggiator

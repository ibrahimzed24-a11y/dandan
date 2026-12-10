#include "genesis/evolution/evolution.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::evolution {

std::vector<Section> default_sections() {
    std::vector<Section> sections;
    Section a;
    a.name = "A";
    a.bars = 8;
    a.mutation = 0.10;
    a.seed_offset = 0;
    Section b = a;
    b.name = "A'";
    b.mutation = 0.18;
    b.seed_offset = 1000;
    b.addition = 0.02;
    Section c = a;
    c.name = "B";
    c.mutation = 0.28;
    c.removal = 0.05;
    c.velocity_drift = 4.0;
    c.seed_offset = 2000;
    Section d = a;
    d.name = "A''";
    d.mutation = 0.12;
    d.seed_offset = 3000;
    sections = {a, b, c, d};
    return sections;
}

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (note_mutation < 0.0 || note_mutation > 1.0) return fail("note_mutation must be in [0,1]");
    if (rhythm_mutation < 0.0 || rhythm_mutation > 1.0) return fail("rhythm_mutation must be in [0,1]");
    if (velocity_mutation < 0.0 || velocity_mutation > 1.0) return fail("velocity_mutation must be in [0,1]");
    if (max_pitch_step < 1 || max_pitch_step > 12) return fail("max_pitch_step must be 1..12");
    if (max_timing_shift < 0) return fail("max_timing_shift must not be negative");
    if (max_velocity_shift < 0) return fail("max_velocity_shift must not be negative");
    if (steps_per_section < 1 || steps_per_section > 16) return fail("steps_per_section must be 1..16");
    for (const auto& section : sections) {
        if (section.bars <= 0) return fail("section bars must be positive");
        if (section.mutation < 0.0 || section.mutation > 1.0) return fail("section mutation must be in [0,1]");
        if (section.removal < 0.0 || section.removal > 1.0) return fail("section removal must be in [0,1]");
        if (section.addition < 0.0 || section.addition > 1.0) return fail("section addition must be in [0,1]");
        if (section.transpose_degrees < -24 || section.transpose_degrees > 24) {
            return fail("section transpose_degrees must be -24..24");
        }
    }
    return true;
}

namespace {

bool overlaps_locked(const std::vector<pattern::Note>& notes, const pattern::Note& candidate) {
    for (const auto& note : notes) {
        if (note.locked && candidate.start < note.end() && candidate.end() > note.start) {
            return true;
        }
    }
    return false;
}

}  // namespace

StepResult mutate(pattern::Pattern& pattern, const theory::Key& key, const Settings& settings,
                  const Section& section, Rng& rng) {
    StepResult result;
    const Tick length = pattern.length_ticks();
    const double rate = std::clamp(section.mutation, 0.0, 1.0);
    pattern.sort_notes();

    std::vector<pattern::Note> locked;
    for (const auto& note : pattern.notes) {
        if (note.locked) {
            locked.push_back(note);
        }
    }

    std::vector<pattern::Note> kept;
    kept.reserve(pattern.notes.size());
    for (auto note : pattern.notes) {
        ++result.notes_considered;
        if (note.locked && settings.respect_locks) {
            ++result.notes_locked;
            kept.push_back(note);
            continue;
        }

        // Thin the pattern. Locked notes never reach this branch.
        if (rng.chance(section.removal)) {
            ++result.notes_removed;
            continue;
        }

        bool changed = false;
        // `rate` is the chance this note changes at all in one step; the three
        // weights then decide which aspect moves. That way a section's rate means
        // one thing, and the character of the change is a separate setting.
        if (rng.chance(rate)) {
            const double weight_pitch = std::max(0.0, settings.note_mutation);
            const double weight_rhythm = std::max(0.0, settings.rhythm_mutation);
            const double weight_velocity = std::max(0.0, settings.velocity_mutation);
            const double total = weight_pitch + weight_rhythm + weight_velocity;
            const double roll = total > 0.0 ? rng.next_double() * total : -1.0;
            if (roll >= 0.0 && roll < weight_pitch) {
                const int direction = rng.chance(0.5) ? 1 : -1;
                const int steps = rng.next_int(1, std::max(1, settings.max_pitch_step));
                int candidate = note.pitch;
                for (int i = 0; i < steps; ++i) {
                    candidate = key.snap(candidate + direction);
                }
                if (candidate >= kMinMidiNote && candidate <= kMaxMidiNote && candidate != note.pitch) {
                    note.pitch = candidate;
                    changed = true;
                    ++result.notes_mutated;
                }
            } else if (roll >= 0.0 && roll < weight_pitch + weight_rhythm && settings.max_timing_shift > 0) {
                const int shift = rng.next_int(-settings.max_timing_shift, settings.max_timing_shift);
                const Tick candidate =
                    std::clamp<Tick>(note.start + shift, 0, std::max<Tick>(0, length - note.duration));
                if (candidate != note.start) {
                    pattern::Note moved = note;
                    moved.start = candidate;
                    if (!overlaps_locked(locked, moved)) {
                        note.start = candidate;
                        changed = true;
                        ++result.notes_mutated;
                    }
                }
            } else if (roll >= 0.0 && settings.max_velocity_shift > 0) {
                const int shift = rng.next_int(-settings.max_velocity_shift, settings.max_velocity_shift);
                const int velocity = std::clamp(note.velocity + shift, kMinVelocity, kMaxVelocity);
                if (velocity != note.velocity) {
                    note.velocity = velocity;
                    changed = true;
                    ++result.notes_mutated;
                }
            }
        }
        if (changed) {
            // The section's velocity drift is the slow swell a long section needs.
            if (section.velocity_drift != 0.0) {
                note.velocity = std::clamp(note.velocity + static_cast<int>(std::llround(section.velocity_drift)),
                                           kMinVelocity, kMaxVelocity);
            }
        }
        kept.push_back(note);
    }

    // Thicken: copy a note into an empty slot. Locked material is the source, so
    // the addition is in the piece's own vocabulary.
    if (section.addition > 0.0 && !pattern.notes.empty()) {
        std::vector<pattern::Note> additions;
        for (const auto& note : pattern.notes) {
            if (!rng.chance(section.addition)) {
                continue;
            }
            pattern::Note copy = note;
            copy.id = 0;
            copy.locked = false;
            const int shift = rng.next_int(-2 * static_cast<int>(pattern.ticks_per_beat()),
                                           2 * static_cast<int>(pattern.ticks_per_beat()));
            copy.start = std::clamp<Tick>(note.start + shift, 0, std::max<Tick>(0, length - note.duration));
            if (overlaps_locked(locked, copy)) {
                continue;
            }
            additions.push_back(copy);
        }
        for (auto& copy : additions) {
            kept.push_back(copy);
            ++result.notes_added;
        }
    }

    pattern.notes = std::move(kept);
    pattern.sort_notes();
    // Locked notes keep their id, because the caller holds it to unlock them
    // again. Everything else is renumbered above the highest locked id.
    std::int32_t next_id = 1;
    for (const auto& note : pattern.notes) {
        if (note.locked && note.id >= next_id) {
            next_id = note.id + 1;
        }
    }
    for (auto& note : pattern.notes) {
        if (!note.locked) {
            note.id = next_id++;
        }
        if (!key.contains(note.pitch)) {
            note.pitch = key.snap(note.pitch);
            ++result.notes_out_of_key;
        }
    }
    return result;
}

int transpose_phrase(pattern::Pattern& pattern, const theory::Key& key, int degrees, bool respect_locks) {
    if (degrees == 0) {
        return 0;
    }
    int moved = 0;
    for (auto& note : pattern.notes) {
        if (respect_locks && note.locked) {
            continue;
        }
        // Work in scale degrees from the note itself, so a phrase in the key stays in
        // the key after the move instead of being shifted by a fixed number of semitones.
        int degree = 0;
        int pitch = note.pitch;
        // Find the degree of the current pitch by walking the scale around it.
        const int tonic = key.tonic_midi(4);
        int best = 0;
        int best_distance = 1000;
        for (int d = -48; d <= 48; ++d) {
            const int candidate = theory::pitch_at_degree(key.scale, tonic, d);
            const int distance = std::abs(candidate - note.pitch);
            if (distance < best_distance) {
                best_distance = distance;
                best = d;
            }
        }
        degree = best;
        pitch = theory::pitch_at_degree(key.scale, tonic, degree + degrees);
        pitch = std::clamp(pitch, 0, 127);
        if (pitch != note.pitch) {
            note.pitch = pitch;
            ++moved;
        }
    }
    return moved;
}

int invert_phrase(pattern::Pattern& pattern, const theory::Key& key, bool respect_locks) {
    int axis = -1;
    for (const auto& note : pattern.notes) {
        if (respect_locks && note.locked) {
            continue;
        }
        axis = note.pitch;
        break;
    }
    if (axis < 0) {
        return 0;
    }
    int moved = 0;
    for (auto& note : pattern.notes) {
        if (respect_locks && note.locked) {
            continue;
        }
        const int mirrored = std::clamp(2 * axis - note.pitch, 0, 127);
        const int snapped = key.snap(mirrored);
        if (snapped != note.pitch) {
            note.pitch = snapped;
            ++moved;
        }
    }
    return moved;
}

Comparison compare(const pattern::Pattern& a, const pattern::Pattern& b) {
    Comparison result;
    if (a.notes.empty() && b.notes.empty()) {
        result.note_overlap = 1.0;
        result.score = 0.0;
        return result;
    }
    std::vector<bool> matched(b.notes.size(), false);
    int matches = 0;
    double pitch_sum = 0.0;
    double start_sum = 0.0;
    for (const auto& note : a.notes) {
        int best = -1;
        int best_distance = 1000;
        for (std::size_t j = 0; j < b.notes.size(); ++j) {
            if (matched[j]) {
                continue;
            }
            const int distance = std::abs(b.notes[j].start - note.start);
            if (distance < best_distance) {
                best_distance = distance;
                best = static_cast<int>(j);
            }
        }
        if (best >= 0 && best_distance <= 480) {  // within an eighth note counts as the same event
            matched[static_cast<std::size_t>(best)] = true;
            ++matches;
            pitch_sum += std::abs(b.notes[static_cast<std::size_t>(best)].pitch - note.pitch);
            start_sum += best_distance;
        }
    }
    const double total = static_cast<double>(std::max(a.notes.size(), b.notes.size()));
    result.note_overlap = total > 0.0 ? static_cast<double>(matches) / total : 1.0;
    result.pitch_distance = matches > 0 ? pitch_sum / static_cast<double>(matches) : 12.0;
    result.start_distance = matches > 0 ? start_sum / static_cast<double>(matches) : 480.0;
    // Overlap dominates, with pitch and timing movement on top, so a pattern that
    // keeps its rhythm but changes its notes does not read as "the same".
    // Pitch movement is weighted heavily on purpose: a pattern that keeps its
    // rhythm and drops every note a fifth is a different pattern, and the number
    // should say so.
    const double pitch_part = std::min(1.0, result.pitch_distance / 7.0);
    const double start_part = std::min(1.0, result.start_distance / 480.0);
    result.score = std::clamp((1.0 - result.note_overlap) * 0.4 + pitch_part * 0.45 + start_part * 0.15, 0.0, 1.0);
    return result;
}

EvolutionResult evolve(const pattern::Pattern& seed, const theory::Key& key, const Settings& settings,
                       Rng& rng) {
    EvolutionResult result;
    const std::vector<Section> sections = settings.sections.empty() ? default_sections() : settings.sections;
    const Tick bar_ticks = seed.ticks_per_bar();

    pattern::Pattern timeline;
    timeline.name = seed.name + " (evolved)";
    timeline.ppq = seed.ppq;
    timeline.beats_per_bar = seed.beats_per_bar;
    timeline.beat_unit = seed.beat_unit;
    timeline.track = seed.track;

    pattern::Pattern current = seed;
    Tick cursor = 0;
    int total_bars = 0;
    for (const auto& section : sections) {
        total_bars += section.bars;
    }
    timeline.bars = total_bars;

    for (std::size_t index = 0; index < sections.size(); ++index) {
        const Section& section = sections[index];
        const Tick section_length = bar_ticks * static_cast<Tick>(section.bars);
        // Each section draws from its own stream, so a change in one section's
        // rate does not shift the notes of the sections after it.
        Rng section_rng(rng.next_u64() ^ static_cast<std::uint64_t>(section.seed_offset));

        if (index > 0 && !section.repeat_previous) {
            current.bars = std::max(1, section.bars);
            if (section.transpose_degrees != 0) {
                transpose_phrase(current, key, section.transpose_degrees, settings.respect_locks);
            }
            if (section.invert) {
                invert_phrase(current, key, settings.respect_locks);
            }
            for (int step = 0; step < settings.steps_per_section; ++step) {
                const StepResult step_result = mutate(current, key, settings, section, section_rng);
                result.steps.push_back(step_result);
            }
        } else if (index > 0) {
            result.steps.push_back(StepResult{});
        } else {
            current.bars = std::max(1, section.bars);
            if (settings.steps_per_section > 1) {
                for (int step = 1; step < settings.steps_per_section; ++step) {
                    result.steps.push_back(mutate(current, key, settings, section, section_rng));
                }
            } else {
                result.steps.push_back(StepResult{});
            }
        }

        // Copy this section's notes into the timeline at the running offset.
        const Tick offset = cursor;
        const int notes_before = static_cast<int>(timeline.notes.size());
        for (const auto& note : current.notes) {
            pattern::Note copy = note;
            copy.start = note.start + offset;
            if (copy.start >= offset + section_length) {
                continue;
            }
            if (copy.start + copy.duration > offset + section_length) {
                copy.duration = std::max<Tick>(1, offset + section_length - copy.start);
            }
            copy.id = 0;
            timeline.add(copy);
        }
        result.section_starts.push_back(offset);
        result.section_notes.push_back(static_cast<int>(timeline.notes.size()) - notes_before);
        cursor += section_length;
    }

    timeline.sort_notes();
    result.pattern = std::move(timeline);
    return result;
}

}  // namespace genesis::evolution

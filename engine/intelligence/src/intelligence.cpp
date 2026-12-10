#include "genesis/intelligence/intelligence.hpp"

#include <algorithm>
#include <cstdlib>

namespace genesis::intelligence {

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (max_snap_semitones < 0 || max_snap_semitones > 12) {
        return fail("intelligence max_snap_semitones must be 0..12");
    }
    if (register_low_pitch < 0 || register_low_pitch > 127) {
        return fail("intelligence register_low_pitch must be 0..127");
    }
    if (register_high_pitch < 0 || register_high_pitch > 127) {
        return fail("intelligence register_high_pitch must be 0..127");
    }
    if (register_high_pitch < register_low_pitch) {
        return fail("intelligence register_high_pitch must not be below register_low_pitch");
    }
    if (register_octaves < -3 || register_octaves > 3) {
        return fail("intelligence register_octaves must be -3..3");
    }
    return true;
}

const harmony::ChordSpan* chord_at(const harmony::Progression& progression, Tick tick) {
    for (const auto& span : progression.chords) {
        if (tick >= span.start && tick < span.start + span.duration) {
            return &span;
        }
    }
    return nullptr;
}

bool is_strong_beat(Tick tick, int ppq, int beat_unit) {
    const Tick beat = genesis::ticks_per_beat(ppq, beat_unit);
    return beat > 0 && (tick % beat) == 0;
}

namespace {

bool is_chord_tone(const harmony::ChordSpan& span, int pitch) {
    if (span.chord.contains_pitch_class(pitch % 12)) {
        return true;
    }
    for (int voice : span.voicing) {
        if ((voice % 12) == (pitch % 12)) {
            return true;
        }
    }
    return false;
}

// A prepared suspension: the note repeats the previous note and the next note is
// a step below it. That is the one case where a strong-beat non-chord tone is
// correct rather than a mistake.
bool prepared_suspension(const pattern::Pattern& melody, std::size_t index) {
    if (index == 0 || index + 1 >= melody.notes.size()) {
        return false;
    }
    const auto& note = melody.notes[index];
    const auto& previous = melody.notes[index - 1];
    const auto& next = melody.notes[index + 1];
    if (previous.pitch != note.pitch) {
        return false;
    }
    const int step = next.pitch - note.pitch;
    return step <= -1 && step >= -2;
}

int nearest_chord_tone(const harmony::ChordSpan& span, int pitch) {
    // Candidates are chord tones in every octave, because the melody sits in its
    // own register and is usually nowhere near the chord voicing's octave.
    std::vector<int> pitch_classes = span.chord.pitch_classes();
    if (pitch_classes.empty()) {
        for (int voice : span.voicing) {
            pitch_classes.push_back(voice % 12);
        }
    }
    int best = pitch;
    int best_distance = 1000;
    for (int pitch_class : pitch_classes) {
        for (int octave = 0; octave <= 10; ++octave) {
            const int candidate = octave * 12 + pitch_class;
            const int distance = std::abs(candidate - pitch);
            if (distance < best_distance) {
                best_distance = distance;
                best = candidate;
            }
        }
    }
    return best;
}

}  // namespace

Report apply(pattern::Pattern& melody, const theory::Key& key, const harmony::Progression& progression,
             const Settings& settings) {
    ContextSettings context_settings;
    context_settings.ppq = melody.ppq;
    context_settings.beats_per_bar = melody.beats_per_bar;
    context_settings.beat_unit = melody.beat_unit;
    MusicalContext context;
    if (!context.prepare(key, progression, context_settings, nullptr)) {
        return Report{};
    }
    return apply(melody, context, settings);
}

Report apply(pattern::Pattern& melody, const MusicalContext& context, const Settings& settings) {
    Report report;
    if (context.progression().chords.empty()) {
        return report;
    }
    const ContextSettings& context_settings = context.settings();
    melody.sort_notes();
    for (std::size_t i = 0; i < melody.notes.size(); ++i) {
        auto& note = melody.notes[i];
        ++report.notes_checked;
        if (!context.key().contains(note.pitch)) {
            note.pitch = context.key().snap(note.pitch);   // the layer also keeps the melody in key
        }
        const harmony::ChordSpan* span = chord_at(context.progression(), note.start);
        if (span == nullptr) {
            continue;
        }
        if (is_chord_tone(*span, note.pitch)) {
            ++report.chord_tone_notes;
            continue;
        }
        const bool strong = settings.strong_beats_only
            ? is_strong_beat(note.start, context_settings.ppq, context_settings.beat_unit)
            : true;
        if (!strong) {
            continue;
        }
        if (settings.allow_prepared_suspensions && prepared_suspension(melody, i)) {
            ++report.notes_exempt;
            continue;
        }
        const int target = nearest_chord_tone(*span, note.pitch);
        if (std::abs(target - note.pitch) > settings.max_snap_semitones) {
            ++report.notes_out_of_reach;
            continue;
        }
        note.pitch = target;
        ++report.notes_snapped;
        ++report.chord_tone_notes;
    }
    melody.sort_notes();
    return report;
}

bool agrees(const pattern::Pattern& melody, const theory::Key& key,
            const harmony::Progression& progression, const Settings& settings, std::string* error) {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    for (std::size_t i = 0; i < melody.notes.size(); ++i) {
        const auto& note = melody.notes[i];
        if (!key.contains(note.pitch)) {
            return fail("melody note " + std::to_string(i) + " is outside the key");
        }
        const harmony::ChordSpan* span = chord_at(progression, note.start);
        if (span == nullptr) {
            continue;
        }
        if (is_chord_tone(*span, note.pitch)) {
            continue;
        }
        const bool strong = settings.strong_beats_only
            ? is_strong_beat(note.start, melody.ppq, melody.beat_unit)
            : true;
        if (!strong) {
            continue;
        }
        if (settings.allow_prepared_suspensions && prepared_suspension(melody, i)) {
            continue;
        }
        return fail("melody note " + std::to_string(i) + " at tick " + std::to_string(note.start) +
                    " is not a chord tone of " + theory::chord_name(span->chord));
    }
    return true;
}

}  // namespace genesis::intelligence

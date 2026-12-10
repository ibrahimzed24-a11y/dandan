#include "genesis/bassline/bassline.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::bassline {

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) return fail("bassline ppq out of range");
    if (bars <= 0) return fail("bassline bars must be positive");
    if (beats_per_bar <= 0 || beat_unit <= 0) return fail("bassline meter must be positive");
    if (octave < 0 || octave > 6) return fail("bassline octave must be 0..6");
    if (division < 1 || division > 8) return fail("bassline division must be 1..8");
    if (density < 0.0 || density > 1.0) return fail("bassline density must be in [0,1]");
    if (gate <= 0.0 || gate > 1.0) return fail("bassline gate must be in (0, 1]");
    if (syncopation < 0.0 || syncopation > 1.0) return fail("bassline syncopation must be in [0,1]");
    if (octave_probability < 0.0 || fifth_probability < 0.0 || passing_probability < 0.0) {
        return fail("bassline note probabilities must not be negative");
    }
    if (velocity < kMinVelocity || velocity > kMaxVelocity) return fail("bassline velocity out of range");
    if (channel < kMinMidiChannel || channel > kMaxMidiChannel) return fail("bassline channel out of range");
    return true;
}

namespace {

const harmony::ChordSpan* span_at(const harmony::Progression& progression, Tick tick) {
    for (const auto& span : progression.chords) {
        if (tick >= span.start && tick < span.start + span.duration) {
            return &span;
        }
    }
    return nullptr;
}

}  // namespace

pattern::Pattern generate(const theory::Key& key, const harmony::Progression& progression,
                          const Settings& settings, Rng& rng, const std::vector<double>* density_per_bar) {
    pattern::Pattern out;
    out.name = "Bass";
    out.ppq = settings.ppq;
    out.bars = settings.bars;
    out.beats_per_bar = settings.beats_per_bar;
    out.beat_unit = settings.beat_unit;
    out.track = 5;

    const Tick length = out.length_ticks();
    const Tick beat_ticks = genesis::ticks_per_beat(settings.ppq, settings.beat_unit);
    const Tick bar_ticks = out.ticks_per_bar();
    const Tick step_ticks = std::max<Tick>(1, beat_ticks / settings.division);
    const Tick sixteenth = std::max<Tick>(1, settings.ppq / 4);
    const int base = (settings.octave + 1) * 12;
    const int ceiling = std::min(kMaxMidiNote, base + 24);

    if (length <= 0 || progression.chords.empty()) {
        return out;
    }

    const int slots = static_cast<int>(length / step_ticks);
    for (int i = 0; i < slots; ++i) {
        const Tick slot_tick = static_cast<Tick>(i) * step_ticks;
        double density = settings.density;
        if (density_per_bar != nullptr && !density_per_bar->empty() && bar_ticks > 0) {
            const std::size_t index = static_cast<std::size_t>(slot_tick / bar_ticks);
            density *= (*density_per_bar)[std::min(index, density_per_bar->size() - 1)];
        }
        if (!rng.chance(std::clamp(density, 0.0, 1.0))) {
            continue;
        }
        const harmony::ChordSpan* span = span_at(progression, slot_tick);
        const harmony::ChordSpan& chord_span = span != nullptr ? *span : progression.chords.front();
        const theory::Chord& chord = chord_span.chord;

        int root = theory::root_midi_at_or_above(chord, base);
        if (root > base + 11) {
            root -= 12;
        }
        root = std::clamp(root, base, ceiling);

        const bool on_beat = (i % settings.division) == 0;
        const Tick in_bar = bar_ticks > 0 ? slot_tick % bar_ticks : 0;
        const bool on_kick = in_bar == 0 || in_bar == 2 * beat_ticks;

        int pitch = root;
        if (!on_beat) {
            const double roll = rng.next_double();
            if (roll < settings.octave_probability) {
                pitch = std::min(ceiling, root + 12);
            } else if (roll < settings.octave_probability + settings.fifth_probability) {
                pitch = key.snap(std::clamp(root + 7, base, ceiling));
            } else if (roll < settings.octave_probability + settings.fifth_probability + settings.passing_probability) {
                const std::vector<int> in_key = key.pitches(base, ceiling);
                if (!in_key.empty()) {
                    pitch = in_key[rng.pick_index(in_key.size())];
                }
            }
        }
        if (settings.kick_avoidance && on_kick && (pitch % 12) != (chord.root_pc % 12)) {
            pitch = root;
        }

        pattern::Note note;
        note.start = slot_tick;
        note.duration = std::max<Tick>(1, static_cast<Tick>(std::llround(static_cast<double>(step_ticks) * settings.gate)));
        if (!on_beat && rng.chance(settings.syncopation)) {
            const Tick pushed = slot_tick + sixteenth;
            if (pushed + 1 < length) {
                note.start = pushed;
            }
        }
        if (note.start + note.duration > length) {
            note.duration = std::max<Tick>(1, length - note.start);
        }
        note.pitch = std::clamp(pitch, kMinMidiNote, kMaxMidiNote);
        int velocity = settings.velocity;
        if (on_beat) {
            velocity += static_cast<int>(std::llround(settings.accent * static_cast<double>(127 - settings.velocity)));
        }
        note.velocity = std::clamp(velocity, kMinVelocity, kMaxVelocity);
        note.channel = settings.channel;
        out.add(note);
    }

    out.sort_notes();
    return out;
}

}  // namespace genesis::bassline

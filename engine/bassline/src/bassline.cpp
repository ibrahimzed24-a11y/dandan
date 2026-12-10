#include "genesis/bassline/bassline.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::bassline {

std::string bass_type_name(BassType type) {
    switch (type) {
        case BassType::Sub: return "Sub Bass";
        case BassType::Deep: return "Deep Bass";
        case BassType::Rolling: return "Rolling Bass";
        case BassType::Offbeat: return "Offbeat Bass";
        case BassType::Pulsating: return "Pulsating Bass";
        case BassType::Syncopated: return "Syncopated Bass";
        case BassType::Acid: return "Acid Bass";
        case BassType::Melodic: return "Melodic Bass";
        case BassType::Arpeggiated: return "Arpeggiated Bass";
        case BassType::PsyRolling: return "Psytrance Rolling Bass";
    }
    return "Rolling Bass";
}

std::optional<BassType> parse_bass_type(std::string_view name) {
    for (const BassType type : all_bass_types()) {
        if (bass_type_name(type) == name) {
            return type;
        }
    }
    // Accept the plain words as well, so a project file can say "acid".
    struct Alias {
        std::string_view word;
        BassType type;
    };
    static const Alias aliases[] = {
        {"sub", BassType::Sub},
        {"deep", BassType::Deep},
        {"rolling", BassType::Rolling},
        {"offbeat", BassType::Offbeat},
        {"pulsating", BassType::Pulsating},
        {"syncopated", BassType::Syncopated},
        {"acid", BassType::Acid},
        {"melodic", BassType::Melodic},
        {"arpeggiated", BassType::Arpeggiated},
        {"psy_rolling", BassType::PsyRolling},
        {"psytrance", BassType::PsyRolling},
    };
    for (const auto& alias : aliases) {
        if (alias.word == name) {
            return alias.type;
        }
    }
    return std::nullopt;
}

std::vector<BassType> all_bass_types() {
    return {BassType::Sub,    BassType::Deep,      BassType::Rolling,     BassType::Offbeat,
            BassType::Pulsating, BassType::Syncopated, BassType::Acid,     BassType::Melodic,
            BassType::Arpeggiated, BassType::PsyRolling};
}

Settings preset(BassType type) {
    Settings s;
    s.type = type;
    switch (type) {
        case BassType::Sub:
            s.octave_low = 1;
            s.octave_high = 1;
            s.division = 1;
            s.density = 0.5;
            s.gate = 0.9;
            s.octave_probability = 0.0;
            s.fifth_probability = 0.0;
            s.passing_probability = 0.05;
            s.accent = 0.1;
            break;
        case BassType::Deep:
            s.octave_low = 2;
            s.octave_high = 2;
            s.division = 2;
            s.density = 0.55;
            s.gate = 0.7;
            s.passing_probability = 0.12;
            break;
        case BassType::Rolling:
            s.octave_low = 2;
            s.octave_high = 3;
            s.division = 4;
            s.density = 0.85;
            s.gate = 0.45;
            s.passing_probability = 0.1;
            break;
        case BassType::Offbeat:
            s.octave_low = 2;
            s.octave_high = 2;
            s.division = 2;
            s.density = 0.9;
            s.gate = 0.4;
            s.offbeats_only = true;
            s.kick_avoidance = true;
            break;
        case BassType::Pulsating:
            s.octave_low = 2;
            s.octave_high = 2;
            s.division = 4;
            s.density = 1.0;
            s.gate = 0.3;
            s.octave_probability = 0.0;
            s.fifth_probability = 0.0;
            s.passing_probability = 0.0;
            break;
        case BassType::Syncopated:
            s.octave_low = 2;
            s.octave_high = 3;
            s.division = 4;
            s.density = 0.6;
            s.gate = 0.5;
            s.syncopation = 0.6;
            s.rest_probability = 0.1;
            break;
        case BassType::Acid:
            s.octave_low = 2;
            s.octave_high = 3;
            s.division = 4;
            s.density = 0.9;
            s.gate = 0.3;
            s.octave_probability = 0.25;
            s.fifth_probability = 0.15;
            s.passing_probability = 0.35;
            s.syncopation = 0.2;
            s.accent = 0.45;
            s.rest_probability = 0.05;
            break;
        case BassType::Melodic:
            s.octave_low = 2;
            s.octave_high = 4;
            s.division = 2;
            s.density = 0.5;
            s.gate = 0.6;
            s.passing_probability = 0.4;
            s.phrase_bars = 2;
            s.motif_repeat = 0.5;
            s.mutation = 0.15;
            break;
        case BassType::Arpeggiated:
            s.octave_low = 2;
            s.octave_high = 3;
            s.division = 4;
            s.density = 0.9;
            s.gate = 0.4;
            s.octave_probability = 0.0;
            s.fifth_probability = 0.0;
            s.passing_probability = 0.0;
            s.phrase_bars = 1;
            s.motif_repeat = 0.75;
            break;
        case BassType::PsyRolling:
            s.octave_low = 2;
            s.octave_high = 2;
            s.division = 4;
            s.density = 1.0;
            s.gate = 0.35;
            s.octave_probability = 0.05;
            s.fifth_probability = 0.0;
            s.passing_probability = 0.0;
            s.kick_avoidance = false;  // the rolling sixteenths run under the kick
            break;
    }
    return s;
}

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) return fail("bassline ppq out of range");
    if (bars <= 0) return fail("bassline bars must be positive");
    if (bars > 32) return fail("bassline bars must be 32 or fewer");
    if (beats_per_bar <= 0 || beat_unit <= 0) return fail("bassline meter must be positive");
    if (octave < 0 || octave > 6) return fail("bassline octave must be 0..6");
    if (octave_low < 0 || octave_low > 6) return fail("bassline low octave must be 0..6");
    if (octave_high < 0 || octave_high > 6) return fail("bassline high octave must be 0..6");
    if (octave_low > octave_high) return fail("bassline octave range is inverted");
    if (division < 1 || division > 8) return fail("bassline division must be 1..8");
    if (density < 0.0 || density > 1.0) return fail("bassline density must be in [0,1]");
    if (gate <= 0.0 || gate > 1.0) return fail("bassline gate must be in (0, 1]");
    if (syncopation < 0.0 || syncopation > 1.0) return fail("bassline syncopation must be in [0,1]");
    if (rest_probability < 0.0 || rest_probability > 1.0) return fail("bassline rest probability must be in [0,1]");
    if (motif_repeat < 0.0 || motif_repeat > 1.0) return fail("bassline motif repeat must be in [0,1]");
    if (mutation < 0.0 || mutation > 1.0) return fail("bassline mutation must be in [0,1]");
    if (swing < 0.0 || swing > 0.75) return fail("bassline swing must be in [0, 0.75]");
    if (phrase_bars < 1 || phrase_bars > 32) return fail("bassline phrase must be 1..32 bars");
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

// One grid slot, decided before any note is written. Keeping the decision apart
// from the note is what lets a phrase repeat: the motif stores intervals above
// the chord root, so repeating it over a different chord still fits the harmony.
struct Cell {
    bool on = false;
    int interval = 0;   // semitones above the chord root
    bool snap = false;  // a passing note, which must be pulled into the key
    int velocity = 0;
    Tick shift = 0;
};

struct Layout {
    Tick length = 0;
    Tick beat_ticks = 0;
    Tick bar_ticks = 0;
    Tick step_ticks = 0;
    Tick sixteenth = 0;
    int base = 0;
    int ceiling = 0;
    int slots = 0;
    int slots_per_bar = 0;
    int slots_per_phrase = 0;
};

Layout make_layout(const Settings& settings) {
    Layout l;
    pattern::Pattern probe;
    probe.ppq = settings.ppq;
    probe.bars = settings.bars;
    probe.beats_per_bar = settings.beats_per_bar;
    probe.beat_unit = settings.beat_unit;
    l.length = probe.length_ticks();
    l.beat_ticks = genesis::ticks_per_beat(settings.ppq, settings.beat_unit);
    l.bar_ticks = probe.ticks_per_bar();
    l.step_ticks = std::max<Tick>(1, l.beat_ticks / std::max(1, settings.division));
    l.sixteenth = std::max<Tick>(1, settings.ppq / 4);
    l.base = (settings.octave_low + 1) * 12;
    l.ceiling = std::min(kMaxMidiNote, (settings.octave_high + 1) * 12 + 11);
    l.slots = l.step_ticks > 0 ? static_cast<int>(l.length / l.step_ticks) : 0;
    l.slots_per_bar = l.step_ticks > 0 ? static_cast<int>(l.bar_ticks / l.step_ticks) : 0;
    const int phrase_bars = std::clamp(settings.phrase_bars, 1, std::max(1, settings.bars));
    l.slots_per_phrase = l.slots_per_bar * phrase_bars;
    return l;
}

int root_midi(const theory::Chord& chord, const Layout& l) {
    int root = theory::root_midi_at_or_above(chord, l.base);
    if (root > l.base + 11) {
        root -= 12;
    }
    return std::clamp(root, l.base, l.ceiling);
}

// Chord tones above the root, used by the arpeggiated type and by mutation.
std::vector<int> chord_intervals(const theory::Chord& chord, const Layout& l) {
    const int root = root_midi(chord, l);
    std::vector<int> out;
    for (const int interval : chord.intervals) {
        int p = root + interval;
        while (p > l.ceiling) {
            p -= 12;
        }
        if (p >= root && p <= l.ceiling) {
            out.push_back(p - root);
        }
    }
    if (out.empty()) {
        out.push_back(0);
    }
    return out;
}

// Fills `cells[first .. first+count)` from the seed. Every random draw happens
// here, in slot order, which is what keeps an unchanged setting set reproducing
// the same bassline it produced before the phrase machinery existed.
void fill_cells(std::vector<Cell>& cells, int first, int count, const Settings& settings,
                const theory::Key& key, const harmony::Progression& progression, const Layout& l,
                Rng& rng, const std::vector<double>* density_per_bar, int& arp_index) {
    for (int i = first; i < first + count && i < static_cast<int>(cells.size()); ++i) {
        Cell& cell = cells[static_cast<std::size_t>(i)];
        const Tick slot_tick = static_cast<Tick>(i) * l.step_ticks;
        double density = settings.density;
        if (density_per_bar != nullptr && !density_per_bar->empty() && l.bar_ticks > 0) {
            const std::size_t index = static_cast<std::size_t>(slot_tick / l.bar_ticks);
            density *= (*density_per_bar)[std::min(index, density_per_bar->size() - 1)];
        }
        const bool drawn = rng.chance(std::clamp(density, 0.0, 1.0));
        const bool on_beat = (i % std::max(1, settings.division)) == 0;
        const bool wanted = drawn && !(settings.offbeats_only && on_beat);
        if (settings.rest_probability > 0.0 && rng.chance(settings.rest_probability)) {
            cell.on = false;
            continue;
        }
        if (!wanted) {
            cell.on = false;
            continue;
        }

        const harmony::ChordSpan* span = span_at(progression, slot_tick);
        const harmony::ChordSpan& chord_span = span != nullptr ? *span : progression.chords.front();
        const theory::Chord& chord = chord_span.chord;

        cell.on = true;
        cell.interval = 0;
        cell.snap = false;
        if (settings.type == BassType::Arpeggiated) {
            const std::vector<int> tones = chord_intervals(chord, l);
            cell.interval = tones[static_cast<std::size_t>(arp_index) % tones.size()];
            ++arp_index;
        } else if (!on_beat) {
            const double roll = rng.next_double();
            if (roll < settings.octave_probability) {
                cell.interval = 12;
            } else if (roll < settings.octave_probability + settings.fifth_probability) {
                cell.interval = 7;
                cell.snap = true;
            } else if (roll < settings.octave_probability + settings.fifth_probability +
                                      settings.passing_probability) {
                const std::vector<int> in_key = key.pitches(l.base, l.ceiling);
                if (!in_key.empty()) {
                    const int root = root_midi(chord, l);
                    cell.interval = in_key[rng.pick_index(in_key.size())] - root;
                    cell.snap = true;
                }
            }
        }
        if (settings.syncopation > 0.0 && !on_beat && rng.chance(settings.syncopation)) {
            // A push may not cross the bar line or the chord it belongs to: a note
            // written for one chord must not sound under the next one.
            // The push is at most a sixteenth and never more than half a slot, so
            // it cannot land on top of the next slot's note and double the attack.
            const Tick push = std::min<Tick>(l.sixteenth, std::max<Tick>(1, l.step_ticks / 2));
            const Tick span_end = chord_span.start + chord_span.duration;
            const Tick bar_end = l.bar_ticks > 0 ? (slot_tick / l.bar_ticks + 1) * l.bar_ticks : l.length;
            if (slot_tick + push < std::min(span_end, bar_end)) {
                cell.shift = push;
            }
        }
        int velocity = settings.velocity;
        if (on_beat) {
            velocity += static_cast<int>(std::llround(settings.accent * static_cast<double>(127 - settings.velocity)));
        }
        cell.velocity = velocity;
    }
}

}  // namespace

pattern::Pattern generate(const theory::Key& key, const harmony::Progression& progression,
                          const Settings& settings, Rng& rng, const std::vector<double>* density_per_bar) {
    return generate_locked(key, progression, settings, rng, pattern::Pattern{}, {}, density_per_bar);
}

pattern::Pattern generate_locked(const theory::Key& key, const harmony::Progression& progression,
                                 const Settings& settings, Rng& rng, const pattern::Pattern& previous,
                                 const std::vector<bool>& locked_steps,
                                 const std::vector<double>* density_per_bar) {
    pattern::Pattern out;
    out.name = "Bass";
    out.ppq = settings.ppq;
    out.bars = settings.bars;
    out.beats_per_bar = settings.beats_per_bar;
    out.beat_unit = settings.beat_unit;
    out.track = 5;

    const Layout l = make_layout(settings);
    if (l.length <= 0 || l.slots <= 0 || progression.chords.empty()) {
        return out;
    }

    std::vector<Cell> cells(static_cast<std::size_t>(l.slots));
    int arp_index = 0;
    fill_cells(cells, 0, l.slots_per_phrase, settings, key, progression, l, rng, density_per_bar, arp_index);

    // The first phrase is the motif. Later phrases either repeat it (possibly
    // mutated) or are generated fresh, so a four bar line can develop instead of
    // being four unrelated bars.
    const std::vector<Cell> motif = cells;
    for (int first = l.slots_per_phrase; first < l.slots; first += l.slots_per_phrase) {
        const int count = std::min(l.slots_per_phrase, l.slots - first);
        const bool repeat = settings.motif_repeat > 0.0 && rng.chance(settings.motif_repeat);
        if (!repeat) {
            fill_cells(cells, first, count, settings, key, progression, l, rng, density_per_bar, arp_index);
            continue;
        }
        for (int i = 0; i < count; ++i) {
            Cell cell = motif[static_cast<std::size_t>(i)];
            if (cell.on && settings.mutation > 0.0 && rng.chance(settings.mutation)) {
                static const int steps[] = {-5, -2, 2, 3, 5, 7, 12, -12};
                cell.interval += steps[rng.pick_index(8)];
                cell.snap = true;
            }
            cells[static_cast<std::size_t>(first + i)] = cell;
        }
    }

    const Tick swing_shift = settings.swing > 0.0
                                 ? static_cast<Tick>(std::llround(settings.swing * static_cast<double>(l.step_ticks) * 0.5))
                                 : 0;

    for (int i = 0; i < l.slots; ++i) {
        const Tick slot_tick = static_cast<Tick>(i) * l.step_ticks;

        // A locked slot keeps what the previous pattern had there.
        const bool locked = i < static_cast<int>(locked_steps.size()) && locked_steps[static_cast<std::size_t>(i)];
        if (locked) {
            for (const auto& kept : previous.notes) {
                if (kept.start >= slot_tick && kept.start < slot_tick + l.step_ticks) {
                    pattern::Note note = kept;
                    if (note.start + note.duration > l.length) {
                        note.duration = std::max<Tick>(1, l.length - note.start);
                    }
                    note.channel = settings.channel;
                    out.add(note);
                    break;
                }
            }
            continue;
        }

        const Cell& cell = cells[static_cast<std::size_t>(i)];
        if (!cell.on) {
            continue;
        }
        const harmony::ChordSpan* span = span_at(progression, slot_tick);
        const harmony::ChordSpan& chord_span = span != nullptr ? *span : progression.chords.front();
        const theory::Chord& chord = chord_span.chord;
        const int root = root_midi(chord, l);

        int pitch = std::clamp(root + cell.interval, l.base, l.ceiling);
        if (cell.snap) {
            pitch = key.snap(std::clamp(pitch, l.base, l.ceiling));
        }
        const Tick in_bar = l.bar_ticks > 0 ? slot_tick % l.bar_ticks : 0;
        const bool on_kick = in_bar == 0 || in_bar == 2 * l.beat_ticks;
        if (settings.kick_avoidance && on_kick && (pitch % 12) != (chord.root_pc % 12)) {
            pitch = root;
        }

        pattern::Note note;
        note.start = slot_tick + cell.shift + ((i % 2 == 1) ? swing_shift : 0);
        note.duration = std::max<Tick>(1, static_cast<Tick>(std::llround(static_cast<double>(l.step_ticks) * settings.gate)));
        if (note.start >= l.length) {
            continue;
        }
        if (note.start + note.duration > l.length) {
            note.duration = std::max<Tick>(1, l.length - note.start);
        }
        note.pitch = std::clamp(pitch, kMinMidiNote, kMaxMidiNote);
        note.velocity = std::clamp(cell.velocity, kMinVelocity, kMaxVelocity);
        note.channel = settings.channel;
        out.add(note);
    }

    out.sort_notes();
    return out;
}

}  // namespace genesis::bassline

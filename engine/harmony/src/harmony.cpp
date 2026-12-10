#include "genesis/harmony/harmony.hpp"

#include <algorithm>
#include <vector>

namespace genesis::harmony {
namespace {

// Functional movement inside a seven-note scale, indexed by degree. Kept small
// and readable on purpose: a producer can predict what it will do.
const std::vector<std::vector<int>>& transitions() {
    static const std::vector<std::vector<int>> table = {
        {3, 4, 5, 1},  // I  -> IV, V, vi, ii
        {4, 6, 3, 0},  // ii -> V, vii, IV, I
        {5, 3, 0},     // iii -> vi, IV, I
        {4, 0, 5, 1},  // IV -> V, I, vi, ii
        {0, 5, 2},     // V  -> I, vi, iii
        {3, 1, 4},     // vi -> IV, ii, V
        {0, 2},        // vii -> I, iii
    };
    return table;
}

int wrap_degree(int degree, int scale_size) {
    if (scale_size <= 0) {
        return 0;
    }
    const int wrapped = degree % scale_size;
    return wrapped < 0 ? wrapped + scale_size : wrapped;
}

}  // namespace

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) return fail("harmony ppq out of range");
    if (bars <= 0) return fail("harmony bars must be positive");
    if (beats_per_bar <= 0 || beat_unit <= 0) return fail("harmony meter must be positive");
    if (beats_per_chord <= 0) return fail("harmony beats_per_chord must be positive");
    if (voices < 3 || voices > 5) return fail("harmony voices must be 3, 4 or 5");
    if (low_pitch < kMinMidiNote || high_pitch > kMaxMidiNote || low_pitch >= high_pitch) {
        return fail("harmony register must satisfy 0 <= low < high <= 127");
    }
    if (seventh_probability < 0.0 || seventh_probability > 1.0) {
        return fail("harmony seventh_probability must be in [0,1]");
    }
    if (inversion_probability < 0.0 || inversion_probability > 1.0) {
        return fail("harmony inversion_probability must be in [0,1]");
    }
    if (channel < kMinMidiChannel || channel > kMaxMidiChannel) return fail("harmony channel out of range");
    return true;
}

Progression generate(const theory::Key& key, const Settings& settings, Rng& rng) {
    Progression result;
    pattern::Pattern& pattern = result.pattern;
    pattern.name = "Harmony";
    pattern.ppq = settings.ppq;
    pattern.bars = settings.bars;
    pattern.beats_per_bar = settings.beats_per_bar;
    pattern.beat_unit = settings.beat_unit;
    pattern.track = 1;

    const Tick beat = pattern.ticks_per_beat();
    const Tick chord_length = beat * static_cast<Tick>(settings.beats_per_chord);
    const Tick length = pattern.length_ticks();
    if (chord_length <= 0 || length <= 0) {
        return result;
    }
    const int chord_count = static_cast<int>((length + chord_length - 1) / chord_length);
    const int scale_size = key.scale.size();

    std::vector<int> degrees;
    degrees.reserve(static_cast<std::size_t>(chord_count));
    if (!settings.progression.empty()) {
        for (int i = 0; i < chord_count; ++i) {
            degrees.push_back(wrap_degree(settings.progression[static_cast<std::size_t>(i) % settings.progression.size()],
                                          scale_size));
        }
    } else {
        int current = 0;
        degrees.push_back(0);
        for (int i = 1; i < chord_count; ++i) {
            const auto& row = transitions()[static_cast<std::size_t>(current % 7)];
            int next = wrap_degree(row[rng.pick_index(row.size())], scale_size);
            if (i == chord_count - 1 && rng.chance(0.6)) {
                next = 0;  // land on the tonic when the progression allows it
            }
            degrees.push_back(next);
            current = next;
        }
    }

    std::vector<int> previous_voicing;
    for (int i = 0; i < chord_count; ++i) {
        ChordSpan span;
        span.degree = degrees[static_cast<std::size_t>(i)];
        span.start = static_cast<Tick>(i) * chord_length;
        span.duration = std::min(chord_length, length - span.start);
        if (span.duration <= 0) {
            break;
        }

        int voices = settings.voices;
        if (voices >= 4 && !rng.chance(settings.seventh_probability)) {
            voices = 3;
        }
        span.chord = key.diatonic_chord(span.degree, voices);

        if (settings.voice_leading) {
            const theory::VoicingChoice choice =
                theory::voice_lead(previous_voicing, span.chord, settings.low_pitch, settings.high_pitch);
            span.voicing = choice.notes;
        } else {
            const int inversion = rng.chance(settings.inversion_probability)
                                      ? rng.next_int(0, std::max(0, span.chord.size() - 1))
                                      : 0;
            span.voicing = theory::voicing_in_range(span.chord, settings.low_pitch, settings.high_pitch, inversion);
        }
        if (span.voicing.empty()) {
            // The register cannot hold the chord as asked; widen it by an
            // octave rather than dropping the chord silently.
            span.voicing = theory::voicing_in_range(span.chord, settings.low_pitch - 12,
                                                    settings.high_pitch + 12, 0);
        }
        previous_voicing = span.voicing;

        for (int pitch : span.voicing) {
            pattern::Note note;
            note.start = span.start;
            note.duration = span.duration;
            note.pitch = pitch;
            note.velocity = settings.velocity;
            note.channel = settings.channel;
            pattern.add(note);
        }
        result.chords.push_back(span);
    }

    pattern.sort_notes();
    return result;
}

}  // namespace genesis::harmony

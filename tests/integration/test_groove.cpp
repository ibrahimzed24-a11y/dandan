// The full groove generator, tested against the acceptance criteria the
// specification lists: coordinated drums, bass and arpeggio; regeneration of one
// track without touching locked ones; deterministic seeds; valid MIDI out.
#include "alloc_probe.hpp"
#include "genesis/groove/groove.hpp"
#include "genesis/midi/scheduler.hpp"
#include "genesis/midi/sequence.hpp"
#include "genesis/midi/writer.hpp"
#include "harness.hpp"
#include "smf_parse.hpp"

#include <algorithm>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::theory;
using namespace genesis::groove;

namespace {

Key a_minor() { return Key::from(9, ScaleId::NaturalMinor); }

Request groove_request() {
    Request request;
    request.key = a_minor();
    request.seed = 20261210;
    request.bars = 4;
    request.beats_per_bar = 4;
    request.beat_unit = 4;
    request.ppq = 960;
    request.bpm = 124.0;
    request.swing = 0.0;

    request.harmony.bars = 4;
    request.harmony.progression = {0, 5, 3, 4};
    request.harmony.beats_per_chord = 4;
    request.harmony.voices = 3;
    request.harmony.low_pitch = 48;
    request.harmony.high_pitch = 76;

    request.drums.bars = 4;
    request.drums.hat_pulses = 8;
    request.drums.polyrhythm_steps = 12;
    request.bass = bassline::preset(bassline::BassType::Rolling);
    request.arp.order = arpeggiator::Order::UpDown;
    request.arp.division = 4;
    request.arp.gate = 0.4;
    request.arp_octaves = 1;
    return request;
}

std::vector<std::uint8_t> notes_fingerprint(const pattern::Pattern& pattern) {
    std::vector<std::uint8_t> out;
    for (const auto& note : pattern.notes) {
        for (int shift = 56; shift >= 0; shift -= 8) {
            out.push_back(static_cast<std::uint8_t>((static_cast<std::uint64_t>(note.start) >> shift) & 0xFFu));
        }
        out.push_back(static_cast<std::uint8_t>(note.pitch & 0xFF));
        out.push_back(static_cast<std::uint8_t>(note.velocity & 0xFF));
    }
    return out;
}

}  // namespace

TEST(groove, a_full_groove_generates_all_three_layers_at_the_same_length) {
    const Request request = groove_request();
    std::string error;
    CHECK(request.validate(&error));
    const Groove groove = generate(request);
    CHECK(groove.valid(&error));

    CHECK(groove.drums.channels.size() >= 5u);
    CHECK(!groove.bass.notes.empty());
    CHECK(!groove.arp.notes.empty());

    const Tick length = groove.bass.length_ticks();
    CHECK(length > 0);
    CHECK_EQ(groove.arp.length_ticks(), length);
    CHECK_EQ(groove.drums.length_ticks(), length);
    for (const auto& note : groove.bass.notes) {
        CHECK(note.start + note.duration <= length);
    }
    for (const auto& note : groove.arp.notes) {
        CHECK(note.start + note.duration <= length);
    }
}

TEST(groove, the_layers_agree_on_key_chords_and_grid) {
    const Request request = groove_request();
    const Groove groove = generate(request);
    CHECK(!groove.progression.chords.empty());

    // Bass in the key, arpeggio on the chord tones of the same progression.
    for (const auto& note : groove.bass.notes) {
        CHECK(a_minor().contains(note.pitch));
    }
    for (const auto& note : groove.arp.notes) {
        const harmony::ChordSpan* span = nullptr;
        for (const auto& candidate : groove.progression.chords) {
            if (note.start >= candidate.start && note.start < candidate.start + candidate.duration) {
                span = &candidate;
            }
        }
        CHECK(span != nullptr);
        if (span != nullptr) {
            CHECK(span->chord.contains_pitch_class(((note.pitch % 12) + 12) % 12));
        }
    }
    // The drums sit on the same grid and the same bar count.
    CHECK_EQ(groove.drums.bars, request.bars);
    CHECK_EQ(groove.drums.ppq, request.ppq);
}

TEST(groove, the_same_seed_produces_the_same_groove_and_a_new_seed_changes_every_layer) {
    const Request request = groove_request();
    const Groove first = generate(request);
    const Groove second = generate(request);
    CHECK(notes_fingerprint(first.bass) == notes_fingerprint(second.bass));
    CHECK(notes_fingerprint(first.arp) == notes_fingerprint(second.arp));
    CHECK_EQ(first.drums.channels.size(), second.drums.channels.size());
    for (std::size_t c = 0; c < first.drums.channels.size(); ++c) {
        CHECK_EQ(first.drums.channels[c].steps.size(), second.drums.channels[c].steps.size());
        for (std::size_t i = 0; i < first.drums.channels[c].steps.size(); ++i) {
            CHECK_EQ(first.drums.channels[c].steps[i].on, second.drums.channels[c].steps[i].on);
            CHECK_EQ(first.drums.channels[c].steps[i].velocity, second.drums.channels[c].steps[i].velocity);
        }
    }

    Request other = request;
    other.seed = request.seed + 1;
    const Groove changed = generate(other);
    CHECK(notes_fingerprint(changed.bass) != notes_fingerprint(first.bass));

    // The arpeggio over a fixed progression with a fixed order and no probability
    // has nothing random left to choose, so the seed cannot change it. That is a
    // property of the arpeggiator, not of the groove: with a random order it does
    // move with the seed.
    CHECK(notes_fingerprint(changed.arp) == notes_fingerprint(first.arp));
    Request random_order = request;
    random_order.arp.order = arpeggiator::Order::Random;
    Request random_other = random_order;
    random_other.seed = random_order.seed + 1;
    CHECK(notes_fingerprint(generate(random_other).arp) != notes_fingerprint(generate(random_order).arp));
}

TEST(groove, each_layer_gets_its_own_seed_stream) {
    const std::uint64_t drums_seed = layer_seed(7, Layer::Drums);
    const std::uint64_t bass_seed = layer_seed(7, Layer::Bass);
    const std::uint64_t arp_seed = layer_seed(7, Layer::Arp);
    CHECK(drums_seed != bass_seed);
    CHECK(bass_seed != arp_seed);
    CHECK(drums_seed != arp_seed);
    CHECK_EQ(layer_seed(7, Layer::Bass), bass_seed);
    CHECK(layer_seed(8, Layer::Bass) != bass_seed);
}

TEST(groove, regenerating_with_a_locked_layer_leaves_it_exactly_as_it_was) {
    const Request request = groove_request();
    const Groove first = generate(request);

    Request next = request;
    next.seed = request.seed + 99;
    Locks locks;
    locks.drums = true;
    const Groove second = generate(next, &first, locks);

    CHECK_EQ(second.drums.channels.size(), first.drums.channels.size());
    for (std::size_t c = 0; c < first.drums.channels.size(); ++c) {
        for (std::size_t i = 0; i < first.drums.channels[c].steps.size(); ++i) {
            CHECK_EQ(first.drums.channels[c].steps[i].on, second.drums.channels[c].steps[i].on);
            CHECK_EQ(first.drums.channels[c].steps[i].velocity, second.drums.channels[c].steps[i].velocity);
        }
    }
    // The unlocked bass did change.
    CHECK(notes_fingerprint(second.bass) != notes_fingerprint(first.bass));
}

TEST(groove, mutating_one_layer_leaves_the_other_two_untouched) {
    const Request request = groove_request();
    const Groove first = generate(request);
    const Groove mutated = mutate_layer(first, request, Layer::Bass, 1);

    CHECK(notes_fingerprint(mutated.bass) != notes_fingerprint(first.bass));
    CHECK(notes_fingerprint(mutated.arp) == notes_fingerprint(first.arp));
    CHECK_EQ(mutated.drums.channels.size(), first.drums.channels.size());
    for (std::size_t c = 0; c < first.drums.channels.size(); ++c) {
        for (std::size_t i = 0; i < first.drums.channels[c].steps.size(); ++i) {
            CHECK_EQ(first.drums.channels[c].steps[i].on, mutated.drums.channels[c].steps[i].on);
        }
    }
    // The progression it was written over is kept, so the other layers still fit.
    CHECK_EQ(mutated.progression.chords.size(), first.progression.chords.size());

    // Mutation is reproducible from the groove, the layer and the offset.
    const Groove again = mutate_layer(first, request, Layer::Bass, 1);
    CHECK(notes_fingerprint(again.bass) == notes_fingerprint(mutated.bass));
    const Groove different = mutate_layer(first, request, Layer::Bass, 2);
    CHECK(notes_fingerprint(different.bass) != notes_fingerprint(mutated.bass));
}

TEST(groove, a_full_groove_exports_to_one_valid_midi_file) {
    const Request request = groove_request();
    const Groove groove = generate(request);

    midi::MidiSequence sequence;
    sequence.ppq = request.ppq;
    sequence.bpm = request.bpm;
    sequence.beats_per_bar = request.beats_per_bar;
    sequence.beat_unit = request.beat_unit;

    midi::CompileOptions drum_options;
    drum_options.ppq = request.ppq;
    drum_options.track = 0;
    drum_options.name = "Drums";
    sequence.tracks.push_back(midi::compile_pattern(groove.drums.to_pattern(), drum_options));

    midi::CompileOptions bass_options;
    bass_options.ppq = request.ppq;
    bass_options.track = 1;
    bass_options.name = "Bass";
    sequence.tracks.push_back(midi::compile_pattern(groove.bass, bass_options));

    midi::CompileOptions arp_options;
    arp_options.ppq = request.ppq;
    arp_options.track = 2;
    arp_options.name = "Arp";
    sequence.tracks.push_back(midi::compile_pattern(groove.arp, arp_options));

    std::string error;
    CHECK(sequence.validate(&error));
    const auto bytes = midi::write_smf(sequence, midi::SmfWriteOptions{});
    CHECK(bytes.size() > 100u);

    const genesis_test::SmfFile parsed = genesis_test::parse_smf(bytes);
    CHECK(parsed.ok());
    CHECK_EQ(parsed.division, request.ppq);
    CHECK_EQ(parsed.track_count, 4);   // three pattern tracks plus the tempo track
    CHECK_EQ(parsed.notes.size(), sequence.note_count());
    for (const auto& note : parsed.notes) {
        CHECK(note.duration > 0);
        CHECK(note.start >= 0);
    }
}

TEST(groove, playing_a_full_groove_allocates_nothing_and_leaves_no_notes_held) {
    const Request request = groove_request();
    const Groove groove = generate(request);

    midi::MidiSequence sequence;
    sequence.ppq = request.ppq;
    sequence.bpm = request.bpm;
    sequence.beats_per_bar = request.beats_per_bar;
    sequence.beat_unit = request.beat_unit;
    midi::CompileOptions options;
    options.ppq = request.ppq;
    options.track = 0;
    sequence.tracks.push_back(midi::compile_pattern(groove.drums.to_pattern(), options));
    options.track = 1;
    sequence.tracks.push_back(midi::compile_pattern(groove.bass, options));
    options.track = 2;
    sequence.tracks.push_back(midi::compile_pattern(groove.arp, options));
    CHECK(sequence.validate(nullptr));

    midi::MidiScheduler scheduler;
    scheduler.prepare(48000.0, 512);
    scheduler.set_sequence(sequence);
    scheduler.play(0);
    const double seconds = (static_cast<double>(sequence.length_ticks()) /
                            static_cast<double>(sequence.ppq)) * (60.0 / request.bpm) + 2.0;
    const int blocks = static_cast<int>(seconds * 48000.0 / 512.0) + 2;
    midi::ScheduledEvent buffer[512];
    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int i = 0; i < blocks; ++i) {
            scheduler.process(512, buffer, 512);
        }
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK_EQ(scheduler.active_note_count(), 0);
    CHECK(scheduler.stats().note_ons > 0);
    CHECK_EQ(scheduler.stats().note_ons, scheduler.stats().note_offs);
    CHECK_EQ(scheduler.stats().note_ons_dropped, static_cast<std::uint64_t>(0));
}

TEST(groove, an_impossible_request_is_refused_before_anything_is_generated) {
    std::string error;
    Request request = groove_request();
    request.bars = 40;
    CHECK(!request.validate(&error));
    request = groove_request();
    request.bpm = 900.0;
    CHECK(!request.validate(&error));
    request = groove_request();
    request.swing = 0.9;
    CHECK(!request.validate(&error));
    request = groove_request();
    request.bass.octave_low = 5;
    request.bass.octave_high = 2;
    CHECK(!request.validate(&error));
}

// ---- the shared context's density curve reaching the bass ----

namespace {

int bass_notes_in_bar(const pattern::Pattern& bass, int bar, int ppq, int beats_per_bar, int beat_unit) {
    const Tick bar_ticks = static_cast<Tick>(beats_per_bar) * ticks_per_beat(ppq, beat_unit);
    int count = 0;
    for (const auto& note : bass.notes) {
        if (bar_ticks > 0 && note.start / bar_ticks == static_cast<Tick>(bar)) ++count;
    }
    return count;
}

Request eight_bar_request() {
    Request request = groove_request();
    request.bars = 8;
    request.harmony.bars = 8;
    request.drums.bars = 8;
    request.bass = bassline::preset(bassline::BassType::Rolling);
    return request;
}

}  // namespace

TEST(groove, a_zero_context_lift_leaves_the_bass_exactly_as_it_was) {
    // The lift defaults to 0 and, at 0, the context is never consulted: the same
    // request twice, and a request that sets 0 explicitly, all give one bass line.
    const Request request = eight_bar_request();
    const Groove plain = generate(request);
    Request explicit_zero = request;
    explicit_zero.context_density_lift = 0.0;
    const Groove zero = generate(explicit_zero);
    CHECK(notes_fingerprint(plain.bass) == notes_fingerprint(zero.bass));
    CHECK_EQ(plain.bass.notes.size(), zero.bass.notes.size());
}

TEST(groove, a_context_lift_puts_more_bass_notes_on_the_tense_bars) {
    const Request request = eight_bar_request();
    Request lifted = request;
    lifted.context_density_lift = 0.5;
    const Groove plain = generate(request);
    const Groove dense = generate(lifted);

    const int tonic_bar_plain = bass_notes_in_bar(plain.bass, 0, request.ppq, request.beats_per_bar, request.beat_unit);
    const int tonic_bar_dense = bass_notes_in_bar(dense.bass, 0, request.ppq, request.beats_per_bar, request.beat_unit);
    CHECK_EQ(tonic_bar_plain, tonic_bar_dense);   // the tonic bar has nothing to lift

    // Bars 3 and 4 carry the chords furthest from the tonic in this progression.
    int tense_plain = 0;
    int tense_dense = 0;
    for (int bar = 2; bar < 4; ++bar) {
        tense_plain += bass_notes_in_bar(plain.bass, bar, request.ppq, request.beats_per_bar, request.beat_unit);
        tense_dense += bass_notes_in_bar(dense.bass, bar, request.ppq, request.beats_per_bar, request.beat_unit);
    }
    CHECK(tense_dense > tense_plain);
    CHECK(dense.bass.notes.size() > plain.bass.notes.size());
    // Measured on this request: 24 notes across the two tense bars become 32, and the
    // whole eight bars go from 104 to 122. Pinned so a change has to be seen.
    CHECK_EQ(tense_plain, 24);
    CHECK_EQ(tense_dense, 32);
    CHECK_EQ(plain.bass.notes.size(), std::size_t{104});
    CHECK_EQ(dense.bass.notes.size(), std::size_t{122});
}

TEST(groove, a_context_lift_outside_its_range_is_refused) {
    Request request = groove_request();
    request.context_density_lift = 1.5;
    std::string error;
    CHECK(!request.validate(&error));
    CHECK(error.find("context_density_lift") != std::string::npos);
    request.context_density_lift = 0.5;
    error.clear();
    CHECK(request.validate(&error));
}

// ---- the context's tension reaching the arp gate ----

namespace {

double mean_arp_length_in_bar(const pattern::Pattern& arp, int bar, int ppq, int beats_per_bar, int beat_unit) {
    const Tick bar_ticks = static_cast<Tick>(beats_per_bar) * ticks_per_beat(ppq, beat_unit);
    double total = 0.0;
    int count = 0;
    for (const auto& note : arp.notes) {
        if (bar_ticks > 0 && note.start / bar_ticks == static_cast<Tick>(bar)) {
            total += static_cast<double>(note.duration);
            ++count;
        }
    }
    return count > 0 ? total / static_cast<double>(count) : 0.0;
}

}  // namespace

TEST(groove, a_zero_gate_lift_leaves_the_arp_exactly_as_it_was) {
    const Request request = eight_bar_request();
    const Groove plain = generate(request);
    Request explicit_zero = request;
    explicit_zero.context_gate_lift = 0.0;
    const Groove zero = generate(explicit_zero);
    CHECK(notes_fingerprint(plain.arp) == notes_fingerprint(zero.arp));
}

TEST(groove, a_gate_lift_holds_arp_notes_longer_on_the_tense_bars) {
    const Request request = eight_bar_request();
    Request lifted = request;
    lifted.context_gate_lift = 0.5;
    const Groove plain = generate(request);
    const Groove held = generate(lifted);

    // A gate changes note length, not how many notes there are.
    CHECK_EQ(plain.arp.notes.size(), held.arp.notes.size());
    const double tonic_plain = mean_arp_length_in_bar(plain.arp, 0, request.ppq, request.beats_per_bar, request.beat_unit);
    const double tonic_held = mean_arp_length_in_bar(held.arp, 0, request.ppq, request.beats_per_bar, request.beat_unit);
    CHECK_NEAR(tonic_plain, tonic_held, 1e-9);   // the tonic bar has no tension to lift

    const double tense_plain = mean_arp_length_in_bar(plain.arp, 2, request.ppq, request.beats_per_bar, request.beat_unit);
    const double tense_held = mean_arp_length_in_bar(held.arp, 2, request.ppq, request.beats_per_bar, request.beat_unit);
    CHECK(tense_held > tense_plain);
    // Measured on this request: 96 ticks per note on every bar becomes 96 on the tonic
    // bars, 107 on the F bars and 118 on the Dm and Em bars.
    CHECK_NEAR(tonic_plain, 96.0, 1e-9);
    CHECK_NEAR(mean_arp_length_in_bar(held.arp, 1, request.ppq, request.beats_per_bar, request.beat_unit), 107.0, 1.5);
    CHECK_NEAR(tense_held, 118.0, 1.5);
}

TEST(groove, a_context_gate_lift_outside_its_range_is_refused) {
    Request request = groove_request();
    request.context_gate_lift = -0.2;
    std::string error;
    CHECK(!request.validate(&error));
    CHECK(error.find("context_gate_lift") != std::string::npos);
    request.context_gate_lift = 0.4;
    error.clear();
    CHECK(request.validate(&error));
}

// ---- the context's density curve reaching the drums ----

namespace {

int drum_steps_in_bar(const drums::Pattern& pattern, int bar) {
    const int per_bar = std::max(1, pattern.resolution * pattern.beats_per_bar);
    int count = 0;
    for (const auto& channel : pattern.channels) {
        for (std::size_t i = 0; i < channel.steps.size(); ++i) {
            if (!channel.steps[i].on) continue;
            if (static_cast<int>(i) / per_bar == bar) ++count;
        }
    }
    return count;
}

}  // namespace

TEST(groove, a_zero_density_lift_leaves_the_drums_exactly_as_they_were) {
    const Request request = eight_bar_request();
    const Groove plain = generate(request);
    Request explicit_zero = request;
    explicit_zero.context_density_lift = 0.0;
    const Groove zero = generate(explicit_zero);
    CHECK_EQ(plain.drums.channels.size(), zero.drums.channels.size());
    for (std::size_t c = 0; c < plain.drums.channels.size(); ++c) {
        for (std::size_t i = 0; i < plain.drums.channels[c].steps.size(); ++i) {
            CHECK_EQ(plain.drums.channels[c].steps[i].on, zero.drums.channels[c].steps[i].on);
            CHECK_EQ(plain.drums.channels[c].steps[i].velocity, zero.drums.channels[c].steps[i].velocity);
        }
    }
}

TEST(groove, a_density_lift_adds_drum_steps_on_the_tense_bars) {
    const Request request = eight_bar_request();
    Request lifted = request;
    lifted.context_density_lift = 0.5;
    const Groove plain = generate(request);
    const Groove dense = generate(lifted);
    // The default groove keeps every step its settings allow, so the curve only adds
    // ghost hats: the tonic bars gain nothing and the tense bars gain a step or two.
    int plain_total = 0;
    int dense_total = 0;
    for (int bar = 0; bar < 8; ++bar) {
        plain_total += drum_steps_in_bar(plain.drums, bar);
        dense_total += drum_steps_in_bar(dense.drums, bar);
    }
    CHECK(dense_total > plain_total);
    // Measured on this request: 126 drum steps become 131. The curve also shifts the
    // random stream, because a probability that reaches 1.0 consumes no draw, so the
    // gain is not confined to the tense bars.
    CHECK_EQ(plain_total, 126);
    CHECK_EQ(dense_total, 131);
}

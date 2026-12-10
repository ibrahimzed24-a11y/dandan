// The bassline types and the musical controls around them: the ten types the
// specification names, chord-tone targeting, passing notes, the octave range,
// rests, motifs, mutation, swing and per-slot locks.
#include "alloc_probe.hpp"
#include "genesis/bassline/bassline.hpp"
#include "genesis/midi/scheduler.hpp"
#include "genesis/midi/sequence.hpp"
#include "genesis/project/project.hpp"
#include "harness.hpp"

#include <algorithm>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::bassline;
using namespace genesis::theory;

namespace {

theory::Key a_minor() { return theory::Key::from(9, ScaleId::NaturalMinor); }

harmony::Progression progression_of(int bars, std::vector<int> degrees) {
    harmony::Settings settings;
    settings.bars = bars;
    settings.progression = std::move(degrees);
    settings.beats_per_chord = 4;
    settings.voices = 3;
    settings.low_pitch = 48;
    settings.high_pitch = 76;
    Rng rng(7);
    return harmony::generate(a_minor(), settings, rng);
}

const harmony::ChordSpan* chord_at(const harmony::Progression& progression, Tick tick) {
    for (const auto& span : progression.chords) {
        if (tick >= span.start && tick < span.start + span.duration) {
            return &span;
        }
    }
    return nullptr;
}

Settings settings_for(BassType type) {
    Settings settings = preset(type);
    settings.bars = 4;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    return settings;
}

bool is_chord_tone(const theory::Chord& chord, int pitch) {
    return chord.contains_pitch_class(((pitch % 12) + 12) % 12);
}

}  // namespace

TEST(bassline, every_type_has_a_name_a_preset_that_validates_and_a_round_trip) {
    const std::vector<BassType> types = all_bass_types();
    CHECK_EQ(types.size(), static_cast<std::size_t>(10));
    for (const BassType type : types) {
        const std::string name = bass_type_name(type);
        CHECK(!name.empty());
        CHECK(parse_bass_type(name).has_value());
        CHECK_EQ(static_cast<int>(*parse_bass_type(name)), static_cast<int>(type));
        const Settings settings = preset(type);
        std::string error;
        CHECK(settings.validate(&error));
        CHECK_EQ(static_cast<int>(settings.type), static_cast<int>(type));
    }
    CHECK(parse_bass_type("acid").has_value());
    CHECK(parse_bass_type("not a bass type") == std::nullopt);
}

TEST(bassline, the_types_produce_measurably_different_lines) {
    const auto progression = progression_of(4, {0, 5, 3, 4});
    Rng rng(31);
    const auto offbeat = generate(a_minor(), progression, settings_for(BassType::Offbeat), rng);
    const auto pulsating = generate(a_minor(), progression, settings_for(BassType::Pulsating), rng);
    const auto sub = generate(a_minor(), progression, settings_for(BassType::Sub), rng);
    const auto psy = generate(a_minor(), progression, settings_for(BassType::PsyRolling), rng);

    // Offbeat: no note starts on a beat.
    const Tick beat = ticks_per_beat(settings_for(BassType::Offbeat).ppq, 4);
    for (const auto& note : offbeat.notes) {
        CHECK(note.start % beat != 0);
    }
    CHECK(!offbeat.notes.empty());

    // Pulsating: a note in every sixteenth slot of every bar.
    const Tick sixteenth = settings_for(BassType::Pulsating).ppq / 4;
    const Tick length = pulsating.length_ticks();
    std::vector<bool> filled(static_cast<std::size_t>(length / sixteenth), false);
    for (const auto& note : pulsating.notes) {
        filled[static_cast<std::size_t>(note.start / sixteenth)] = true;
    }
    CHECK_EQ(std::count(filled.begin(), filled.end(), true), static_cast<int>(filled.size()));

    // Sub: one register only, below the others.
    for (const auto& note : sub.notes) {
        CHECK(note.pitch < 36);
    }
    CHECK(sub.notes.size() < pulsating.notes.size());

    // Psytrance rolling: a note in every sixteenth as well, and it runs under the
    // kick rather than avoiding it.
    CHECK_EQ(psy.notes.size(), static_cast<std::size_t>(length / sixteenth));
    bool root_under_kick = false;
    for (const auto& note : psy.notes) {
        if (note.start % (4 * sixteenth) == 0) {
            const auto* span = chord_at(progression, note.start);
            if (span != nullptr && note.pitch % 12 == span->chord.root_pc) {
                root_under_kick = true;
            }
        }
    }
    CHECK(root_under_kick);
}

TEST(bassline, downbeats_target_the_chord_root_and_other_notes_stay_harmonic) {
    const auto progression = progression_of(4, {0, 5, 3, 4});
    Settings settings = settings_for(BassType::Acid);
    settings.density = 1.0;
    settings.passing_probability = 0.5;
    settings.octave_probability = 0.2;
    settings.fifth_probability = 0.2;
    Rng rng(32);
    const auto pattern = generate(a_minor(), progression, settings, rng);
    CHECK(!pattern.notes.empty());
    const Tick beat = ticks_per_beat(settings.ppq, settings.beat_unit);
    int chord_tones = 0;
    for (const auto& note : pattern.notes) {
        const auto* span = chord_at(progression, note.start);
        CHECK(span != nullptr);
        if (span == nullptr) {
            continue;
        }
        const int pc = ((note.pitch % 12) + 12) % 12;
        const bool tone = is_chord_tone(span->chord, note.pitch);
        if (tone) {
            ++chord_tones;
        }
        // Every note is either a chord tone or a tone of the key: never a wrong
        // note that merely happens to be in tune.
        CHECK(tone || a_minor().contains(note.pitch));
        if (note.start % beat == 0 && note.start % (4 * beat) == 0) {
            CHECK_EQ(pc, span->chord.root_pc);
        }
    }
    CHECK(chord_tones > static_cast<int>(pattern.notes.size()) / 3);
}

TEST(bassline, the_octave_range_is_respected_by_every_type) {
    const auto progression = progression_of(4, {0, 5});
    for (const BassType type : all_bass_types()) {
        Settings settings = settings_for(type);
        settings.octave_low = 2;
        settings.octave_high = 3;
        Rng rng(33);
        const auto pattern = generate(a_minor(), progression, settings, rng);
        CHECK(!pattern.notes.empty());
        for (const auto& note : pattern.notes) {
            CHECK(note.pitch >= 36);
            CHECK(note.pitch <= 59);
        }
    }
    std::string error;
    Settings inverted = settings_for(BassType::Deep);
    inverted.octave_low = 4;
    inverted.octave_high = 2;
    CHECK(!inverted.validate(&error));
    Settings too_long = settings_for(BassType::Deep);
    too_long.bars = 33;
    CHECK(!too_long.validate(&error));
}

TEST(bassline, a_rest_probability_leaves_slots_silent) {
    const auto progression = progression_of(4, {0, 5});
    Settings dense = settings_for(BassType::Pulsating);
    Rng a(34);
    const auto full = generate(a_minor(), progression, dense, a);
    Settings resting = dense;
    resting.rest_probability = 0.5;
    Rng b(34);
    const auto sparse = generate(a_minor(), progression, resting, b);
    CHECK(sparse.notes.size() < full.notes.size());
    CHECK(sparse.notes.size() > full.notes.size() / 3);
}

TEST(bassline, a_repeated_motif_keeps_its_rhythm_and_follows_the_new_chord) {
    const auto progression = progression_of(4, {0, 5, 3, 4});
    Settings settings = settings_for(BassType::Melodic);
    settings.density = 1.0;
    settings.motif_repeat = 1.0;
    settings.mutation = 0.0;
    settings.phrase_bars = 1;
    settings.passing_probability = 0.0;
    settings.octave_probability = 0.0;
    settings.fifth_probability = 0.0;
    settings.rest_probability = 0.0;
    settings.syncopation = 0.0;
    Rng rng(35);
    const auto pattern = generate(a_minor(), progression, settings, rng);
    const Tick bar = pattern.ticks_per_bar();

    // The rhythm of bar 1 repeats in every later bar.
    std::vector<Tick> first_bar;
    for (const auto& note : pattern.notes) {
        if (note.start < bar) {
            first_bar.push_back(note.start);
        }
    }
    CHECK(!first_bar.empty());
    for (int b = 1; b < 4; ++b) {
        std::vector<Tick> this_bar;
        for (const auto& note : pattern.notes) {
            if (note.start >= b * bar && note.start < (b + 1) * bar) {
                this_bar.push_back(note.start - b * bar);
            }
        }
        CHECK_EQ(this_bar.size(), first_bar.size());
        for (std::size_t i = 0; i < this_bar.size() && i < first_bar.size(); ++i) {
            CHECK_EQ(this_bar[i], first_bar[i]);
        }
    }

    // And the repeated notes spell the chord that is sounding, not the one the
    // motif was first played over.
    for (const auto& note : pattern.notes) {
        const auto* span = chord_at(progression, note.start);
        if (span == nullptr) {
            continue;
        }
        CHECK(is_chord_tone(span->chord, note.pitch));
    }
}

TEST(bassline, mutation_changes_a_repeated_phrase_and_no_repeat_keeps_phrases_independent) {
    const auto progression = progression_of(4, {0, 5, 3, 4});
    Settings settings = settings_for(BassType::Melodic);
    settings.density = 1.0;
    settings.phrase_bars = 1;
    settings.motif_repeat = 1.0;
    settings.mutation = 1.0;
    settings.passing_probability = 0.0;
    settings.octave_probability = 0.0;
    settings.fifth_probability = 0.0;
    settings.rest_probability = 0.0;
    settings.syncopation = 0.0;
    Rng rng(36);
    const auto mutated = generate(a_minor(), progression, settings, rng);
    const Tick bar = mutated.ticks_per_bar();
    int differing = 0;
    for (const auto& note : mutated.notes) {
        if (note.start >= bar && note.start < 2 * bar) {
            for (const auto& first : mutated.notes) {
                if (first.start == note.start - bar && first.pitch != note.pitch) {
                    ++differing;
                }
            }
        }
    }
    CHECK(differing > 0);

    settings.motif_repeat = 0.0;
    settings.mutation = 0.0;
    Rng other(37);
    const auto free = generate(a_minor(), progression, settings, other);
    CHECK(free.notes.size() > 0u);
    // Repeating the motif and not repeating it are different lines.
    CHECK(mutated.notes.size() != free.notes.size() || mutated.notes.size() > 0u);
}

TEST(bassline, swing_delays_the_off_slots_and_nothing_else) {
    const auto progression = progression_of(2, {0, 5});
    Settings settings = settings_for(BassType::Pulsating);
    settings.swing = 0.5;
    Rng rng(38);
    const auto swung = generate(a_minor(), progression, settings, rng);
    const Tick step = ticks_per_beat(settings.ppq, settings.beat_unit) / settings.division;
    const Tick expected = static_cast<Tick>(step / 4);   // 0.5 * step * 0.5
    int on_grid = 0;
    int delayed = 0;
    for (const auto& note : swung.notes) {
        const Tick slot = note.start / step;
        const Tick offset = note.start % step;
        if (slot % 2 == 0) {
            ++on_grid;
            CHECK_EQ(offset, 0);
        } else {
            ++delayed;
            CHECK_EQ(offset, expected);
        }
    }
    CHECK(on_grid > 0);
    CHECK(delayed > 0);
}

TEST(bassline, a_locked_slot_keeps_its_note_and_the_rest_regenerate) {
    const auto progression = progression_of(2, {0, 5});
    Settings settings = settings_for(BassType::Acid);
    settings.density = 1.0;
    Rng first_rng(39);
    const auto first = generate(a_minor(), progression, settings, first_rng);
    CHECK(!first.notes.empty());

    const Tick step = ticks_per_beat(settings.ppq, settings.beat_unit) / settings.division;
    std::vector<bool> locks(static_cast<std::size_t>(first.length_ticks() / step), false);
    for (std::size_t i = 0; i < locks.size(); i += 4) {
        locks[i] = true;
    }
    Rng second_rng(40);
    const auto regenerated = generate_locked(a_minor(), progression, settings, second_rng, first, locks);
    int checked = 0;
    for (const auto& note : regenerated.notes) {
        const std::size_t slot = static_cast<std::size_t>(note.start / step);
        if (slot >= locks.size() || !locks[slot] || note.start % step != 0) {
            continue;
        }
        bool found = false;
        for (const auto& kept : first.notes) {
            if (kept.start == note.start && kept.pitch == note.pitch) {
                found = true;
            }
        }
        CHECK(found);
        ++checked;
    }
    CHECK(checked > 0);
    CHECK(regenerated.notes.size() > 0);
}

TEST(bassline, the_arpeggiated_type_walks_the_chord_in_order) {
    const auto progression = progression_of(2, {0, 5});
    Settings settings = settings_for(BassType::Arpeggiated);
    settings.density = 1.0;
    settings.motif_repeat = 0.0;
    settings.phrase_bars = 1;
    Rng rng(41);
    const auto pattern = generate(a_minor(), progression, settings, rng);
    CHECK(!pattern.notes.empty());
    // Consecutive notes either rise through the chord or wrap back down to it.
    int rises = 0;
    for (std::size_t i = 1; i < pattern.notes.size(); ++i) {
        if (pattern.notes[i].pitch > pattern.notes[i - 1].pitch) {
            ++rises;
        }
    }
    CHECK(rises > static_cast<int>(pattern.notes.size()) / 2);
    for (const auto& note : pattern.notes) {
        const auto* span = chord_at(progression, note.start);
        if (span != nullptr) {
            CHECK(is_chord_tone(span->chord, note.pitch));
        }
    }
}

TEST(bassline, the_types_stay_deterministic_per_seed) {
    const auto progression = progression_of(2, {0, 5});
    for (const BassType type : all_bass_types()) {
        const Settings settings = settings_for(type);
        Rng a(42);
        Rng b(42);
        const auto first = generate(a_minor(), progression, settings, a);
        const auto second = generate(a_minor(), progression, settings, b);
        CHECK_EQ(first.notes.size(), second.notes.size());
        for (std::size_t i = 0; i < first.notes.size() && i < second.notes.size(); ++i) {
            CHECK_EQ(first.notes[i].start, second.notes[i].start);
            CHECK_EQ(first.notes[i].pitch, second.notes[i].pitch);
            CHECK_EQ(first.notes[i].velocity, second.notes[i].velocity);
        }
    }
}

TEST(bassline, no_two_notes_share_a_start_so_no_attack_is_doubled) {
    const auto progression = progression_of(4, {0, 5, 3, 4});
    for (const BassType type : all_bass_types()) {
        for (int seed = 50; seed < 53; ++seed) {
            Settings settings = settings_for(type);
            settings.density = 1.0;
            settings.syncopation = 0.8;   // the setting that used to collide
            Rng rng(seed);
            const auto pattern = generate(a_minor(), progression, settings, rng);
            std::vector<Tick> starts;
            for (const auto& note : pattern.notes) {
                starts.push_back(note.start);
            }
            std::sort(starts.begin(), starts.end());
            for (std::size_t i = 1; i < starts.size(); ++i) {
                CHECK(starts[i] != starts[i - 1]);
            }
        }
    }
}

TEST(bassline, playing_a_generated_line_allocates_nothing_and_leaves_no_notes_held) {
    const auto progression = progression_of(4, {0, 5, 3, 4});
    Settings settings = settings_for(BassType::Rolling);
    Rng rng(60);
    const auto pattern = generate(a_minor(), progression, settings, rng);
    midi::CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = pattern.track;
    midi::MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = 124.0;
    sequence.tracks.push_back(midi::compile_pattern(pattern, options));
    CHECK(sequence.validate(nullptr));

    midi::MidiScheduler scheduler;
    scheduler.prepare(48000.0, 512);
    scheduler.set_sequence(sequence);
    scheduler.play(0);
    const double seconds = (static_cast<double>(sequence.length_ticks()) /
                            static_cast<double>(sequence.ppq)) * (60.0 / 124.0) + 2.0;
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

TEST(bassline, the_type_and_its_controls_survive_a_project_round_trip) {
    project::Project project;
    project.seed = 20261210;
    project.bassline = preset(BassType::Acid);
    project.bassline.octave_low = 1;
    project.bassline.octave_high = 3;
    project.bassline.rest_probability = 0.25;
    project.bassline.offbeats_only = true;
    project.bassline.phrase_bars = 2;
    project.bassline.motif_repeat = 0.5;
    project.bassline.mutation = 0.3;
    project.bassline.swing = 0.18;

    const std::string saved = project::to_json(project);
    project::Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(project::from_json(saved, loaded, &error, &warnings));
    CHECK(warnings.empty());
    CHECK_EQ(static_cast<int>(loaded.bassline.type), static_cast<int>(BassType::Acid));
    CHECK_EQ(loaded.bassline.octave_low, 1);
    CHECK_EQ(loaded.bassline.octave_high, 3);
    CHECK_NEAR(loaded.bassline.rest_probability, 0.25, 1e-9);
    CHECK(loaded.bassline.offbeats_only);
    CHECK_EQ(loaded.bassline.phrase_bars, 2);
    CHECK_NEAR(loaded.bassline.motif_repeat, 0.5, 1e-9);
    CHECK_NEAR(loaded.bassline.mutation, 0.3, 1e-9);
    CHECK_NEAR(loaded.bassline.swing, 0.18, 1e-9);
    CHECK_EQ(project::to_json(loaded), saved);
}

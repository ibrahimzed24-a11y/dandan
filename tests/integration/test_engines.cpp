// Rhythm, arpeggiator and bassline engines, plus the five-engine integration.
//
// The parent's standing requirement is that every test is real: these check
// properties that would break the music if they failed (Euclidean distributions,
// note counts, chord agreement, register and key containment, kick avoidance),
// not just that a function returned something.
#include "alloc_probe.hpp"
#include "genesis/arpeggiator/arpeggiator.hpp"
#include "genesis/bassline/bassline.hpp"
#include "genesis/midi/scheduler.hpp"
#include "genesis/midi/writer.hpp"
#include "genesis/project/project.hpp"
#include "genesis/rhythm/rhythm.hpp"
#include "harness.hpp"
#include "smf_parse.hpp"

#include <algorithm>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::theory;

namespace {

Key a_minor() { return Key::from(9, ScaleId::NaturalMinor); }

rhythm::Settings rhythm_settings() {
    rhythm::Settings settings;
    settings.bars = 2;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    rhythm::Lane kick;
    kick.name = "Kick";
    kick.mode = rhythm::LaneMode::Euclidean;
    kick.steps = 16;
    kick.pulses = 4;
    kick.pitch = 36;
    kick.velocity = 110;
    rhythm::Lane hat;
    hat.name = "Hat";
    hat.mode = rhythm::LaneMode::Grid;
    hat.steps = 16;
    hat.density = 0.5;
    hat.pitch = 42;
    hat.velocity = 70;
    settings.lanes = {kick, hat};
    return settings;
}

arpeggiator::Settings arp_settings() {
    arpeggiator::Settings settings;
    settings.bars = 2;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    settings.order = arpeggiator::Order::Up;
    settings.division = 4;
    settings.gate = 0.5;
    return settings;
}

bassline::Settings bass_settings() {
    bassline::Settings settings;
    settings.bars = 2;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    settings.division = 2;
    settings.density = 1.0;
    settings.syncopation = 0.0;
    settings.octave = 2;
    return settings;
}

harmony::Progression two_chord_progression() {
    harmony::Settings settings;
    settings.bars = 2;
    settings.progression = {0, 5};
    settings.beats_per_chord = 4;
    settings.voices = 3;
    settings.low_pitch = 48;
    settings.high_pitch = 76;
    Rng rng(7);
    return harmony::generate(a_minor(), settings, rng);
}

project::Project five_engine_project() {
    project::Project project;
    project.name = "engines";
    project.seed = 20261210;
    project.bpm = 124.0;
    project.key = a_minor();
    project.melody.bars = 4;
    project.melody.density = 0.55;
    project.harmony.bars = 4;
    project.rhythm = rhythm_settings();
    project.arpeggiator = arp_settings();
    project.bassline = bass_settings();
    project::regenerate(project);
    return project;
}

}  // namespace

// ---------------------------------------------------------------- rhythm ----

TEST(rhythm, euclidean_distributions_match_the_known_patterns) {
    CHECK(rhythm::euclidean_pattern(8, 3) == (std::vector<int>{1, 0, 0, 1, 0, 0, 1, 0}));
    CHECK(rhythm::euclidean_pattern(8, 5) == (std::vector<int>{1, 0, 1, 0, 1, 1, 0, 1}));
    CHECK(rhythm::euclidean_pattern(4, 4) == (std::vector<int>{1, 1, 1, 1}));
    CHECK(rhythm::euclidean_pattern(8, 0) == (std::vector<int>{0, 0, 0, 0, 0, 0, 0, 0}));
    const auto rotated = rhythm::euclidean_pattern(8, 3, 1);
    CHECK_EQ(rotated, (std::vector<int>{0, 0, 1, 0, 0, 1, 0, 1}));
    int total = 0;
    for (int step : rhythm::euclidean_pattern(16, 7)) {
        total += step;
    }
    CHECK_EQ(total, 7);
}

TEST(rhythm, a_full_grid_lane_fills_every_step_of_the_pattern) {
    rhythm::Settings settings = rhythm_settings();
    settings.lanes = {rhythm::Lane{}};
    settings.lanes[0].steps = 16;
    settings.lanes[0].density = 1.0;
    settings.lanes[0].ratchet_probability = 0.0;
    settings.lanes[0].ghost_probability = 0.0;
    settings.lanes[0].accent = 0.0;
    Rng rng(1);
    const auto result = rhythm::generate(settings, rng);
    CHECK_EQ(result.pattern.notes.size(), static_cast<std::size_t>(32));  // 16 steps per bar x 2 bars
    const Tick step = result.pattern.ticks_per_beat() / 4;  // a step is a sixteenth
    for (const auto& note : result.pattern.notes) {
        CHECK_EQ(note.start % step, static_cast<Tick>(0));
        CHECK(note.duration > 0);
        CHECK(note.start + note.duration <= result.pattern.length_ticks());
    }
    std::string error;
    CHECK(result.pattern.validate(&error));
}

TEST(rhythm, swing_delays_every_second_step_and_nothing_else) {
    rhythm::Settings settings = rhythm_settings();
    settings.swing = 0.5;
    settings.lanes = {rhythm::Lane{}};
    settings.lanes[0].density = 1.0;
    settings.lanes[0].accent = 0.0;
    Rng rng(3);
    const auto result = rhythm::generate(settings, rng);
    const Tick step = result.pattern.ticks_per_beat() / 4;
    for (std::size_t i = 0; i < result.pattern.notes.size(); ++i) {
        const auto& note = result.pattern.notes[i];
        const std::size_t index = static_cast<std::size_t>(note.start / step);
        if (index % 2 == 0) {
            CHECK_EQ(note.start % step, static_cast<Tick>(0));
        } else {
            CHECK(note.start % step > 0);
        }
    }
}

TEST(rhythm, accents_make_the_first_step_of_a_beat_louder) {
    rhythm::Settings settings = rhythm_settings();
    settings.lanes = {rhythm::Lane{}};
    settings.lanes[0].density = 1.0;
    settings.lanes[0].accent = 0.5;
    settings.lanes[0].velocity = 60;
    Rng rng(4);
    const auto result = rhythm::generate(settings, rng);
    const Tick step = result.pattern.ticks_per_beat() / 4;
    int accented = 0;
    int plain = 0;
    for (const auto& note : result.pattern.notes) {
        if (note.start == 0 || note.start == 4 * step) {
            accented = note.velocity;
        } else if (note.start == step) {
            plain = note.velocity;
        }
    }
    CHECK(accented > plain);
    CHECK(plain >= 60);
}

TEST(rhythm, ratchets_add_a_second_hit_inside_the_step) {
    rhythm::Settings settings = rhythm_settings();
    settings.lanes = {rhythm::Lane{}};
    settings.lanes[0].steps = 4;
    settings.lanes[0].density = 1.0;
    settings.lanes[0].ratchet_probability = 1.0;
    Rng rng(5);
    const auto result = rhythm::generate(settings, rng);
    // A 4-step lane loops every four sixteenths: 32 sixteenths in two bars, so
    // 32 steps and two hits each.
    CHECK_EQ(result.pattern.notes.size(), static_cast<std::size_t>(64));
    const Tick step = result.pattern.ticks_per_beat() / 4;
    for (std::size_t i = 0; i + 1 < result.pattern.notes.size(); i += 2) {
        // The ratchet hit sits inside the step, after its parent and before the
        // step ends.
        CHECK(result.pattern.notes[i + 1].start > result.pattern.notes[i].start);
        CHECK(result.pattern.notes[i + 1].start < result.pattern.notes[i].start + step);
        CHECK_EQ(result.pattern.notes[i + 1].pitch, result.pattern.notes[i].pitch);
    }
}

TEST(rhythm, a_polyrhythm_lane_loops_on_its_own_length_not_the_bar) {
    rhythm::Settings settings = rhythm_settings();
    settings.bars = 3;  // 48 sixteenths: four full 12-step loops against three 16-step loops
    rhythm::Lane straight;
    straight.steps = 16;
    straight.density = 1.0;
    straight.pitch = 36;
    rhythm::Lane triplet;
    triplet.mode = rhythm::LaneMode::Polyrhythm;
    triplet.steps = 12;
    triplet.pulses = 4;
    triplet.pitch = 38;
    settings.lanes = {straight, triplet};
    Rng rng(6);
    const auto result = rhythm::generate(settings, rng);
    CHECK_EQ(result.lane_steps.size(), static_cast<std::size_t>(2));
    CHECK_EQ(result.lane_steps[0].size(), static_cast<std::size_t>(16));
    CHECK_EQ(result.lane_steps[1].size(), static_cast<std::size_t>(12));
    int straight_notes = 0;
    int triplet_notes = 0;
    for (const auto& note : result.pattern.notes) {
        if (note.pitch == 38) {
            ++triplet_notes;
        } else if (note.pitch == 36) {
            ++straight_notes;
        }
    }
    CHECK_EQ(straight_notes, 48);  // three bars of sixteenths
    CHECK_EQ(triplet_notes, 16);   // four 12-step loops, four pulses each
}

TEST(rhythm, generation_is_deterministic_per_seed) {
    const auto run = [](std::uint64_t seed) {
        Rng rng(seed);
        return rhythm::generate(rhythm_settings(), rng).pattern.notes;
    };
    const auto first = run(20261210);
    const auto second = run(20261210);
    CHECK_EQ(first.size(), second.size());
    bool identical = first.size() == second.size();
    for (std::size_t i = 0; identical && i < first.size(); ++i) {
        identical = first[i].start == second[i].start && first[i].pitch == second[i].pitch &&
                    first[i].velocity == second[i].velocity;
    }
    CHECK(identical);
    const auto other = run(20261211);
    bool different = other.size() != first.size();
    for (std::size_t i = 0; !different && i < first.size(); ++i) {
        different = other[i].start != first[i].start || other[i].pitch != first[i].pitch;
    }
    CHECK(different);
}

TEST(rhythm, invalid_settings_are_rejected) {
    std::string error;
    rhythm::Settings settings = rhythm_settings();
    CHECK(settings.validate(&error));
    settings.swing = 0.9;
    CHECK(!settings.validate(&error));
    CHECK(!error.empty());
    rhythm::Settings zero = rhythm_settings();
    zero.lanes[0].steps = 0;
    CHECK(!zero.validate(&error));
}

// ----------------------------------------------------------- arpeggiator ----

TEST(arpeggiator, up_and_down_walk_the_voicing_in_order) {
    const std::vector<int> voicing{57, 60, 64};
    CHECK_EQ(arpeggiator::expand_order(voicing, arpeggiator::Order::Up, 1, {}),
             (std::vector<int>{57, 60, 64}));
    CHECK_EQ(arpeggiator::expand_order(voicing, arpeggiator::Order::Down, 1, {}),
             (std::vector<int>{64, 60, 57}));
    CHECK_EQ(arpeggiator::expand_order(voicing, arpeggiator::Order::UpDown, 1, {}),
             (std::vector<int>{57, 60, 64, 60}));
    CHECK_EQ(arpeggiator::expand_order(voicing, arpeggiator::Order::DownUp, 1, {}),
             (std::vector<int>{64, 60, 57, 60}));
    CHECK_EQ(arpeggiator::expand_order(voicing, arpeggiator::Order::Custom, 1, {1, 3, 2}),
             (std::vector<int>{57, 64, 60}));
}

TEST(arpeggiator, octave_expansion_repeats_the_voicing_an_octave_higher) {
    const std::vector<int> voicing{57, 60, 64};
    const auto two = arpeggiator::expand_order(voicing, arpeggiator::Order::Up, 2, {});
    CHECK_EQ(two.size(), static_cast<std::size_t>(6));
    CHECK_EQ(two[3], 69);
    CHECK_EQ(two[5], 76);
}

TEST(arpeggiator, notes_follow_the_requested_division_and_gate) {
    arpeggiator::Settings settings = arp_settings();
    settings.bars = 1;
    settings.division = 4;
    settings.gate = 0.5;
    settings.note_probability = 1.0;
    Rng rng(11);
    const auto pattern = arpeggiator::generate({57, 60, 64}, settings, rng);
    CHECK_EQ(pattern.notes.size(), static_cast<std::size_t>(16));
    const Tick step = pattern.ticks_per_beat() / 4;
    for (std::size_t i = 0; i < pattern.notes.size(); ++i) {
        CHECK_EQ(pattern.notes[i].start, static_cast<Tick>(i) * step);
        CHECK_EQ(pattern.notes[i].duration, step / 2);
        CHECK_EQ(pattern.notes[i].pitch, (std::vector<int>{57, 60, 64})[i % 3]);
    }
    std::string error;
    CHECK(pattern.validate(&error));
}

TEST(arpeggiator, probability_controls_how_many_notes_sound) {
    arpeggiator::Settings settings = arp_settings();
    settings.note_probability = 0.0;
    Rng rng(12);
    CHECK(arpeggiator::generate({57, 60, 64}, settings, rng).notes.empty());
    settings.note_probability = 1.0;
    Rng rng2(12);
    CHECK_EQ(arpeggiator::generate({57, 60, 64}, settings, rng2).notes.size(),
             static_cast<std::size_t>(32));
}

TEST(arpeggiator, a_progression_arpeggiates_each_chord_inside_its_own_span) {
    const auto progression = two_chord_progression();
    arpeggiator::Settings settings = arp_settings();
    Rng rng(13);
    const auto pattern = arpeggiator::generate_progression(progression, settings, rng);
    CHECK(!pattern.notes.empty());
    for (const auto& note : pattern.notes) {
        const harmony::ChordSpan* span = nullptr;
        for (const auto& candidate : progression.chords) {
            if (note.start >= candidate.start && note.start < candidate.start + candidate.duration) {
                span = &candidate;
                break;
            }
        }
        CHECK(span != nullptr);
        if (span != nullptr) {
            CHECK(span->chord.contains_pitch_class(note.pitch % 12));
        }
    }
}

TEST(arpeggiator, invalid_settings_are_rejected) {
    std::string error;
    arpeggiator::Settings settings = arp_settings();
    CHECK(settings.validate(&error));
    settings.gate = 0.0;
    CHECK(!settings.validate(&error));
    settings = arp_settings();
    settings.octaves = 9;
    CHECK(!settings.validate(&error));
}

// -------------------------------------------------------------- bassline ----

TEST(bassline, every_note_is_in_the_key_and_in_the_configured_register) {
    const auto progression = two_chord_progression();
    bassline::Settings settings = bass_settings();
    settings.density = 1.0;
    settings.octave_probability = 0.4;
    settings.fifth_probability = 0.3;
    settings.passing_probability = 0.3;
    Rng rng(21);
    const auto pattern = bassline::generate(a_minor(), progression, settings, rng);
    CHECK(!pattern.notes.empty());
    const int base = (settings.octave + 1) * 12;
    for (const auto& note : pattern.notes) {
        CHECK(a_minor().contains(note.pitch));
        CHECK(note.pitch >= base);
        CHECK(note.pitch <= base + 24);
        CHECK(note.duration > 0);
        CHECK(note.start + note.duration <= pattern.length_ticks());
    }
    std::string error;
    CHECK(pattern.validate(&error));
}

TEST(bassline, kick_avoidance_keeps_everything_but_the_root_off_the_kick) {
    const auto progression = two_chord_progression();
    bassline::Settings settings = bass_settings();
    settings.density = 1.0;
    settings.octave_probability = 0.5;
    settings.fifth_probability = 0.3;
    settings.passing_probability = 0.5;
    settings.kick_avoidance = true;
    Rng rng(22);
    const auto pattern = bassline::generate(a_minor(), progression, settings, rng);
    const Tick beat = pattern.ticks_per_beat();
    int checked = 0;
    for (const auto& note : pattern.notes) {
        const Tick in_bar = note.start % pattern.ticks_per_bar();
        if (in_bar != 0 && in_bar != 2 * beat) {
            continue;
        }
        ++checked;
        const harmony::ChordSpan* span = nullptr;
        for (const auto& candidate : progression.chords) {
            if (note.start >= candidate.start && note.start < candidate.start + candidate.duration) {
                span = &candidate;
            }
        }
        CHECK(span != nullptr);
        if (span != nullptr) {
            CHECK_EQ(note.pitch % 12, span->chord.root_pc % 12);
        }
    }
    CHECK(checked > 0);
}

TEST(bassline, density_controls_how_much_of_the_grid_is_played) {
    const auto progression = two_chord_progression();
    bassline::Settings sparse = bass_settings();
    sparse.density = 0.0;
    Rng rng(23);
    CHECK(bassline::generate(a_minor(), progression, sparse, rng).notes.empty());
    bassline::Settings full = bass_settings();
    full.density = 1.0;
    Rng rng2(23);
    const auto pattern = bassline::generate(a_minor(), progression, full, rng2);
    CHECK_EQ(pattern.notes.size(), static_cast<std::size_t>(16));  // 8 slots per bar x 2 bars
}

TEST(bassline, generation_is_deterministic_per_seed) {
    const auto progression = two_chord_progression();
    const auto run = [&progression](std::uint64_t seed) {
        Rng rng(seed);
        return bassline::generate(a_minor(), progression, bass_settings(), rng).notes;
    };
    const auto a = run(99);
    const auto b = run(99);
    CHECK_EQ(a.size(), b.size());
    bool identical = !a.empty() && a.size() == b.size();
    for (std::size_t i = 0; identical && i < a.size(); ++i) {
        identical = a[i].start == b[i].start && a[i].pitch == b[i].pitch;
    }
    CHECK(identical);
}

TEST(bassline, invalid_settings_are_rejected) {
    std::string error;
    bassline::Settings settings = bass_settings();
    CHECK(settings.validate(&error));
    settings.division = 0;
    CHECK(!settings.validate(&error));
    settings = bass_settings();
    settings.gate = 1.5;
    CHECK(!settings.validate(&error));
}

// ------------------------------------------------- five engines together ----

TEST(engines, a_project_generates_five_valid_patterns) {
    const auto project = five_engine_project();
    CHECK_EQ(project.patterns.size(), static_cast<std::size_t>(6));
    for (const auto& pattern : project.patterns) {
        std::string error;
        CHECK(pattern.validate(&error));
        CHECK(!pattern.notes.empty());
        CHECK(pattern.length_ticks() > 0);
        for (const auto& note : pattern.notes) {
            CHECK(note.start >= 0);
            CHECK(note.duration > 0);
            CHECK(note.start + note.duration <= pattern.length_ticks());
        }
    }
    CHECK_EQ(project.patterns[0].track, static_cast<TrackId>(0));
    CHECK_EQ(project.patterns[4].track, static_cast<TrackId>(4));
}

TEST(engines, the_sequence_pairs_every_note_on_and_off_across_all_six_tracks) {
    const auto project = five_engine_project();
    const auto sequence = project::build_sequence(project);
    std::string error;
    CHECK(sequence.validate(&error));
    CHECK_EQ(sequence.tracks.size(), static_cast<std::size_t>(6));
    std::size_t notes = 0;
    for (const auto& pattern : project.patterns) {
        notes += pattern.notes.size();
    }
    CHECK_EQ(sequence.note_count(), notes);
}

TEST(engines, the_six_engine_sequence_exports_a_real_midi_file_that_reloads) {
    const auto project = five_engine_project();
    const auto sequence = project::build_sequence(project);
    const auto bytes = midi::write_smf(sequence, midi::SmfWriteOptions{});
    CHECK(bytes.size() > 200);
    const auto parsed = genesis_test::parse_smf(bytes);
    CHECK(parsed.ok());
    // Format 1: a conductor track carrying tempo and meter, then one track per
    // pattern.
    CHECK_EQ(parsed.track_count, 7);   // conductor track plus six pattern tracks
    CHECK_EQ(parsed.notes.size(), sequence.note_count());
    CHECK_EQ(parsed.division, project.ppq);
    std::vector<int> tracks_with_notes;
    for (const auto& note : parsed.notes) {
        CHECK(note.duration > 0);
        if (std::find(tracks_with_notes.begin(), tracks_with_notes.end(), note.track) == tracks_with_notes.end()) {
            tracks_with_notes.push_back(note.track);
        }
    }
    CHECK_EQ(tracks_with_notes.size(), static_cast<std::size_t>(6));
}

TEST(engines, the_same_seed_produces_identical_bytes_for_every_engine) {
    const auto first = project::build_sequence(five_engine_project());
    const auto second = project::build_sequence(five_engine_project());
    CHECK_EQ(midi::write_smf(first, midi::SmfWriteOptions{}), midi::write_smf(second, midi::SmfWriteOptions{}));
}

TEST(engines, scheduling_the_full_sequence_allocates_nothing_and_leaves_no_notes_held) {
    const auto project = five_engine_project();
    const auto sequence = project::build_sequence(project);
    midi::MidiScheduler scheduler;
    scheduler.prepare(48000.0, 512);
    scheduler.set_sequence(sequence);
    scheduler.play(0);
    const Tick length = sequence.length_ticks();
    const double bpm = project.bpm;
    const int ppq = project.ppq;
    const double seconds = (static_cast<double>(length) / static_cast<double>(ppq)) * (60.0 / bpm) + 2.0;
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
    CHECK_EQ(scheduler.stats().note_offs_skipped, static_cast<std::uint64_t>(0));
}

TEST(engines, a_saved_five_engine_project_reloads_to_the_same_notes) {
    const auto project = five_engine_project();
    const std::string text = project::to_json(project);
    project::Project reloaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(project::from_json(text, reloaded, &error, &warnings));
    CHECK_EQ(reloaded.patterns.size(), project.patterns.size());
    CHECK_EQ(reloaded.rhythm.lanes.size(), project.rhythm.lanes.size());
    CHECK_EQ(reloaded.arpeggiator.order, project.arpeggiator.order);
    CHECK_EQ(reloaded.bassline.octave, project.bassline.octave);
    project::regenerate(reloaded);
    CHECK_EQ(reloaded.patterns.size(), static_cast<std::size_t>(6));
    for (std::size_t p = 0; p < project.patterns.size() && p < reloaded.patterns.size(); ++p) {
        CHECK_EQ(reloaded.patterns[p].notes.size(), project.patterns[p].notes.size());
        for (std::size_t n = 0; n < project.patterns[p].notes.size() && n < reloaded.patterns[p].notes.size(); ++n) {
            CHECK_EQ(reloaded.patterns[p].notes[n].pitch, project.patterns[p].notes[n].pitch);
            CHECK_EQ(reloaded.patterns[p].notes[n].start, project.patterns[p].notes[n].start);
        }
    }
}

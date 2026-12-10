// The arpeggiator's step machinery: as-played order, triplet and dotted
// divisions, rests, ties, velocity lanes and ratchets. Each is measured on the
// notes that come out, not on the settings that went in.
#include "alloc_probe.hpp"
#include "genesis/arpeggiator/arpeggiator.hpp"
#include "genesis/midi/scheduler.hpp"
#include "genesis/midi/sequence.hpp"
#include "genesis/project/project.hpp"
#include "genesis/theory/scale.hpp"
#include "harness.hpp"

#include <vector>

using namespace genesis;
using namespace genesis::arpeggiator;

namespace {

Settings base_settings() {
    Settings settings;
    settings.ppq = 480;
    settings.bars = 1;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    settings.division = 4;      // sixteenths
    settings.gate = 0.5;
    settings.octaves = 1;
    settings.accent = 0.0;
    settings.velocity = 90;
    settings.note_probability = 1.0;
    return settings;
}

}  // namespace

TEST(arpeggiator_steps, as_played_keeps_the_order_the_notes_were_given) {
    const std::vector<int> voicing{67, 60, 64};   // G, C, E as a player might hold them
    Rng rng(1);
    Settings up = base_settings();
    up.order = Order::Up;
    up.division = 1;   // one step per beat, four steps in the bar
    const auto ascending = generate(voicing, up, rng);
    CHECK_EQ(ascending.note_count(), 4u);
    CHECK_EQ(ascending.notes[0].pitch, 60);
    CHECK_EQ(ascending.notes[1].pitch, 64);

    Rng played_rng(1);
    Settings as_played = up;
    as_played.order = Order::AsPlayed;
    const auto played = generate(voicing, as_played, played_rng);
    CHECK_EQ(played.note_count(), 4u);
    CHECK_EQ(played.notes[0].pitch, 67);
    CHECK_EQ(played.notes[1].pitch, 60);
    CHECK_EQ(played.notes[2].pitch, 64);
    CHECK_EQ(played.notes[3].pitch, 67);   // the cycle wraps
    CHECK_EQ(order_name(Order::AsPlayed), std::string("as_played"));
    CHECK(parse_order("as_played").has_value());
}

TEST(arpeggiator_steps, triplet_and_dotted_divisions_place_steps_by_the_right_amount) {
    const std::vector<int> voicing{60, 64, 67};
    Settings straight = base_settings();
    straight.division = 4;
    Rng a(7);
    const auto plain = generate(voicing, straight, a);
    // Sixteenths: 16 steps of 120 ticks in a 4/4 bar.
    CHECK_EQ(plain.note_count(), 16u);
    CHECK_EQ(plain.notes[1].start, 120);

    Settings triplet = straight;
    triplet.division_kind = DivisionKind::Triplet;
    Rng b(7);
    const auto swung = generate(voicing, triplet, b);
    CHECK_EQ(swung.note_count(), 24u);          // 24 triplet sixteenths in the bar
    CHECK_EQ(swung.notes[1].start, 80);
    CHECK_EQ(swung.notes[3].start, 240);

    Settings dotted = straight;
    dotted.division_kind = DivisionKind::Dotted;
    Rng c(7);
    const auto dotted_pattern = generate(voicing, dotted, c);
    CHECK_EQ(dotted_pattern.notes[1].start, 180);
    CHECK_EQ(dotted_pattern.notes[2].start, 360);
    CHECK_EQ(division_name(DivisionKind::Triplet), std::string("triplet"));
    CHECK(parse_division("dotted").has_value());
}

TEST(arpeggiator_steps, a_rest_step_is_silent_and_a_tie_extends_the_note_before_it) {
    const std::vector<int> voicing{60, 64, 67};
    Settings settings = base_settings();
    settings.division = 1;   // four steps in the bar
    settings.steps = {StepKind::Note, StepKind::Rest, StepKind::Tie, StepKind::Note};
    Rng rng(3);
    const auto pattern = generate(voicing, settings, rng);
    CHECK_EQ(pattern.note_count(), 2u);
    CHECK_EQ(pattern.notes[0].start, 0);
    CHECK_EQ(pattern.notes[0].duration, 720);   // half of its own step, plus the tied step
    CHECK_EQ(pattern.notes[1].start, 1440);
}

TEST(arpeggiator_steps, a_velocity_lane_replaces_the_accent_rule) {
    const std::vector<int> voicing{60, 64, 67};
    Settings settings = base_settings();
    settings.division = 1;
    settings.accent = 0.5;
    settings.velocity_steps = {100, 40, 80, 120};
    Rng rng(5);
    const auto pattern = generate(voicing, settings, rng);
    CHECK_EQ(pattern.note_count(), 4u);
    CHECK_EQ(pattern.notes[0].velocity, 100);
    CHECK_EQ(pattern.notes[1].velocity, 40);
    CHECK_EQ(pattern.notes[2].velocity, 80);
    CHECK_EQ(pattern.notes[3].velocity, 120);
}

TEST(arpeggiator_steps, a_ratchet_splits_a_step_into_repeats_within_the_step) {
    const std::vector<int> voicing{60, 64, 67};
    Settings settings = base_settings();
    settings.division = 1;
    settings.gate = 0.5;
    settings.ratchet = 3;
    Rng rng(9);
    const auto pattern = generate(voicing, settings, rng);
    CHECK_EQ(pattern.note_count(), 12u);   // four steps of three repeats
    CHECK_EQ(pattern.notes[0].start, 0);
    CHECK_EQ(pattern.notes[1].start, 160);
    CHECK_EQ(pattern.notes[2].start, 320);
    CHECK_EQ(pattern.notes[3].start, 480);
    CHECK_EQ(pattern.notes[0].duration, 80);   // half of one ratchet slice
    // Every repeat inside a step shares the pitch.
    CHECK_EQ(pattern.notes[0].pitch, pattern.notes[1].pitch);
}

TEST(arpeggiator_steps, step_patterns_longer_than_the_bar_are_refused) {
    Settings settings = base_settings();
    settings.steps.assign(65, StepKind::Note);
    std::string error;
    CHECK(!settings.validate(&error));
    settings.steps.assign(64, StepKind::Note);
    CHECK(settings.validate(&error));
    settings.steps[0] = StepKind::Tie;
    CHECK(!settings.validate(&error));
    settings.steps.clear();
    settings.ratchet = 0;
    CHECK(!settings.validate(&error));
    settings.ratchet = 5;
    CHECK(!settings.validate(&error));
    settings.ratchet = 2;
    settings.velocity_steps = {1, 200};
    CHECK(!settings.validate(&error));
    settings.velocity_steps = {1, 127};   // velocity 0 would be a note-off, so 1 is the floor
    // A tie at step 0 is still refused even with everything else valid.
    settings.steps.assign(2, StepKind::Note);
    settings.steps[0] = StepKind::Tie;
    CHECK(!settings.validate(&error));
    settings.steps.assign(2, StepKind::Note);
    CHECK(settings.validate(&error));
}

TEST(arpeggiator_steps, the_step_machinery_is_still_deterministic_per_seed) {
    const std::vector<int> voicing{60, 63, 67, 70};
    Settings settings = base_settings();
    settings.order = Order::Random;
    settings.division_kind = DivisionKind::Triplet;
    settings.steps = {StepKind::Note, StepKind::Note, StepKind::Rest, StepKind::Tie};
    settings.ratchet = 2;
    Rng a(20261210);
    Rng b(20261210);
    const auto first = generate(voicing, settings, a);
    const auto second = generate(voicing, settings, b);
    CHECK_EQ(first.note_count(), second.note_count());
    for (std::size_t i = 0; i < first.notes.size(); ++i) {
        CHECK_EQ(first.notes[i].pitch, second.notes[i].pitch);
        CHECK_EQ(first.notes[i].start, second.notes[i].start);
        CHECK_EQ(first.notes[i].velocity, second.notes[i].velocity);
    }
    CHECK(first.note_count() > 0u);
}

TEST(arpeggiator_steps, the_step_settings_survive_a_project_round_trip) {
    project::Project project;
    project.seed = 20261210;
    project.arpeggiator.bars = 2;
    project.arpeggiator.order = Order::AsPlayed;
    project.arpeggiator.division_kind = DivisionKind::Triplet;
    project.arpeggiator.steps = {StepKind::Note, StepKind::Rest, StepKind::Note, StepKind::Tie};
    project.arpeggiator.velocity_steps = {120, 90, 60, 100};
    project.arpeggiator.ratchet = 2;
    const std::string saved = project::to_json(project);
    project::Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(project::from_json(saved, loaded, &error, &warnings));
    CHECK(warnings.empty());
    CHECK(loaded.arpeggiator.order == Order::AsPlayed);
    CHECK(loaded.arpeggiator.division_kind == DivisionKind::Triplet);
    CHECK_EQ(loaded.arpeggiator.steps.size(), 4u);
    CHECK(loaded.arpeggiator.steps[1] == StepKind::Rest);
    CHECK(loaded.arpeggiator.steps[3] == StepKind::Tie);
    CHECK_EQ(loaded.arpeggiator.velocity_steps.size(), 4u);
    CHECK_EQ(loaded.arpeggiator.velocity_steps[2], 60);
    CHECK_EQ(loaded.arpeggiator.ratchet, 2);
    CHECK_EQ(project::to_json(loaded), saved);
}

TEST(arpeggiator_steps, the_chromatic_scale_is_available_and_snaps_every_pitch) {
    const theory::Scale* scale = theory::find_scale("chromatic");
    CHECK(scale != nullptr);
    CHECK_EQ(scale->degrees.size(), 12u);
    // With a chromatic scale every note is already in key, so snapping moves
    // nothing: the mapping is the identity over two octaves from C.
    for (int note = 60; note < 84; ++note) {
        CHECK_EQ(theory::snap_to_scale(*scale, 0, note), note);
    }
    // The scale is in the catalogue with the rest, and reachable by name.
    const auto scales = theory::all_scales();
    CHECK_EQ(scales.size(), static_cast<std::size_t>(18));
}

TEST(arpeggiator_steps, playing_a_generated_arpeggio_allocates_nothing_and_leaves_no_notes_held) {
    Settings settings;
    settings.order = Order::UpDown;
    settings.octaves = 2;
    settings.steps = {StepKind::Note, StepKind::Tie, StepKind::Rest, StepKind::Note};
    settings.ratchet = 2;
    Rng rng(5);
    const auto exported = generate({60, 64, 67, 71}, settings, rng);
    midi::CompileOptions options;
    options.ppq = exported.ppq;
    options.track = exported.track;
    midi::MidiSequence sequence;
    sequence.ppq = exported.ppq;
    sequence.bpm = 120.0;
    sequence.tracks.push_back(midi::compile_pattern(exported, options));
    CHECK(sequence.validate(nullptr));

    midi::MidiScheduler scheduler;
    scheduler.prepare(48000.0, 512);
    scheduler.set_sequence(sequence);
    scheduler.play(0);
    const double seconds = (static_cast<double>(sequence.length_ticks()) /
                            static_cast<double>(sequence.ppq)) * 0.5 + 2.0;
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

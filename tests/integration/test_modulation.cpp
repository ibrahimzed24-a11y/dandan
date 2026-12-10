// Modulation: LFO shapes, synced rates, step and random sources, macros,
// routing to CC, and the automation track that comes out of it.
#include "genesis/modulation/modulation.hpp"
#include "genesis/project/project.hpp"
#include "harness.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::modulation;

namespace {

Settings base_settings() {
    Settings settings;
    settings.ppq = 960;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    settings.bpm = 120.0;  // 1920 ticks per second
    return settings;
}

Lfo sine_lfo() {
    Lfo lfo;
    lfo.name = "sweep";
    lfo.wave = Wave::Sine;
    lfo.rate = Rate{1.0, RateUnit::Hertz};  // 1920 ticks per cycle
    lfo.depth = 1.0;
    return lfo;
}

}  // namespace

TEST(modulation, a_sine_lfo_has_the_shape_it_should) {
    Settings settings = base_settings();
    settings.lfos.push_back(sine_lfo());
    Engine engine;
    engine.configure(settings, 1);
    CHECK_NEAR(engine.source_value("sweep", 0), 0.5, 1e-9);
    CHECK_NEAR(engine.source_value("sweep", 480), 1.0, 1e-6);    // quarter cycle
    CHECK_NEAR(engine.source_value("sweep", 960), 0.5, 1e-6);    // half cycle
    CHECK_NEAR(engine.source_value("sweep", 1440), 0.0, 1e-6);   // three quarters
    CHECK_NEAR(engine.source_value("sweep", 1920), 0.5, 1e-6);   // back to the start
}

TEST(modulation, a_synced_rate_repeats_on_the_bar) {
    Settings settings = base_settings();
    Lfo lfo = sine_lfo();
    lfo.rate = Rate{1.0, RateUnit::Bars};
    settings.lfos.push_back(lfo);
    Engine engine;
    engine.configure(settings, 1);
    const Tick bar = genesis::ticks_per_bar(960, 4, 4);
    CHECK_NEAR(engine.source_value("sweep", 0), engine.source_value("sweep", bar), 1e-9);
    CHECK_NEAR(engine.source_value("sweep", bar / 4), 1.0, 1e-6);
    CHECK_NEAR(engine.source_value("sweep", 3 * bar / 4), 0.0, 1e-6);
}

TEST(modulation, square_has_two_levels_and_saw_is_monotonic_within_a_cycle) {
    Settings settings = base_settings();
    Lfo square = sine_lfo();
    square.name = "square";
    square.wave = Wave::Square;
    Lfo saw = sine_lfo();
    saw.name = "saw";
    saw.wave = Wave::Saw;
    settings.lfos = {square, saw};
    Engine engine;
    engine.configure(settings, 1);
    for (Tick tick = 0; tick < 1920; tick += 37) {
        const double value = engine.source_value("square", tick);
        CHECK(value == 0.0 || value == 1.0);
    }
    CHECK_NEAR(engine.source_value("square", 0), 1.0, 1e-9);
    CHECK_NEAR(engine.source_value("square", 960), 0.0, 1e-9);
    double previous = -1.0;
    for (Tick tick = 0; tick < 1920; tick += 60) {
        const double value = engine.source_value("saw", tick);
        CHECK(value >= previous);
        previous = value;
    }
}

TEST(modulation, sample_and_hold_is_deterministic_per_seed_and_holds_within_a_cycle) {
    Settings settings = base_settings();
    Lfo hold = sine_lfo();
    hold.name = "random";
    hold.wave = Wave::SampleHold;
    settings.lfos = {hold};
    Engine a;
    a.configure(settings, 20261210);
    Engine b;
    b.configure(settings, 20261210);
    Engine c;
    c.configure(settings, 20261211);
    // Constant across one cycle, different in the next.
    CHECK_NEAR(a.source_value("random", 0), a.source_value("random", 900), 1e-12);
    CHECK(std::fabs(a.source_value("random", 0) - a.source_value("random", 1920)) > 1e-9);
    // Same seed, same values, even asked out of order (no hidden stream state).
    CHECK_NEAR(a.source_value("random", 5000), b.source_value("random", 5000), 1e-12);
    CHECK_NEAR(a.source_value("random", 137), a.source_value("random", 137), 1e-12);
    bool differs = false;
    for (Tick tick = 0; tick < 1920 * 8 && !differs; tick += 1920) {
        differs = std::fabs(a.source_value("random", tick) - c.source_value("random", tick)) > 1e-9;
    }
    CHECK(differs);
}

TEST(modulation, a_step_sequence_holds_each_step_and_can_smooth) {
    Settings settings = base_settings();
    StepSequence sequence;
    sequence.name = "steps";
    sequence.steps = {0.0, 0.5, 1.0, 0.25};
    sequence.rate = Rate{1.0, RateUnit::Beats};  // one step per beat
    settings.steps.push_back(sequence);
    Engine engine;
    engine.configure(settings, 1);
    CHECK_NEAR(engine.source_value("steps", 0), 0.0, 1e-12);
    CHECK_NEAR(engine.source_value("steps", 500), 0.0, 1e-12);
    CHECK_NEAR(engine.source_value("steps", 960), 0.5, 1e-12);
    CHECK_NEAR(engine.source_value("steps", 1920), 1.0, 1e-12);
    CHECK_NEAR(engine.source_value("steps", 2880), 0.25, 1e-12);
    CHECK_NEAR(engine.source_value("steps", 3840), 0.0, 1e-12);  // wraps

    sequence.smooth = true;
    settings.steps[0] = sequence;
    Engine smooth;
    smooth.configure(settings, 1);
    CHECK_NEAR(smooth.source_value("steps", 480), 0.25, 1e-9);
}

TEST(modulation, a_macro_is_a_static_control_and_routes_map_its_range) {
    Settings settings = base_settings();
    Macro macro;
    macro.name = "energy";
    macro.value = 0.8;
    settings.macros.push_back(macro);
    Route route;
    route.source = "energy";
    route.destination = Destination::Cc;
    route.cc = 74;
    route.depth = 1.0;
    route.minimum = 0.2;
    route.maximum = 0.6;
    settings.routes.push_back(route);
    Engine engine;
    engine.configure(settings, 1);
    CHECK_NEAR(engine.source_value("energy", 0), 0.8, 1e-12);
    CHECK_NEAR(engine.route_value(route, 0), 0.2 + 0.4 * 0.8, 1e-9);
    CHECK_EQ(engine.cc_value(route, 0), static_cast<int>(std::llround((0.2 + 0.4 * 0.8) * 127.0)));
}

TEST(modulation, the_automation_track_holds_valid_cc_values_and_skips_repeats) {
    Settings settings = base_settings();
    settings.lfos.push_back(sine_lfo());
    Route route;
    route.source = "sweep";
    route.destination = Destination::Cc;
    route.cc = 1;
    route.channel = 3;
    settings.routes.push_back(route);
    Engine engine;
    engine.configure(settings, 1);
    const Tick length = 8 * genesis::ticks_per_bar(960, 4, 4);
    const auto track = engine.cc_track(length);
    CHECK(!track.events.empty());
    Tick previous_tick = -1;
    int previous_value = -1;
    for (const auto& event : track.events) {
        CHECK(event.type == midi::MidiEventType::ControlChange);
        CHECK_EQ(event.controller, 1);
        CHECK_EQ(event.channel, 3);
        CHECK(event.value >= 0 && event.value <= 127);
        CHECK(event.tick > previous_tick);
        CHECK(event.value != previous_value);
        previous_tick = event.tick;
        previous_value = event.value;
    }
    // Four CC events per beat over eight bars, minus the repeats.
    CHECK(track.events.size() <= static_cast<std::size_t>(8 * 4 * 4));
}

TEST(modulation, the_automation_track_is_added_to_a_sequence_only_when_a_cc_route_exists) {
    Settings settings = base_settings();
    Macro macro;
    macro.name = "energy";
    settings.macros.push_back(macro);
    Route parameter_route;
    parameter_route.source = "energy";
    parameter_route.destination = Destination::Parameter;
    parameter_route.parameter = "melody.density";
    settings.routes.push_back(parameter_route);
    Engine engine;
    engine.configure(settings, 1);
    midi::MidiSequence sequence;
    CHECK(!engine.add_to_sequence(sequence, 3840));
    CHECK(sequence.tracks.empty());

    Route cc_route = parameter_route;
    cc_route.destination = Destination::Cc;
    cc_route.cc = 11;
    settings.routes.push_back(cc_route);
    Engine with_cc;
    with_cc.configure(settings, 1);
    CHECK(with_cc.add_to_sequence(sequence, 3840));
    CHECK_EQ(sequence.tracks.size(), static_cast<std::size_t>(1));
    std::string error;
    CHECK(sequence.validate(&error));
}

TEST(modulation, invalid_settings_are_refused) {
    std::string error;
    Settings settings = base_settings();
    settings.lfos.push_back(sine_lfo());
    CHECK(settings.validate(&error));

    Settings unknown = settings;
    Route route;
    route.source = "does_not_exist";
    route.destination = Destination::Cc;
    unknown.routes.push_back(route);
    CHECK(!unknown.validate(&error));
    CHECK(!error.empty());

    Settings bad_cc = settings;
    Route bad = route;
    bad.source = "sweep";
    bad.cc = 200;
    bad_cc.routes.push_back(bad);
    CHECK(!bad_cc.validate(&error));

    Settings zero_rate = settings;
    zero_rate.lfos[0].rate.value = 0.0;
    CHECK(!zero_rate.validate(&error));

    Settings empty_steps = settings;
    StepSequence sequence;
    sequence.name = "empty";
    sequence.steps.clear();
    empty_steps.steps.push_back(sequence);
    CHECK(!empty_steps.validate(&error));

    Settings out_of_range = settings;
    StepSequence steps;
    steps.name = "loud";
    steps.steps = {0.0, 2.0};
    out_of_range.steps.push_back(steps);
    CHECK(!out_of_range.validate(&error));
}

TEST(modulation, modulation_is_a_function_of_the_tick_not_of_call_order) {
    Settings settings = base_settings();
    settings.lfos.push_back(sine_lfo());
    Engine engine;
    engine.configure(settings, 7);
    const double forward = engine.source_value("sweep", 1234);
    engine.source_value("sweep", 99999);
    engine.source_value("sweep", 1);
    const double again = engine.source_value("sweep", 1234);
    CHECK_NEAR(forward, again, 1e-12);
}

// ------------------------------------------- modulation reaches the generators ----

namespace {

project::Project modulated_project() {
    project::Project project;
    project.seed = 20261210;
    project.bpm = 124.0;
    project.key = theory::Key::from(9, theory::ScaleId::NaturalMinor);
    project.melody.bars = 4;
    project.harmony.bars = 4;
    project.rhythm.bars = 4;
    project.arpeggiator.bars = 4;
    project.bassline.bars = 4;
    project.melody.density = 0.8;
    project.bassline.density = 1.0;
    project.bassline.division = 2;
    project.modulation.ppq = project.ppq;
    project.modulation.bpm = project.bpm;
    project.modulation.beats_per_bar = project.beats_per_bar;
    project.modulation.beat_unit = project.beat_unit;
    return project;
}

// A one-step-per-bar sequence of 0 or 1, so each bar is either on or off.
void add_bar_gate(project::Project& project, const std::string& parameter, const std::vector<double>& per_bar) {
    modulation::StepSequence sequence;
    sequence.name = "gate_" + parameter;
    sequence.steps = per_bar;
    sequence.rate = {1.0, modulation::RateUnit::Bars};
    project.modulation.steps.push_back(sequence);
    modulation::Route route;
    route.source = sequence.name;
    route.destination = modulation::Destination::Parameter;
    route.parameter = parameter;
    project.modulation.routes.push_back(route);
}

int notes_starting_in_bar(const pattern::Pattern& pattern, int bar) {
    const Tick bar_ticks = pattern.ticks_per_bar();
    int count = 0;
    for (const auto& note : pattern.notes) {
        if (note.start >= bar_ticks * bar && note.start < bar_ticks * (bar + 1)) {
            ++count;
        }
    }
    return count;
}

}  // namespace

TEST(modulation, a_route_on_melody_density_silences_the_bars_it_gates) {
    project::Project project = modulated_project();
    const auto without = project::generate(project);
    CHECK(notes_starting_in_bar(without.melody, 1) > 0);
    CHECK(notes_starting_in_bar(without.melody, 2) > 0);

    add_bar_gate(project, "melody.density", {1.0, 0.0, 1.0, 0.0});
    const auto gated = project::generate(project);
    CHECK(notes_starting_in_bar(gated.melody, 0) > 0);
    CHECK_EQ(notes_starting_in_bar(gated.melody, 1), 0);
    CHECK(notes_starting_in_bar(gated.melody, 2) > 0);
    CHECK_EQ(notes_starting_in_bar(gated.melody, 3), 0);
}

TEST(modulation, a_route_on_bass_density_thins_only_the_bars_it_targets) {
    project::Project project = modulated_project();
    const auto without = project::generate(project);
    const int full = notes_starting_in_bar(without.bass, 1);
    CHECK(full > 0);

    add_bar_gate(project, "bass.density", {1.0, 0.0, 1.0, 1.0});
    const auto gated = project::generate(project);
    CHECK_EQ(notes_starting_in_bar(gated.bass, 1), 0);
    CHECK_EQ(notes_starting_in_bar(gated.bass, 2), full);
}

TEST(modulation, a_route_on_arp_gate_shortens_the_notes_in_the_bar_it_targets) {
    project::Project project = modulated_project();
    const auto without = project::generate(project);
    const Tick bar = without.arpeggio.ticks_per_bar();
    auto mean_duration = [](const pattern::Pattern& pattern, int bar_index) {
        const Tick bar_ticks = pattern.ticks_per_bar();
        double total = 0.0;
        int count = 0;
        for (const auto& note : pattern.notes) {
            if (note.start >= bar_ticks * bar_index && note.start < bar_ticks * (bar_index + 1)) {
                total += static_cast<double>(note.duration);
                ++count;
            }
        }
        return count > 0 ? total / count : 0.0;
    };
    const double plain = mean_duration(without.arpeggio, 1);
    CHECK(plain > 0.0);

    add_bar_gate(project, "arp.gate", {1.0, 0.25, 1.0, 1.0});
    const auto gated = project::generate(project);
    const double shortened = mean_duration(gated.arpeggio, 1);
    CHECK(shortened > 0.0);
    CHECK(shortened < plain * 0.6);
    CHECK_NEAR(mean_duration(gated.arpeggio, 2), plain, 1.0);
    (void)bar;
}

TEST(modulation, with_no_routes_generation_is_unchanged) {
    project::Project project = modulated_project();
    const auto a = project::generate(project).melody.notes;
    project.modulation.lfos.push_back(Lfo{"unused", Wave::Sine, {1.0, RateUnit::Bars}, 1.0, 0.0, 0.0});
    const auto b = project::generate(project).melody.notes;
    CHECK_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        CHECK_EQ(a[i].pitch, b[i].pitch);
        CHECK_EQ(a[i].start, b[i].start);
        CHECK_EQ(a[i].velocity, b[i].velocity);
    }
}

TEST(modulation, the_project_file_stores_the_modulation_and_reproduces_it) {
    project::Project project = modulated_project();
    add_bar_gate(project, "melody.density", {1.0, 0.0, 1.0, 0.0});
    Lfo lfo;
    lfo.name = "sweep";
    lfo.wave = Wave::Triangle;
    lfo.rate = {0.5, RateUnit::Bars};
    project.modulation.lfos.push_back(lfo);
    modulation::Macro macro;
    macro.name = "energy";
    macro.value = 0.7;
    project.modulation.macros.push_back(macro);
    Route cc;
    cc.source = "energy";
    cc.destination = Destination::Cc;
    cc.cc = 74;
    project.modulation.routes.push_back(cc);

    const std::string text = project::to_json(project);
    project::Project reloaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(project::from_json(text, reloaded, &error, &warnings));
    CHECK_EQ(reloaded.modulation.lfos.size(), static_cast<std::size_t>(1));
    CHECK_EQ(reloaded.modulation.lfos[0].name, std::string("sweep"));
    CHECK(reloaded.modulation.lfos[0].wave == Wave::Triangle);
    CHECK_NEAR(reloaded.modulation.lfos[0].rate.value, 0.5, 1e-12);
    CHECK(reloaded.modulation.lfos[0].rate.unit == RateUnit::Bars);
    CHECK_EQ(reloaded.modulation.macros.size(), static_cast<std::size_t>(1));
    CHECK_EQ(reloaded.modulation.routes.size(), static_cast<std::size_t>(2));
    CHECK_EQ(reloaded.modulation.routes[1].cc, 74);
    CHECK_EQ(reloaded.modulation.steps.size(), static_cast<std::size_t>(1));
    CHECK_EQ(reloaded.modulation.steps[0].steps.size(), static_cast<std::size_t>(4));

    // And the reloaded project regenerates the same gated melody.
    const auto original = project::generate(project);
    const auto again = project::generate(reloaded);
    CHECK_EQ(original.melody.notes.size(), again.melody.notes.size());
    for (std::size_t i = 0; i < original.melody.notes.size() && i < again.melody.notes.size(); ++i) {
        CHECK_EQ(original.melody.notes[i].pitch, again.melody.notes[i].pitch);
        CHECK_EQ(original.melody.notes[i].start, again.melody.notes[i].start);
    }
}

TEST(modulation, a_project_with_a_cc_route_exports_automation_in_its_sequence) {
    project::Project project = modulated_project();
    project::regenerate(project);
    CHECK_EQ(project::build_sequence(project).tracks.size(), static_cast<std::size_t>(6));
    modulation::Macro macro;
    macro.name = "energy";
    macro.value = 0.5;
    project.modulation.macros.push_back(macro);
    Route cc;
    cc.source = "energy";
    cc.destination = Destination::Cc;
    cc.cc = 1;
    project.modulation.routes.push_back(cc);
    const auto sequence = project::build_sequence(project);
    CHECK_EQ(sequence.tracks.size(), static_cast<std::size_t>(7));   // six pattern tracks plus automation
    CHECK(!sequence.tracks.back().events.empty());
    for (const auto& event : sequence.tracks.back().events) {
        CHECK(event.type == midi::MidiEventType::ControlChange);
        CHECK_EQ(event.controller, 1);
    }
    std::string error;
    CHECK(sequence.validate(&error));
}

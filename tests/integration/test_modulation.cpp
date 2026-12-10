// Modulation: LFO shapes, synced rates, step and random sources, macros,
// routing to CC, and the automation track that comes out of it.
#include "genesis/modulation/modulation.hpp"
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

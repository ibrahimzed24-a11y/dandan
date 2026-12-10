// The modulation matrix and its LFOs.
#include "genesis/voice/mod_matrix.hpp"

#include "harness.hpp"
#include "alloc_probe.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace genesis::voice;

namespace {

constexpr double kSampleRate = 48000.0;

LfoSettings lfo_settings(LfoShape shape, double rate) {
    LfoSettings settings;
    settings.shape = shape;
    settings.rate_hz = rate;
    settings.depth = 1.0;
    return settings;
}

std::vector<double> run_lfo(Lfo& lfo, int samples) {
    std::vector<double> values;
    values.reserve(static_cast<std::size_t>(samples));
    for (int i = 0; i < samples; ++i) values.push_back(lfo.process());
    return values;
}

}  // namespace

TEST(mod_matrix, an_lfo_runs_at_the_rate_it_was_given) {
    Lfo lfo;
    lfo.prepare(kSampleRate);
    lfo.set_settings(lfo_settings(LfoShape::Sine, 10.0));
    lfo.note_on(0.0);
    const std::vector<double> values = run_lfo(lfo, 48000);
    // Ten cycles a second: ten upward crossings of zero in a second, give or take the
    // one sitting exactly on the first sample of the window.
    int crossings = 0;
    for (std::size_t i = 1; i < values.size(); ++i) {
        if (values[i - 1] < 0.0 && values[i] >= 0.0) ++crossings;
    }
    CHECK(crossings >= 9);
    CHECK(crossings <= 10);
    double peak = 0.0;
    for (double value : values) peak = std::max(peak, std::fabs(value));
    CHECK_NEAR(peak, 1.0, 0.01);
}

TEST(mod_matrix, the_lfo_shapes_have_the_shapes_they_are_named_after) {
    Lfo lfo;
    lfo.prepare(kSampleRate);
    // A triangle starts at -1, is at +1 halfway through, and comes back.
    lfo.set_settings(lfo_settings(LfoShape::Triangle, 1.0));
    lfo.note_on(0.0);
    const std::vector<double> triangle = run_lfo(lfo, 48000);
    CHECK_NEAR(triangle.front(), -1.0, 0.01);
    CHECK_NEAR(triangle[24000], 1.0, 0.02);
    CHECK_NEAR(triangle[47999], -1.0, 0.01);
    // A saw ramps from -1 to +1 and jumps back.
    lfo.set_settings(lfo_settings(LfoShape::Saw, 1.0));
    lfo.note_on(0.0);
    const std::vector<double> saw = run_lfo(lfo, 48000);
    CHECK_NEAR(saw.front(), -1.0, 0.01);
    CHECK(saw[12000] > -0.51);
    CHECK(saw[12000] < -0.49);
    // A square is one value for half a cycle and the other for the next.
    lfo.set_settings(lfo_settings(LfoShape::Square, 1.0));
    lfo.note_on(0.0);
    const std::vector<double> square = run_lfo(lfo, 48000);
    CHECK_NEAR(square[100], 1.0, 1e-9);
    CHECK_NEAR(square[30000], -1.0, 1e-9);
    // A sample-and-hold holds its value for a whole cycle and then moves.
    lfo.set_settings(lfo_settings(LfoShape::SampleHold, 4.0));
    lfo.note_on(0.0);
    const std::vector<double> held = run_lfo(lfo, 48000);
    int changes = 0;
    for (std::size_t i = 1; i < held.size(); ++i) {
        if (held[i] != held[i - 1]) ++changes;
    }
    CHECK(changes >= 3);   // the fourth step lands on the last sample or just past it
    CHECK(changes <= 4);
    for (double value : held) {
        CHECK(value >= -1.0);
        CHECK(value <= 1.0);
    }
}

TEST(mod_matrix, depth_scales_the_lfo_and_zero_depth_is_silence) {
    Lfo lfo;
    lfo.prepare(kSampleRate);
    LfoSettings settings = lfo_settings(LfoShape::Sine, 2.0);
    settings.depth = 0.25;
    lfo.set_settings(settings);
    lfo.note_on(0.0);
    const std::vector<double> values = run_lfo(lfo, 48000);
    double peak = 0.0;
    for (double value : values) peak = std::max(peak, std::fabs(value));
    CHECK_NEAR(peak, 0.25, 0.01);
    settings.depth = 0.0;
    lfo.set_settings(settings);
    for (double value : run_lfo(lfo, 1000)) CHECK_EQ(value, 0.0);
}

TEST(mod_matrix, a_route_adds_its_source_times_its_depth_to_its_destination) {
    ModMatrix matrix;
    std::string error;
    CHECK(matrix.add_route({ModSource::Envelope1, ModDest::CutoffHz, 4000.0}, &error));
    CHECK(matrix.add_route({ModSource::Velocity, ModDest::CutoffHz, 2000.0}, &error));
    CHECK(matrix.add_route({ModSource::Envelope2, ModDest::PitchCents, -1200.0}, &error));
    CHECK(matrix.add_route({ModSource::Lfo1, ModDest::Level, 0.5}, &error));
    CHECK_EQ(matrix.route_count(), 4);

    ModInputs inputs;
    inputs.envelope1 = 0.5;
    inputs.velocity = 1.0;
    inputs.envelope2 = 1.0;
    inputs.lfo1 = -1.0;
    const ModOutputs outputs = matrix.evaluate(inputs);
    CHECK_NEAR(outputs.cutoff_hz, 0.5 * 4000.0 + 1.0 * 2000.0, 1e-6);
    CHECK_NEAR(outputs.pitch_cents, -1200.0, 1e-6);
    // Level is a scale that starts at 1, so a full negative LFO halves it.
    CHECK_NEAR(outputs.level, 0.5, 1e-6);
    CHECK_NEAR(outputs.resonance, 0.0, 1e-9);

    // Nothing moving means nothing added.
    ModInputs quiet;
    quiet.envelope1 = 0.0;
    quiet.velocity = 0.0;
    quiet.envelope2 = 0.0;
    quiet.lfo1 = 0.0;
    const ModOutputs idle = matrix.evaluate(quiet);
    CHECK_NEAR(idle.cutoff_hz, 0.0, 1e-9);
    CHECK_NEAR(idle.level, 1.0, 1e-9);
}

TEST(mod_matrix, every_source_and_destination_is_reachable_by_name) {
    const ModSource sources[] = {ModSource::Envelope1, ModSource::Envelope2, ModSource::Lfo1, ModSource::Lfo2,
                                 ModSource::Velocity,  ModSource::Key,       ModSource::ModWheel, ModSource::Random,
                                 ModSource::Constant};
    for (ModSource source : sources) {
        ModSource parsed = ModSource::Envelope1;
        CHECK(parse_mod_source(mod_source_name(source), &parsed));
        CHECK(parsed == source);
    }
    const ModDest destinations[] = {ModDest::PitchCents, ModDest::CutoffHz, ModDest::Resonance, ModDest::Level,
                                    ModDest::ScanPosition, ModDest::Pan,   ModDest::Drive};
    for (ModDest dest : destinations) {
        ModDest parsed = ModDest::CutoffHz;
        CHECK(parse_mod_dest(mod_dest_name(dest), &parsed));
        CHECK(parsed == dest);
    }
    const LfoShape shapes[] = {LfoShape::Sine, LfoShape::Triangle, LfoShape::Saw, LfoShape::Square,
                               LfoShape::SampleHold};
    for (LfoShape shape : shapes) {
        LfoShape parsed = LfoShape::Sine;
        CHECK(parse_lfo_shape(lfo_shape_name(shape), &parsed));
        CHECK(parsed == shape);
    }
    ModSource bad = ModSource::Envelope1;
    CHECK(!parse_mod_source("aftertouch", &bad));
    ModDest bad_dest = ModDest::Level;
    CHECK(!parse_mod_dest("reverb_mix", &bad_dest));
    LfoShape bad_shape = LfoShape::Sine;
    CHECK(!parse_lfo_shape("chaos", &bad_shape));
}

TEST(mod_matrix, the_matrix_holds_a_bounded_number_of_routes_and_refuses_junk) {
    ModMatrix matrix;
    std::string error;
    for (int i = 0; i < ModMatrix::kMaxRoutes; ++i) {
        CHECK(matrix.add_route({ModSource::Constant, ModDest::CutoffHz, 1.0}, &error));
    }
    CHECK(!matrix.add_route({ModSource::Constant, ModDest::CutoffHz, 1.0}, &error));
    CHECK(!error.empty());
    matrix.clear();
    CHECK_EQ(matrix.route_count(), 0);
    const double not_a_number = std::nan("");
    CHECK(!matrix.add_route({ModSource::Constant, ModDest::Level, not_a_number}, &error));
    CHECK(matrix.validate(&error));
}

TEST(mod_matrix, the_outputs_stay_inside_their_ranges) {
    ModMatrix matrix;
    std::string error;
    CHECK(matrix.add_route({ModSource::Constant, ModDest::Resonance, 5.0}, &error));
    CHECK(matrix.add_route({ModSource::Constant, ModDest::Pan, -9.0}, &error));
    CHECK(matrix.add_route({ModSource::Constant, ModDest::Drive, 4.0}, &error));
    CHECK(matrix.add_route({ModSource::Constant, ModDest::Level, -5.0}, &error));
    const ModOutputs outputs = matrix.evaluate(ModInputs{});
    CHECK_NEAR(outputs.resonance, 1.0, 1e-9);
    CHECK_NEAR(outputs.pan, -1.0, 1e-9);
    CHECK_NEAR(outputs.drive, 1.0, 1e-9);
    CHECK_NEAR(outputs.level, 0.0, 1e-9);   // a negative level is silence, not inversion
}

TEST(mod_matrix, the_lfo_and_the_matrix_allocate_nothing_per_sample) {
    Lfo lfo;
    lfo.prepare(kSampleRate);
    lfo.set_settings(lfo_settings(LfoShape::SampleHold, 6.0));
    lfo.note_on(0.0);
    ModMatrix matrix;
    std::string error;
    CHECK(matrix.add_route({ModSource::Lfo1, ModDest::CutoffHz, 3000.0}, &error));
    CHECK(matrix.add_route({ModSource::Envelope1, ModDest::Level, 0.5}, &error));

    ModInputs inputs;
    long long allocations = 0;
    double sink = 0.0;
    {
        genesis_test::AllocationProbe probe;
        for (int i = 0; i < 48000; ++i) {
            inputs.lfo1 = lfo.process();
            inputs.envelope1 = 0.5;
            sink += matrix.evaluate(inputs).cutoff_hz;
        }
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK(std::isfinite(sink));
}

TEST(mod_matrix, lfo_settings_that_make_no_sense_are_refused) {
    std::string error;
    LfoSettings settings = lfo_settings(LfoShape::Sine, 1.0);
    CHECK(settings.validate(&error));
    settings.rate_hz = 0.0;
    CHECK(!settings.validate(&error));
    CHECK(!error.empty());
    settings = lfo_settings(LfoShape::Sine, 1.0);
    settings.depth = 2.0;
    CHECK(!settings.validate(&error));
    settings = lfo_settings(LfoShape::Sine, 1.0);
    settings.phase = 1.5;
    CHECK(!settings.validate(&error));
}

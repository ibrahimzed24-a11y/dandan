// The oscillator system, measured rather than described.
//
// Every claim this stage makes is checked here by reading rendered samples: the
// frequency is the frequency, the table's mip levels really do keep harmonics under
// Nyquist (compared against a naive oscillator at the same pitch), scanning really
// does change the spectrum, unison really does widen the image, and the render loop
// allocates nothing.
#include "genesis/oscillator/oscillator.hpp"
#include "genesis/oscillator/wavetable.hpp"

#include "harness.hpp"
#include "alloc_probe.hpp"

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

using namespace genesis::oscillator;

namespace {

constexpr double kSampleRate = 48000.0;

// Amplitude of a sinusoid at `frequency` in `buffer`, by correlation. Exact when
// the window holds a whole number of cycles, which the tests arrange.
double magnitude_at(const std::vector<double>& buffer, double frequency, double sample_rate) {
    double re = 0.0;
    double im = 0.0;
    const double w = 6.283185307179586 * frequency / sample_rate;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const double angle = w * static_cast<double>(i);
        re += buffer[i] * std::cos(angle);
        im += buffer[i] * std::sin(angle);
    }
    return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(buffer.size());
}

double rms(const std::vector<double>& buffer) {
    double sum = 0.0;
    for (double value : buffer) sum += value * value;
    return std::sqrt(sum / static_cast<double>(buffer.size()));
}

// Upward crossings only: a saw passes zero twice a cycle, once on the ramp and once
// at the jump, so counting both would count the cycle twice.
int zero_crossings(const std::vector<double>& buffer) {
    int count = 0;
    for (std::size_t i = 1; i < buffer.size(); ++i) {
        if (buffer[i - 1] < 0.0 && buffer[i] >= 0.0) ++count;
    }
    return count;
}

double correlation(const std::vector<double>& a, const std::vector<double>& b) {
    double ab = 0.0;
    double aa = 0.0;
    double bb = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        ab += a[i] * b[i];
        aa += a[i] * a[i];
        bb += b[i] * b[i];
    }
    if (aa <= 0.0 || bb <= 0.0) return 0.0;
    return ab / std::sqrt(aa * bb);
}

bool all_finite(const std::vector<double>& buffer) {
    for (double value : buffer) {
        if (!std::isfinite(value)) return false;
    }
    return true;
}

double naive_saw(double phase) { return 2.0 * phase - 1.0; }

}  // namespace

TEST(oscillator, a_sine_table_reads_the_cycle_it_was_built_from) {
    const Wavetable sine = Wavetable::preset("sine");
    CHECK_EQ(sine.frame_count(), 1);
    CHECK_NEAR(sine.sample(0.0, 0.0, 0), 0.0, 1e-6);
    CHECK_NEAR(sine.sample(0.25, 0.0, 0), 1.0, 1e-3);
    CHECK_NEAR(sine.sample(0.75, 0.0, 0), -1.0, 1e-3);
    CHECK_NEAR(sine.peak(), 1.0, 1e-3);
    // Phases outside 0..1 wrap instead of reading out of bounds.
    CHECK_NEAR(sine.sample(1.25, 0.0, 0), 1.0, 1e-3);
    CHECK_NEAR(sine.sample(-0.75, 0.0, 0), 1.0, 1e-3);
}

TEST(oscillator, the_mip_level_follows_the_phase_increment) {
    // 1024 harmonics only fit under Nyquist below 23.4 Hz (0.5 * 48000 / 1024), so
    // level 0 is reserved for the very bottom of the keyboard; at 40 Hz 600 harmonics
    // fit and level 1 (512 harmonics) is the right choice.
    CHECK_EQ(Wavetable::mip_level_for(20.0 / kSampleRate), 0);
    CHECK_EQ(Wavetable::mip_level_for(40.0 / kSampleRate), 1);
    // At 5 kHz only 4 harmonics fit (0.5 / (5000/48000) = 4.8), which is level 8.
    CHECK_EQ(Wavetable::mip_level_for(5000.0 / kSampleRate), 8);
    CHECK_EQ(Wavetable::harmonics(8), 4);
    // Above 12 kHz nothing but the fundamental is left.
    CHECK_EQ(Wavetable::mip_level_for(20000.0 / kSampleRate), 10);
    CHECK_EQ(Wavetable::harmonics(10), 1);
}

TEST(oscillator, a_wavetable_saw_aliases_far_less_than_a_naive_saw) {
    // 5 kHz at 48 kHz: harmonic 10 sits at 50 kHz and folds back to 2 kHz. A naive
    // saw puts real energy there; a band-limited table must not.
    const double frequency = 5000.0;
    const std::size_t frames = 4800;   // 40 whole cycles of 2 kHz, so the bin is clean
    const Wavetable saw = Wavetable::preset("saw");

    WavetableOscillator table_oscillator;
    table_oscillator.prepare(kSampleRate);
    table_oscillator.set_table(&saw);
    table_oscillator.set_frequency(frequency);
    table_oscillator.note_on(0.0);
    std::vector<double> table_audio(frames, 0.0);
    for (auto& value : table_audio) value = table_oscillator.process();

    std::vector<double> naive_audio(frames, 0.0);
    double phase = 0.0;
    for (auto& value : naive_audio) {
        value = naive_saw(phase);
        phase += frequency / kSampleRate;
        if (phase >= 1.0) phase -= 1.0;
    }

    const double table_alias = magnitude_at(table_audio, 2000.0, kSampleRate);
    const double naive_alias = magnitude_at(naive_audio, 2000.0, kSampleRate);
    CHECK(naive_alias > 0.02);
    CHECK(table_alias < naive_alias * 0.05);   // at least 26 dB down
    // And the fundamental is still the fundamental.
    CHECK(magnitude_at(table_audio, frequency, kSampleRate) > 0.5);
}

TEST(oscillator, polyblep_saw_aliases_less_than_a_naive_saw) {
    const double frequency = 5000.0;
    const std::size_t frames = 4800;
    AnalogOscillator oscillator;
    oscillator.prepare(kSampleRate);
    oscillator.set_shape(AnalogShape::Saw);
    oscillator.set_frequency(frequency);
    std::vector<double> audio(frames, 0.0);
    for (auto& value : audio) value = oscillator.process();

    std::vector<double> naive(frames, 0.0);
    double phase = 0.0;
    for (auto& value : naive) {
        value = naive_saw(phase);
        phase += frequency / kSampleRate;
        if (phase >= 1.0) phase -= 1.0;
    }

    const double blep_alias = magnitude_at(audio, 2000.0, kSampleRate);
    const double naive_alias = magnitude_at(naive, 2000.0, kSampleRate);
    CHECK(naive_alias > 0.02);
    CHECK(blep_alias < naive_alias * 0.35);   // at least 9 dB down
    CHECK(magnitude_at(audio, frequency, kSampleRate) > 0.5);
}

TEST(oscillator, the_analogue_shapes_have_the_expected_level_and_harmonics) {
    const std::size_t frames = 4800;
    const double pitch = 500.0;       // 50 cycles in 4800 samples

    AnalogOscillator square;
    square.prepare(kSampleRate);
    square.set_shape(AnalogShape::Square);
    square.set_frequency(pitch);
    std::vector<double> square_audio(frames, 0.0);
    for (auto& value : square_audio) value = square.process();
    // A unit square's fundamental is 4/pi.
    CHECK_NEAR(magnitude_at(square_audio, pitch, kSampleRate), 4.0 / 3.141592653589793, 0.08);
    // Even harmonics are absent from a 50% square.
    CHECK(magnitude_at(square_audio, 2.0 * pitch, kSampleRate) < 0.02);

    AnalogOscillator triangle;
    triangle.prepare(kSampleRate);
    triangle.set_shape(AnalogShape::Triangle);
    triangle.set_frequency(pitch);
    std::vector<double> triangle_audio(frames, 0.0);
    for (auto& value : triangle_audio) value = triangle.process();
    double peak = 0.0;
    for (double value : triangle_audio) peak = std::max(peak, std::fabs(value));
    CHECK(peak > 0.85);
    CHECK(peak < 1.15);
    // A triangle's third harmonic is 1/9 of its fundamental, a square's is 1/3.
    const double triangle_ratio =
        magnitude_at(triangle_audio, 3.0 * pitch, kSampleRate) / magnitude_at(triangle_audio, pitch, kSampleRate);
    CHECK(triangle_ratio < 0.2);

    AnalogOscillator pulse;
    pulse.prepare(kSampleRate);
    pulse.set_shape(AnalogShape::Pulse);
    pulse.set_pulse_width(0.25);
    pulse.set_frequency(pitch);
    std::vector<double> pulse_audio(frames, 0.0);
    for (auto& value : pulse_audio) value = pulse.process();
    // A 25% pulse has even harmonics that a square does not.
    CHECK(magnitude_at(pulse_audio, 2.0 * pitch, kSampleRate) > 0.1);
}

TEST(oscillator, the_frequency_of_a_rendered_tone_is_the_frequency_asked_for) {
    AnalogOscillator oscillator;
    oscillator.prepare(kSampleRate);
    oscillator.set_shape(AnalogShape::Saw);
    oscillator.set_frequency(440.0);
    std::vector<double> audio(48000, 0.0);
    for (auto& value : audio) value = oscillator.process();
    // A saw passes zero upward once per cycle.
    CHECK_NEAR(static_cast<double>(zero_crossings(audio)), 440.0, 1.0);
    // A unit saw's fundamental is 2/pi, not 1.
    CHECK_NEAR(magnitude_at(audio, 440.0, kSampleRate), 2.0 / 3.141592653589793, 0.08);
}

TEST(oscillator, scanning_the_stack_changes_the_spectrum) {
    const Wavetable basic = Wavetable::preset("basic");   // sine, triangle, saw, square
    CHECK_EQ(basic.frame_count(), 4);
    const double pitch = 500.0;
    const std::size_t frames = 4800;

    auto render_at = [&](double position) {
        ScanSettings scan;
        scan.mode = ScanMode::Static;
        scan.position = position;
        WavetableOscillator oscillator;
        oscillator.prepare(kSampleRate);
        oscillator.set_table(&basic);
        oscillator.set_frequency(pitch);
        oscillator.set_scan(scan);
        oscillator.note_on(0.0);
        std::vector<double> audio(frames, 0.0);
        for (auto& value : audio) value = oscillator.process();
        return audio;
    };

    const std::vector<double> sine_end = render_at(0.0);
    const std::vector<double> square_end = render_at(1.0);
    const double sine_third = magnitude_at(sine_end, 3.0 * pitch, kSampleRate) /
                              magnitude_at(sine_end, pitch, kSampleRate);
    const double square_third = magnitude_at(square_end, 3.0 * pitch, kSampleRate) /
                                magnitude_at(square_end, pitch, kSampleRate);
    CHECK(sine_third < 0.02);
    CHECK(square_third > 0.25);
}

TEST(oscillator, a_ping_pong_scan_walks_the_stack_and_comes_back) {
    const Wavetable basic = Wavetable::preset("basic");
    ScanSettings scan;
    scan.mode = ScanMode::PingPong;
    scan.rate_hz = 1.0;
    scan.depth = 1.0;
    scan.position = 0.0;

    WavetableOscillator oscillator;
    oscillator.prepare(kSampleRate);
    oscillator.set_table(&basic);
    oscillator.set_frequency(220.0);
    oscillator.set_scan(scan);
    oscillator.note_on(0.0);
    // A quarter of the way through a 1 Hz ping-pong is halfway up the stack.
    for (int i = 0; i < 12000; ++i) (void)oscillator.process();
    CHECK_NEAR(oscillator.position(), 0.5, 0.01);
    // Halfway through is the top of the stack.
    for (int i = 0; i < 12000; ++i) (void)oscillator.process();
    CHECK_NEAR(oscillator.position(), 1.0, 0.01);
    // Three quarters is halfway down again.
    for (int i = 0; i < 12000; ++i) (void)oscillator.process();
    CHECK_NEAR(oscillator.position(), 0.5, 0.01);
}

TEST(oscillator, the_read_position_moves_while_the_tone_plays) {
    const Wavetable basic = Wavetable::preset("basic");
    ScanSettings scan;
    scan.mode = ScanMode::Forward;
    scan.rate_hz = 1.0;
    scan.depth = 1.0;
    scan.position = 0.0;

    WavetableOscillator oscillator;
    oscillator.prepare(kSampleRate);
    oscillator.set_table(&basic);
    oscillator.set_frequency(500.0);
    oscillator.set_scan(scan);
    oscillator.note_on(0.0);

    std::vector<double> first(4800, 0.0);
    for (auto& value : first) value = oscillator.process();
    for (int i = 0; i < 19200; ++i) (void)oscillator.process();   // skip to half a second in
    std::vector<double> later(4800, 0.0);
    for (auto& value : later) value = oscillator.process();

    const double first_third = magnitude_at(first, 1500.0, kSampleRate);
    const double later_third = magnitude_at(later, 1500.0, kSampleRate);
    // The scan moved the read position, so the third harmonic changed.
    CHECK(std::fabs(first_third - later_third) > 0.02);
}

TEST(oscillator, a_position_between_two_frames_is_their_average) {
    std::vector<std::vector<double>> frames;
    frames.push_back({1.0});          // sine
    frames.push_back({0.0, 1.0});     // second harmonic
    const Wavetable table = Wavetable::from_harmonics(frames, nullptr);
    CHECK_EQ(table.frame_count(), 2);
    for (double phase : {0.0, 0.1, 0.25, 0.4, 0.6, 0.9}) {
        const double low = table.sample(phase, 0.0, 0);
        const double high = table.sample(phase, 1.0, 0);
        const double middle = table.sample(phase, 0.5, 0);
        CHECK_NEAR(middle, 0.5 * (low + high), 1e-6);
    }
}

TEST(oscillator, a_cycle_can_be_imported_and_matches_the_built_in_table) {
    std::vector<float> cycle(2048);
    for (int i = 0; i < 2048; ++i) {
        cycle[static_cast<std::size_t>(i)] =
            static_cast<float>(0.8 * std::sin(6.283185307179586 * i / 2048.0));
    }
    std::string error;
    const Wavetable imported = Wavetable::from_cycle_samples({cycle}, &error);
    CHECK(error.empty());
    const Wavetable built_in = Wavetable::preset("sine");
    for (double phase : {0.0, 0.15, 0.3, 0.5, 0.7, 0.95}) {
        CHECK_NEAR(imported.sample(phase, 0.0, 0), built_in.sample(phase, 0.0, 0), 2e-3);
    }
    // Importing something that is not a power-of-two cycle is refused, not guessed.
    std::string bad_error;
    const Wavetable bad = Wavetable::from_cycle_samples({{0.0f, 1.0f, 0.0f}}, &bad_error);
    CHECK(bad.empty());
    CHECK(!bad_error.empty());
}

TEST(oscillator, presets_are_named_and_an_unknown_name_is_empty) {
    const std::vector<std::string> names = Wavetable::preset_names();
    CHECK_EQ(static_cast<int>(names.size()), 7);
    for (const std::string& name : names) {
        const Wavetable table = Wavetable::preset(name);
        CHECK(!table.empty());
        CHECK_EQ(table.name(), name);
        CHECK_NEAR(table.peak(), 1.0, 1e-3);
    }
    CHECK(Wavetable::preset("no_such_table").empty());
}

namespace {

OscillatorStack make_stack(const Wavetable* table, int unison, double detune_cents, std::uint32_t seed) {
    StackSettings settings;
    settings.sample_rate = kSampleRate;
    settings.unison = unison;
    settings.unison_detune_cents = detune_cents;
    settings.unison_spread = 0.9;
    settings.drift_cents = 0.0;
    settings.seed = seed;
    settings.wavetable_level = 0.7;
    OscillatorStack stack;
    stack.prepare(settings, table);
    return stack;
}

void render_into(OscillatorStack& stack, std::vector<double>& left, std::vector<double>& right) {
    for (std::size_t i = 0; i < left.size(); i += 512) {
        const int block = static_cast<int>(std::min<std::size_t>(512, left.size() - i));
        stack.render(left.data() + i, right.data() + i, block);
    }
}

}  // namespace

TEST(oscillator, unison_detune_widens_the_stereo_image) {
    const Wavetable saw = Wavetable::preset("saw");
    const std::size_t frames = 24000;

    OscillatorStack clean = make_stack(&saw, 4, 0.0, 7u);
    clean.note_on(220.0, 1.0, false);
    std::vector<double> clean_left(frames, 0.0);
    std::vector<double> clean_right(frames, 0.0);
    render_into(clean, clean_left, clean_right);

    OscillatorStack wide = make_stack(&saw, 4, 14.0, 7u);
    wide.note_on(220.0, 1.0, false);
    std::vector<double> wide_left(frames, 0.0);
    std::vector<double> wide_right(frames, 0.0);
    render_into(wide, wide_left, wide_right);

    const double clean_correlation = correlation(clean_left, clean_right);
    const double wide_correlation = correlation(wide_left, wide_right);
    CHECK(clean_correlation > 0.95);   // same pitch in every voice: nearly mono
    CHECK(wide_correlation < clean_correlation - 0.05);
    CHECK(all_finite(wide_left));
    CHECK(all_finite(wide_right));
    // Detuning spreads energy away from the exact pitch.
    const double clean_peak = magnitude_at(clean_left, 220.0, kSampleRate);
    const double wide_peak = magnitude_at(wide_left, 220.0, kSampleRate);
    CHECK(wide_peak < clean_peak);
}

TEST(oscillator, the_sub_oscillator_sits_an_octave_below_the_note) {
    StackSettings settings;
    settings.sample_rate = kSampleRate;
    settings.wavetable_on = false;
    settings.analog_on = false;
    settings.sub_on = true;
    settings.sub_level = 1.0;
    settings.drift_cents = 0.0;
    OscillatorStack stack;
    stack.prepare(settings, nullptr);
    stack.note_on(440.0, 1.0, false);
    std::vector<double> left(48000, 0.0);
    std::vector<double> right(48000, 0.0);
    render_into(stack, left, right);
    // A square at 220 Hz passes zero upward 220 times a second.
    CHECK_NEAR(static_cast<double>(zero_crossings(left)), 220.0, 3.0);
    CHECK_NEAR(magnitude_at(left, 220.0, kSampleRate), 4.0 / 3.141592653589793 * 0.70710678118654752, 0.08);
    CHECK(magnitude_at(left, 440.0, kSampleRate) < 0.02);
}

TEST(oscillator, the_noise_is_seeded_so_a_run_reproduces) {
    StackSettings settings;
    settings.sample_rate = kSampleRate;
    settings.wavetable_on = false;
    settings.noise_on = true;
    settings.noise_level = 0.5;
    settings.drift_cents = 0.0;
    settings.seed = 99u;

    auto render_noise = [&](std::uint32_t seed, std::vector<double>& left) {
        StackSettings local = settings;
        local.seed = seed;
        OscillatorStack stack;
        stack.prepare(local, nullptr);
        stack.note_on(220.0, 1.0, false);
        std::vector<double> right(left.size(), 0.0);
        render_into(stack, left, right);
    };

    std::vector<double> first(4096, 0.0);
    std::vector<double> second(4096, 0.0);
    std::vector<double> other(4096, 0.0);
    render_noise(99u, first);
    render_noise(99u, second);
    render_noise(100u, other);
    CHECK(first == second);
    CHECK(first != other);
    CHECK(rms(first) > 0.1);
}

TEST(oscillator, the_render_loop_allocates_nothing) {
    const Wavetable basic = Wavetable::preset("basic");
    StackSettings settings;
    settings.sample_rate = kSampleRate;
    settings.unison = 8;
    settings.analog_on = true;
    settings.sub_on = true;
    settings.noise_on = true;
    settings.scan.mode = ScanMode::PingPong;
    settings.scan.rate_hz = 0.7;
    settings.drift_cents = 4.0;
    OscillatorStack stack;
    stack.prepare(settings, &basic);
    stack.note_on(261.63, 0.9, true);

    std::vector<double> left(2048, 0.0);
    std::vector<double> right(2048, 0.0);
    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int block = 0; block < 8; ++block) stack.render(left.data(), right.data(), 2048);
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK(all_finite(left));
}

TEST(oscillator, a_full_stack_at_the_top_of_the_range_stays_finite_and_bounded) {
    const Wavetable pulse = Wavetable::preset("pulse_sweep");
    StackSettings settings;
    settings.sample_rate = kSampleRate;
    settings.unison = kMaxUnison;
    settings.unison_detune_cents = 30.0;
    settings.analog_on = true;
    settings.analog_level = 1.0;
    settings.sub_on = true;
    settings.sub_level = 1.0;
    settings.noise_on = true;
    settings.noise_level = 1.0;
    settings.wavetable_level = 1.0;
    settings.drift_cents = 10.0;
    settings.scan.mode = ScanMode::Random;
    settings.scan.rate_hz = 8.0;
    std::string error;
    CHECK(settings.validate(&error));
    CHECK(error.empty());

    OscillatorStack stack;
    stack.prepare(settings, &pulse);
    stack.note_on(midi_note_frequency(127), 1.0, true);
    std::vector<double> left(8192, 0.0);
    std::vector<double> right(8192, 0.0);
    render_into(stack, left, right);
    CHECK(all_finite(left));
    CHECK(all_finite(right));
    CHECK(stack.peak_since_reset() > 0.0);
    CHECK(stack.peak_since_reset() < 6.0);
    // 12.5 kHz is above the wavetable's usable range but must still be a tone, not
    // an alias soup: the fundamental dominates what comes out.
    CHECK(magnitude_at(left, midi_note_frequency(127), kSampleRate) > 0.05);
}

TEST(oscillator, settings_that_make_no_sense_are_refused) {
    StackSettings settings;
    std::string error;
    settings.unison = 0;
    CHECK(!settings.validate(&error));
    CHECK(!error.empty());
    settings = StackSettings{};
    settings.unison_detune_cents = 400.0;
    CHECK(!settings.validate(&error));
    settings = StackSettings{};
    settings.scan.depth = 2.0;
    CHECK(!settings.validate(&error));
    settings = StackSettings{};
    settings.analog_pulse_width = 0.0;
    CHECK(!settings.validate(&error));
    // And the names a project file would carry round trip.
    ScanMode mode = ScanMode::Static;
    CHECK(parse_scan_mode("pingpong", &mode));
    CHECK(mode == ScanMode::PingPong);
    CHECK_EQ(scan_mode_name(mode), std::string("pingpong"));
    CHECK(!parse_scan_mode("zigzag", &mode));
    AnalogShape shape = AnalogShape::Saw;
    CHECK(parse_analog_shape("pulse", &shape));
    CHECK(shape == AnalogShape::Pulse);
    CHECK_EQ(analog_shape_name(shape), std::string("pulse"));
    CHECK(!parse_analog_shape("organ", &shape));
}

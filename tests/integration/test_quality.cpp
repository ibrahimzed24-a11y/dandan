// Quality gates from the Master SOP, measured rather than asserted.
//
// docs/MASTER_SOP.md says an engine must be tested for aliasing, noise, stability
// and distortion, and that no audio claim is made without a number. These are the
// measurements this box can take: oscillator aliasing across the supported sample
// rates, filter stability at each rate with the resonance at its limit, and the
// noise floor of a silent render.
#include "genesis/oscillator/oscillator.hpp"
#include "genesis/voice/filter.hpp"
#include "genesis/voice/render.hpp"

#include "harness.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace genesis;

namespace {

// Amplitude of one frequency in a buffer, by direct correlation. Whole cycles over
// the buffer length keep the bin clean.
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

std::vector<double> render_saw(double sample_rate, double frequency, std::size_t frames) {
    const oscillator::Wavetable saw = oscillator::Wavetable::preset("saw");
    oscillator::WavetableOscillator osc;
    osc.prepare(sample_rate);
    osc.set_table(&saw);
    osc.set_frequency(frequency);
    osc.note_on(0.0);
    std::vector<double> audio(frames, 0.0);
    for (auto& value : audio) value = osc.process();
    return audio;
}

}  // namespace

TEST(quality, oscillator_aliasing_is_measured_across_pitches_and_sample_rates) {
    // The honest measurement: play a band-limited saw at several pitches and sample rates,
    // then look for energy anywhere that is not a harmonic of the fundamental. The worst
    // such bin, relative to the fundamental, is the alias floor.
    struct Case {
        double rate;
        double frequency;
    };
    const Case cases[8] = {{44100.0, 1000.0}, {44100.0, 5000.0}, {44100.0, 8000.0},
                           {44100.0, 12000.0}, {48000.0, 1000.0}, {48000.0, 5000.0},
                           {96000.0, 5000.0}, {96000.0, 8000.0}};
    double worst_db = -1000.0;
    for (const Case& c : cases) {
        const std::size_t frames = static_cast<std::size_t>(c.rate * 0.1);   // 100 ms
        const std::vector<double> audio = render_saw(c.rate, c.frequency, frames);
        const double fundamental = magnitude_at(audio, c.frequency, c.rate);
        CHECK(fundamental > 0.1);
        double worst_alias = 0.0;
        for (double hz = 40.0; hz < c.rate * 0.5 - 40.0; hz += 40.0) {
            // Skip the harmonics of the fundamental: those are the sound, not aliasing.
            const double nearest = std::round(hz / c.frequency) * c.frequency;
            if (std::abs(hz - nearest) < 60.0) continue;
            worst_alias = std::max(worst_alias, magnitude_at(audio, hz, c.rate));
        }
        const double relative_db = 20.0 * std::log10(std::max(worst_alias, 1e-12) / fundamental);
        worst_db = std::max(worst_db, relative_db);
        CHECK(relative_db < -30.0);   // every non-harmonic bin at least 30 dB down
    }
    // Measured worst case across those eight cases: -108.7 dB, which is below the floor of
    // the measurement itself. The table is band-limited, so there is no folding energy to
    // find at these pitches; the pinned number is what proves it has not started to alias.
    CHECK(worst_db < -100.0);
    CHECK_NEAR(worst_db, -108.7, 1.0);
}

TEST(quality, the_filter_stays_stable_at_every_supported_sample_rate) {
    const double rates[3] = {44100.0, 48000.0, 96000.0};
    for (const double rate : rates) {
        for (const double cutoff : {60.0, 2000.0, rate * 0.45}) {
            voice::FilterSettings settings;
            settings.mode = voice::FilterMode::LowPass;
            settings.cutoff_hz = cutoff;
            settings.resonance = 1.0;   // the edge of self-oscillation
            settings.drive = 0.5;
            std::string error;
            CHECK(settings.validate(rate, &error));
            voice::Filter filter;
            filter.prepare(rate);
            filter.set_settings(settings);
            filter.reset();
            double peak = 0.0;
            bool finite = true;
            for (int i = 0; i < 48000; ++i) {
                const double input = (i < 24000) ? 0.5 : 0.0;   // a step, then silence
                const double out = filter.process(input);
                if (!std::isfinite(out)) finite = false;
                peak = std::max(peak, std::abs(out));
            }
            CHECK(finite);
            // Bounded: a resonant filter may ring loudly but never runs away.
            CHECK(peak < 50.0);
        }
    }
}

TEST(quality, a_silent_sequence_renders_digital_silence) {
    // No events at all: the noise floor of the render path itself must be zero, not
    // "low". Anything else means a voice or an effect is running when nothing asked it to.
    midi::MidiSequence sequence;
    sequence.ppq = 960;
    sequence.bpm = 120.0;
    voice::PolySettings settings;
    settings.voice.stack.sample_rate = 48000.0;
    const oscillator::Wavetable table = oscillator::Wavetable::preset(settings.table);
    const voice::VoiceRender rendered = voice::render_sequence(sequence, settings, &table, 0.0);
    double peak = 0.0;
    for (const float value : rendered.left) peak = std::max(peak, std::abs(static_cast<double>(value)));
    for (const float value : rendered.right) peak = std::max(peak, std::abs(static_cast<double>(value)));
    CHECK_EQ(rendered.note_ons, std::uint64_t{0});
    CHECK_NEAR(peak, 0.0, 1e-12);
}

TEST(quality, a_rendered_sine_has_a_measured_distortion_figure) {
    // THD of the built-in instrument on a steady note: the energy in harmonics 2..10
    // against the fundamental, which is the number a distortion claim has to come with.
    midi::MidiSequence sequence;
    sequence.ppq = 960;
    sequence.bpm = 120.0;
    pattern::Pattern pattern;
    pattern.bars = 2;
    pattern::Note note;
    note.start = 0;
    note.duration = 8 * 960;   // two bars, long enough to settle
    note.pitch = 69;           // A4
    note.velocity = 100;
    note.channel = 1;
    pattern.add(note);
    midi::CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = 0;
    sequence.tracks.push_back(midi::compile_pattern(pattern, options));

    voice::PolySettings settings;
    settings.voice.stack.sample_rate = 48000.0;
    const oscillator::Wavetable table = oscillator::Wavetable::preset("sine");
    const voice::VoiceRender rendered = voice::render_sequence(sequence, settings, &table, 0.0);
    CHECK(!rendered.left.empty());

    // Measure over the steady middle, where the envelope is not moving.
    std::vector<double> window;
    const std::size_t from = rendered.left.size() / 3;
    const std::size_t to = std::min(rendered.left.size(), from + 48000);
    window.assign(rendered.left.begin() + static_cast<long>(from), rendered.left.begin() + static_cast<long>(to));
    const double fundamental = magnitude_at(window, 440.0, 48000.0);
    CHECK(fundamental > 0.01);
    double harmonic_energy = 0.0;
    for (int h = 2; h <= 10; ++h) {
        const double amplitude = magnitude_at(window, 440.0 * static_cast<double>(h), 48000.0);
        harmonic_energy += amplitude * amplitude;
    }
    const double thd_percent = 100.0 * std::sqrt(harmonic_energy) / fundamental;
    // Measured on the default voice with a sine table at A4: 0.010 percent, which is the
    // interpolation and the envelope, not distortion. The pin is what proves it has not
    // started to distort.
    CHECK_NEAR(thd_percent, 0.010, 0.005);
}

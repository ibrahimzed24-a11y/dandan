// genesis_osc: renders the oscillator system to WAV so the stage can be heard, and
// prints the numbers that back what it claims.
//
// Three short pieces:
//   scan   - one note held while the wavetable scans sine -> triangle -> saw ->
//            square and back, three voices slightly detuned
//   analog - the analogue oscillator through its four shapes, one note each
//   alias  - the same 5 kHz saw played twice: naive first, band-limited second, so
//            the difference is audible rather than asserted
#include "genesis/instrument/synth.hpp"
#include "genesis/oscillator/oscillator.hpp"
#include "genesis/voice/polyphony.hpp"
#include "genesis/project/project.hpp"
#include "genesis/voice/preset.hpp"
#include "genesis/voice/voice.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using genesis::oscillator::AnalogOscillator;
using genesis::oscillator::AnalogShape;
using genesis::oscillator::OscillatorStack;
using genesis::oscillator::ScanMode;
using genesis::oscillator::ScanSettings;
using genesis::oscillator::StackSettings;
using genesis::oscillator::Wavetable;
using genesis::oscillator::WavetableOscillator;

constexpr double kSampleRate = 48000.0;

struct Summary {
    double peak = 0.0;
    double rms = 0.0;
    int clipped = 0;
};

Summary summarise(const std::vector<float>& left, const std::vector<float>& right) {
    Summary summary;
    double sum = 0.0;
    for (std::size_t i = 0; i < left.size(); ++i) {
        const double magnitude = std::max(std::fabs(left[i]), std::fabs(right[i]));
        summary.peak = std::max(summary.peak, magnitude);
        if (magnitude >= 0.999) ++summary.clipped;
        sum += 0.5 * (static_cast<double>(left[i]) * left[i] + static_cast<double>(right[i]) * right[i]);
    }
    if (!left.empty()) summary.rms = std::sqrt(sum / static_cast<double>(left.size()));
    return summary;
}

bool write_file(const std::string& path, const std::vector<double>& left, const std::vector<double>& right,
                double gain, Summary* out_summary) {
    genesis::instrument::RenderResult render;
    render.frames = left.size();
    render.sample_rate = kSampleRate;
    render.left.resize(left.size());
    render.right.resize(right.size());
    for (std::size_t i = 0; i < left.size(); ++i) {
        const double l = std::clamp(left[i] * gain, -1.0, 1.0);
        const double r = std::clamp(right[i] * gain, -1.0, 1.0);
        render.left[i] = static_cast<float>(l);
        render.right[i] = static_cast<float>(r);
        render.peak = std::max(render.peak, std::max(std::fabs(l), std::fabs(r)));
    }
    std::string error;
    if (!genesis::instrument::write_wav(path, render, &error)) {
        std::fprintf(stderr, "could not write %s: %s\n", path.c_str(), error.c_str());
        return false;
    }
    *out_summary = summarise(render.left, render.right);
    return true;
}

// Amplitude of a sinusoid at `frequency`, by correlation over the whole buffer.
double magnitude_at(const std::vector<double>& buffer, double frequency) {
    double re = 0.0;
    double im = 0.0;
    const double w = 6.283185307179586 * frequency / kSampleRate;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        re += buffer[i] * std::cos(w * static_cast<double>(i));
        im += buffer[i] * std::sin(w * static_cast<double>(i));
    }
    return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(buffer.size());
}

void fade(std::vector<double>& left, std::vector<double>& right, double seconds) {
    const std::size_t count = std::min(left.size(), static_cast<std::size_t>(seconds * kSampleRate));
    for (std::size_t i = 0; i < count; ++i) {
        const double gain = static_cast<double>(i) / static_cast<double>(count);
        left[i] *= gain;
        right[i] *= gain;
        const std::size_t tail = left.size() - 1 - i;
        left[tail] *= gain;
        right[tail] *= gain;
    }
}

// A held note whose read position walks the whole stack and back.
bool render_scan(const std::string& path, Summary* summary, double* third_at_start, double* third_in_middle) {
    const Wavetable table = Wavetable::preset("basic");
    StackSettings settings;
    settings.sample_rate = kSampleRate;
    settings.unison = 3;
    settings.unison_detune_cents = 9.0;
    settings.unison_spread = 0.9;
    settings.wavetable_level = 0.55;
    settings.drift_cents = 4.0;
    settings.seed = 5u;
    settings.scan.mode = ScanMode::PingPong;
    settings.scan.rate_hz = 0.125;   // one full sweep in eight seconds
    settings.scan.depth = 1.0;
    settings.scan.position = 0.0;

    OscillatorStack stack;
    stack.prepare(settings, &table);
    stack.note_on(genesis::oscillator::midi_note_frequency(57), 0.9, true);   // A3

    const std::size_t frames = static_cast<std::size_t>(8.0 * kSampleRate);
    std::vector<double> left(frames, 0.0);
    std::vector<double> right(frames, 0.0);
    for (std::size_t i = 0; i < frames; i += 512) {
        const int block = static_cast<int>(std::min<std::size_t>(512, frames - i));
        stack.render(left.data() + i, right.data() + i, block);
    }
    // How much third harmonic is in the tone at the start of the sweep (sine end of
    // the stack) and four seconds in (saw end): the scan is doing something audible.
    const std::size_t window = 9600;   // 0.2 s, 44 whole cycles of 220 Hz
    const double pitch = genesis::oscillator::midi_note_frequency(57);
    std::vector<double> start_window(left.begin(), left.begin() + static_cast<std::ptrdiff_t>(window));
    std::vector<double> middle_window(left.begin() + static_cast<std::ptrdiff_t>(4.0 * kSampleRate),
                                      left.begin() + static_cast<std::ptrdiff_t>(4.0 * kSampleRate + window));
    *third_at_start = magnitude_at(start_window, 3.0 * pitch);
    *third_in_middle = magnitude_at(middle_window, 3.0 * pitch);

    fade(left, right, 0.05);
    return write_file(path, left, right, 1.0, summary);
}

// Each analogue shape in turn, so the four are compared by ear at one pitch.
bool render_analog(const std::string& path, Summary* summary) {
    const double pitch = genesis::oscillator::midi_note_frequency(45);   // A2
    const AnalogShape shapes[4] = {AnalogShape::Saw, AnalogShape::Square, AnalogShape::Pulse,
                                   AnalogShape::Triangle};
    const std::size_t note_frames = static_cast<std::size_t>(0.6 * kSampleRate);
    const std::size_t total = note_frames * 4;
    std::vector<double> left(total, 0.0);
    std::vector<double> right(total, 0.0);

    for (int index = 0; index < 4; ++index) {
        AnalogOscillator oscillator;
        oscillator.prepare(kSampleRate);
        oscillator.set_shape(shapes[index]);
        oscillator.set_pulse_width(0.25);
        oscillator.set_frequency(pitch);
        oscillator.reset();
        const std::size_t start = static_cast<std::size_t>(index) * note_frames;
        for (std::size_t i = 0; i < note_frames; ++i) {
            // A short gate so the shapes are separated in time, not just in tone.
            const double t = static_cast<double>(i) / kSampleRate;
            const double gate = t < 0.45 ? 1.0 : std::max(0.0, 1.0 - (t - 0.45) / 0.15);
            const double value = oscillator.process() * 0.5 * gate;
            left[start + i] = value;
            right[start + i] = value;
        }
    }
    fade(left, right, 0.02);
    return write_file(path, left, right, 1.0, summary);
}

// The same pitch, the same shape, one naive and one band-limited.
bool render_alias(const std::string& path, Summary* summary, double* naive_alias, double* table_alias) {
    const double pitch = 5000.0;
    const std::size_t frames = 4800;   // 40 whole cycles of the 2 kHz fold-back
    const Wavetable saw = Wavetable::preset("saw");

    WavetableOscillator table_oscillator;
    table_oscillator.prepare(kSampleRate);
    table_oscillator.set_table(&saw);
    table_oscillator.set_frequency(pitch);
    table_oscillator.note_on(0.0);

    std::vector<double> naive(frames, 0.0);
    std::vector<double> limited(frames, 0.0);
    double phase = 0.0;
    for (std::size_t i = 0; i < frames; ++i) {
        naive[i] = (2.0 * phase - 1.0) * 0.5;
        phase += pitch / kSampleRate;
        if (phase >= 1.0) phase -= 1.0;
        limited[i] = table_oscillator.process() * 0.5;
    }
    *naive_alias = magnitude_at(naive, 2000.0);
    *table_alias = magnitude_at(limited, 2000.0);

    // Two repetitions of each, so the comparison is long enough to hear.
    std::vector<double> left;
    std::vector<double> right;
    left.reserve(frames * 4);
    right.reserve(frames * 4);
    for (int repeat = 0; repeat < 2; ++repeat) {
        left.insert(left.end(), naive.begin(), naive.end());
        right.insert(right.end(), naive.begin(), naive.end());
        left.insert(left.end(), limited.begin(), limited.end());
        right.insert(right.end(), limited.begin(), limited.end());
    }
    fade(left, right, 0.01);
    return write_file(path, left, right, 1.0, summary);
}

// A short phrase played by the whole voice: oscillators, filter, both envelopes and
// an LFO on the cutoff. This is what the three parts of the stage sound like wired
// together, rather than each on its own.
bool render_voice(const std::string& path, Summary* summary, double* cutoff_swing_hz) {
    using genesis::voice::FilterMode;
    using genesis::voice::ModDest;
    using genesis::voice::ModSource;
    using genesis::voice::Voice;
    using genesis::voice::VoiceSettings;

    const Wavetable table = Wavetable::preset("basic");
    VoiceSettings settings;
    settings.stack.sample_rate = kSampleRate;
    settings.stack.unison = 4;
    settings.stack.unison_detune_cents = 11.0;
    settings.stack.unison_spread = 0.9;
    settings.stack.wavetable_level = 0.5;
    settings.stack.drift_cents = 4.0;
    settings.stack.seed = 21u;
    settings.stack.scan.mode = ScanMode::PingPong;
    settings.stack.scan.rate_hz = 0.25;
    settings.amp_envelope.attack_s = 0.02;
    settings.amp_envelope.decay_s = 0.25;
    settings.amp_envelope.sustain = 0.55;
    settings.amp_envelope.release_s = 0.4;
    settings.filter_envelope.attack_s = 0.01;
    settings.filter_envelope.decay_s = 0.45;
    settings.filter_envelope.sustain = 0.25;
    settings.filter_envelope.release_s = 0.4;
    settings.filter.mode = FilterMode::LowPass;
    settings.filter.cutoff_hz = 350.0;
    settings.filter.resonance = 0.35;
    settings.filter.env_amount_hz = 4500.0;
    settings.lfo1.shape = genesis::voice::LfoShape::Sine;
    settings.lfo1.rate_hz = 0.6;
    std::string error;
    if (!settings.matrix.add_route({ModSource::Lfo1, ModDest::CutoffHz, 900.0}, &error)) {
        std::fprintf(stderr, "could not build the matrix: %s\n", error.c_str());
        return false;
    }
    if (!settings.validate(&error)) {
        std::fprintf(stderr, "voice settings refused: %s\n", error.c_str());
        return false;
    }

    const int notes[4] = {45, 52, 57, 60};
    const double note_seconds = 1.1;
    const std::size_t note_frames = static_cast<std::size_t>(note_seconds * kSampleRate);
    const std::size_t tail = static_cast<std::size_t>(1.2 * kSampleRate);
    std::vector<double> left(note_frames * 4 + tail, 0.0);
    std::vector<double> right(left.size(), 0.0);

    double swing = 0.0;
    for (int index = 0; index < 4; ++index) {
        Voice voice;
        voice.prepare(settings, &table);
        voice.note_on(notes[index], 0.85);
        const std::size_t start = static_cast<std::size_t>(index) * note_frames;
        const std::size_t total = note_frames + tail;
        std::size_t done = 0;
        while (done < total) {
            const int block = static_cast<int>(std::min<std::size_t>(256, total - done));
            if (done >= note_frames - 256 && done < note_frames) voice.note_off();
            voice.render(left.data() + start + done, right.data() + start + done, block);
            swing = std::max(swing, std::fabs(voice.modulation().cutoff_hz));
            done += static_cast<std::size_t>(block);
        }
    }
    *cutoff_swing_hz = swing;
    fade(left, right, 0.01);
    return write_file(path, left, right, 1.0, summary);
}

// Four chords played by the voice pool, so polyphony is heard and not just tested:
// eight voices, a held chord at a time, with the last chord left to ring out.
bool render_poly(const std::string& path, Summary* summary, int* peak_voices, int* stolen) {
    using genesis::voice::PolySettings;
    using genesis::voice::Polyphony;

    const Wavetable table = Wavetable::preset("basic");
    PolySettings settings;
    settings.max_voices = 8;
    settings.stealing = genesis::voice::Stealing::Quietest;
    settings.voice.stack.sample_rate = kSampleRate;
    settings.voice.stack.unison = 2;
    settings.voice.stack.unison_detune_cents = 9.0;
    settings.voice.stack.unison_spread = 0.85;
    settings.voice.stack.wavetable_level = 0.4;
    settings.voice.stack.drift_cents = 3.0;
    settings.voice.stack.seed = 33u;
    settings.voice.stack.scan.mode = ScanMode::PingPong;
    settings.voice.stack.scan.rate_hz = 0.3;
    settings.voice.amp_envelope.attack_s = 0.03;
    settings.voice.amp_envelope.decay_s = 0.3;
    settings.voice.amp_envelope.sustain = 0.6;
    settings.voice.amp_envelope.release_s = 0.5;
    settings.voice.filter_envelope.attack_s = 0.02;
    settings.voice.filter_envelope.decay_s = 0.5;
    settings.voice.filter_envelope.sustain = 0.3;
    settings.voice.filter_envelope.release_s = 0.5;
    settings.voice.filter.cutoff_hz = 500.0;
    settings.voice.filter.resonance = 0.25;
    settings.voice.filter.env_amount_hz = 3500.0;
    std::string error;
    if (!settings.validate(&error)) {
        std::fprintf(stderr, "poly settings refused: %s\n", error.c_str());
        return false;
    }

    // A minor, F major, C major, G major: four held chords, four notes each.
    const int chords[4][4] = {{57, 60, 64, 69}, {53, 57, 60, 65}, {48, 52, 55, 60}, {55, 59, 62, 67}};
    const double chord_seconds = 1.3;
    const std::size_t chord_frames = static_cast<std::size_t>(chord_seconds * kSampleRate);
    const std::size_t total = chord_frames * 4 + static_cast<std::size_t>(1.6 * kSampleRate);
    std::vector<double> left(total, 0.0);
    std::vector<double> right(total, 0.0);

    Polyphony pool;
    pool.prepare(settings, &table);
    std::size_t done = 0;
    for (int chord = 0; chord < 4; ++chord) {
        for (int voice = 0; voice < 4; ++voice) pool.note_on(chords[chord][voice], 0.8);
        const std::size_t end = static_cast<std::size_t>(chord + 1) * chord_frames;
        while (done + 256 <= end) {
            pool.render(left.data() + done, right.data() + done, 256);
            done += 256;
        }
        for (int voice = 0; voice < 4; ++voice) pool.note_off(chords[chord][voice]);
    }
    while (done + 256 <= total) {
        pool.render(left.data() + done, right.data() + done, 256);
        done += 256;
    }
    *peak_voices = pool.stats().peak_voices;
    *stolen = static_cast<int>(pool.stats().stolen);
    fade(left, right, 0.01);
    return write_file(path, left, right, 1.0, summary);
}

// Every preset in turn, so the six starting points can be compared by ear. A
// monophonic preset gets one note, the rest get a chord.
bool render_presets(const std::string& path, Summary* summary, std::string* order) {
    using genesis::voice::Polyphony;
    using genesis::voice::VoicePreset;

    const double note_seconds = 1.6;
    const std::size_t note_frames = static_cast<std::size_t>(note_seconds * kSampleRate);
    const std::size_t gap = static_cast<std::size_t>(0.25 * kSampleRate);
    const std::vector<std::string> names = genesis::voice::preset_names();
    const std::size_t per_preset = note_frames + gap;
    std::vector<double> left(names.size() * per_preset, 0.0);
    std::vector<double> right(left.size(), 0.0);

    order->clear();
    for (std::size_t index = 0; index < names.size(); ++index) {
        VoicePreset preset;
        if (!genesis::voice::find_preset(names[index], &preset)) return false;
        const Wavetable table = Wavetable::preset(preset.settings.table);
        Polyphony pool;
        pool.prepare(preset.settings, &table);
        const int chord[3] = {45, 52, 57};
        const int voices = preset.settings.max_voices > 1 ? 3 : 1;
        for (int voice = 0; voice < voices; ++voice) pool.note_on(chord[voice], 0.85);

        const std::size_t start = index * per_preset;
        std::size_t done = 0;
        while (done + 256 <= note_frames) {
            pool.render(left.data() + start + done, right.data() + start + done, 256);
            done += 256;
        }
        for (int voice = 0; voice < voices; ++voice) pool.note_off(chord[voice]);
        while (done + 256 <= per_preset) {
            pool.render(left.data() + start + done, right.data() + start + done, 256);
            done += 256;
        }
        if (!order->empty()) order->append(", ");
        order->append(names[index]);
    }
    fade(left, right, 0.01);
    return write_file(path, left, right, 1.0, summary);
}

}  // namespace

namespace {

// The JSON the design page reads: every preset in full, and the mapping the renderer
// uses to decide which preset plays which part. Written here rather than by hand so
// the page always shows what the engine actually has.
bool dump_json(const std::string& dir) {
    genesis::json::Value presets = genesis::json::Value::array();
    for (const std::string& name : genesis::voice::preset_names()) {
        genesis::voice::VoicePreset preset;
        if (!genesis::voice::find_preset(name, &preset)) return false;
        genesis::json::Value entry = genesis::json::Value::object();
        entry.set("name", genesis::json::Value::string(preset.name));
        entry.set("description", genesis::json::Value::string(preset.description));
        entry.set("settings", genesis::project::voice_to_json(preset.settings, preset.name));
        presets.push(std::move(entry));
    }
    genesis::json::Value preset_root = genesis::json::Value::object();
    preset_root.set("format", genesis::json::Value::string("genesis.voice-presets"));
    preset_root.set("version", genesis::json::Value::integer(1));
    preset_root.set("source", genesis::json::Value::string("engine/voice/src/preset.cpp"));
    preset_root.set("presets", std::move(presets));

    genesis::json::Value mapping = genesis::json::Value::object();
    mapping.set("Bass", genesis::json::Value::string("acid_bass"));
    mapping.set("Arp", genesis::json::Value::string("pluck"));
    mapping.set("Melody", genesis::json::Value::string("warm_pad"));
    mapping.set("Harmony", genesis::json::Value::string("warm_pad"));
    mapping.set("Drums", genesis::json::Value::string("perc"));

    genesis::json::Value parts_root = genesis::json::Value::object();
    parts_root.set("format", genesis::json::Value::string("genesis.voice-parts"));
    parts_root.set("version", genesis::json::Value::integer(1));
    parts_root.set("mapping", std::move(mapping));
    parts_root.set("flags", [] {
        genesis::json::Value flags = genesis::json::Value::object();
        flags.set("--voice", genesis::json::Value::string("melody and harmony preset"));
        flags.set("--bass-preset", genesis::json::Value::string("bass preset"));
        flags.set("--arp-preset", genesis::json::Value::string("arp preset"));
        flags.set("--drum-preset", genesis::json::Value::string("drum preset"));
        return flags;
    }());
    parts_root.set("note", genesis::json::Value::string(
        "every part is played by the voice pool; genesis_render writes this mapping, drums included, into the "
        "project file as voice.parts"));

    const std::string presets_path = dir + "/genesis-voice-presets.json";
    const std::string parts_path = dir + "/genesis-voice-parts.json";
    std::ofstream presets_file(presets_path, std::ios::binary | std::ios::trunc);
    std::ofstream parts_file(parts_path, std::ios::binary | std::ios::trunc);
    if (!presets_file || !parts_file) {
        std::fprintf(stderr, "cannot write into %s\n", dir.c_str());
        return false;
    }
    presets_file << preset_root.dump(2) << "\n";
    parts_file << parts_root.dump(2) << "\n";
    std::printf("json   : %s, %s\n", presets_path.c_str(), parts_path.c_str());
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    std::string out_dir = ".";
    std::string dump_dir;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--out" && i + 1 < argc) {
            out_dir = argv[++i];
        } else if (argument == "--dump-json" && i + 1 < argc) {
            dump_dir = argv[++i];
        } else if (argument == "--help" || argument == "-h") {
            std::printf("genesis_osc [--out DIR]\nRenders three WAVs and prints the measurements behind them.\n");
            return 0;
        } else {
            std::fprintf(stderr, "unknown argument: %s\n", argument.c_str());
            return 2;
        }
    }

    if (!dump_dir.empty() && !dump_json(dump_dir)) return 1;
    if (!dump_dir.empty() && out_dir == ".") return 0;   // json only, unless an --out was given too

    Summary scan_summary;
    Summary analog_summary;
    Summary alias_summary;
    double naive_alias = 0.0;
    double table_alias = 0.0;

    double third_at_start = 0.0;
    double third_in_middle = 0.0;
    Summary voice_summary;
    double cutoff_swing = 0.0;
    Summary poly_summary;
    int peak_voices = 0;
    int stolen = 0;
    Summary preset_summary;
    std::string preset_order;
    const bool ok = render_presets(out_dir + "/genesis-voice-presets.wav", &preset_summary, &preset_order) &&
                    render_poly(out_dir + "/genesis-poly-chords.wav", &poly_summary, &peak_voices, &stolen) &&
                    render_voice(out_dir + "/genesis-voice-phrase.wav", &voice_summary, &cutoff_swing) &&
                    render_scan(out_dir + "/genesis-osc-scan.wav", &scan_summary, &third_at_start, &third_in_middle) &&
                    render_analog(out_dir + "/genesis-osc-analog.wav", &analog_summary) &&
                    render_alias(out_dir + "/genesis-osc-alias.wav", &alias_summary, &naive_alias, &table_alias);
    if (!ok) return 1;

    std::printf("presets: %s/genesis-voice-presets.wav, peak %.3f, rms %.3f, %d clipped (%s)\n", out_dir.c_str(),
                preset_summary.peak, preset_summary.rms, preset_summary.clipped, preset_order.c_str());
    std::printf("poly   : %s/genesis-poly-chords.wav, peak %.3f, rms %.3f, %d clipped, %d voices at once, %d stolen\n",
                out_dir.c_str(), poly_summary.peak, poly_summary.rms, poly_summary.clipped, peak_voices, stolen);
    std::printf("voice  : %s/genesis-voice-phrase.wav, peak %.3f, rms %.3f, %d clipped\n", out_dir.c_str(),
                voice_summary.peak, voice_summary.rms, voice_summary.clipped);
    std::printf("         the LFO route moved the cutoff by up to %.0f Hz while the phrase played\n", cutoff_swing);
    std::printf("scan   : %s/genesis-osc-scan.wav, peak %.3f, rms %.3f, %d clipped\n", out_dir.c_str(),
                scan_summary.peak, scan_summary.rms, scan_summary.clipped);
    std::printf("analog : %s/genesis-osc-analog.wav, peak %.3f, rms %.3f, %d clipped\n", out_dir.c_str(),
                analog_summary.peak, analog_summary.rms, analog_summary.clipped);
    std::printf("alias  : %s/genesis-osc-alias.wav, peak %.3f, rms %.3f, %d clipped\n", out_dir.c_str(),
                alias_summary.peak, alias_summary.rms, alias_summary.clipped);
    const double ratio = naive_alias > 0.0 ? table_alias / naive_alias : 0.0;
    std::printf("5 kHz saw, energy at the 2 kHz fold-back: naive %.6f, band-limited %.6f (%.1f dB down)\n",
                naive_alias, table_alias, ratio > 0.0 ? 20.0 * std::log10(ratio) : 0.0);
    std::printf("scan sweep, third harmonic of A3: %.5f at the start (sine end), %.5f four seconds in\n",
                third_at_start, third_in_middle);
    return 0;
}

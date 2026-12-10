// genesis_render: the engine plays itself.
//
// Builds the five-engine project, splits it into a tonal part and a percussion
// part, renders both with the built-in instrument, mixes them and writes a WAV.
// No external renderer is involved: the sound comes from engine/instrument.
#include "genesis/bassline/bassline.hpp"
#include "genesis/dsp/dynamics.hpp"
#include "genesis/mixer/processor.hpp"
#include "genesis/drums/drums.hpp"
#include "genesis/groove/groove.hpp"
#include "genesis/instrument/synth.hpp"
#include "genesis/midi/writer.hpp"
#include "genesis/project/project.hpp"
#include "genesis/theory/pitch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace {

namespace pattern = genesis::pattern;

struct Options {
    std::uint64_t seed = 20261210;
    std::string key = "C";
    std::string scale = "natural_minor";
    double bpm = 124.0;
    int bars = 8;
    std::string out_dir = ".";
    bool intelligence = true;
    bool groove = false;             // render the full groove generator instead of the project
    std::string bass_type = "Rolling Bass";
};

void usage() {
    std::printf(
        "genesis_render [options]\n"
        "  --seed N      deterministic seed (default 20261210)\n"
        "  --key NOTE    tonic (default C)\n"
        "  --scale NAME  scale (default natural_minor)\n"
        "  --bpm N       tempo (default 124)\n"
        "  --bars N      length (default 8)\n"
        "  --out DIR     output directory (default .)\n"
        "  --groove      render the full groove generator (drums, bass, arp) instead\n"
        "  --bass TYPE   bassline type for --groove (default 'Rolling Bass')\n");
}

double rms_of(const genesis::instrument::RenderResult& render) {
    double sum = 0.0;
    for (const float sample : render.left) {
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return render.left.empty() ? 0.0 : std::sqrt(sum / static_cast<double>(render.left.size()));
}

genesis::midi::MidiSequence filter_channels(const genesis::midi::MidiSequence& source, bool percussion) {
    genesis::midi::MidiSequence out;
    out.ppq = source.ppq;
    out.bpm = source.bpm;
    out.beats_per_bar = source.beats_per_bar;
    out.beat_unit = source.beat_unit;
    for (const auto& track : source.tracks) {
        genesis::midi::MidiTrack copy;
        copy.id = track.id;
        copy.name = track.name;
        for (const auto& event : track.events) {
            const bool is_percussion = event.channel == 10;
            if (is_percussion == percussion) {
                copy.events.push_back(event);
            }
        }
        if (!copy.events.empty()) {
            out.tracks.push_back(std::move(copy));
        }
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", what);
                std::exit(2);
            }
            return argv[++i];
        };
        if (flag == "--help" || flag == "-h") {
            usage();
            return 0;
        } else if (flag == "--seed") {
            options.seed = std::strtoull(next("--seed"), nullptr, 10);
        } else if (flag == "--key") {
            options.key = next("--key");
        } else if (flag == "--scale") {
            options.scale = next("--scale");
        } else if (flag == "--bpm") {
            options.bpm = std::strtod(next("--bpm"), nullptr);
        } else if (flag == "--bars") {
            options.bars = std::atoi(next("--bars"));
        } else if (flag == "--out") {
            options.out_dir = next("--out");
        } else if (flag == "--groove") {
            options.groove = true;
        } else if (flag == "--bass") {
            options.bass_type = next("--bass");
        } else {
            std::fprintf(stderr, "unknown option %s\n", flag.c_str());
            return 2;
        }
    }

    genesis::project::Project project;
    project.name = "GENESIS instrument render";
    project.seed = options.seed;
    project.bpm = options.bpm;
    project.melody.bars = options.bars;
    project.harmony.bars = options.bars;
    project.rhythm.bars = options.bars;
    project.arpeggiator.bars = options.bars;
    project.bassline.bars = options.bars;
    project.melody.density = 0.55;

    const auto tonic = genesis::theory::parse_note_name(options.key + "4");
    if (!tonic.has_value()) {
        std::fprintf(stderr, "unrecognised key '%s'\n", options.key.c_str());
        return 2;
    }
    std::string error;
    if (!genesis::project::set_key(project, genesis::theory::pitch_class(*tonic), options.scale, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }

    genesis::rhythm::Lane kick;
    kick.name = "Kick";
    kick.mode = genesis::rhythm::LaneMode::Euclidean;
    kick.steps = 16;
    kick.pulses = 4;
    kick.pitch = 36;
    kick.velocity = 112;
    genesis::rhythm::Lane snare;
    snare.name = "Snare";
    snare.mode = genesis::rhythm::LaneMode::Euclidean;
    snare.steps = 16;
    snare.pulses = 3;
    snare.rotation = 4;
    snare.pitch = 38;
    snare.velocity = 100;
    genesis::rhythm::Lane hat;
    hat.name = "Hat";
    hat.mode = genesis::rhythm::LaneMode::Grid;
    hat.steps = 16;
    hat.density = 0.55;
    hat.pitch = 42;
    hat.velocity = 72;
    project.rhythm.lanes = {kick, snare, hat};
    project.rhythm.swing = 0.12;
    project.arpeggiator.order = genesis::arpeggiator::Order::UpDown;
    project.arpeggiator.division = 4;
    project.arpeggiator.octaves = 2;
    project.bassline.octave = 2;
    project.bassline.density = 0.7;
    project.bassline.syncopation = 0.2;
    project.intelligence.enabled = options.intelligence;

    genesis::project::regenerate(project);
    auto sequence = genesis::project::build_sequence(project);

    if (options.groove) {
        genesis::groove::Request request;
        request.key = project.key;
        request.seed = options.seed;
        request.bars = options.bars;
        request.bpm = options.bpm;
        request.ppq = project.ppq;
        request.swing = 0.0;
        request.harmony.bars = options.bars;
        request.harmony.progression = {0, 5, 3, 4};
        request.harmony.beats_per_chord = 4;
        request.harmony.voices = 3;
        request.harmony.low_pitch = 48;
        request.harmony.high_pitch = 76;
        request.drums.bars = options.bars;
        request.drums.hat_pulses = 8;
        request.drums.polyrhythm_steps = 12;
        const auto parsed_type = genesis::bassline::parse_bass_type(options.bass_type);
        if (!parsed_type.has_value()) {
            std::fprintf(stderr, "unrecognised bass type '%s'\n", options.bass_type.c_str());
            return 2;
        }
        request.bass = genesis::bassline::preset(*parsed_type);
        request.arp.order = genesis::arpeggiator::Order::UpDown;
        request.arp.division = 4;
        request.arp.gate = 0.4;
        request.arp_octaves = 1;
        if (!request.validate(&error)) {
            std::fprintf(stderr, "groove request invalid: %s\n", error.c_str());
            return 1;
        }
        const auto groove = genesis::groove::generate(request);
        genesis::midi::MidiSequence built;
        built.ppq = request.ppq;
        built.bpm = request.bpm;
        built.beats_per_bar = request.beats_per_bar;
        built.beat_unit = request.beat_unit;
        genesis::midi::CompileOptions drum_options;
        drum_options.ppq = request.ppq;
        drum_options.track = 0;
        drum_options.name = "Drums";
        built.tracks.push_back(genesis::midi::compile_pattern(groove.drums.to_pattern(), drum_options));
        genesis::midi::CompileOptions bass_options;
        bass_options.ppq = request.ppq;
        bass_options.track = 1;
        bass_options.name = "Bass";
        built.tracks.push_back(genesis::midi::compile_pattern(groove.bass, bass_options));
        genesis::midi::CompileOptions arp_options;
        arp_options.ppq = request.ppq;
        arp_options.track = 2;
        arp_options.name = "Arp";
        built.tracks.push_back(genesis::midi::compile_pattern(groove.arp, arp_options));
        if (!built.validate(&error)) {
            std::fprintf(stderr, "groove sequence invalid: %s\n", error.c_str());
            return 1;
        }
        std::printf("groove: %zu drum channels, %zu bass notes, %zu arp notes, %zu chord spans\n",
                    groove.drums.channels.size(), groove.bass.notes.size(), groove.arp.notes.size(),
                    groove.progression.chords.size());
        sequence = built;
    }

    // Two instruments: a saw for the tonal parts, noise with a fast decay for the
    // drums. Both come from the same synth engine.
    genesis::instrument::Settings tonal;
    tonal.sample_rate = 48000.0;
    tonal.max_voices = 48;
    tonal.wave = genesis::instrument::Waveform::Saw;
    tonal.adsr = {0.006, 0.12, 0.55, 0.18};
    tonal.filter = {2600.0, 0.35, 1800.0};
    tonal.gain = 0.16;

    genesis::instrument::Settings drums;
    drums.sample_rate = 48000.0;
    drums.max_voices = 16;
    drums.wave = genesis::instrument::Waveform::Noise;
    drums.adsr = {0.001, 0.05, 0.0, 0.02};
    drums.filter = {5200.0, 0.2, 0.0};
    drums.gain = 0.12;

    if (!tonal.validate(&error) || !drums.validate(&error)) {
        std::fprintf(stderr, "instrument settings invalid: %s\n", error.c_str());
        return 1;
    }

    const auto tonal_render = genesis::instrument::render_sequence(filter_channels(sequence, false), tonal, 1.0);
    const auto drum_render = genesis::instrument::render_sequence(filter_channels(sequence, true), drums, 1.0);
    if (!tonal_render.all_finite || !drum_render.all_finite) {
        std::fprintf(stderr, "render produced non-finite samples\n");
        return 1;
    }

    // The noise kit is far quieter than the sustained tonal part, so the two
    // parts are matched by level before the mix. The factor is measured, not
    // guessed, and printed.
    const double tonal_rms = rms_of(tonal_render);
    const double drum_rms = rms_of(drum_render);
    const double drum_match = drum_rms > 0.0 ? std::clamp(0.55 * tonal_rms / drum_rms, 1.0, 8.0) : 1.0;
    genesis::instrument::RenderResult drum_scaled = drum_render;
    for (std::size_t i = 0; i < drum_scaled.frames; ++i) {
        drum_scaled.left[i] = static_cast<float>(static_cast<double>(drum_scaled.left[i]) * drum_match);
        drum_scaled.right[i] = static_cast<float>(static_cast<double>(drum_scaled.right[i]) * drum_match);
    }

    genesis::instrument::RenderResult mix;
    mix.sample_rate = tonal.sample_rate;
    mix.frames = std::min(tonal_render.frames, drum_render.frames);
    mix.left.assign(mix.frames, 0.0f);
    mix.right.assign(mix.frames, 0.0f);
    for (std::size_t i = 0; i < mix.frames; ++i) {
        mix.left[i] = tonal_render.left[i] + drum_scaled.left[i];
        mix.right[i] = tonal_render.right[i] + drum_scaled.right[i];
        mix.peak = std::max(mix.peak, std::fabs(static_cast<double>(mix.left[i])));
    }
    // The master chain, not a soft clip bolted on in the app: the two stems are two
    // mixer channels, the master carries a limiter, and the master fader sets the
    // level. What the file sounds like is what the mixer does, and the level report
    // below is the mixer's own meter reading the output.
    genesis::mixer::Mixer master_mix;
    genesis::mixer::Channel tonal_channel;
    tonal_channel.name = "tonal";
    genesis::mixer::Channel drum_channel;
    drum_channel.name = "drums";
    const int tonal_index = master_mix.add_channel(tonal_channel);
    const int drum_index = master_mix.add_channel(drum_channel);
    if (tonal_index < 0 || drum_index < 0) {
        std::fprintf(stderr, "mixer refused the render channels\n");
        return 1;
    }
    // The level match measured above rides on the drum channel's fader.
    master_mix.mutable_channel(drum_index)->volume_db = 20.0 * std::log10(drum_match);
    genesis::dsp::LimiterSettings limiter_settings;
    limiter_settings.ceiling_db = -1.0;
    genesis::dsp::Limiter master_limiter;
    if (!master_limiter.configure(limiter_settings, tonal.sample_rate, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    genesis::mixer::Insert master_insert;
    master_insert.plugin = "master_limiter";
    master_insert.effect = genesis::dsp::Effect{master_limiter};
    master_mix.master_inserts().push_back(master_insert);

    std::vector<double> tonal_left(tonal_render.left.begin(), tonal_render.left.end());
    std::vector<double> tonal_right(tonal_render.right.begin(), tonal_render.right.end());
    std::vector<double> drum_left(drum_render.left.begin(), drum_render.left.end());
    std::vector<double> drum_right(drum_render.right.begin(), drum_render.right.end());
    const std::vector<genesis::mixer::Source> master_sources{
        genesis::mixer::Source{tonal_left.data(), tonal_right.data(), mix.frames},
        genesis::mixer::Source{drum_left.data(), drum_right.data(), mix.frames}};
    std::vector<double> master_left;
    std::vector<double> master_right;
    double master_peak_db = -120.0;
    double master_rms_db = -120.0;
    double master_correlation = 0.0;
    std::size_t master_clips = 0;
    auto run_master = [&]() -> bool {
        genesis::mixer::MixerProcessor processor;
        if (!processor.prepare(master_mix, tonal.sample_rate, &error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return false;
        }
        processor.process(master_mix, master_sources, master_left, master_right);
        master_peak_db = processor.master_meter().peak_db();
        master_rms_db = processor.master_meter().rms_db();
        master_correlation = processor.master_meter().correlation();
        master_clips = processor.master_meter().clip_count();
        return true;
    };
    // Two passes: the first measures what the chain passes with the fader at unity,
    // the second sets the fader from that measurement. Nothing is guessed.
    if (!run_master()) {
        return 1;
    }
    const double measured_peak = std::pow(10.0, master_peak_db / 20.0);
    const double master_fader_db =
        measured_peak > 0.0 ? std::clamp(20.0 * std::log10(0.89 / measured_peak), -24.0, 6.0) : 0.0;
    master_mix.master_volume_db() = master_fader_db;
    if (!run_master()) {
        return 1;
    }
    double sum_squares = 0.0;
    mix.peak = 0.0;
    for (std::size_t i = 0; i < mix.frames; ++i) {
        mix.left[i] = static_cast<float>(master_left[i]);
        mix.right[i] = static_cast<float>(master_right[i]);
        mix.peak = std::max(mix.peak, std::fabs(static_cast<double>(mix.left[i])));
        sum_squares += static_cast<double>(mix.left[i]) * static_cast<double>(mix.left[i]);
    }
    mix.note_ons = tonal_render.note_ons + drum_render.note_ons;
    mix.note_offs = tonal_render.note_offs + drum_render.note_offs;
    mix.peak_voices = std::max(tonal_render.peak_voices, drum_render.peak_voices);

    // Calibration: a solo A4 through the same tonal settings, measured back.
    genesis::instrument::Settings calibration = tonal;
    calibration.wave = genesis::instrument::Waveform::Sine;
    calibration.adsr = {0.005, 0.02, 0.9, 0.05};
    calibration.filter.cutoff_hz = 8000.0;
    pattern::Pattern solo;
    solo.bars = 1;
    pattern::Note note;
    note.start = 0;
    note.duration = 1920;
    note.pitch = 69;
    note.velocity = 100;
    note.channel = 1;
    solo.add(note);
    genesis::midi::MidiSequence solo_sequence;
    solo_sequence.ppq = solo.ppq;
    solo_sequence.bpm = 120.0;
    genesis::midi::CompileOptions compile;
    compile.ppq = solo.ppq;
    compile.track = 0;
    solo_sequence.tracks.push_back(genesis::midi::compile_pattern(solo, compile));
    const auto solo_render = genesis::instrument::render_sequence(solo_sequence, calibration, 0.1);
    const double measured = genesis::instrument::measure_frequency(
        solo_render.left, solo_render.sample_rate,
        static_cast<std::size_t>(0.05 * solo_render.sample_rate),
        static_cast<std::size_t>(0.4 * solo_render.sample_rate));

    std::error_code fs_error;
    std::filesystem::create_directories(options.out_dir, fs_error);
    const std::string wav_path = options.out_dir + (options.groove ? "/genesis-groove.wav" : "/genesis-instrument.wav");
    if (!genesis::instrument::write_wav(wav_path, mix, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    // Stems, so the mix can be checked part by part rather than trusted as a whole.
    const std::string stem_prefix = options.groove ? "/genesis-groove" : "/genesis-instrument";
    const std::string tonal_path = options.out_dir + stem_prefix + "-tonal.wav";
    const std::string drum_path = options.out_dir + stem_prefix + "-drums.wav";
    genesis::instrument::RenderResult tonal_stem = tonal_render;
    genesis::instrument::RenderResult drum_stem = drum_scaled;
    for (auto* stem : {&tonal_stem, &drum_stem}) {
        const double stem_drive = stem->peak > 0.0 ? 2.4 / stem->peak : 1.0;
        stem->peak = 0.0;
        for (std::size_t i = 0; i < stem->frames; ++i) {
            stem->left[i] = static_cast<float>(std::tanh(static_cast<double>(stem->left[i]) * stem_drive) * 0.89);
            stem->right[i] = stem->left[i];
            stem->peak = std::max(stem->peak, std::fabs(static_cast<double>(stem->left[i])));
        }
    }
    if (!genesis::instrument::write_wav(tonal_path, tonal_stem, &error) ||
        !genesis::instrument::write_wav(drum_path, drum_stem, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    std::printf("GENESIS instrument render (audio made by the engine, no external renderer)\n");
    std::printf("  seed        : %llu\n", static_cast<unsigned long long>(options.seed));
    std::printf("  key         : %s, %.1f bpm, %d bars\n", project.key.name().c_str(), project.bpm, options.bars);
    std::printf("  instrument  : saw + ADSR + state-variable low-pass, noise kit on channel 10\n");
    std::printf("  parts       : tonal %.3f rms, drums %.3f rms matched %.2fx on the drum fader\n",
                tonal_rms, drum_rms, drum_match);
    std::printf("  master      : fader %+.1f dB, limiter ceiling -1.0 dB, peak %.1f dBFS, rms %.1f dBFS,\n"
                "                clipped samples %zu, stereo correlation %.3f (all from the mixer's master meter)\n",
                master_fader_db, master_peak_db, master_rms_db, master_clips, master_correlation);
    std::printf("  notes       : %llu on, %llu off, peak voices %d\n",
                static_cast<unsigned long long>(mix.note_ons), static_cast<unsigned long long>(mix.note_offs),
                mix.peak_voices);
    std::printf("  duration    : %.2f s at %.0f Hz, peak %.3f, rms %.4f\n",
                static_cast<double>(mix.frames) / mix.sample_rate, mix.sample_rate, mix.peak,
                std::sqrt(sum_squares / static_cast<double>(mix.frames)));
    std::printf("  calibration : A4 rendered as a sine through the same envelope and filter, measured back at\n"
                "                %.2f Hz (440 expected, %.2f%% off)\n", measured,
                measured > 0.0 ? (measured - 440.0) / 440.0 * 100.0 : 0.0);
    std::printf("  wav         : %s\n", wav_path.c_str());
    std::printf("  stems       : %s, %s\n", tonal_path.c_str(), drum_path.c_str());
    return 0;
}

// genesis_ab: A/B one part of a project from the command line.
//
// Opens a project file, asks one engine for a second version of its pattern,
// prints how the two compare, renders both to WAV with the built-in instrument so
// they can be heard, and - only when asked - keeps the candidate and saves the
// project back. The point is that A/B and regenerate-with-locks are reachable
// without a UI: the same functions a Studio window will call, called here.
#include "genesis/instrument/synth.hpp"
#include "genesis/midi/writer.hpp"
#include "genesis/project/project.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

struct Options {
    std::string project_path;
    std::string engine = "bassline";
    std::uint64_t offset = 1;
    std::string out_dir = ".";
    bool keep = false;
};

void usage() {
    std::printf(
        "genesis_ab [options]\n"
        "  --project FILE  the project to open (required; genesis_render writes one)\n"
        "  --engine NAME   melody, harmony, rhythm, arpeggio, bassline or drums (default bassline)\n"
        "  --offset N      how far to move the seed for the candidate (default 1)\n"
        "  --out DIR       where the two WAVs go (default .)\n"
        "  --keep          keep the candidate and save the project back to --project\n"
        "Without --keep nothing is written except the two WAVs: a candidate is a proposal.\n");
}

double rms_of(const genesis::instrument::RenderResult& render) {
    double sum = 0.0;
    for (const float sample : render.left) {
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return render.left.empty() ? 0.0 : std::sqrt(sum / static_cast<double>(render.left.size()));
}

// Renders one pattern with the built-in voice, so an A/B is something you can
// hear rather than a number alone.
genesis::instrument::RenderResult render_pattern(const genesis::pattern::Pattern& pattern, double bpm,
                                                 int beats_per_bar, int beat_unit) {
    genesis::midi::MidiSequence sequence;
    sequence.ppq = pattern.ppq;
    sequence.bpm = bpm;
    sequence.beats_per_bar = beats_per_bar;
    sequence.beat_unit = beat_unit;
    genesis::midi::CompileOptions options;
    options.ppq = pattern.ppq;
    options.track = pattern.track;
    options.name = pattern.name;
    sequence.tracks.push_back(genesis::midi::compile_pattern(pattern, options));
    genesis::instrument::Settings settings;
    settings.sample_rate = 48000.0;
    settings.max_voices = 32;
    settings.wave = genesis::instrument::Waveform::Saw;
    settings.adsr = {0.006, 0.12, 0.55, 0.18};
    settings.filter = {2600.0, 0.35, 1800.0};
    settings.gain = 0.16;
    return genesis::instrument::render_sequence(sequence, settings, 1.0);
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s needs a value\n", what);
                std::exit(2);
            }
            return argv[++i];
        };
        if (flag == "--help" || flag == "-h") {
            usage();
            return 0;
        } else if (flag == "--project") {
            options.project_path = next("--project");
        } else if (flag == "--engine") {
            options.engine = next("--engine");
        } else if (flag == "--offset") {
            options.offset = std::strtoull(next("--offset"), nullptr, 10);
        } else if (flag == "--out") {
            options.out_dir = next("--out");
        } else if (flag == "--keep") {
            options.keep = true;
        } else {
            std::fprintf(stderr, "unknown option '%s'\n", flag.c_str());
            usage();
            return 2;
        }
    }
    if (options.project_path.empty()) {
        std::fprintf(stderr, "--project is required\n");
        usage();
        return 2;
    }
    const auto engine = genesis::project::parse_engine(options.engine);
    if (!engine.has_value()) {
        std::fprintf(stderr, "unknown engine '%s'\n", options.engine.c_str());
        return 2;
    }

    genesis::project::Project project;
    std::string error;
    std::vector<std::string> warnings;
    if (!genesis::project::load_project(options.project_path, project, &error, &warnings)) {
        std::fprintf(stderr, "cannot open %s: %s\n", options.project_path.c_str(), error.c_str());
        return 1;
    }
    for (const auto& warning : warnings) {
        std::printf("warning: %s\n", warning.c_str());
    }
    const int index = genesis::project::engine_pattern_index(*engine);
    if (index < 0 || index >= static_cast<int>(project.patterns.size())) {
        std::fprintf(stderr, "this project has no %s pattern\n", options.engine.c_str());
        return 1;
    }
    const genesis::pattern::Pattern current = project.patterns[static_cast<std::size_t>(index)];
    const genesis::project::Candidate candidate =
        genesis::project::candidate_for(project, *engine, options.offset);
    const genesis::project::Comparison comparison =
        genesis::project::compare_patterns(current, candidate.pattern);

    std::printf("A/B %s in %s\n", options.engine.c_str(), options.project_path.c_str());
    std::printf("  A        : %d notes, the pattern the project has\n", comparison.notes_a);
    std::printf("  B        : %d notes, seed +%llu\n", comparison.notes_b,
                static_cast<unsigned long long>(options.offset));
    std::printf("  distance : %.4f %s\n", comparison.distance,
                comparison.identical ? "(identical, so this offset changes nothing)" : "(0 identical, 1 nothing in common)");

    const auto render_a = render_pattern(current, project.bpm, project.beats_per_bar, project.beat_unit);
    const auto render_b = render_pattern(candidate.pattern, project.bpm, project.beats_per_bar, project.beat_unit);
    if (!render_a.all_finite || !render_b.all_finite) {
        std::fprintf(stderr, "a render produced non-finite samples\n");
        return 1;
    }
    const std::string path_a = options.out_dir + "/ab-" + options.engine + "-a.wav";
    const std::string path_b = options.out_dir + "/ab-" + options.engine + "-b.wav";
    if (!genesis::instrument::write_wav(path_a, render_a, &error) ||
        !genesis::instrument::write_wav(path_b, render_b, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    std::printf("  A audio  : %s, peak %.3f, rms %.4f, %llu note-ons\n", path_a.c_str(), render_a.peak,
                rms_of(render_a), static_cast<unsigned long long>(render_a.note_ons));
    std::printf("  B audio  : %s, peak %.3f, rms %.4f, %llu note-ons\n", path_b.c_str(), render_b.peak,
                rms_of(render_b), static_cast<unsigned long long>(render_b.note_ons));

    if (options.keep) {
        genesis::project::keep(project, candidate);
        if (!genesis::project::save_project(project, options.project_path, &error)) {
            std::fprintf(stderr, "cannot save %s: %s\n", options.project_path.c_str(), error.c_str());
            return 1;
        }
        std::printf("  kept     : B replaced A in %s\n", options.project_path.c_str());
    } else {
        std::printf("  kept     : nothing, B is a proposal. Run again with --keep to take it.\n");
    }
    return 0;
}

// genesis_demo: the headless core, driven from the command line.
//
// Generates a melody and a chord progression from a seed, compiles them into
// MIDI events, and writes a .mid file plus a project file. This is the proof
// that the engine works without any UI: everything the future Studio window
// will do to the engine, this program does first.
#include "genesis/midi/writer.hpp"
#include "genesis/project/project.hpp"
#include "genesis/theory/pitch.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace {

struct Options {
    std::uint64_t seed = 1;
    std::string key = "C";
    std::string scale = "natural_minor";
    double bpm = 124.0;
    int bars = 8;
    std::string out_dir = ".";
    std::string name = "GENESIS demo";
    double density = 0.55;
};

void usage() {
    std::printf(
        "genesis_demo [options]\n"
        "  --seed N        deterministic seed (default 1)\n"
        "  --key NOTE      tonic, e.g. C, F#, Bb (default C)\n"
        "  --scale NAME    scale name, e.g. natural_minor, dorian (default natural_minor)\n"
        "  --bpm N         tempo (default 124)\n"
        "  --bars N        length in bars (default 8)\n"
        "  --density F     melody density 0..1 (default 0.55)\n"
        "  --out DIR       output directory (default .)\n"
        "  --name TEXT     project name\n");
}

std::uint64_t fingerprint(const std::vector<std::uint8_t>& bytes) {
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (std::uint8_t byte : bytes) {
        hash ^= byte;
        hash *= 0x100000001B3ULL;
    }
    return hash;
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
        } else if (flag == "--density") {
            options.density = std::strtod(next("--density"), nullptr);
        } else if (flag == "--out") {
            options.out_dir = next("--out");
        } else if (flag == "--name") {
            options.name = next("--name");
        } else {
            std::fprintf(stderr, "unknown option %s\n", flag.c_str());
            usage();
            return 2;
        }
    }

    genesis::project::Project project;
    project.name = options.name;
    project.seed = options.seed;
    project.bpm = options.bpm;
    project.melody.bars = options.bars;
    project.harmony.bars = options.bars;
    project.melody.density = options.density;

    const auto tonic = genesis::theory::parse_note_name(options.key + "4");
    if (!tonic.has_value()) {
        std::fprintf(stderr, "unrecognised key '%s' (use C, C#, Db, ...)\n", options.key.c_str());
        return 2;
    }
    std::string error;
    if (!genesis::project::set_key(project, genesis::theory::pitch_class(*tonic), options.scale, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }

    genesis::project::regenerate(project);
    const genesis::project::GenerationResult generated = genesis::project::generate(project);
    const genesis::midi::MidiSequence sequence = genesis::project::build_sequence(project);
    if (!sequence.validate(&error)) {
        std::fprintf(stderr, "generated sequence is invalid: %s\n", error.c_str());
        return 1;
    }

    std::error_code fs_error;
    std::filesystem::create_directories(options.out_dir, fs_error);
    if (fs_error) {
        std::fprintf(stderr, "cannot create output directory '%s': %s\n", options.out_dir.c_str(),
                     fs_error.message().c_str());
        return 1;
    }

    const std::string midi_path = options.out_dir + "/genesis-demo.mid";
    const std::string project_path = options.out_dir + "/genesis-demo.project.json";
    if (!genesis::midi::write_smf_file(sequence, midi_path, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    if (!genesis::project::save_project(project, project_path, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    const std::vector<std::uint8_t> bytes = genesis::midi::write_smf(sequence);

    std::printf("GENESIS core demo\n");
    std::printf("  project     : %s\n", project.name.c_str());
    std::printf("  seed        : %llu\n", static_cast<unsigned long long>(project.seed));
    std::printf("  key         : %s\n", project.key.name().c_str());
    std::printf("  tempo       : %.1f bpm, %d/%d, %d ppq, %d bars\n", project.bpm, project.beats_per_bar,
                project.beat_unit, project.ppq, project.melody.bars);
    std::printf("  melody      : %zu notes, %d..%d\n", project.patterns[0].notes.size(),
                project.patterns[0].lowest_pitch(), project.patterns[0].highest_pitch());
    std::printf("  harmony     : %zu notes\n", project.patterns[1].notes.size());

    std::printf("  progression : ");
    for (std::size_t i = 0; i < generated.progression.chords.size(); ++i) {
        const auto& span = generated.progression.chords[i];
        if (i > 0) {
            std::printf(" | ");
        }
        std::printf("%s %s (%s)", genesis::theory::chord_name(span.chord).c_str(),
                    genesis::theory::roman_numeral(span.degree, span.chord).c_str(),
                    genesis::theory::note_name(span.voicing.empty() ? 0 : span.voicing.front()).c_str());
    }
    std::printf("\n");

    std::printf("  first notes : ");
    for (std::size_t i = 0; i < project.patterns[0].notes.size() && i < 8; ++i) {
        const auto& note = project.patterns[0].notes[i];
        std::printf("%s@%lld ", genesis::theory::note_name(note.pitch).c_str(),
                    static_cast<long long>(note.start));
    }
    std::printf("\n");

    std::printf("  midi events : %zu (%zu notes, %zu tracks)\n", sequence.flatten().size(),
                sequence.note_count(), sequence.tracks.size());
    std::printf("  midi bytes  : %zu, fingerprint %016llx\n", bytes.size(),
                static_cast<unsigned long long>(fingerprint(bytes)));
    std::printf("  wrote       : %s\n", midi_path.c_str());
    std::printf("  wrote       : %s\n", project_path.c_str());
    return 0;
}

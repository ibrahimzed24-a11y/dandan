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
    double swing = 0.12;
    std::string arp_order = "up_down";
    int arp_division = 4;
    int arp_octaves = 2;
    int bass_octave = 2;
    double bass_density = 0.7;
    bool intelligence = false;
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
        "  --swing F       drum swing 0..0.75 (default 0.12)\n"
        "  --arp-order O   up, down, up_down, down_up, random, custom (default up_down)\n"
        "  --arp-div N     arpeggiator notes per beat (default 4)\n"
        "  --arp-octaves N arpeggiator octave span 1..4 (default 2)\n"
        "  --bass-octave N bass register (default 2)\n"
        "  --bass-density F bass density 0..1 (default 0.7)\n"
        "  --intelligence  make strong-beat melody notes agree with the chord under them\n"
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
        } else if (flag == "--swing") {
            options.swing = std::strtod(next("--swing"), nullptr);
        } else if (flag == "--arp-order") {
            options.arp_order = next("--arp-order");
        } else if (flag == "--arp-div") {
            options.arp_division = std::atoi(next("--arp-div"));
        } else if (flag == "--arp-octaves") {
            options.arp_octaves = std::atoi(next("--arp-octaves"));
        } else if (flag == "--bass-octave") {
            options.bass_octave = std::atoi(next("--bass-octave"));
        } else if (flag == "--bass-density") {
            options.bass_density = std::strtod(next("--bass-density"), nullptr);
        } else if (flag == "--intelligence") {
            options.intelligence = true;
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
    project.rhythm.bars = options.bars;
    project.arpeggiator.bars = options.bars;
    project.bassline.bars = options.bars;
    project.melody.density = options.density;

    // A drum kit: kick and snare on Euclidean distributions, hats on a
    // probability grid, all on channel 10.
    project.rhythm.swing = options.swing;
    genesis::rhythm::Lane kick;
    kick.name = "Kick";
    kick.mode = genesis::rhythm::LaneMode::Euclidean;
    kick.steps = 16;
    kick.pulses = 4;
    kick.pitch = 36;
    kick.velocity = 112;
    kick.accent = 0.3;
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
    hat.accent = 0.2;
    hat.ghost_probability = 0.15;
    project.rhythm.lanes = {kick, snare, hat};

    project.arpeggiator.division = options.arp_division;
    project.arpeggiator.octaves = options.arp_octaves;
    project.arpeggiator.gate = 0.45;
    project.arpeggiator.velocity = 80;
    if (const auto order = genesis::arpeggiator::parse_order(options.arp_order)) {
        project.arpeggiator.order = *order;
    } else {
        std::fprintf(stderr, "unrecognised arp order '%s'\n", options.arp_order.c_str());
        return 2;
    }

    project.bassline.octave = options.bass_octave;
    project.bassline.density = options.bass_density;
    project.bassline.division = 2;
    project.bassline.syncopation = 0.2;
    project.bassline.kick_avoidance = true;
    project.intelligence.enabled = options.intelligence;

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
    if (project.patterns.size() >= 5) {
        std::printf("  rhythm      : %zu notes across %zu lanes\n", project.patterns[2].notes.size(),
                    project.rhythm.lanes.size());
        std::printf("  arpeggio    : %zu notes (%s, %d per beat, %d octaves)\n", project.patterns[3].notes.size(),
                    genesis::arpeggiator::order_name(project.arpeggiator.order).c_str(),
                    project.arpeggiator.division, project.arpeggiator.octaves);
        std::printf("  intelligence: %s\n", project.intelligence.enabled ? "on (strong beats must be chord tones)" : "off");
        std::printf("  bass        : %zu notes (%d..%d, kick avoidance %s)\n", project.patterns[4].notes.size(),
                    project.patterns[4].lowest_pitch(), project.patterns[4].highest_pitch(),
                    project.bassline.kick_avoidance ? "on" : "off");
    }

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

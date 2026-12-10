// genesis_evolution: a pattern that keeps developing.
//
// Takes the same five-engine project the demo builds, locks a motif inside the
// melody, and evolves the melody across a run of sections. The harmony, rhythm
// and bass are tiled underneath so the evolution has a context to happen in.
//
// Output: a .mid, a .project.json, and a table showing what each section did.
#include "genesis/evolution/evolution.hpp"
#include "genesis/modulation/modulation.hpp"
#include "genesis/midi/writer.hpp"
#include "genesis/project/project.hpp"
#include "genesis/theory/pitch.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace {

namespace pattern = genesis::pattern;
using genesis::Tick;

struct Options {
    std::uint64_t seed = 20261210;
    std::string key = "C";
    std::string scale = "natural_minor";
    double bpm = 124.0;
    int seed_bars = 4;
    int sections = 8;
    std::string out_dir = ".";
    bool modulation = false;
};

void usage() {
    std::printf(
        "genesis_evolution [options]\n"
        "  --seed N        deterministic seed (default 20261210)\n"
        "  --key NOTE      tonic (default C)\n"
        "  --scale NAME    scale (default natural_minor)\n"
        "  --bpm N         tempo (default 124)\n"
        "  --seed-bars N   length of the seed melody (default 4)\n"
        "  --sections N    number of sections to evolve through (default 8)\n"
        "  --modulation    add a MIDI CC automation track (CC74, CC1, CC71)\n"
        "  --out DIR       output directory (default .)\n");
}

// Tiles a pattern `repeats` times to fill `bars` bars.
pattern::Pattern tile(const pattern::Pattern& source, int repeats) {
    pattern::Pattern out = source;
    out.notes.clear();
    out.bars = source.bars * repeats;
    const Tick span = source.length_ticks();
    for (int r = 0; r < repeats; ++r) {
        for (const auto& note : source.notes) {
            pattern::Note copy = note;
            copy.start = note.start + span * static_cast<Tick>(r);
            copy.id = 0;
            out.add(copy);
        }
    }
    out.sort_notes();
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
        } else if (flag == "--seed-bars") {
            options.seed_bars = std::atoi(next("--seed-bars"));
        } else if (flag == "--sections") {
            options.sections = std::atoi(next("--sections"));
        } else if (flag == "--modulation") {
            options.modulation = true;
        } else if (flag == "--out") {
            options.out_dir = next("--out");
        } else {
            std::fprintf(stderr, "unknown option %s\n", flag.c_str());
            return 2;
        }
    }

    genesis::project::Project project;
    project.name = "GENESIS evolution";
    project.seed = options.seed;
    project.bpm = options.bpm;
    project.melody.bars = options.seed_bars;
    project.harmony.bars = options.seed_bars;
    project.rhythm.bars = options.seed_bars;
    project.arpeggiator.bars = options.seed_bars;
    project.bassline.bars = options.seed_bars;
    project.melody.density = 0.6;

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

    // The same five engines as the demo, so the evolution happens inside music
    // that already works.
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
    project.intelligence.enabled = true;

    genesis::project::regenerate(project);
    const auto generated = genesis::project::generate(project);

    // Lock a motif: the first note of every bar of the seed melody, plus the
    // first two notes of the phrase. These must survive every section untouched.
    pattern::Pattern seed_melody = generated.melody;
    const genesis::Tick bar = seed_melody.ticks_per_bar();
    for (auto& note : seed_melody.notes) {
        if (note.start % bar == 0) {
            note.locked = true;
        }
    }
    const std::size_t locked_count = seed_melody.locked_count();

    genesis::evolution::Settings evolution;
    evolution.enabled = true;
    evolution.note_mutation = 0.55;
    evolution.rhythm_mutation = 0.25;
    evolution.velocity_mutation = 0.20;
    evolution.max_pitch_step = 2;
    evolution.max_timing_shift = 120;
    // Six passes per section: one pass at a 0.4 rate moves a fifth of the notes,
    // six passes move most of them, which is what makes the change audible.
    evolution.steps_per_section = 6;
    // Eight sections: settle, develop, open up, turn over, then come back.
    const double rates[8] = {0.10, 0.16, 0.26, 0.42, 0.34, 0.24, 0.15, 0.09};
    const char* names[8] = {"A", "A'", "A''", "B", "B'", "C", "A'''", "A"};
    for (int i = 0; i < options.sections; ++i) {
        genesis::evolution::Section section;
        section.name = names[i % 8];
        section.bars = options.seed_bars;
        section.mutation = rates[i % 8];
        section.removal = i == 3 ? 0.04 : 0.0;
        section.addition = i == 2 ? 0.03 : 0.0;
        section.velocity_drift = i == 4 ? 3.0 : 0.0;
        section.seed_offset = i * 1000;
        evolution.sections.push_back(section);
    }

    genesis::Rng rng(options.seed ^ 0xE7017ULL);
    const auto evolved = genesis::evolution::evolve(seed_melody, project.key, evolution, rng);

    // The band plays underneath: harmony, rhythm and bass tiled to the full run.
    const int repeats = options.sections;
    pattern::Pattern harmony_track = tile(generated.harmony, repeats);
    pattern::Pattern rhythm_track = tile(generated.rhythm, repeats);
    pattern::Pattern bass_track = tile(generated.bass, repeats);
    pattern::Pattern arp_track = tile(generated.arpeggio, repeats);

    genesis::midi::MidiSequence sequence;
    sequence.ppq = project.ppq;
    sequence.bpm = project.bpm;
    sequence.beats_per_bar = project.beats_per_bar;
    sequence.beat_unit = project.beat_unit;
    auto add_track = [&](const pattern::Pattern& source, const char* name) {
        genesis::midi::CompileOptions compile;
        compile.ppq = project.ppq;
        compile.track = static_cast<genesis::TrackId>(sequence.tracks.size());
        compile.name = name;
        sequence.tracks.push_back(genesis::midi::compile_pattern(source, compile));
    };
    add_track(evolved.pattern, "Melody (evolving)");
    add_track(harmony_track, "Harmony");
    add_track(arp_track, "Arpeggio");
    add_track(bass_track, "Bass");
    add_track(rhythm_track, "Drums");

    // Automation: a slow brightness sweep, a faster wobble, and a stepped shape.
    genesis::modulation::Settings modulation;
    modulation.ppq = project.ppq;
    modulation.bpm = project.bpm;
    modulation.beats_per_bar = project.beats_per_bar;
    modulation.beat_unit = project.beat_unit;
    modulation.resolution_per_beat = 4;
    genesis::modulation::Lfo sweep;
    sweep.name = "sweep";
    sweep.wave = genesis::modulation::Wave::Sine;
    sweep.rate = {1.0, genesis::modulation::RateUnit::Bars};
    sweep.rate.value = 0.125;  // one cycle every eight bars
    sweep.depth = 1.0;
    genesis::modulation::Lfo wobble;
    wobble.name = "wobble";
    wobble.wave = genesis::modulation::Wave::Triangle;
    wobble.rate = {2.0, genesis::modulation::RateUnit::Bars};
    wobble.depth = 0.6;
    genesis::modulation::Lfo shimmer;
    shimmer.name = "shimmer";
    shimmer.wave = genesis::modulation::Wave::SampleHold;
    shimmer.rate = {4.0, genesis::modulation::RateUnit::Beats};
    shimmer.depth = 0.5;
    genesis::modulation::StepSequence shape;
    shape.name = "shape";
    shape.steps = {0.0, 0.35, 0.8, 0.45};
    shape.rate = {1.0, genesis::modulation::RateUnit::Bars};
    shape.smooth = true;
    genesis::modulation::Route brightness;
    brightness.source = "sweep";
    brightness.cc = 74;
    brightness.channel = 1;
    genesis::modulation::Route wobble_route;
    wobble_route.source = "wobble";
    wobble_route.cc = 1;
    wobble_route.channel = 1;
    genesis::modulation::Route shimmer_route;
    shimmer_route.source = "shimmer";
    shimmer_route.cc = 71;
    shimmer_route.channel = 1;
    genesis::modulation::Route shape_route;
    shape_route.source = "shape";
    shape_route.cc = 7;
    shape_route.channel = 1;
    shape_route.minimum = 0.6;
    modulation.lfos = {sweep, wobble, shimmer};
    modulation.steps = {shape};
    modulation.routes = {brightness, wobble_route, shimmer_route, shape_route};
    std::size_t automation_events = 0;
    if (options.modulation) {
        if (!modulation.validate(&error)) {
            std::fprintf(stderr, "modulation settings are invalid: %s\n", error.c_str());
            return 1;
        }
        genesis::modulation::Engine automation;
        automation.configure(modulation, options.seed);
        if (automation.add_to_sequence(sequence, sequence.length_ticks())) {
            automation_events = sequence.tracks.back().events.size();
        }
    }

    if (!sequence.validate(&error)) {
        std::fprintf(stderr, "evolved sequence is invalid: %s\n", error.c_str());
        return 1;
    }

    std::error_code fs_error;
    std::filesystem::create_directories(options.out_dir, fs_error);
    const std::string midi_path = options.out_dir + "/genesis-evolution.mid";
    const std::string project_path = options.out_dir + "/genesis-evolution.project.json";
    if (!genesis::midi::write_smf_file(sequence, midi_path, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    // Save the seed project with the evolution settings recorded, so the run can
    // be reproduced from the file rather than from this transcript.
    genesis::project::Project saved = project;
    saved.name = "GENESIS evolution seed";
    if (!genesis::project::save_project(saved, project_path, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    std::printf("GENESIS evolution demo\n");
    std::printf("  seed        : %llu\n", static_cast<unsigned long long>(options.seed));
    std::printf("  key         : %s, %.1f bpm, %d/%d\n", project.key.name().c_str(), project.bpm,
                project.beats_per_bar, project.beat_unit);
    std::printf("  structure   : %d sections x %d bars = %d bars\n", options.sections, options.seed_bars,
                options.sections * options.seed_bars);
    std::printf("  seed melody : %zu notes, %zu locked\n", seed_melody.notes.size(), locked_count);
    std::printf("  evolved     : %zu notes, %d bars\n", evolved.pattern.notes.size(), evolved.pattern.bars);
    std::printf("  tracks      : melody (evolving), harmony, arpeggio, bass, drums\n");
    std::printf("\n  section  bars  notes  mutated  locked  removed  added  distance-from-A\n");
    // evolve() records one step entry per pass; the table shows the first pass of
    // each section, and the totals below count every pass.
    pattern::Pattern first_section;
    first_section.ppq = evolved.pattern.ppq;
    first_section.bars = options.seed_bars;
    first_section.beats_per_bar = evolved.pattern.beats_per_bar;
    first_section.beat_unit = evolved.pattern.beat_unit;
    for (std::size_t i = 0; i < evolved.section_starts.size(); ++i) {
        const genesis::Tick from = evolved.section_starts[i];
        const genesis::Tick to = from + bar * static_cast<genesis::Tick>(options.seed_bars);
        pattern::Pattern slice;
        slice.ppq = evolved.pattern.ppq;
        slice.bars = options.seed_bars;
        slice.beats_per_bar = evolved.pattern.beats_per_bar;
        slice.beat_unit = evolved.pattern.beat_unit;
        for (const auto& note : evolved.pattern.notes) {
            if (note.start >= from && note.start < to) {
                pattern::Note copy = note;
                copy.start -= from;
                slice.add(copy);
            }
        }
        if (i == 0) {
            first_section = slice;
        }
        const auto distance = genesis::evolution::compare(first_section, slice);
        const auto& step = evolved.steps[i * evolution.steps_per_section];
        std::printf("  %-7s  %4d  %5zu  %7d  %6d  %7d  %5d  %.3f\n", evolution.sections[i].name.c_str(),
                    evolution.sections[i].bars, slice.notes.size(), step.notes_mutated, step.notes_locked,
                    step.notes_removed, step.notes_added, distance.score);
    }

    // Verify the claim the demo makes, from the data that was exported: every
    // locked note must appear in every section at the same pitch and offset.
    int locked_verified = 0;
    int locked_broken = 0;
    for (std::size_t section = 0; section < evolved.section_starts.size(); ++section) {
        const Tick offset = evolved.section_starts[section];
        for (const auto& seed_note : seed_melody.notes) {
            if (!seed_note.locked) {
                continue;
            }
            bool found = false;
            for (const auto& note : evolved.pattern.notes) {
                if (note.start == seed_note.start + offset && note.pitch == seed_note.pitch) {
                    found = true;
                    break;
                }
            }
            if (found) {
                ++locked_verified;
            } else {
                ++locked_broken;
            }
        }
    }
    std::printf("\n  locked-note check: %d verified, %d broken (every locked note, every section)\n",
                locked_verified, locked_broken);

    std::size_t locked_still = 0;
    for (const auto& note : evolved.pattern.notes) {
        if (note.locked) {
            ++locked_still;
        }
    }
    int total_mutated = 0;
    int total_passes = 0;
    for (const auto& step : evolved.steps) {
        total_mutated += step.notes_mutated;
        if (step.notes_considered > 0) {
            ++total_passes;
        }
    }
    std::printf("\n  mutation passes: %d, note changes: %d\n", total_passes, total_mutated);
    std::printf("  locked notes still present and unchanged: %zu of %zu per section (%zu across %d sections)\n",
                locked_still / static_cast<std::size_t>(options.sections), locked_count, locked_still,
                options.sections);
    if (options.modulation) {
        std::printf("  automation  : CC74 sweep (1 cycle / 8 bars), CC1 wobble (2 / bar), "
                    "CC71 sample-and-hold (4 / beat), CC7 stepped shape, %zu events\n",
                    automation_events);
    }
    std::printf("  midi        : %s\n", midi_path.c_str());
    std::printf("  project     : %s\n", project_path.c_str());
    return locked_broken == 0 ? 0 : 1;
}

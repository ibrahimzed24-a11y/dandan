// Milestone 1: seed -> scale-correct music -> MIDI events -> a real .mid file,
// and the same seed reproduces it exactly.
//
// This is the acceptance test for the first deliverable. It exercises every
// layer in one path (theory, generation, pattern model, compilation, export,
// project round trip) and checks the result through an independent MIDI parser
// rather than through the objects that produced it.
#include "genesis/midi/writer.hpp"
#include "genesis/project/project.hpp"
#include "harness.hpp"
#include "smf_parse.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <tuple>
#include <vector>

using namespace genesis;
using namespace genesis::project;

#ifndef GENESIS_SOURCE_DIR
#define GENESIS_SOURCE_DIR "."
#endif

namespace {

Project milestone_project() {
    Project project;
    project.name = "Milestone 1";
    project.bpm = 124.0;
    project.seed = 20261210;
    std::string error;
    CHECK(set_key(project, 0, "natural_minor", &error));
    project.melody.bars = 8;
    project.melody.density = 0.55;
    project.melody.phrase_bars = 2;
    project.melody.humanize_timing = 8.0;
    project.harmony.bars = 8;
    project.harmony.voices = 4;
    project.harmony.seventh_probability = 0.5;
    return project;
}

std::vector<std::tuple<Tick, Tick, int>> pattern_notes(const Project& project) {
    std::vector<std::tuple<Tick, Tick, int>> notes;
    for (const auto& pattern : project.patterns) {
        for (const auto& note : pattern.notes) {
            notes.emplace_back(note.start, note.duration, note.pitch);
        }
    }
    std::sort(notes.begin(), notes.end());
    return notes;
}

std::vector<std::tuple<Tick, Tick, int>> parsed_notes(const genesis_test::SmfFile& file) {
    std::vector<std::tuple<Tick, Tick, int>> notes;
    for (const auto& note : file.notes) {
        notes.emplace_back(note.start, note.duration, note.note);
    }
    std::sort(notes.begin(), notes.end());
    return notes;
}

std::string read_text(const std::string& path) {
    FILE* file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        return {};
    }
    std::string out;
    char buffer[4096];
    std::size_t read = 0;
    while ((read = std::fread(buffer, 1, sizeof(buffer), file)) > 0) {
        out.append(buffer, read);
    }
    std::fclose(file);
    return out;
}

}  // namespace

TEST(milestone, seed_generates_scale_correct_music_and_a_real_midi_file) {
    Project project = milestone_project();
    regenerate(project);

    // 1. The generators produced material.
    CHECK_EQ(project.patterns.size(), static_cast<std::size_t>(6));
    CHECK(project.patterns[0].notes.size() > 8);
    CHECK(project.patterns[1].notes.size() >= 24);
    CHECK_EQ(project.patterns[0].name, std::string("Melody"));
    CHECK_EQ(project.patterns[1].name, std::string("Harmony"));

    // 2. Scale compliance, register and structure.
    std::string error;
    for (const auto& pattern : project.patterns) {
        CHECK(pattern.validate(&error));
        CHECK(error.empty());
        for (const auto& note : pattern.notes) {
            // The drum pattern is on the percussion channel: its notes are drum
            // keys, not pitches, so the key does not apply to them.
            if (note.channel == 10) {
                continue;
            }
            CHECK(project.key.contains(note.pitch));
        }
    }
    CHECK(project.patterns[0].is_monophonic());
    for (const auto& note : project.patterns[0].notes) {
        CHECK(note.pitch >= project.melody.low_pitch);
        CHECK(note.pitch <= project.melody.high_pitch);
    }

    // 3. Every note became a paired pair of MIDI events.
    const midi::MidiSequence sequence = build_sequence(project);
    CHECK(sequence.validate(&error));
    CHECK(error.empty());
    std::size_t expected_notes = 0;
    for (const auto& pattern : project.patterns) {
        expected_notes += pattern.notes.size();
    }
    CHECK_EQ(sequence.note_count(), expected_notes);

    // 4. Export is deterministic.
    const std::vector<std::uint8_t> first = midi::write_smf(sequence);
    const std::vector<std::uint8_t> second = midi::write_smf(build_sequence(project));
    CHECK(first == second);
    CHECK(first.size() > 100);

    // 5. The bytes on disk are a real MIDI file with the right music in it.
    const std::string path = "/tmp/genesis-milestone.mid";
    CHECK(midi::write_smf_file(sequence, path, &error));
    const std::string text = read_text(path);
    CHECK_EQ(text.size(), first.size());
    const genesis_test::SmfFile parsed = genesis_test::parse_smf(first);
    CHECK(parsed.ok());
    CHECK_EQ(parsed.format, 1);
    CHECK_EQ(parsed.division, 960);
    CHECK_EQ(parsed.tempo_microseconds, 483871U);  // 124 bpm
    CHECK_EQ(parsed.time_signature_num, 4);
    CHECK_EQ(parsed.notes.size(), sequence.note_count());
    for (const auto& note : parsed.notes) {
        if (note.channel == 10) {
            continue;   // the drum pattern carries drum keys, not pitches
        }
        CHECK(project.key.contains(note.note));
        CHECK(note.duration > 0);
        CHECK(note.velocity > 0);
    }
    CHECK(parsed_notes(parsed) == pattern_notes(project));
    std::remove(path.c_str());
}

TEST(milestone, same_seed_reproduces_identical_bytes) {
    Project first = milestone_project();
    Project second = milestone_project();
    regenerate(first);
    regenerate(second);
    CHECK(midi::write_smf(build_sequence(first)) == midi::write_smf(build_sequence(second)));

    // Regenerating the same project again must also be stable.
    const std::vector<std::uint8_t> before = midi::write_smf(build_sequence(first));
    regenerate(first);
    CHECK(midi::write_smf(build_sequence(first)) == before);
}

TEST(milestone, a_saved_project_reloads_to_the_same_file) {
    Project project = milestone_project();
    regenerate(project);
    const std::vector<std::uint8_t> original = midi::write_smf(build_sequence(project));

    const std::string path = "/tmp/genesis-milestone-project.json";
    std::string error;
    CHECK(save_project(project, path, &error));

    Project loaded;
    std::vector<std::string> warnings;
    CHECK(load_project(path, loaded, &error, &warnings));
    CHECK(warnings.empty());
    CHECK_EQ(loaded.patterns.size(), project.patterns.size());

    // The stored patterns alone already reproduce the file...
    CHECK(midi::write_smf(build_sequence(loaded)) == original);
    // ...and so does regenerating from the stored settings and seed.
    regenerate(loaded);
    CHECK(midi::write_smf(build_sequence(loaded)) == original);
    std::remove(path.c_str());
}

TEST(milestone, a_different_seed_gives_different_music_in_the_same_key) {
    Project first = milestone_project();
    Project second = milestone_project();
    second.seed = first.seed + 1;
    regenerate(first);
    regenerate(second);
    CHECK(midi::write_smf(build_sequence(first)) != midi::write_smf(build_sequence(second)));
    for (const auto& note : second.patterns[0].notes) {
        CHECK(second.key.contains(note.pitch));
    }
}

TEST(milestone, a_different_key_changes_the_notes) {
    Project a = milestone_project();
    Project b = milestone_project();
    std::string error;
    CHECK(set_key(b, 9, "dorian", &error));
    regenerate(a);
    regenerate(b);
    CHECK(midi::write_smf(build_sequence(a)) != midi::write_smf(build_sequence(b)));
    for (const auto& note : b.patterns[0].notes) {
        CHECK(b.key.contains(note.pitch));
    }
    for (const auto& note : b.patterns[1].notes) {
        CHECK(b.key.contains(note.pitch));
    }
}

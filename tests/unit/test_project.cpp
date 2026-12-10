#include "genesis/project/project.hpp"
#include "harness.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::project;

namespace {

Project make_project() {
    Project project;
    project.name = "Test piece";
    project.bpm = 124.0;
    project.seed = 20261210;
    std::string error;
    CHECK(set_key(project, 0, "natural_minor", &error));
    project.melody.bars = 4;
    project.harmony.bars = 4;
    return project;
}

std::string temp_path(const char* name) {
    return std::string("/tmp/genesis-test-") + name;
}

}  // namespace

TEST(project, set_key_validates_scale_name) {
    Project project;
    std::string error;
    CHECK(set_key(project, 2, "dorian", &error));
    CHECK_EQ(project.key.scale.name, std::string("dorian"));
    CHECK_EQ(project.key.tonic_pc, 2);
    CHECK(!set_key(project, 0, "klingon", &error));
    CHECK(!error.empty());
}

TEST(project, json_round_trip_is_byte_identical) {
    Project project = make_project();
    regenerate(project);
    const std::string first = to_json(project);

    Project loaded;
    std::string error;
    CHECK(from_json(first, loaded, &error));
    CHECK(error.empty());
    const std::string second = to_json(loaded);
    CHECK_EQ(second, first);
    CHECK_EQ(loaded.name, project.name);
    CHECK_EQ(loaded.seed, project.seed);
    CHECK_NEAR(loaded.bpm, project.bpm, 1e-9);
    CHECK_EQ(loaded.patterns.size(), project.patterns.size());
    CHECK_EQ(loaded.patterns[0].notes.size(), project.patterns[0].notes.size());
    CHECK_EQ(loaded.patterns[0].notes[0].pitch, project.patterns[0].notes[0].pitch);
}

TEST(project, large_seed_survives_round_trip) {
    Project project = make_project();
    project.seed = 18446744073709551615ULL;
    Project loaded;
    std::string error;
    CHECK(from_json(to_json(project), loaded, &error));
    CHECK_EQ(loaded.seed, 18446744073709551615ULL);
}

TEST(project, regeneration_is_deterministic) {
    Project a = make_project();
    Project b = make_project();
    regenerate(a);
    regenerate(b);
    CHECK_EQ(a.patterns.size(), static_cast<std::size_t>(5));
    CHECK_EQ(a.patterns[0].notes.size(), b.patterns[0].notes.size());
    CHECK_EQ(a.patterns[1].notes.size(), b.patterns[1].notes.size());
    for (std::size_t i = 0; i < a.patterns[0].notes.size(); ++i) {
        CHECK_EQ(a.patterns[0].notes[i].start, b.patterns[0].notes[i].start);
        CHECK_EQ(a.patterns[0].notes[i].pitch, b.patterns[0].notes[i].pitch);
        CHECK_EQ(a.patterns[0].notes[i].velocity, b.patterns[0].notes[i].velocity);
    }
}

TEST(project, different_seed_gives_different_music) {
    Project a = make_project();
    Project b = make_project();
    b.seed = a.seed + 1;
    regenerate(a);
    regenerate(b);
    bool differs = a.patterns[0].notes.size() != b.patterns[0].notes.size();
    for (std::size_t i = 0; !differs && i < a.patterns[0].notes.size(); ++i) {
        differs = a.patterns[0].notes[i].pitch != b.patterns[0].notes[i].pitch ||
                  a.patterns[0].notes[i].start != b.patterns[0].notes[i].start;
    }
    CHECK(differs);
}

TEST(project, save_load_and_regenerate_reproduces_midi) {
    Project project = make_project();
    regenerate(project);

    const std::string path = temp_path("project.json");
    std::string error;
    CHECK(save_project(project, path, &error));

    Project loaded;
    std::vector<std::string> warnings;
    CHECK(load_project(path, loaded, &error, &warnings));
    CHECK(warnings.empty());

    regenerate(loaded);
    CHECK_EQ(loaded.patterns[0].notes.size(), project.patterns[0].notes.size());
    for (std::size_t i = 0; i < project.patterns[0].notes.size(); ++i) {
        CHECK_EQ(loaded.patterns[0].notes[i].start, project.patterns[0].notes[i].start);
        CHECK_EQ(loaded.patterns[0].notes[i].pitch, project.patterns[0].notes[i].pitch);
    }
    std::remove(path.c_str());
}

TEST(project, refuses_a_newer_version) {
    Project project = make_project();
    std::string text = to_json(project);
    const std::string from = "\"version\": 1";
    const std::string to = "\"version\": 99";
    const std::size_t position = text.find(from);
    CHECK(position != std::string::npos);
    text.replace(position, from.size(), to);

    Project loaded;
    std::string error;
    CHECK(!from_json(text, loaded, &error));
    CHECK(error.find("99") != std::string::npos);
    CHECK(error.find("newer") != std::string::npos);
}

TEST(project, refuses_a_foreign_file) {
    Project loaded;
    std::string error;
    CHECK(!from_json("{\"hello\": 1}", loaded, &error));
    CHECK(error.find("format") != std::string::npos);

    error.clear();
    CHECK(!from_json("not json at all", loaded, &error));
    CHECK(!error.empty());
}

TEST(project, reports_unknown_keys_as_warnings) {
    Project project = make_project();
    std::string text = to_json(project);
    const std::size_t brace = text.find('{');
    CHECK(brace != std::string::npos);
    text.insert(brace + 1, "\n  \"future_field\": 7,");

    Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(from_json(text, loaded, &error, &warnings));
    CHECK_EQ(warnings.size(), static_cast<std::size_t>(1));
    CHECK(warnings[0].find("future_field") != std::string::npos);
}

TEST(project, locked_notes_survive_regeneration) {
    Project project = make_project();
    regenerate(project);
    CHECK(!project.patterns[0].notes.empty());

    // Lock the first two melody notes, then regenerate with a different seed.
    const Tick locked_start = project.patterns[0].notes[0].start;
    const int locked_pitch = project.patterns[0].notes[0].pitch;
    project.patterns[0].notes[0].locked = true;
    const Tick second_start = project.patterns[0].notes[1].start;
    const int second_pitch = project.patterns[0].notes[1].pitch;
    project.patterns[0].notes[1].locked = true;

    project.seed = project.seed + 999;
    regenerate(project);

    bool found_first = false;
    bool found_second = false;
    for (const auto& note : project.patterns[0].notes) {
        if (note.start == locked_start && note.pitch == locked_pitch && note.locked) {
            found_first = true;
        }
        if (note.start == second_start && note.pitch == second_pitch && note.locked) {
            found_second = true;
        }
    }
    CHECK(found_first);
    CHECK(found_second);
    std::string error;
    CHECK(project.patterns[0].validate(&error));
}

TEST(project, build_sequence_matches_patterns) {
    Project project = make_project();
    regenerate(project);
    const midi::MidiSequence sequence = build_sequence(project);
    CHECK_EQ(sequence.tracks.size(), project.patterns.size());
    CHECK_EQ(sequence.ppq, project.ppq);
    CHECK_NEAR(sequence.bpm, project.bpm, 1e-9);

    std::size_t expected = 0;
    for (const auto& pattern : project.patterns) {
        expected += pattern.notes.size();
    }
    CHECK_EQ(sequence.note_count(), expected);
    std::string error;
    CHECK(sequence.validate(&error));
    CHECK(error.empty());
    CHECK_EQ(sequence.length_ticks(), project.patterns[0].length_ticks());
}

TEST(project, generation_ignores_melody_settings_for_harmony) {
    Project a = make_project();
    Project b = make_project();
    b.melody.density = 0.95;
    b.melody.contour = melody::Contour::Descending;
    regenerate(a);
    regenerate(b);
    CHECK_EQ(a.patterns[1].notes.size(), b.patterns[1].notes.size());
    for (std::size_t i = 0; i < a.patterns[1].notes.size(); ++i) {
        CHECK_EQ(a.patterns[1].notes[i].pitch, b.patterns[1].notes[i].pitch);
        CHECK_EQ(a.patterns[1].notes[i].start, b.patterns[1].notes[i].start);
    }
}

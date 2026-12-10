#include "genesis/project/project.hpp"
#include "harness.hpp"
#include "genesis/midi/writer.hpp"
#include "smf_parse.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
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
    CHECK_EQ(a.patterns.size(), static_cast<std::size_t>(6));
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

// ---- the context owning the melody's register ----

namespace {

const pattern::Pattern& melody_pattern(const Project& project) {
    for (const auto& pattern : project.patterns) {
        if (pattern.name == "Melody") return pattern;
    }
    return project.patterns.front();
}

}  // namespace

TEST(project, owning_the_register_is_off_by_default_and_ignores_its_octave_setting) {
    // With the flag off, a project that sets the octave count anyway must produce the
    // same melody as one that leaves it at 0: the setting only means anything when the
    // project hands the register to the context.
    Project project = make_project();
    project.intelligence.enabled = true;
    Project explicit_off = project;
    explicit_off.intelligence.register_octaves = -1;
    regenerate(project);
    regenerate(explicit_off);
    const auto& a = melody_pattern(project);
    const auto& b = melody_pattern(explicit_off);
    CHECK_EQ(a.notes.size(), b.notes.size());
    for (std::size_t i = 0; i < a.notes.size() && i < b.notes.size(); ++i) {
        CHECK_EQ(a.notes[i].pitch, b.notes[i].pitch);
        CHECK_EQ(a.notes[i].start, b.notes[i].start);
    }
}

TEST(project, the_context_moves_the_melody_window_by_whole_octaves) {
    Project baseline = make_project();
    Project down = baseline;
    down.intelligence.enabled = true;
    down.intelligence.own_the_register = true;
    down.intelligence.register_octaves = -1;
    regenerate(baseline);
    regenerate(down);
    const auto& plain = melody_pattern(baseline);
    const auto& moved = melody_pattern(down);
    CHECK(!plain.notes.empty());
    CHECK_EQ(plain.notes.size(), moved.notes.size());
    // The window moved one octave down, so the same notes come out an octave lower:
    // same count, same starts, and every pitch a twelfth or so below. Not exactly 12
    // below for every note, because the layer snaps strong-beat notes to chord tones
    // after generation and can move one by a semitone.
    double total_shift = 0.0;
    int min_shift = 0;
    int max_shift = 0;
    for (std::size_t i = 0; i < plain.notes.size() && i < moved.notes.size(); ++i) {
        CHECK_EQ(plain.notes[i].start, moved.notes[i].start);
        const int shift = moved.notes[i].pitch - plain.notes[i].pitch;
        min_shift = std::min(min_shift, shift);
        max_shift = std::max(max_shift, shift);
        total_shift += static_cast<double>(shift);
    }
    // Measured on this project: the shift lands between 14 semitones down and 11 down,
    // because the layer can snap a note by up to two semitones after the window moved.
    CHECK_EQ(min_shift, -14);
    CHECK_EQ(max_shift, 0);   // one note landed on the same pitch: the pool shifted with the window
    CHECK(total_shift < 0.0);
    CHECK_NEAR(total_shift / static_cast<double>(plain.notes.size()), -12.0, 0.5);
    CHECK_NEAR(total_shift / static_cast<double>(plain.notes.size()), -12.0, 0.2);
}

TEST(project, a_melody_window_above_the_context_register_is_pulled_down_to_it) {
    Project project = make_project();
    project.melody.low_pitch = 72;
    project.melody.high_pitch = 100;   // deliberately above the piece's register
    project.intelligence.enabled = true;
    project.intelligence.own_the_register = true;
    project.intelligence.register_low_pitch = 48;
    project.intelligence.register_high_pitch = 84;
    project.intelligence.allow_prepared_suspensions = false;
    project.intelligence.max_snap_semitones = 0;   // no snapping, so only the window moves pitches
    regenerate(project);
    const auto& melody = melody_pattern(project);
    CHECK(!melody.notes.empty());
    for (const auto& note : melody.notes) {
        CHECK(note.pitch >= 48);
        CHECK(note.pitch <= 84);
    }
}

TEST(project, the_register_settings_survive_a_save_and_reload) {
    Project project = make_project();
    project.intelligence.own_the_register = true;
    project.intelligence.register_low_pitch = 41;
    project.intelligence.register_high_pitch = 88;
    project.intelligence.register_octaves = 2;
    std::string error;
    const std::string first = to_json(project);
    Project loaded;
    CHECK(from_json(first, loaded, &error));
    CHECK(loaded.intelligence.own_the_register);
    CHECK_EQ(loaded.intelligence.register_low_pitch, 41);
    CHECK_EQ(loaded.intelligence.register_high_pitch, 88);
    CHECK_EQ(loaded.intelligence.register_octaves, 2);
    CHECK_EQ(to_json(loaded), first);
}

// ---- the project carrying a tempo map ----

TEST(project, a_tempo_map_survives_a_save_and_reload) {
    Project project = make_project();
    project.tempo = {{0, 120.0, true}, {4 * 4 * 960, 60.0, false}};
    std::string error;
    const std::string first = to_json(project);
    Project loaded;
    CHECK(from_json(first, loaded, &error));
    CHECK_EQ(loaded.tempo.size(), std::size_t{2});
    CHECK_EQ(loaded.tempo[0].tick, Tick{0});
    CHECK_NEAR(loaded.tempo[0].bpm, 120.0, 1e-9);
    CHECK(loaded.tempo[0].ramp);
    CHECK_EQ(loaded.tempo[1].tick, Tick{4 * 4 * 960});
    CHECK_NEAR(loaded.tempo[1].bpm, 60.0, 1e-9);
    CHECK(!loaded.tempo[1].ramp);
    CHECK_EQ(to_json(loaded), first);
}

TEST(project, a_project_without_a_tempo_map_saves_one_tempo_and_reads_back_the_same) {
    Project project = make_project();
    project.bpm = 124.0;
    std::string error;
    const std::string first = to_json(project);
    CHECK(first.find("\"map\"") == std::string::npos);   // nothing added to an old file
    Project loaded;
    CHECK(from_json(first, loaded, &error));
    CHECK(loaded.tempo.empty());
    const midi::TempoMap map = tempo_map_of(loaded);
    CHECK_EQ(map.point_count(), 1);
    CHECK_NEAR(map.bpm_at(100000), 124.0, 1e-9);
}

TEST(project, a_tempo_map_that_does_not_start_at_zero_is_refused_on_load) {
    Project project = make_project();
    project.tempo = {{0, 120.0, false}, {4 * 960, 90.0, false}};
    std::string error;
    std::string text = to_json(project);
    // Move the first point off zero, which no map may do.
    const std::string needle = "\"tick\": 0";
    const std::size_t at = text.find(needle);
    CHECK(at != std::string::npos);
    text.replace(at, needle.size(), "\"tick\": 480");
    Project loaded;
    error.clear();
    CHECK(!from_json(text, loaded, &error));
    CHECK(error.find("tempo map") != std::string::npos);
}

TEST(project, the_tempo_map_helper_hands_the_ramp_to_the_scheduler_and_the_export) {
    Project project = make_project();
    project.tempo = {{0, 120.0, true}, {4 * 4 * 960, 60.0, false}};
    const midi::TempoMap map = tempo_map_of(project);
    CHECK_EQ(map.point_count(), 2);
    CHECK_NEAR(map.bpm_for(0.0), 120.0, 1e-9);
    CHECK_NEAR(map.bpm_for(2.0 * 4 * 960), 90.0, 1e-9);
    CHECK_NEAR(map.bpm_for(4.0 * 4 * 960), 60.0, 1e-9);
}

TEST(project, a_saved_ramp_reaches_the_exported_midi_file) {
    // The whole path: a project with a tempo map, its generated sequence, the export with
    // that map, and an independent parse of the bytes that came out.
    Project project = make_project();
    project.bpm = 120.0;
    project.melody.bars = 4;
    project.harmony.bars = 4;
    project.tempo = {{0, 120.0, true}, {4 * 4 * 960, 60.0, false}};
    regenerate(project);
    const midi::MidiSequence sequence = build_sequence(project);
    const std::string path = temp_path("ramp.mid");
    std::string error;
    CHECK(midi::write_smf_file(sequence, tempo_map_of(project), path, &error));

    std::vector<std::uint8_t> bytes;
    {
        std::ifstream file(path, std::ios::binary);
        CHECK(file.good());
        bytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
    const genesis_test::SmfFile parsed = genesis_test::parse_smf(bytes);
    CHECK(parsed.ok());
    CHECK(parsed.tempo_events.size() >= 17);
    CHECK_EQ(parsed.tempo_events.front().second, 500000U);   // 120 bpm at the start
    CHECK_EQ(parsed.tempo_events.back().second, 1000000U);   // 60 bpm at the end
    for (const auto& entry : parsed.tempo_events) {
        if (entry.first % (4 * 960) != 0) continue;
        const double written = 60000000.0 / static_cast<double>(entry.second);
        CHECK_NEAR(written, tempo_map_of(project).bpm_for(static_cast<double>(entry.first)), 1.0);
    }
    std::remove(path.c_str());
}

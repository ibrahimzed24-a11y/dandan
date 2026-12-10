#include "genesis/midi/writer.hpp"
#include "golden_sequence.hpp"
#include "harness.hpp"
#include "smf_parse.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::midi;

#ifndef GENESIS_SOURCE_DIR
#define GENESIS_SOURCE_DIR "."
#endif

namespace {

std::vector<std::uint8_t> read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

MidiSequence simple_sequence() {
    pattern::Pattern pattern;
    pattern.name = "Writer";
    pattern.bars = 1;
    pattern.track = 2;
    pattern::Note note;
    note.start = 0;
    note.duration = 480;
    note.pitch = 60;
    note.velocity = 100;
    note.channel = 1;
    pattern.add(note);
    note.start = 480;
    note.duration = 240;
    note.pitch = 67;
    note.velocity = 80;
    note.channel = 2;
    pattern.add(note);

    MidiSequence sequence;
    sequence.ppq = 960;
    sequence.bpm = 120.0;
    sequence.beats_per_bar = 4;
    sequence.beat_unit = 4;
    CompileOptions options;
    options.ppq = 960;
    options.track = 2;
    options.name = pattern.name;
    sequence.tracks.push_back(compile_pattern(pattern, options));
    return sequence;
}

}  // namespace

TEST(writer, header_is_well_formed) {
    const std::vector<std::uint8_t> bytes = write_smf(simple_sequence());
    CHECK(bytes.size() > 14);
    CHECK_EQ(static_cast<char>(bytes[0]), 'M');
    CHECK_EQ(static_cast<char>(bytes[1]), 'T');
    CHECK_EQ(static_cast<char>(bytes[2]), 'h');
    CHECK_EQ(static_cast<char>(bytes[3]), 'd');
    CHECK_EQ(static_cast<int>(bytes[7]), 6);   // header length
    CHECK_EQ(static_cast<int>(bytes[8]), 0);   // format 1
    CHECK_EQ(static_cast<int>(bytes[9]), 1);
    CHECK_EQ(static_cast<int>(bytes[10]), 0);  // 2 tracks: conductor + 1
    CHECK_EQ(static_cast<int>(bytes[11]), 2);
    CHECK_EQ(static_cast<int>(bytes[12]), 0x03);  // 960 = 0x03C0
    CHECK_EQ(static_cast<int>(bytes[13]), 0xC0);
}

TEST(writer, tempo_and_meter_are_written) {
    const std::vector<std::uint8_t> bytes = write_smf(simple_sequence());
    const genesis_test::SmfFile parsed = genesis_test::parse_smf(bytes);
    CHECK(parsed.ok());
    CHECK_EQ(parsed.format, 1);
    CHECK_EQ(parsed.division, 960);
    CHECK_EQ(parsed.tempo_microseconds, 500000U);  // 120 bpm
    CHECK_EQ(parsed.time_signature_num, 4);
    CHECK_EQ(parsed.time_signature_den, 4);
    CHECK_EQ(parsed.track_count, 2);
}

TEST(writer, notes_survive_a_real_file_round_trip) {
    const std::vector<std::uint8_t> bytes = write_smf(simple_sequence());
    const genesis_test::SmfFile parsed = genesis_test::parse_smf(bytes);
    CHECK(parsed.ok());
    CHECK_EQ(parsed.notes.size(), static_cast<std::size_t>(2));

    std::vector<genesis_test::SmfNote> notes = parsed.notes;
    std::sort(notes.begin(), notes.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
    CHECK_EQ(notes[0].start, 0);
    CHECK_EQ(notes[0].duration, 480);
    CHECK_EQ(notes[0].note, 60);
    CHECK_EQ(notes[0].velocity, 100);
    CHECK_EQ(notes[0].channel, 1);
    CHECK_EQ(notes[1].start, 480);
    CHECK_EQ(notes[1].duration, 240);
    CHECK_EQ(notes[1].note, 67);
    CHECK_EQ(notes[1].velocity, 80);
    CHECK_EQ(notes[1].channel, 2);
}

TEST(writer, export_is_deterministic) {
    const MidiSequence sequence = simple_sequence();
    const std::vector<std::uint8_t> first = write_smf(sequence);
    const std::vector<std::uint8_t> second = write_smf(sequence);
    CHECK(first == second);

    const MidiSequence rebuilt = simple_sequence();
    CHECK(write_smf(rebuilt) == first);
}

TEST(writer, writes_a_real_file_to_disk) {
    const std::string path = "/tmp/genesis-test-writer.mid";
    std::string error;
    CHECK(write_smf_file(simple_sequence(), path, &error));
    CHECK(error.empty());
    const std::vector<std::uint8_t> bytes = read_file(path);
    CHECK(!bytes.empty());
    const genesis_test::SmfFile parsed = genesis_test::parse_smf(bytes);
    CHECK(parsed.ok());
    CHECK_EQ(parsed.notes.size(), static_cast<std::size_t>(2));
    std::remove(path.c_str());
}

TEST(writer, golden_file_is_unchanged) {
    const std::string path = std::string(GENESIS_SOURCE_DIR) + "/tests/golden/writer-golden.mid";
    const std::vector<std::uint8_t> expected = read_file(path);
    if (expected.empty()) {
        genesis_test::fail(__FILE__, __LINE__,
                           "golden file missing: run genesis_make_golden to create " + path);
    }
    const std::vector<std::uint8_t> actual = write_smf(genesis_test::golden_sequence());
    CHECK_EQ(actual.size(), expected.size());
    CHECK(actual == expected);

    const genesis_test::SmfFile parsed = genesis_test::parse_smf(expected);
    CHECK(parsed.ok());
    CHECK_EQ(parsed.notes.size(), static_cast<std::size_t>(8));
    CHECK_EQ(parsed.tempo_microseconds, 483871U);  // 124 bpm
}

TEST(writer, handles_many_tracks_and_long_positions) {
    MidiSequence sequence;
    sequence.ppq = 960;
    sequence.bpm = 174.0;
    for (int track = 0; track < 4; ++track) {
        pattern::Pattern pattern;
        pattern.bars = 16;
        pattern.track = track;
        pattern.name = "Track " + std::to_string(track);
        for (int i = 0; i < 16; ++i) {
            pattern::Note note;
            note.start = static_cast<Tick>(i) * 3840;
            note.duration = 1920;
            note.pitch = 48 + track * 5 + i;
            note.velocity = 90;
            note.channel = 1 + track;
            pattern.add(note);
        }
        CompileOptions options;
        options.ppq = 960;
        options.track = track;
        options.name = pattern.name;
        sequence.tracks.push_back(compile_pattern(pattern, options));
    }
    const std::vector<std::uint8_t> bytes = write_smf(sequence);
    const genesis_test::SmfFile parsed = genesis_test::parse_smf(bytes);
    CHECK(parsed.ok());
    CHECK_EQ(parsed.track_count, 5);
    CHECK_EQ(parsed.notes.size(), static_cast<std::size_t>(64));
    CHECK_EQ(parsed.tempo_microseconds, 344828U);  // 174 bpm
    std::int64_t latest = 0;
    for (const auto& note : parsed.notes) {
        latest = std::max(latest, note.start);
    }
    CHECK_EQ(latest, static_cast<std::int64_t>(15) * 3840);
}

// ---- exporting a tempo map, ramps included ----

TEST(writer, a_ramping_tempo_map_is_written_as_a_run_of_tempo_events) {
    MidiSequence sequence = simple_sequence();
    sequence.beats_per_bar = 4;
    sequence.beat_unit = 4;

    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 120.0, true}, {4 * 4 * 960, 60.0, false}}, &error));

    const std::vector<std::uint8_t> bytes = write_smf(sequence, map);
    const genesis_test::SmfFile parsed = genesis_test::parse_smf(bytes);
    CHECK(parsed.ok());
    // One event at tick 0 plus one per beat across sixteen beats, and the final point.
    CHECK(parsed.tempo_events.size() >= 17);
    CHECK_EQ(parsed.tempo_events.front().first, std::int64_t{0});
    CHECK_EQ(parsed.tempo_events.front().second, 500000U);      // 120 bpm
    CHECK_EQ(parsed.tempo_events.back().first, std::int64_t{4 * 4 * 960});
    CHECK_EQ(parsed.tempo_events.back().second, 1000000U);      // 60 bpm
    // At each bar line the written tempo is within 1 bpm of what the map says.
    for (const auto& entry : parsed.tempo_events) {
        if (entry.first % (4 * 960) != 0) continue;
        const double written = 60000000.0 / static_cast<double>(entry.second);
        CHECK_NEAR(written, map.bpm_for(static_cast<double>(entry.first)), 1.0);
    }
}

TEST(writer, a_map_without_a_ramp_writes_the_same_file_as_the_single_bpm_path) {
    MidiSequence sequence = simple_sequence();
    TempoMap map;
    std::string error;
    CHECK(map.set({{0, 124.0}}, &error));
    sequence.bpm = 124.0;
    CHECK(write_smf(sequence, map) == write_smf(sequence));
}

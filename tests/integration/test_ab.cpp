// A/B candidates and per-track regeneration with locks, at the project level.
#include "genesis/project/project.hpp"
#include "harness.hpp"

#include <cstdio>
#include <string>

using namespace genesis;
using namespace genesis::project;

namespace {

Project make_project() {
    Project project;
    project.seed = 20261210;
    project.bpm = 124.0;
    project.melody.bars = 4;
    project.harmony.bars = 4;
    project.rhythm.bars = 4;
    project.arpeggiator.bars = 4;
    project.bassline.bars = 4;
    project.melody.density = 0.55;
    std::string error;
    set_key(project, 9, "natural_minor", &error);
    regenerate(project);
    return project;
}

bool same_notes(const pattern::Pattern& a, const pattern::Pattern& b) {
    if (a.note_count() != b.note_count()) {
        return false;
    }
    for (std::size_t i = 0; i < a.notes.size(); ++i) {
        if (a.notes[i].start != b.notes[i].start || a.notes[i].duration != b.notes[i].duration ||
            a.notes[i].pitch != b.notes[i].pitch || a.notes[i].velocity != b.notes[i].velocity ||
            a.notes[i].channel != b.notes[i].channel) {
            return false;
        }
    }
    return true;
}

}  // namespace

TEST(ab, a_candidate_is_what_that_engine_would_make_with_the_seed_moved_on) {
    Project project = make_project();
    const pattern::Pattern bass_before = project.patterns[static_cast<int>(Engine::Bassline)];

    const Candidate candidate = candidate_for(project, Engine::Bassline, 1);
    CHECK(candidate.engine == Engine::Bassline);
    CHECK_EQ(candidate.seed_offset, static_cast<std::uint64_t>(1));
    CHECK(candidate.pattern.note_count() > 0);

    // A proposal changes nothing: the project is exactly as it was.
    CHECK(same_notes(project.patterns[static_cast<int>(Engine::Bassline)], bass_before));

    // The same offset is the same candidate, every time.
    const Candidate again = candidate_for(project, Engine::Bassline, 1);
    CHECK(same_notes(candidate.pattern, again.pattern));

    // A different offset is different material.
    const Candidate other = candidate_for(project, Engine::Bassline, 2);
    CHECK(compare_patterns(candidate.pattern, other.pattern).distance > 0.0);

    // The candidate keeps the part's name and track, so keeping it does not
    // rename or re-track the part it replaces.
    CHECK_EQ(candidate.pattern.name, project.patterns[static_cast<int>(Engine::Bassline)].name);
    CHECK_EQ(candidate.pattern.track, project.patterns[static_cast<int>(Engine::Bassline)].track);
}

TEST(ab, comparing_two_patterns_gives_numbers_not_a_feeling) {
    Project project = make_project();
    const pattern::Pattern& bass = project.patterns[static_cast<int>(Engine::Bassline)];
    const Comparison self = compare_patterns(bass, bass);
    CHECK(self.identical);
    CHECK_NEAR(self.distance, 0.0, 1e-12);
    CHECK_EQ(self.notes_a, self.notes_b);

    const Candidate other = candidate_for(project, Engine::Bassline, 3);
    const Comparison different = compare_patterns(bass, other.pattern);
    CHECK(!different.identical);
    CHECK(different.distance > 0.0);
    CHECK(different.distance <= 1.0);
    CHECK_EQ(different.notes_a, static_cast<int>(bass.note_count()));
    CHECK_EQ(different.notes_b, static_cast<int>(other.pattern.note_count()));
}

TEST(ab, keeping_a_candidate_replaces_one_engine_and_leaves_the_rest_alone) {
    Project project = make_project();
    std::vector<pattern::Pattern> before = project.patterns;
    const Candidate candidate = candidate_for(project, Engine::Arpeggio, 5);
    keep(project, candidate);

    for (int index = 0; index < static_cast<int>(before.size()); ++index) {
        if (index == static_cast<int>(Engine::Arpeggio)) {
            CHECK(!same_notes(project.patterns[static_cast<std::size_t>(index)], before[static_cast<std::size_t>(index)]));
            CHECK(same_notes(project.patterns[static_cast<std::size_t>(index)], candidate.pattern));
        } else {
            CHECK(same_notes(project.patterns[static_cast<std::size_t>(index)], before[static_cast<std::size_t>(index)]));
        }
    }
}

TEST(ab, regenerating_one_engine_keeps_the_locked_notes_it_had) {
    Project project = make_project();
    const int index = static_cast<int>(Engine::Melody);
    CHECK(project.patterns[static_cast<std::size_t>(index)].note_count() > 2);
    // Lock the first two notes of the melody and remember them.
    pattern::Pattern& melody = project.patterns[static_cast<std::size_t>(index)];
    melody.sort_notes();
    const pattern::Note first = melody.notes[0];
    const pattern::Note second = melody.notes[1];
    melody.set_locked(first.id, true);
    melody.set_locked(second.id, true);
    CHECK_EQ(melody.locked_count(), static_cast<std::size_t>(2));
    const pattern::Pattern before = melody;

    CHECK(regenerate_engine(project, Engine::Melody, 7));
    const pattern::Pattern& after = project.patterns[static_cast<std::size_t>(index)];
    bool kept_first = false;
    bool kept_second = false;
    for (const auto& note : after.notes) {
        if (note.locked && note.pitch == first.pitch && note.start == first.start) {
            kept_first = true;
        }
        if (note.locked && note.pitch == second.pitch && note.start == second.start) {
            kept_second = true;
        }
    }
    CHECK(kept_first);
    CHECK(kept_second);
    CHECK_EQ(after.locked_count(), static_cast<std::size_t>(2));

    // And the melody actually changed around them, or the test proves nothing: a
    // regeneration that returned the same notes would pass every check above.
    CHECK(compare_patterns(before, after).distance > 0.0);
}

TEST(ab, an_engine_this_build_does_not_have_is_refused) {
    Project project = make_project();
    CHECK(!regenerate_engine(project, static_cast<Engine>(99), 1));
    CHECK_EQ(engine_name(Engine::Bassline), std::string("bassline"));
    CHECK_EQ(engine_name(Engine::Drums), std::string("drums"));
    CHECK_EQ(engine_pattern_index(Engine::Drums), 5);
}

TEST(ab, a_kept_candidate_survives_a_save_and_reload_and_only_that_part_changes) {
    // The command-line A/B writes the kept pattern back into the project file, so
    // the path that matters is: keep, save, reload, and check that the candidate is
    // there and that nothing else moved.
    Project project = make_project();
    const std::vector<pattern::Pattern> before = project.patterns;
    const std::string path = "/tmp/genesis-ab-test.genesis";
    std::string error;
    CHECK(save_project(project, path, &error));

    const Candidate candidate = candidate_for(project, Engine::Bassline, 4);
    keep(project, candidate);
    CHECK(save_project(project, path, &error));

    Project reloaded;
    std::vector<std::string> warnings;
    CHECK(load_project(path, reloaded, &error, &warnings));
    CHECK(warnings.empty());
    CHECK_EQ(reloaded.patterns.size(), before.size());
    for (int index = 0; index < static_cast<int>(before.size()); ++index) {
        if (index == static_cast<int>(Engine::Bassline)) {
            CHECK(same_notes(reloaded.patterns[static_cast<std::size_t>(index)], candidate.pattern));
        } else {
            CHECK(same_notes(reloaded.patterns[static_cast<std::size_t>(index)], before[static_cast<std::size_t>(index)]));
        }
    }

    // Asking for the same candidate again on the reloaded project is now a no-op,
    // which is what the command line reports as distance 0.
    const Candidate again = candidate_for(reloaded, Engine::Bassline, 4);
    CHECK(compare_patterns(reloaded.patterns[static_cast<int>(Engine::Bassline)], again.pattern).identical);
    std::remove(path.c_str());
}

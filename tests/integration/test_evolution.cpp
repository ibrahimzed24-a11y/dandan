// The Evolution engine: mutation, locks, determinism, sections and A/B distance.
#include "genesis/evolution/evolution.hpp"
#include "genesis/melody/melody.hpp"
#include "genesis/project/project.hpp"
#include "harness.hpp"

#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::theory;

namespace {

Key a_minor() { return Key::from(9, ScaleId::NaturalMinor); }

pattern::Pattern four_bar_melody() {
    melody::Settings settings;
    settings.bars = 4;
    settings.density = 0.7;
    settings.low_pitch = 60;
    settings.high_pitch = 84;
    Rng rng(20261210);
    return melody::generate(a_minor(), settings, rng);
}

evolution::Settings mutation_settings() {
    evolution::Settings settings;
    settings.enabled = true;
    settings.note_mutation = 1.0;   // only pitch moves
    settings.rhythm_mutation = 0.0;
    settings.velocity_mutation = 0.0;
    settings.max_pitch_step = 1;
    return settings;
}

evolution::Section hot_section(int bars) {
    evolution::Section section;
    section.name = "hot";
    section.bars = bars;
    section.mutation = 1.0;  // every unlocked note changes
    return section;
}

}  // namespace

TEST(evolution, a_mutation_pass_changes_unlocked_notes_and_keeps_them_in_key) {
    auto pattern = four_bar_melody();
    const auto before = pattern.notes;
    evolution::Settings settings = mutation_settings();
    Rng rng(7);
    const auto result = evolution::mutate(pattern, a_minor(), settings, hot_section(4), rng);
    CHECK_EQ(result.notes_considered, static_cast<int>(before.size()));
    CHECK(result.notes_mutated > 0);
    CHECK_EQ(result.notes_out_of_key, 0);
    int moved = 0;
    for (std::size_t i = 0; i < before.size() && i < pattern.notes.size(); ++i) {
        CHECK(a_minor().contains(pattern.notes[i].pitch));
        if (pattern.notes[i].pitch != before[i].pitch) {
            ++moved;
            // A pitch mutation of at most one scale step never leaps a fifth.
            CHECK(std::abs(pattern.notes[i].pitch - before[i].pitch) <= 3);
        }
    }
    CHECK(moved > 0);
}

TEST(evolution, locked_notes_survive_every_step_unchanged) {
    auto pattern = four_bar_melody();
    // Lock the first note of every bar: a motif anchor.
    const Tick bar = pattern.ticks_per_bar();
    for (auto& note : pattern.notes) {
        if (note.start % bar == 0) {
            note.locked = true;
        }
    }
    std::vector<pattern::Note> locked_before;
    for (const auto& note : pattern.notes) {
        if (note.locked) {
            locked_before.push_back(note);
        }
    }
    CHECK(!locked_before.empty());

    evolution::Settings settings = mutation_settings();
    evolution::Section section = hot_section(4);
    section.removal = 0.5;   // try to delete them too
    section.addition = 0.5;  // and to cover them
    Rng rng(11);
    for (int step = 0; step < 12; ++step) {
        evolution::mutate(pattern, a_minor(), settings, section, rng);
        for (const auto& locked : locked_before) {
            const pattern::Note* found = pattern.find(locked.id);
            CHECK(found != nullptr);
            if (found != nullptr) {
                CHECK_EQ(found->pitch, locked.pitch);
                CHECK_EQ(found->start, locked.start);
                CHECK_EQ(found->velocity, locked.velocity);
                CHECK(found->locked);
            }
        }
    }
    CHECK_EQ(pattern.locked_count(), locked_before.size());
}

TEST(evolution, respect_locks_can_be_turned_off) {
    auto pattern = four_bar_melody();
    pattern.notes.front().locked = true;
    const int locked_pitch = pattern.notes.front().pitch;
    evolution::Settings settings = mutation_settings();
    settings.respect_locks = false;
    bool changed = false;
    Rng rng(13);
    for (int step = 0; step < 8 && !changed; ++step) {
        evolution::mutate(pattern, a_minor(), settings, hot_section(4), rng);
        changed = pattern.notes.front().pitch != locked_pitch;
    }
    CHECK(changed);
}

TEST(evolution, mutation_is_deterministic_per_seed) {
    const auto run = [](std::uint64_t seed) {
        auto pattern = four_bar_melody();
        evolution::Settings settings = mutation_settings();
        evolution::Section section = hot_section(4);
        section.mutation = 0.3;
        Rng rng(seed);
        for (int step = 0; step < 4; ++step) {
            evolution::mutate(pattern, a_minor(), settings, section, rng);
        }
        return pattern.notes;
    };
    const auto a = run(99);
    const auto b = run(99);
    CHECK_EQ(a.size(), b.size());
    bool identical = !a.empty();
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        identical = identical && a[i].pitch == b[i].pitch && a[i].start == b[i].start &&
                    a[i].velocity == b[i].velocity;
    }
    CHECK(identical);
    const auto c = run(100);
    bool different = c.size() != a.size();
    for (std::size_t i = 0; !different && i < a.size() && i < c.size(); ++i) {
        different = a[i].pitch != c[i].pitch || a[i].start != c[i].start;
    }
    CHECK(different);
}

TEST(evolution, removal_and_addition_move_the_note_count_in_the_expected_direction) {
    auto thinner = four_bar_melody();
    const std::size_t start_count = thinner.notes.size();
    evolution::Settings settings = mutation_settings();
    evolution::Section cut = hot_section(4);
    cut.mutation = 0.0;
    cut.removal = 1.0;
    Rng cut_rng(3);
    evolution::mutate(thinner, a_minor(), settings, cut, cut_rng);
    CHECK_EQ(thinner.notes.size(), static_cast<std::size_t>(0));
    CHECK(start_count > 0);

    auto thicker = four_bar_melody();
    evolution::Section add = hot_section(4);
    add.mutation = 0.0;
    add.addition = 1.0;
    Rng add_rng(3);
    evolution::mutate(thicker, a_minor(), settings, add, add_rng);
    CHECK(thicker.notes.size() > start_count);
}

TEST(evolution, the_distance_between_two_patterns_reads_identical_as_zero) {
    const auto a = four_bar_melody();
    const auto b = a;
    const auto same = evolution::compare(a, b);
    CHECK_NEAR(same.score, 0.0, 1e-9);
    CHECK_NEAR(same.note_overlap, 1.0, 1e-9);
    CHECK_NEAR(same.pitch_distance, 0.0, 1e-9);

    auto changed = a;
    for (auto& note : changed.notes) {
        note.pitch = std::clamp(note.pitch + 5, kMinMidiNote, kMaxMidiNote);
    }
    const auto moved = evolution::compare(a, changed);
    CHECK(moved.score > 0.1);
    CHECK(moved.pitch_distance > 3.0);
}

TEST(evolution, evolving_four_sections_gives_a_thirty_two_bar_timeline) {
    const auto seed = four_bar_melody();
    evolution::Settings settings = mutation_settings();
    settings.sections = evolution::default_sections();
    Rng rng(20261210);
    const auto result = evolution::evolve(seed, a_minor(), settings, rng);
    CHECK_EQ(result.pattern.bars, 32);
    CHECK_EQ(result.section_starts.size(), static_cast<std::size_t>(4));
    CHECK_EQ(result.section_starts[0], static_cast<Tick>(0));
    CHECK_EQ(result.section_starts[1], seed.ticks_per_bar() * 8);
    CHECK_EQ(result.pattern.length_ticks(), seed.ticks_per_bar() * 32);
    CHECK(!result.pattern.notes.empty());
    CHECK_EQ(result.section_notes.size(), static_cast<std::size_t>(4));
    std::string error;
    CHECK(result.pattern.validate(&error));
    for (const auto& note : result.pattern.notes) {
        CHECK(a_minor().contains(note.pitch));
        CHECK(note.start >= 0);
        CHECK(note.start + note.duration <= result.pattern.length_ticks());
    }
}

TEST(evolution, the_piece_drifts_further_from_its_seed_as_sections_pass) {
    const auto seed = four_bar_melody();
    evolution::Settings settings = mutation_settings();
    settings.sections = evolution::default_sections();
    Rng rng(4242);
    const auto result = evolution::evolve(seed, a_minor(), settings, rng);
    // Compare the first section with each later section: the distance must grow,
    // which is the property that makes this evolution rather than a re-roll.
    pattern::Pattern first = seed;
    first.bars = 8;
    const Tick bar = seed.ticks_per_bar();
    double previous = -1.0;
    int growing = 0;
    for (std::size_t section = 1; section < result.section_starts.size(); ++section) {
        pattern::Pattern slice;
        slice.ppq = result.pattern.ppq;
        slice.bars = 8;
        slice.beats_per_bar = result.pattern.beats_per_bar;
        slice.beat_unit = result.pattern.beat_unit;
        const Tick from = result.section_starts[section];
        for (const auto& note : result.pattern.notes) {
            if (note.start >= from && note.start < from + bar * 8) {
                pattern::Note copy = note;
                copy.start -= from;
                slice.add(copy);
            }
        }
        const double score = evolution::compare(first, slice).score;
        CHECK(score >= 0.0);
        if (previous >= 0.0 && score > previous) {
            ++growing;
        }
        previous = score;
    }
    CHECK(growing >= 1);
}

TEST(evolution, invalid_settings_are_rejected) {
    std::string error;
    evolution::Settings settings = mutation_settings();
    CHECK(settings.validate(&error));
    settings.max_pitch_step = 0;
    CHECK(!settings.validate(&error));
    CHECK(!error.empty());
    settings = mutation_settings();
    settings.sections.push_back(hot_section(0));
    CHECK(!settings.validate(&error));
}

TEST(evolution, a_repeated_section_is_left_untouched) {
    const auto seed = four_bar_melody();
    evolution::Settings settings = mutation_settings();
    evolution::Section a = hot_section(4);
    evolution::Section b = a;
    b.repeat_previous = true;
    settings.sections = {a, b};
    Rng rng(17);
    const auto result = evolution::evolve(seed, a_minor(), settings, rng);
    CHECK_EQ(result.section_notes.size(), static_cast<std::size_t>(2));
    CHECK_EQ(result.section_notes[0], result.section_notes[1]);
}

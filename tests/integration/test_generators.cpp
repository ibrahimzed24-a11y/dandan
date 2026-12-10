#include "genesis/harmony/harmony.hpp"
#include "genesis/melody/melody.hpp"
#include "genesis/theory/key.hpp"
#include "harness.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::theory;

namespace {

Key c_minor() { return Key::from(0, ScaleId::NaturalMinor); }

melody::Settings melody_settings() {
    melody::Settings settings;
    settings.bars = 4;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    settings.low_pitch = 60;
    settings.high_pitch = 84;
    settings.density = 0.6;
    settings.contour = melody::Contour::Alternating;
    settings.phrase_bars = 2;
    settings.motif_repeat = 0.5;
    return settings;
}

harmony::Settings harmony_settings() {
    harmony::Settings settings;
    settings.bars = 4;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    settings.low_pitch = 48;
    settings.high_pitch = 76;
    return settings;
}

bool every_note_in_scale(const pattern::Pattern& pattern, const Key& key) {
    for (const auto& note : pattern.notes) {
        if (!key.contains(note.pitch)) {
            return false;
        }
    }
    return true;
}

std::size_t count_notes(const pattern::Pattern& pattern) {
    return pattern.notes.size();
}

}  // namespace

TEST(generators, melody_stays_in_the_key_across_many_seeds) {
    const Key key = c_minor();
    for (std::uint64_t seed = 0; seed < 50; ++seed) {
        Rng rng(seed);
        const pattern::Pattern pattern = melody::generate(key, melody_settings(), rng);
        CHECK(every_note_in_scale(pattern, key));
    }
}

TEST(generators, melody_respects_register_and_validates) {
    const Key key = c_minor();
    melody::Settings settings = melody_settings();
    settings.low_pitch = 67;
    settings.high_pitch = 79;
    for (std::uint64_t seed = 0; seed < 50; ++seed) {
        Rng rng(seed);
        const pattern::Pattern pattern = melody::generate(key, settings, rng);
        for (const auto& note : pattern.notes) {
            CHECK(note.pitch >= 67);
            CHECK(note.pitch <= 79);
        }
        std::string error;
        CHECK(pattern.validate(&error));
        CHECK(error.empty());
        CHECK(pattern.is_monophonic());
    }
}

TEST(generators, melody_is_deterministic) {
    const Key key = c_minor();
    const melody::Settings settings = melody_settings();
    Rng first_rng(4242);
    Rng second_rng(4242);
    const pattern::Pattern first = melody::generate(key, settings, first_rng);
    const pattern::Pattern second = melody::generate(key, settings, second_rng);
    CHECK_EQ(first.notes.size(), second.notes.size());
    for (std::size_t i = 0; i < first.notes.size(); ++i) {
        CHECK_EQ(first.notes[i].start, second.notes[i].start);
        CHECK_EQ(first.notes[i].pitch, second.notes[i].pitch);
        CHECK_EQ(first.notes[i].duration, second.notes[i].duration);
        CHECK_EQ(first.notes[i].velocity, second.notes[i].velocity);
    }
}

TEST(generators, melody_seeds_produce_different_music) {
    const Key key = c_minor();
    const melody::Settings settings = melody_settings();
    int different = 0;
    for (std::uint64_t seed = 0; seed < 20; ++seed) {
        Rng a(seed);
        Rng b(seed + 1000);
        const pattern::Pattern first = melody::generate(key, settings, a);
        const pattern::Pattern second = melody::generate(key, settings, b);
        bool differs = first.notes.size() != second.notes.size();
        for (std::size_t i = 0; !differs && i < first.notes.size(); ++i) {
            differs = first.notes[i].pitch != second.notes[i].pitch;
        }
        if (differs) {
            ++different;
        }
    }
    CHECK(different >= 19);
}

TEST(generators, density_controls_note_count) {
    const Key key = c_minor();
    melody::Settings sparse = melody_settings();
    sparse.density = 0.15;
    melody::Settings dense = melody_settings();
    dense.density = 0.9;

    std::size_t sparse_total = 0;
    std::size_t dense_total = 0;
    for (std::uint64_t seed = 0; seed < 10; ++seed) {
        Rng a(seed);
        Rng b(seed);
        sparse_total += count_notes(melody::generate(key, sparse, a));
        dense_total += count_notes(melody::generate(key, dense, b));
    }
    CHECK(dense_total > sparse_total * 3);
    CHECK(sparse_total > 0);
}

TEST(generators, zero_density_is_silence) {
    const Key key = c_minor();
    melody::Settings settings = melody_settings();
    settings.density = 0.0;
    Rng rng(1);
    const pattern::Pattern pattern = melody::generate(key, settings, rng);
    CHECK(pattern.notes.empty());
}

TEST(generators, ascending_contour_climbs) {
    const Key key = c_minor();
    melody::Settings settings = melody_settings();
    settings.contour = melody::Contour::Ascending;
    settings.density = 1.0;
    settings.step_bias = 1.0;
    settings.max_leap_steps = 1;
    settings.low_pitch = 48;
    settings.high_pitch = 96;
    settings.bars = 2;
    settings.phrase_bars = 2;
    settings.motif_repeat = 0.0;
    Rng rng(7);
    const pattern::Pattern pattern = melody::generate(key, settings, rng);
    CHECK(pattern.notes.size() >= 8);
    for (std::size_t i = 1; i < 8; ++i) {
        CHECK(pattern.notes[i].pitch > pattern.notes[i - 1].pitch);
    }
}

TEST(generators, descending_contour_falls) {
    const Key key = c_minor();
    melody::Settings settings = melody_settings();
    settings.contour = melody::Contour::Descending;
    settings.density = 1.0;
    settings.step_bias = 1.0;
    settings.max_leap_steps = 1;
    settings.low_pitch = 48;
    settings.high_pitch = 96;
    settings.bars = 2;
    settings.phrase_bars = 2;
    settings.motif_repeat = 0.0;
    Rng rng(7);
    const pattern::Pattern pattern = melody::generate(key, settings, rng);
    CHECK(pattern.notes.size() >= 8);
    for (std::size_t i = 1; i < 8; ++i) {
        CHECK(pattern.notes[i].pitch < pattern.notes[i - 1].pitch);
    }
}

TEST(generators, alternating_contour_changes_direction) {
    const Key key = c_minor();
    melody::Settings settings = melody_settings();
    settings.contour = melody::Contour::Alternating;
    settings.density = 1.0;
    settings.step_bias = 1.0;
    settings.max_leap_steps = 1;
    settings.low_pitch = 48;
    settings.high_pitch = 96;
    settings.bars = 2;
    settings.phrase_bars = 2;
    settings.motif_repeat = 0.0;
    Rng rng(11);
    const pattern::Pattern pattern = melody::generate(key, settings, rng);
    CHECK(pattern.notes.size() >= 6);
    int up = 0;
    int down = 0;
    for (std::size_t i = 1; i < 6; ++i) {
        if (pattern.notes[i].pitch > pattern.notes[i - 1].pitch) ++up;
        if (pattern.notes[i].pitch < pattern.notes[i - 1].pitch) ++down;
    }
    CHECK(up >= 2);
    CHECK(down >= 2);
}

TEST(generators, motif_repeat_keeps_the_rhythm) {
    const Key key = c_minor();
    melody::Settings settings = melody_settings();
    settings.bars = 4;
    settings.phrase_bars = 2;
    settings.motif_repeat = 1.0;
    settings.density = 0.7;
    Rng rng(31);
    const pattern::Pattern pattern = melody::generate(key, settings, rng);

    const Tick phrase = 2 * 4 * 960;
    std::vector<Tick> first;
    std::vector<Tick> second;
    for (const auto& note : pattern.notes) {
        if (note.start < phrase) {
            first.push_back(note.start);
        } else if (note.start < 2 * phrase) {
            second.push_back(note.start - phrase);
        }
    }
    CHECK(!first.empty());
    CHECK_EQ(first.size(), second.size());
    for (std::size_t i = 0; i < first.size() && i < second.size(); ++i) {
        CHECK_EQ(first[i], second[i]);
    }
}

TEST(generators, humanisation_keeps_the_pattern_valid) {
    const Key key = c_minor();
    melody::Settings settings = melody_settings();
    settings.humanize_timing = 25.0;
    settings.humanize_velocity = 12.0;
    settings.density = 0.8;
    for (std::uint64_t seed = 0; seed < 20; ++seed) {
        Rng rng(seed);
        const pattern::Pattern pattern = melody::generate(key, settings, rng);
        std::string error;
        CHECK(pattern.validate(&error));
        CHECK(pattern.is_monophonic());
        for (const auto& note : pattern.notes) {
            CHECK(note.velocity >= 1);
            CHECK(note.velocity <= 127);
        }
    }
}

TEST(generators, melody_settings_validation) {
    std::string error;
    melody::Settings settings;
    CHECK(settings.validate(&error));

    melody::Settings bad_register;
    bad_register.low_pitch = 80;
    bad_register.high_pitch = 60;
    CHECK(!bad_register.validate(&error));

    melody::Settings bad_density;
    bad_density.density = 1.5;
    CHECK(!bad_density.validate(&error));

    melody::Settings bad_channel;
    bad_channel.channel = 0;
    CHECK(!bad_channel.validate(&error));
}

TEST(generators, harmony_chord_count_follows_the_grid) {
    const Key key = c_minor();
    harmony::Settings settings = harmony_settings();
    Rng rng(3);
    const harmony::Progression progression = harmony::generate(key, settings, rng);
    CHECK_EQ(progression.chords.size(), static_cast<std::size_t>(4));
    CHECK_EQ(progression.chords[0].start, 0);
    CHECK_EQ(progression.chords[0].duration, 3840);

    harmony::Settings half_bar = harmony_settings();
    half_bar.beats_per_chord = 2;
    Rng again(3);
    const harmony::Progression faster = harmony::generate(key, half_bar, again);
    CHECK_EQ(faster.chords.size(), static_cast<std::size_t>(8));
}

TEST(generators, harmony_honours_an_explicit_progression) {
    const Key key = c_minor();
    harmony::Settings settings = harmony_settings();
    settings.progression = {0, 5, 3, 4};
    Rng rng(9);
    const harmony::Progression progression = harmony::generate(key, settings, rng);
    CHECK_EQ(progression.chords.size(), static_cast<std::size_t>(4));
    const std::vector<int> expected = {0, 5, 3, 4};
    for (std::size_t i = 0; i < progression.chords.size(); ++i) {
        CHECK_EQ(progression.chords[i].degree, expected[i]);
    }
    // C minor: i, VI, iv, v
    CHECK_EQ(chord_name(progression.chords[0].chord), std::string("Cm"));
    CHECK_EQ(chord_name(progression.chords[1].chord), std::string("G#"));
    CHECK_EQ(chord_name(progression.chords[2].chord), std::string("Fm"));
    CHECK_EQ(chord_name(progression.chords[3].chord), std::string("Gm"));
}

TEST(generators, harmony_voicings_match_their_chords) {
    const Key key = c_minor();
    harmony::Settings settings = harmony_settings();
    for (std::uint64_t seed = 0; seed < 20; ++seed) {
        Rng rng(seed);
        const harmony::Progression progression = harmony::generate(key, settings, rng);
        for (const auto& span : progression.chords) {
            CHECK(!span.voicing.empty());
            CHECK(is_voicing_of(span.voicing, span.chord));
            for (int pitch : span.voicing) {
                CHECK(pitch >= settings.low_pitch);
                CHECK(pitch <= settings.high_pitch);
                CHECK(key.contains(pitch));
            }
        }
    }
}

TEST(generators, harmony_pattern_is_valid_and_in_scale) {
    const Key key = c_minor();
    harmony::Settings settings = harmony_settings();
    Rng rng(17);
    const harmony::Progression progression = harmony::generate(key, settings, rng);
    std::string error;
    CHECK(progression.pattern.validate(&error));
    CHECK(every_note_in_scale(progression.pattern, key));
}

TEST(generators, harmony_voice_leading_moves_less_than_root_positions) {
    const Key key = c_minor();
    harmony::Settings led = harmony_settings();
    led.voice_leading = true;
    harmony::Settings blocked = harmony_settings();
    blocked.voice_leading = false;
    blocked.inversion_probability = 0.0;

    Rng a(23);
    Rng b(23);
    const harmony::Progression led_progression = harmony::generate(key, led, a);
    const harmony::Progression blocked_progression = harmony::generate(key, blocked, b);
    CHECK_EQ(led_progression.chords.size(), blocked_progression.chords.size());

    int led_movement = 0;
    int blocked_movement = 0;
    for (std::size_t i = 1; i < led_progression.chords.size(); ++i) {
        led_movement += voicing_distance(led_progression.chords[i - 1].voicing, led_progression.chords[i].voicing);
        blocked_movement +=
            voicing_distance(blocked_progression.chords[i - 1].voicing, blocked_progression.chords[i].voicing);
    }
    CHECK(led_movement <= blocked_movement);
    CHECK(led_movement > 0);
}

TEST(generators, harmony_sevenths_when_requested) {
    const Key key = c_minor();
    harmony::Settings settings = harmony_settings();
    settings.voices = 4;
    settings.seventh_probability = 1.0;
    Rng rng(5);
    const harmony::Progression progression = harmony::generate(key, settings, rng);
    for (const auto& span : progression.chords) {
        CHECK_EQ(span.chord.size(), 4);
        CHECK_EQ(span.voicing.size(), static_cast<std::size_t>(4));
    }
}

TEST(generators, harmony_is_deterministic) {
    const Key key = c_minor();
    const harmony::Settings settings = harmony_settings();
    Rng a(88);
    Rng b(88);
    const harmony::Progression first = harmony::generate(key, settings, a);
    const harmony::Progression second = harmony::generate(key, settings, b);
    CHECK_EQ(first.chords.size(), second.chords.size());
    for (std::size_t i = 0; i < first.chords.size(); ++i) {
        CHECK_EQ(first.chords[i].degree, second.chords[i].degree);
        CHECK(first.chords[i].voicing == second.chords[i].voicing);
    }
    CHECK_EQ(first.pattern.notes.size(), second.pattern.notes.size());
}

TEST(generators, harmony_settings_validation) {
    std::string error;
    harmony::Settings settings;
    CHECK(settings.validate(&error));

    harmony::Settings bad_voices;
    bad_voices.voices = 9;
    CHECK(!bad_voices.validate(&error));

    harmony::Settings bad_beats;
    bad_beats.beats_per_chord = 0;
    CHECK(!bad_beats.validate(&error));
}

TEST(generators, exotic_scales_still_generate_in_key) {
    const std::vector<std::string> names = {"whole_tone", "diminished_whole_half", "phrygian_dominant",
                                           "hungarian_minor", "major_pentatonic", "blues"};
    for (const auto& name : names) {
        const Scale* scale = find_scale(name);
        CHECK(scale != nullptr);
        const Key key(3, *scale);
        Rng melody_rng(4);
        const pattern::Pattern melody_pattern = melody::generate(key, melody_settings(), melody_rng);
        CHECK(every_note_in_scale(melody_pattern, key));
        Rng harmony_rng(4);
        const harmony::Progression progression = harmony::generate(key, harmony_settings(), harmony_rng);
        CHECK(every_note_in_scale(progression.pattern, key));
        CHECK(!progression.chords.empty());
    }
}

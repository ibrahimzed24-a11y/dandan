// Style profiles: the numbers behind the names, and the proof that they change
// what the engines produce instead of only labelling it.
#include "genesis/profiles/profiles.hpp"
#include "harness.hpp"

#include <set>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::profiles;

namespace {

project::Project base_project() {
    project::Project project;
    project.seed = 20261210;
    project.bpm = 124.0;
    project.melody.bars = 8;
    project.harmony.bars = 8;
    project.rhythm.bars = 8;
    project.arpeggiator.bars = 8;
    project.bassline.bars = 8;
    return project;
}

}  // namespace

TEST(profiles, all_eight_styles_exist_once_and_are_valid) {
    const auto list = builtin_profiles();
    CHECK_EQ(list.size(), 8u);
    std::set<std::string> ids;
    for (const auto& profile : list) {
        std::string error;
        CHECK(valid(profile, &error));
        CHECK(ids.insert(profile.id).second);   // no duplicate ids
        CHECK(!profile.name.empty());
        CHECK(find_profile(profile.id) != nullptr);
    }
    CHECK(find_profile("progressive_house") != nullptr);
    CHECK(find_profile("psytrance") != nullptr);
    CHECK(find_profile("cinematic_experimental") != nullptr);
    CHECK(find_profile("not_a_style") == nullptr);
}

TEST(profiles, the_profiles_are_not_the_same_numbers_under_different_names) {
    const auto list = builtin_profiles();
    for (std::size_t i = 0; i < list.size(); ++i) {
        for (std::size_t j = i + 1; j < list.size(); ++j) {
            const auto& a = list[i];
            const auto& b = list[j];
            const bool identical = a.density == b.density && a.low_pitch == b.low_pitch &&
                                   a.high_pitch == b.high_pitch && a.arp_division == b.arp_division &&
                                   a.bass_density == b.bass_density && a.swing == b.swing &&
                                   a.kick_pulses == b.kick_pulses && a.hat_pulses == b.hat_pulses;
            CHECK(!identical);
        }
    }
}

TEST(profiles, applying_a_profile_leaves_the_key_tempo_meter_and_seed_alone) {
    project::Project project = base_project();
    project.name = "kept";
    const auto key_before = project.key;
    const double bpm_before = project.bpm;
    const std::uint64_t seed_before = project.seed;
    const int bars_before = project.melody.bars;
    std::string error;
    for (const auto& profile : builtin_profiles()) {
        CHECK(apply(profile, project, &error));
        CHECK_EQ(project.key.tonic_pc, key_before.tonic_pc);
        CHECK_EQ(project.key.scale.name, key_before.scale.name);
        CHECK_NEAR(project.bpm, bpm_before, 1e-12);
        CHECK_EQ(project.seed, seed_before);
        CHECK_EQ(project.melody.bars, bars_before);
        CHECK_EQ(project.name, std::string("kept"));
    }
}

TEST(profiles, two_profiles_generate_measurably_different_music) {
    const auto* ambient = find_profile("ambient");
    const auto* trance = find_profile("trance");
    CHECK(ambient != nullptr);
    CHECK(trance != nullptr);
    std::string error;

    project::Project sparse = base_project();
    CHECK(apply(*ambient, sparse, &error));
    project::regenerate(sparse);
    const auto sparse_sequence = project::build_sequence(sparse);

    project::Project dense = base_project();
    CHECK(apply(*trance, dense, &error));
    project::regenerate(dense);
    const auto dense_sequence = project::build_sequence(dense);

    const auto count_notes = [](const midi::MidiSequence& sequence) {
        std::size_t notes = 0;
        for (const auto& track : sequence.tracks) {
            for (const auto& event : track.events) {
                if (event.type == midi::MidiEventType::NoteOn) {
                    ++notes;
                }
            }
        }
        return notes;
    };
    const std::size_t sparse_notes = count_notes(sparse_sequence);
    const std::size_t dense_notes = count_notes(dense_sequence);
    CHECK(sparse_notes > 0u);
    CHECK(dense_notes > sparse_notes * 2);   // trance is not a label on the same notes
}

TEST(profiles, applying_the_same_profile_twice_is_deterministic) {
    std::string error;
    project::Project a = base_project();
    project::Project b = base_project();
    CHECK(apply(*find_profile("organic_house"), a, &error));
    CHECK(apply(*find_profile("organic_house"), b, &error));
    project::regenerate(a);
    project::regenerate(b);
    const auto first = project::build_sequence(a);
    const auto second = project::build_sequence(b);
    CHECK_EQ(first.tracks.size(), second.tracks.size());
    CHECK_EQ(project::to_json(a), project::to_json(b));
}

TEST(profiles, an_impossible_profile_is_refused_and_leaves_the_project_untouched) {
    project::Project project = base_project();
    const std::string before = project::to_json(project);
    Profile broken = *find_profile("deep_house");
    broken.low_pitch = 90;
    broken.high_pitch = 40;   // inverted range
    std::string error;
    CHECK(!apply(broken, project, &error));
    CHECK(!error.empty());
    CHECK_EQ(project::to_json(project), before);
    broken = *find_profile("deep_house");
    broken.swing = 0.9;
    CHECK(!valid(broken, &error));
    broken = *find_profile("deep_house");
    broken.density = 1.5;
    CHECK(!valid(broken, &error));
}

TEST(profiles, the_ten_drum_styles_exist_validate_and_apply) {
    const std::vector<DrumStyle> styles = builtin_drum_styles();
    CHECK_EQ(styles.size(), static_cast<std::size_t>(10));
    std::string error;
    for (const auto& style : styles) {
        CHECK(valid(style, &error));
        CHECK(find_drum_style(style.id) != nullptr);
        drums::Settings settings;
        settings.bars = 2;
        CHECK(apply(style, settings, &error));
        CHECK_EQ(settings.hat_pulses, style.hat_pulses);
        CHECK_EQ(settings.kick_pulses, style.kick_pulses);
    }
    CHECK(find_drum_style("no_such_style") == nullptr);
    DrumStyle broken = styles.front();
    broken.swing = 0.9;
    CHECK(!valid(broken, &error));
}

TEST(profiles, the_drum_styles_produce_measurably_different_patterns) {
    std::string error;
    auto pattern_for = [&](const char* id) {
        const DrumStyle* style = find_drum_style(id);
        CHECK(style != nullptr);
        drums::Settings settings;
        settings.bars = 2;
        if (style != nullptr) {
            CHECK(apply(*style, settings, &error));
        }
        Rng rng(4);
        return drums::generate(settings, rng);
    };
    const auto ambient = pattern_for("ambient");
    const auto tech = pattern_for("tech_house");
    const auto psy = pattern_for("psytrance");

    auto hits = [](const drums::Pattern& pattern, drums::Instrument instrument) {
        int count = 0;
        for (const auto& channel : pattern.channels) {
            if (channel.instrument != instrument) {
                continue;
            }
            for (const auto& step : channel.steps) {
                if (step.on) {
                    ++count;
                }
            }
        }
        return count;
    };
    // Ambient is sparse, tech house and psytrance are busy, and they differ in
    // where the weight sits rather than only in total.
    const int ambient_total = hits(ambient, drums::Instrument::Kick) + hits(ambient, drums::Instrument::ClosedHat);
    const int tech_total = hits(tech, drums::Instrument::Kick) + hits(tech, drums::Instrument::ClosedHat);
    const int psy_total = hits(psy, drums::Instrument::Kick) + hits(psy, drums::Instrument::ClosedHat);
    CHECK(ambient_total < tech_total);
    CHECK(ambient_total < psy_total);
    CHECK(hits(tech, drums::Instrument::ClosedHat) > hits(ambient, drums::Instrument::ClosedHat));
    CHECK_EQ(hits(ambient, drums::Instrument::Clap), 0);   // ambient sets no clap
    CHECK(hits(tech, drums::Instrument::Clap) > 0);
}

// The drum machine: the grid it generates, the patterns it exports, and the
// musical properties that make it a generator rather than a randomiser.
#include "alloc_probe.hpp"
#include "genesis/drums/drums.hpp"
#include "genesis/midi/scheduler.hpp"
#include "genesis/midi/sequence.hpp"
#include "genesis/project/project.hpp"
#include "harness.hpp"

#include <algorithm>
#include <string>

using namespace genesis;
using namespace genesis::drums;

namespace {

Settings base_settings() {
    Settings settings;
    settings.ppq = 480;
    settings.bars = 2;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    settings.resolution = 4;      // sixteenths: 32 steps over two bars
    settings.velocity = 104;
    settings.ghost_probability = 0.0;
    settings.fill_last_bar = false;
    settings.polyrhythm_steps = 0;
    return settings;
}

const Channel* find_channel(const Pattern& pattern, Instrument instrument) {
    for (const auto& strip : pattern.channels) {
        if (strip.instrument == instrument) {
            return &strip;
        }
    }
    return nullptr;
}

int count_on(const Channel& strip) {
    return static_cast<int>(std::count_if(strip.steps.begin(), strip.steps.end(),
                                          [](const Step& step) { return step.on; }));
}

}  // namespace

TEST(drums, the_grid_has_the_requested_length_and_a_channel_per_instrument) {
    Settings settings = base_settings();
    Rng rng(1);
    const Pattern pattern = generate(settings, rng);
    std::string error;
    CHECK(pattern.valid(&error));
    CHECK_EQ(pattern.step_count(), 32);
    CHECK(find_channel(pattern, Instrument::Kick) != nullptr);
    CHECK(find_channel(pattern, Instrument::Snare) != nullptr);
    CHECK(find_channel(pattern, Instrument::ClosedHat) != nullptr);
    CHECK(find_channel(pattern, Instrument::Shaker) != nullptr);
    // 16, 32 and 64 steps are all reachable.
    settings.bars = 1;
    Rng one_bar(1);
    CHECK_EQ(generate(settings, one_bar).step_count(), 16);
    settings.bars = 4;
    Rng four_bars(1);
    CHECK_EQ(generate(settings, four_bars).step_count(), 64);
}

TEST(drums, four_on_the_floor_puts_a_kick_on_every_beat) {
    Settings settings = base_settings();
    settings.kick_feel = KickFeel::FourOnFloor;
    Rng rng(2);
    const Pattern pattern = generate(settings, rng);
    const Channel* kick = find_channel(pattern, Instrument::Kick);
    CHECK(kick != nullptr);
    CHECK_EQ(count_on(*kick), 8);   // two bars of four beats
    for (std::size_t i = 0; i < kick->steps.size(); ++i) {
        const bool on_beat = (i % 4) == 0;
        CHECK_EQ(kick->steps[i].on, on_beat);
    }
    // The beat steps are accented, the rest are not.
    CHECK(kick->steps[0].accent);
    CHECK(!kick->steps[1].accent);
    CHECK(kick->steps[0].velocity > kick->steps[1].velocity);
}

TEST(drums, offbeat_half_time_and_double_time_move_the_kick_where_they_say) {
    Settings settings = base_settings();
    Rng a(3);
    settings.kick_feel = KickFeel::Offbeat;
    const Pattern offbeat = generate(settings, a);
    const Channel* off_kick = find_channel(offbeat, Instrument::Kick);
    CHECK(!off_kick->steps[0].on);
    CHECK(off_kick->steps[2].on);   // the offbeat eighth

    Rng b(3);
    settings.kick_feel = KickFeel::HalfTime;
    const Pattern half = generate(settings, b);
    const Channel* half_kick = find_channel(half, Instrument::Kick);
    CHECK_EQ(count_on(*half_kick), 4);   // one kick per two beats

    Rng c(3);
    settings.kick_feel = KickFeel::DoubleTime;
    const Pattern doubled = generate(settings, c);
    const Channel* double_kick = find_channel(doubled, Instrument::Kick);
    CHECK_EQ(count_on(*double_kick), 16);
}

TEST(drums, a_euclidean_hat_spreads_its_pulses_evenly) {
    Settings settings = base_settings();
    settings.hat_pulses = 8;
    Rng rng(4);
    const Pattern pattern = generate(settings, rng);
    const Channel* hat = find_channel(pattern, Instrument::ClosedHat);
    CHECK(hat != nullptr);
    CHECK_EQ(count_on(*hat), 8);
    // Eight pulses over 32 steps: one every four steps, on the beat.
    for (std::size_t i = 0; i < hat->steps.size(); ++i) {
        CHECK_EQ(hat->steps[i].on, (i % 4) == 0);
    }
}

TEST(drums, ghost_notes_are_quieter_than_the_hits_they_sit_between) {
    Settings settings = base_settings();
    settings.hat_pulses = 4;
    settings.ghost_probability = 0.8;
    Rng rng(5);
    const Pattern pattern = generate(settings, rng);
    const Channel* hat = find_channel(pattern, Instrument::ClosedHat);
    int ghosts = 0;
    int hits = 0;
    for (const auto& step : hat->steps) {
        if (!step.on) {
            continue;
        }
        if (step.ghost) {
            ++ghosts;
            CHECK(step.velocity < 60);
        } else {
            ++hits;
        }
    }
    CHECK(ghosts > 0);
    CHECK(hits >= 4);
}

TEST(drums, a_polyrhythm_channel_keeps_its_own_step_count) {
    Settings settings = base_settings();
    settings.polyrhythm_steps = 12;   // shaker cycles in three beats against four
    Rng rng(6);
    const Pattern pattern = generate(settings, rng);
    const Channel* shaker = find_channel(pattern, Instrument::Shaker);
    CHECK(shaker != nullptr);
    CHECK_EQ(shaker->steps.size(), 12u);
    const Channel* kick = find_channel(pattern, Instrument::Kick);
    CHECK_EQ(kick->steps.size(), 32u);
    // Exported, the shaker repeats to fill the pattern instead of stopping early.
    const auto exported = pattern.to_pattern();
    int shaker_notes = 0;
    for (const auto& note : exported.notes) {
        if (note.pitch == shaker->midi_note) {
            ++shaker_notes;
        }
    }
    // Five pulses per 12-step cycle, and the cycle repeats until the pattern ends
    // (the last repeat is cut short, so this is not exactly three whole cycles).
    CHECK(shaker_notes >= 10);
    Tick latest = 0;
    for (const auto& note : exported.notes) {
        if (note.pitch == shaker->midi_note) {
            latest = std::max(latest, note.start);
        }
    }
    CHECK(latest > static_cast<Tick>(shaker->steps.size()) * pattern.step_duration());
}

TEST(drums, mute_and_solo_decide_what_reaches_the_export) {
    Settings settings = base_settings();
    Rng rng(7);
    Pattern pattern = generate(settings, rng);
    const int total = static_cast<int>(pattern.to_pattern().note_count());
    CHECK(total > 0);
    for (auto& strip : pattern.channels) {
        strip.mute = strip.instrument == Instrument::Kick;
    }
    const int without_kick = static_cast<int>(pattern.to_pattern().note_count());
    CHECK(without_kick < total);
    for (auto& strip : pattern.channels) {
        strip.mute = false;
        strip.solo = strip.instrument == Instrument::ClosedHat;
    }
    const auto soloed = pattern.to_pattern();
    for (const auto& note : soloed.notes) {
        CHECK_EQ(note.pitch, 42);
    }
}

TEST(drums, the_same_seed_gives_the_same_pattern_and_a_new_seed_changes_it) {
    Settings settings = base_settings();
    settings.ghost_probability = 0.4;
    settings.kick_feel = KickFeel::Broken;
    Rng a(20261210);
    Rng b(20261210);
    Rng c(11);
    const Pattern first = generate(settings, a);
    const Pattern second = generate(settings, b);
    const Pattern other = generate(settings, c);
    CHECK_EQ(first.to_pattern().note_count(), second.to_pattern().note_count());
    for (std::size_t i = 0; i < first.channels.size(); ++i) {
        for (std::size_t s = 0; s < first.channels[i].steps.size(); ++s) {
            CHECK_EQ(first.channels[i].steps[s].on, second.channels[i].steps[s].on);
            CHECK_EQ(first.channels[i].steps[s].velocity, second.channels[i].steps[s].velocity);
        }
    }
    bool differs = false;
    for (std::size_t i = 0; i < first.channels.size() && !differs; ++i) {
        for (std::size_t s = 0; s < first.channels[i].steps.size(); ++s) {
            if (first.channels[i].steps[s].on != other.channels[i].steps[s].on) {
                differs = true;
                break;
            }
        }
    }
    CHECK(differs);
}

TEST(drums, a_fill_appears_only_in_the_last_bar_and_invalid_settings_are_refused) {
    Settings settings = base_settings();
    settings.bars = 2;
    settings.fill_last_bar = true;
    Rng rng(8);
    const Pattern pattern = generate(settings, rng);
    const Channel* snare = find_channel(pattern, Instrument::Snare);
    CHECK(snare != nullptr);
    int second_half = 0;
    for (std::size_t i = 16; i < snare->steps.size(); ++i) {
        if (snare->steps[i].on) {
            ++second_half;
        }
    }
    CHECK(second_half > 2);   // more than the plain backbeat in the last bar

    std::string error;
    Settings bad = base_settings();
    bad.resolution = 0;
    CHECK(!validate(bad, &error));
    bad = base_settings();
    bad.swing = 0.9;
    CHECK(!validate(bad, &error));
    bad = base_settings();
    bad.ratchet = 5;
    CHECK(!validate(bad, &error));
    bad = base_settings();
    bad.velocity = 0;
    CHECK(!validate(bad, &error));
}

TEST(drums, the_exported_pattern_lands_on_the_midi_grid_and_pairs_its_notes) {
    Settings settings = base_settings();
    Rng rng(9);
    const Pattern pattern = generate(settings, rng);
    const auto exported = pattern.to_pattern();
    CHECK_EQ(exported.notes.size(), exported.note_count());
    CHECK(exported.note_count() > 0u);
    const Tick bar = exported.ticks_per_bar();
    for (const auto& note : exported.notes) {
        CHECK(note.start >= 0);
        CHECK(note.start < exported.length_ticks());
        CHECK(note.duration > 0);
        CHECK(note.velocity >= kMinVelocity && note.velocity <= kMaxVelocity);
        CHECK_EQ(note.channel, 10);
        (void)bar;
    }
    // The same grid compiles to paired MIDI events with nothing left held.
    midi::CompileOptions options;
    options.ppq = exported.ppq;
    options.track = exported.track;
    const auto track = midi::compile_pattern(exported, options);
    int ons = 0;
    int offs = 0;
    for (const auto& event : track.events) {
        if (event.type == midi::MidiEventType::NoteOn && event.velocity > 0) {
            ++ons;
        } else if (event.type == midi::MidiEventType::NoteOff) {
            ++offs;
        }
    }
    CHECK_EQ(ons, static_cast<int>(exported.note_count()));
    CHECK_EQ(offs, ons);
}

TEST(drums, playing_the_exported_grid_allocates_nothing_and_leaves_no_notes_held) {
    Settings settings = base_settings();
    Rng rng(11);
    const auto exported = generate(settings, rng).to_pattern();
    midi::CompileOptions options;
    options.ppq = exported.ppq;
    options.track = exported.track;
    midi::MidiSequence sequence;
    sequence.ppq = exported.ppq;
    sequence.bpm = 120.0;
    sequence.tracks.push_back(midi::compile_pattern(exported, options));
    CHECK(sequence.validate(nullptr));

    midi::MidiScheduler scheduler;
    scheduler.prepare(48000.0, 512);
    scheduler.set_sequence(sequence);
    scheduler.play(0);
    const double seconds = (static_cast<double>(sequence.length_ticks()) /
                            static_cast<double>(sequence.ppq)) * 0.5 + 2.0;
    const int blocks = static_cast<int>(seconds * 48000.0 / 512.0) + 2;
    midi::ScheduledEvent buffer[512];
    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int i = 0; i < blocks; ++i) {
            scheduler.process(512, buffer, 512);
        }
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK_EQ(scheduler.active_note_count(), 0);
    CHECK(scheduler.stats().note_ons > 0);
    CHECK_EQ(scheduler.stats().note_ons, scheduler.stats().note_offs);
    CHECK_EQ(scheduler.stats().note_ons_dropped, static_cast<std::uint64_t>(0));
}

TEST(drums, the_settings_survive_a_project_round_trip) {
    project::Project project;
    project.seed = 20261210;
    project.drums.bars = 4;
    project.drums.resolution = 4;
    project.drums.swing = 0.12;
    project.drums.kick_feel = KickFeel::Broken;
    project.drums.kick_pulses = 5;
    project.drums.hat_pulses = 11;
    project.drums.shaker_pulses = 9;
    project.drums.open_hat_every = 2;
    project.drums.snare_pulses = 3;
    project.drums.clap_pulses = 4;
    project.drums.tom_pulses = 2;
    project.drums.conga_pulses = 6;
    project.drums.ghost_probability = 0.4;
    project.drums.step_probability = 0.9;
    project.drums.accent = 0.3;
    project.drums.velocity = 110;
    project.drums.ratchet = 2;
    project.drums.fill_last_bar = false;
    project.drums.polyrhythm_steps = 12;

    const std::string saved = project::to_json(project);
    project::Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(project::from_json(saved, loaded, &error, &warnings));
    CHECK(warnings.empty());
    CHECK_EQ(loaded.drums.bars, 4);
    CHECK_EQ(loaded.drums.resolution, 4);
    CHECK_NEAR(loaded.drums.swing, 0.12, 1e-9);
    CHECK_EQ(static_cast<int>(loaded.drums.kick_feel), static_cast<int>(KickFeel::Broken));
    CHECK_EQ(loaded.drums.kick_pulses, 5);
    CHECK_EQ(loaded.drums.hat_pulses, 11);
    CHECK_EQ(loaded.drums.shaker_pulses, 9);
    CHECK_EQ(loaded.drums.open_hat_every, 2);
    CHECK_EQ(loaded.drums.clap_pulses, 4);
    CHECK_EQ(loaded.drums.tom_pulses, 2);
    CHECK_EQ(loaded.drums.conga_pulses, 6);
    CHECK_NEAR(loaded.drums.ghost_probability, 0.4, 1e-9);
    CHECK_NEAR(loaded.drums.step_probability, 0.9, 1e-9);
    CHECK_EQ(loaded.drums.velocity, 110);
    CHECK_EQ(loaded.drums.ratchet, 2);
    CHECK(!loaded.drums.fill_last_bar);
    CHECK_EQ(loaded.drums.polyrhythm_steps, 12);
    CHECK_EQ(project::to_json(loaded), saved);

    // And the settings that came back generate the same pattern.
    Rng a(3);
    Rng b(3);
    const auto first = generate(project.drums, a);
    const auto second = generate(loaded.drums, b);
    CHECK_EQ(first.channels.size(), second.channels.size());
    for (std::size_t c = 0; c < first.channels.size(); ++c) {
        for (std::size_t i = 0; i < first.channels[c].steps.size(); ++i) {
            CHECK_EQ(first.channels[c].steps[i].on, second.channels[c].steps[i].on);
            CHECK_EQ(first.channels[c].steps[i].velocity, second.channels[c].steps[i].velocity);
        }
    }
}

TEST(drums, a_regenerated_project_carries_its_drum_pattern) {
    project::Project project;
    project.seed = 20261210;
    project.drums.bars = 2;
    project::regenerate(project);
    CHECK_EQ(project.patterns.size(), static_cast<std::size_t>(6));
    const auto& drum_pattern = project.patterns[5];
    CHECK_EQ(drum_pattern.name, std::string("Drums"));
    CHECK(!drum_pattern.notes.empty());
    for (const auto& note : drum_pattern.notes) {
        CHECK_EQ(note.channel, 10);
    }
    // Its own seed stream: changing the melody cannot move the drums.
    project::Project other = project;
    other.melody.density = 0.2;
    project::regenerate(other);
    CHECK_EQ(other.patterns[5].notes.size(), project.patterns[5].notes.size());
    for (std::size_t i = 0; i < project.patterns[5].notes.size(); ++i) {
        CHECK_EQ(other.patterns[5].notes[i].start, project.patterns[5].notes[i].start);
        CHECK_EQ(other.patterns[5].notes[i].pitch, project.patterns[5].notes[i].pitch);
    }
    // A different seed does move them.
    project::Project seeded = project;
    seeded.seed = project.seed + 1;
    project::regenerate(seeded);
    bool differs = seeded.patterns[5].notes.size() != project.patterns[5].notes.size();
    for (std::size_t i = 0; !differs && i < project.patterns[5].notes.size(); ++i) {
        differs = seeded.patterns[5].notes[i].start != project.patterns[5].notes[i].start ||
                  seeded.patterns[5].notes[i].pitch != project.patterns[5].notes[i].pitch;
    }
    CHECK(differs);
}

// ---- a per-bar density curve on the drum grid ----

namespace {

int steps_on_in_bar(const drums::Pattern& pattern, int bar) {
    const int per_bar = std::max(1, pattern.resolution * pattern.beats_per_bar);
    int count = 0;
    for (const auto& channel : pattern.channels) {
        for (std::size_t i = 0; i < channel.steps.size(); ++i) {
            if (!channel.steps[i].on) continue;
            if (static_cast<int>(i) / per_bar == bar) ++count;
        }
    }
    return count;
}

drums::Settings loose_grid() {
    drums::Settings settings;
    settings.ppq = 960;
    settings.bars = 4;
    settings.beats_per_bar = 4;
    settings.beat_unit = 4;
    settings.resolution = 4;
    settings.hat_pulses = 8;
    settings.step_probability = 0.6;   // a grid with holes in it, so a lift has something to fill
    settings.ghost_probability = 0.2;
    return settings;
}

}  // namespace

TEST(drums, no_density_curve_means_the_pattern_the_settings_alone_produce) {
    const drums::Settings settings = loose_grid();
    Rng a(4242);
    Rng b(4242);
    const drums::Pattern plain = drums::generate(settings, a);
    const drums::Pattern explicit_null = drums::generate(settings, b, nullptr);
    CHECK_EQ(plain.channels.size(), explicit_null.channels.size());
    for (std::size_t c = 0; c < plain.channels.size() && c < explicit_null.channels.size(); ++c) {
        CHECK_EQ(plain.channels[c].steps.size(), explicit_null.channels[c].steps.size());
        for (std::size_t i = 0; i < plain.channels[c].steps.size(); ++i) {
            CHECK_EQ(plain.channels[c].steps[i].on, explicit_null.channels[c].steps[i].on);
            CHECK_EQ(plain.channels[c].steps[i].velocity, explicit_null.channels[c].steps[i].velocity);
        }
    }
}

TEST(drums, a_density_curve_fills_the_bar_it_names_and_leaves_the_others) {
    const drums::Settings settings = loose_grid();
    // Bar 3 gets twice the density; every other bar is unchanged at 1.0.
    const std::vector<double> curve = {1.0, 1.0, 2.0, 1.0};
    Rng plain_rng(999);
    Rng lifted_rng(999);
    const drums::Pattern plain = drums::generate(settings, plain_rng);
    const drums::Pattern lifted = drums::generate(settings, lifted_rng, &curve);
    // The doubled bar keeps more of its steps. The other bars are not guaranteed to be
    // identical: a probability that reaches 1.0 consumes no random draw, so the stream
    // shifts for everything drawn after it. That is why the test pins the bar it names
    // and the total, not bar-by-bar equality.
    CHECK(steps_on_in_bar(lifted, 2) > steps_on_in_bar(plain, 2));
    int plain_total = 0;
    int lifted_total = 0;
    for (int bar = 0; bar < 4; ++bar) {
        plain_total += steps_on_in_bar(plain, bar);
        lifted_total += steps_on_in_bar(lifted, bar);
    }
    CHECK(lifted_total > plain_total);
    // A curve of all 1.0 is the same pattern as no curve at all.
    const std::vector<double> ones = {1.0, 1.0, 1.0, 1.0};
    Rng ones_rng(999);
    const drums::Pattern unchanged = drums::generate(settings, ones_rng, &ones);
    for (std::size_t c = 0; c < plain.channels.size(); ++c) {
        for (std::size_t i = 0; i < plain.channels[c].steps.size(); ++i) {
            CHECK_EQ(plain.channels[c].steps[i].on, unchanged.channels[c].steps[i].on);
        }
    }
}

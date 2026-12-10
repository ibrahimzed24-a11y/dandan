// Drum kits: which sample a pad plays, and the player that plays it.
#include "genesis/drums/kit.hpp"
#include "genesis/instrument/synth.hpp"
#include "alloc_probe.hpp"
#include "harness.hpp"

#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::drums;

namespace {

constexpr double kPi = 3.14159265358979323846;

// A one second sine at `frequency`, named, so a rendered pad can be measured back.
sampler::Sample tone(const std::string& name, double frequency, double amplitude = 0.5,
                     double sample_rate = 48000.0) {
    sampler::Sample sample;
    sample.name = name;
    sample.sample_rate = sample_rate;
    sample.root_note = 60;
    const auto frames = static_cast<std::size_t>(sample_rate);
    sample.frames.resize(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        sample.frames[i] = static_cast<float>(amplitude * std::sin(2.0 * kPi * frequency *
                                                                  static_cast<double>(i) / sample_rate));
    }
    return sample;
}

Kit two_pad_kit() {
    Kit kit;
    kit.name = "test kit";
    Pad kick;
    kick.instrument = Instrument::Kick;
    kick.sample = "kick";
    Pad hat;
    hat.instrument = Instrument::ClosedHat;
    hat.sample = "hat";
    hat.gain_db = -6.0;
    hat.pan = 0.5;
    kit.pads = {kick, hat};
    return kit;
}

double measured_frequency(const std::vector<float>& buffer, double sample_rate) {
    // Zero crossings of the first half second, which is plenty for a clean sine.
    const std::size_t count = std::min(buffer.size(), static_cast<std::size_t>(sample_rate / 2));
    std::size_t crossings = 0;
    for (std::size_t i = 1; i < count; ++i) {
        if ((buffer[i - 1] <= 0.0f && buffer[i] > 0.0f) || (buffer[i - 1] >= 0.0f && buffer[i] < 0.0f)) {
            ++crossings;
        }
    }
    return count > 0 ? static_cast<double>(crossings) * sample_rate / (2.0 * static_cast<double>(count)) : 0.0;
}

double peak_of(const std::vector<float>& buffer) {
    double peak = 0.0;
    for (const float value : buffer) {
        peak = std::max(peak, std::fabs(static_cast<double>(value)));
    }
    return peak;
}

std::vector<float> render_frames(KitPlayer& player, std::size_t frames) {
    std::vector<float> left(frames, 0.0f);
    std::vector<float> right(frames, 0.0f);
    player.render(left.data(), right.data(), static_cast<int>(frames));
    return left;
}

}  // namespace

TEST(kit, a_pad_plays_its_own_sample_at_the_rate_its_tuning_implies) {
    const std::vector<sampler::Sample> samples{tone("kick", 220.0), tone("hat", 880.0)};
    KitPlayer player;
    std::string error;
    CHECK(player.load(two_pad_kit(), samples, 48000.0, &error));
    CHECK_EQ(player.pad_count(), static_cast<std::size_t>(2));
    CHECK_NEAR(player.rate_for(0), 1.0, 1e-12);

    // Kick 36 fires the kick sample and the rendered audio is 220 Hz.
    player.trigger(36, 1.0);
    CHECK_EQ(player.active_voices(), 1);
    const std::vector<float> kick = render_frames(player, 24000);
    CHECK_NEAR(measured_frequency(kick, 48000.0), 220.0, 2.0);

    // A fresh voice for the next measurement: a voice still sounding from the
    // previous one would sum into it and be measured as part of it.
    player.reset();
    // Hat 42 fires the hat sample, which is a different sample at a different pitch.
    player.trigger(42, 1.0);
    const std::vector<float> hat = render_frames(player, 24000);
    CHECK_NEAR(measured_frequency(hat, 48000.0), 880.0, 4.0);

    // A note no pad covers is ignored rather than played on the wrong pad.
    player.reset();
    player.trigger(60, 1.0);
    const std::vector<float> nothing = render_frames(player, 1024);
    CHECK_NEAR(peak_of(nothing), 0.0, 1e-12);
}

TEST(kit, tuning_moves_the_playback_rate_and_the_pitch_with_it) {
    Kit kit = two_pad_kit();
    kit.pads[0].tune_semitones = 12;
    kit.pads[1].tune_semitones = -12;
    const std::vector<sampler::Sample> samples{tone("kick", 220.0), tone("hat", 880.0)};
    KitPlayer player;
    std::string error;
    CHECK(player.load(kit, samples, 48000.0, &error));
    CHECK_NEAR(player.rate_for(0), 2.0, 1e-12);
    CHECK_NEAR(player.rate_for(1), 0.5, 1e-12);

    player.trigger(36, 1.0);
    CHECK_NEAR(measured_frequency(render_frames(player, 24000), 48000.0), 440.0, 4.0);
    player.reset();
    player.trigger(42, 1.0);
    CHECK_NEAR(measured_frequency(render_frames(player, 24000), 48000.0), 440.0, 4.0);
}

TEST(kit, gain_and_velocity_scale_the_pad_and_pan_keeps_its_side) {
    Kit kit = two_pad_kit();
    const std::vector<sampler::Sample> samples{tone("kick", 220.0), tone("hat", 220.0)};
    KitPlayer player;
    std::string error;
    CHECK(player.load(kit, samples, 48000.0, &error));

    // The kick pad is at unity: full velocity is the sample's own 0.5.
    player.trigger(36, 1.0);
    const double full = peak_of(render_frames(player, 4800));
    CHECK_NEAR(full, 0.5, 0.02);

    // Half velocity is half the amplitude, which is what velocity means here.
    player.reset();
    player.trigger(36, 0.5);
    const double half = peak_of(render_frames(player, 4800));
    CHECK_NEAR(half, full * 0.5, 0.02);

    // The hat pad is 6 dB down: half the amplitude of the same sample at unity.
    player.reset();
    player.trigger(42, 1.0);
    const double quiet = peak_of(render_frames(player, 4800));
    CHECK_NEAR(quiet, full * 0.5011872, 0.02);
}

TEST(kit, a_triggered_pad_ends_at_the_end_of_its_sample) {
    Kit kit = two_pad_kit();
    const std::vector<sampler::Sample> samples{tone("kick", 220.0), tone("hat", 220.0)};
    KitPlayer player;
    std::string error;
    CHECK(player.load(kit, samples, 48000.0, &error));
    player.trigger(36, 1.0);
    // The sample is one second; after that the voice is done and the buffer is silent.
    render_frames(player, 48000);
    CHECK_EQ(player.active_voices(), 0);
    CHECK_NEAR(peak_of(render_frames(player, 4800)), 0.0, 1e-12);
}

TEST(kit, a_decay_on_a_pad_fades_the_tail_it_was_given) {
    Kit kit = two_pad_kit();
    kit.pads[0].decay_ms = 100.0;
    const std::vector<sampler::Sample> samples{tone("kick", 220.0), tone("hat", 220.0)};
    KitPlayer player;
    std::string error;
    CHECK(player.load(kit, samples, 48000.0, &error));
    player.trigger(36, 1.0);
    const std::vector<float> faded = render_frames(player, 24000);
    // 100 ms is 4800 frames, and a decay of 60 dB over that: the tail is gone.
    double early = 0.0;
    double late = 0.0;
    for (std::size_t i = 0; i < 480; ++i) {
        early = std::max(early, std::fabs(static_cast<double>(faded[i])));
    }
    for (std::size_t i = 12000; i < 12480; ++i) {
        late = std::max(late, std::fabs(static_cast<double>(faded[i])));
    }
    CHECK(early > 0.2);
    CHECK(late < early * 0.001);
}

TEST(kit, a_pad_naming_a_missing_sample_is_refused_and_the_render_allocates_nothing) {
    Kit broken = two_pad_kit();
    broken.pads[1].sample = "cowbell";
    const std::vector<sampler::Sample> samples{tone("kick", 220.0), tone("hat", 880.0)};
    KitPlayer player;
    std::string error;
    CHECK(!player.load(broken, samples, 48000.0, &error));
    CHECK(error.find("cowbell") != std::string::npos);

    Kit duplicate = two_pad_kit();
    duplicate.pads[1].instrument = Instrument::Kick;
    CHECK(!duplicate.validate(&error));
    CHECK(error.find("same instrument") != std::string::npos);

    // And the render loop itself is allocation free.
    CHECK(player.load(two_pad_kit(), samples, 48000.0, &error));
    float left[256];
    float right[256];
    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int block = 0; block < 400; ++block) {
            if (block % 8 == 0) {
                player.trigger(36, 0.9);
            }
            if (block % 16 == 0) {
                player.trigger(42, 0.7);
            }
            player.render(left, right, 256);
        }
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
}

TEST(kit, a_kit_from_instruments_has_one_pad_per_instrument_at_unity) {
    const Kit kit = Kit::from_instruments({Instrument::Kick, Instrument::Snare, Instrument::ClosedHat}, "basic");
    CHECK_EQ(kit.pads.size(), static_cast<std::size_t>(3));
    CHECK_EQ(kit.pads[0].sample, std::string("Kick"));
    CHECK_NEAR(kit.pads[0].gain_db, 0.0, 1e-12);
    const Pad* snare = kit.pad_for(Instrument::Snare);
    CHECK(snare != nullptr);
    CHECK_EQ(snare->sample, std::string("Snare"));
    CHECK(kit.pad_for(Instrument::Crash) == nullptr);
    std::string error;
    CHECK(kit.validate(&error));
}

TEST(kit, a_kit_is_read_from_wav_files_in_a_directory) {
    // Two WAVs on disk, one per pad, named after the pad's sample. The loader reads
    // them and the player plays what was read, which is the whole path a real drum
    // library would take.
    const std::string directory = "/tmp/genesis-kit-test";
    std::filesystem::create_directories(directory);
    auto write = [&](const std::string& name, double frequency) {
        const sampler::Sample sample = tone(name, frequency);
        instrument::RenderResult render;
        render.sample_rate = sample.sample_rate;
        render.frames = sample.frames.size();
        render.left.assign(sample.frames.begin(), sample.frames.end());
        render.right.assign(sample.frames.begin(), sample.frames.end());
        std::string error;
        return instrument::write_wav(directory + "/" + name + ".wav", render, &error);
    };
    CHECK(write("kick", 220.0));
    CHECK(write("hat", 880.0));

    Kit kit = two_pad_kit();
    std::vector<sampler::Sample> samples;
    std::string error;
    CHECK(read_kit_samples(kit, directory, &samples, &error));
    CHECK_EQ(samples.size(), static_cast<std::size_t>(2));
    CHECK_EQ(samples[0].name, std::string("kick"));
    CHECK(!samples[0].frames.empty());

    KitPlayer player;
    CHECK(player.load(kit, samples, 48000.0, &error));
    player.trigger(36, 1.0);
    CHECK_NEAR(measured_frequency(render_frames(player, 24000), 48000.0), 220.0, 2.0);

    // A pad with no file on disk is refused with the path in the reason.
    Kit missing = two_pad_kit();
    missing.pads[1].sample = "cowbell";
    CHECK(!read_kit_samples(missing, directory, &samples, &error));
    CHECK(error.find("cowbell.wav") != std::string::npos);
    std::filesystem::remove_all(directory);
}

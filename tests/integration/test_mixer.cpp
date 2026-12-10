// The mixer model and its routing graph. No audio: these are the rules the audio
// engine will depend on, checked on the graph itself.
#include "genesis/mixer/automation.hpp"
#include "genesis/mixer/mixer.hpp"
#include "genesis/mixer/processor.hpp"
#include "alloc_probe.hpp"
#include "harness.hpp"

#include <string>

using namespace genesis;
using namespace genesis::mixer;

namespace {

Channel make(const std::string& name, ChannelKind kind = ChannelKind::Instrument) {
    Channel channel;
    channel.name = name;
    channel.kind = kind;
    return channel;
}

// Two instruments into a bus, the bus into the master.
Mixer routed_mixer(int* bus, int* lead, int* pad) {
    Mixer mixer;
    *bus = mixer.add_channel(make("bus", ChannelKind::Bus));
    *lead = mixer.add_channel(make("lead"));
    *pad = mixer.add_channel(make("pad"));
    mixer.mutable_channel(*lead)->output = *bus;
    mixer.mutable_channel(*pad)->output = *bus;
    return mixer;
}

}  // namespace

TEST(mixer, a_centred_channel_is_three_db_down_on_both_sides) {
    Mixer mixer;
    const int index = mixer.add_channel(make("lead"));
    const Gain gain = mixer.output_gain(index);
    CHECK(gain.audible);
    CHECK_NEAR(gain.left, 0.70710678, 1e-6);
    CHECK_NEAR(gain.right, 0.70710678, 1e-6);
}

TEST(mixer, the_fader_is_in_decibels_and_pan_moves_the_image) {
    Mixer mixer;
    const int index = mixer.add_channel(make("lead"));
    mixer.mutable_channel(index)->volume_db = -6.0;
    const Gain quieter = mixer.output_gain(index);
    CHECK_NEAR(quieter.left, 0.70710678 * 0.50118723, 1e-5);
    mixer.mutable_channel(index)->volume_db = 0.0;
    mixer.mutable_channel(index)->pan = -1.0;
    const Gain left = mixer.output_gain(index);
    CHECK_NEAR(left.left, 1.0, 1e-6);
    CHECK_NEAR(left.right, 0.0, 1e-6);
    mixer.mutable_channel(index)->pan = 1.0;
    const Gain right = mixer.output_gain(index);
    CHECK_NEAR(right.left, 0.0, 1e-6);
    CHECK_NEAR(right.right, 1.0, 1e-6);
}

TEST(mixer, mute_silences_a_channel_and_a_bus_silences_what_feeds_it) {
    int bus = 0;
    int lead = 0;
    int pad = 0;
    Mixer mixer = routed_mixer(&bus, &lead, &pad);
    CHECK(mixer.output_gain(lead).audible);
    mixer.mutable_channel(lead)->mute = true;
    CHECK(!mixer.output_gain(lead).audible);
    CHECK_NEAR(mixer.output_gain(lead).left, 0.0, 1e-12);
    CHECK(mixer.output_gain(pad).audible);
    mixer.mutable_channel(bus)->mute = true;
    CHECK(!mixer.output_gain(pad).audible);
    CHECK(!mixer.output_gain(bus).audible);
}

TEST(mixer, solo_silences_the_rest_but_keeps_its_own_path_open) {
    int bus = 0;
    int lead = 0;
    int pad = 0;
    Mixer mixer = routed_mixer(&bus, &lead, &pad);
    const int drums = mixer.add_channel(make("drums"));
    mixer.mutable_channel(lead)->solo = true;
    CHECK(mixer.any_solo());
    CHECK(mixer.is_audible(lead));
    CHECK(mixer.is_audible(bus));    // the bus carries the soloed channel
    CHECK(!mixer.is_audible(pad));   // same bus, but not soloed
    CHECK(!mixer.is_audible(drums));
    CHECK(mixer.output_gain(lead).audible);
    CHECK_NEAR(mixer.output_gain(pad).left, 0.0, 1e-12);
    // Two solos are both heard.
    mixer.mutable_channel(drums)->solo = true;
    CHECK(mixer.is_audible(drums));
    CHECK(mixer.is_audible(lead));
    CHECK(!mixer.is_audible(pad));
}

TEST(mixer, a_bus_gain_multiplies_into_the_master_gain) {
    int bus = 0;
    int lead = 0;
    int pad = 0;
    Mixer mixer = routed_mixer(&bus, &lead, &pad);
    mixer.mutable_channel(lead)->volume_db = -6.0;
    mixer.mutable_channel(bus)->volume_db = -6.0;
    const Gain gain = mixer.output_gain(lead);
    CHECK_NEAR(gain.left, 0.70710678 * 0.50118723 * 0.50118723, 1e-5);
}

TEST(mixer, sends_are_pre_or_post_fader_and_never_route_through_the_fader_twice) {
    int bus = 0;
    int lead = 0;
    int pad = 0;
    Mixer mixer = routed_mixer(&bus, &lead, &pad);
    const int reverb = mixer.add_channel(make("reverb", ChannelKind::Bus));
    Send post;
    post.destination = reverb;
    post.level = 0.5;
    Send pre = post;
    pre.pre_fader = true;
    mixer.mutable_channel(lead)->sends = {post, pre};
    mixer.mutable_channel(lead)->volume_db = -6.0;
    CHECK_NEAR(mixer.send_gain(lead, 0), 0.5 * 0.50118723, 1e-6);   // post-fader
    CHECK_NEAR(mixer.send_gain(lead, 1), 0.5, 1e-9);                // pre-fader
    CHECK_NEAR(mixer.send_gain(lead, 7), 0.0, 1e-12);               // no such send
    mixer.mutable_channel(lead)->mute = true;
    CHECK_NEAR(mixer.send_gain(lead, 0), 0.0, 1e-12);               // muted sends nothing
}

TEST(mixer, cycles_and_dangling_routes_are_refused) {
    Mixer mixer;
    const int a = mixer.add_channel(make("a", ChannelKind::Bus));
    const int b = mixer.add_channel(make("b", ChannelKind::Bus));
    std::string error;
    CHECK(mixer.validate(&error));
    mixer.mutable_channel(a)->output = b;
    mixer.mutable_channel(b)->output = a;
    CHECK(!mixer.validate(&error));
    CHECK(error.find("cycle") != std::string::npos);

    mixer.mutable_channel(b)->output = Channel::kMaster;
    CHECK(mixer.validate(&error));
    mixer.mutable_channel(a)->output = a;
    CHECK(!mixer.validate(&error));
    mixer.mutable_channel(a)->output = 99;
    CHECK(!mixer.validate(&error));
}

TEST(mixer, a_send_that_feeds_back_into_its_own_channel_is_a_cycle) {
    Mixer mixer;
    const int a = mixer.add_channel(make("a", ChannelKind::Bus));
    const int b = mixer.add_channel(make("b", ChannelKind::Bus));
    // b feeds a, and a sends into b: the signal can return to where it started.
    mixer.mutable_channel(a)->output = b;
    mixer.mutable_channel(b)->output = a;
    std::string error;
    CHECK(!mixer.validate(&error));   // already a routing cycle
    mixer.mutable_channel(b)->output = Channel::kMaster;
    CHECK(mixer.validate(&error));
    // Now a plain send into a bus that does not feed back is fine...
    Send send;
    send.destination = b;
    send.level = 1.0;
    mixer.mutable_channel(a)->sends = {send};
    CHECK(mixer.validate(&error));
    // ...but a send into a channel that feeds a is a cycle.
    mixer.mutable_channel(b)->output = a;
    mixer.mutable_channel(a)->output = Channel::kMaster;
    CHECK(!mixer.validate(&error));
    CHECK(error.find("cycle") != std::string::npos);
}

TEST(mixer, bad_values_and_a_full_board_are_refused_rather_than_clamped) {
    Mixer mixer;
    const int index = mixer.add_channel(make("lead"));
    std::string error;
    mixer.mutable_channel(index)->volume_db = 100.0;
    CHECK(!mixer.validate(&error));
    mixer.mutable_channel(index)->volume_db = 0.0;
    mixer.mutable_channel(index)->pan = 2.0;
    CHECK(!mixer.validate(&error));
    mixer.mutable_channel(index)->pan = 0.0;
    Insert insert;
    insert.plugin = "some.plugin";
    insert.wet = 1.5;
    mixer.mutable_channel(index)->inserts = {insert};
    CHECK(!mixer.validate(&error));
    mixer.mutable_channel(index)->inserts.clear();
    CHECK(mixer.validate(&error));
    while (mixer.channel_count() < Mixer::kMaxChannels) {
        CHECK(mixer.add_channel(make("more")) >= 0);
    }
    CHECK_EQ(mixer.add_channel(make("overflow")), -1);
}

TEST(mixer, insert_order_is_kept_and_bypass_and_wet_are_per_slot) {
    Mixer mixer;
    const int index = mixer.add_channel(make("lead"));
    Insert eq;
    eq.plugin = "genesis.eq";
    Insert comp;
    comp.plugin = "genesis.compressor";
    comp.bypassed = true;
    comp.wet = 0.35;
    mixer.mutable_channel(index)->inserts = {eq, comp};
    const Channel& channel = mixer.channel(index);
    CHECK_EQ(channel.inserts.size(), 2u);
    CHECK_EQ(channel.inserts[0].plugin, std::string("genesis.eq"));
    CHECK_EQ(channel.inserts[1].plugin, std::string("genesis.compressor"));
    CHECK(channel.inserts[1].bypassed);
    CHECK_NEAR(channel.inserts[1].wet, 0.35, 1e-12);
}

namespace {

std::vector<double> sine_buffer(double amplitude, double frequency_hz, double sample_rate, std::size_t frames,
                                double phase_offset = 0.0) {
    std::vector<double> out(frames, 0.0);
    for (std::size_t i = 0; i < frames; ++i) {
        out[i] = amplitude * std::sin(2.0 * 3.14159265358979323846 * frequency_hz *
                                          static_cast<double>(i) / sample_rate + phase_offset);
    }
    return out;
}

double rms(const std::vector<double>& buffer, std::size_t from = 0) {
    if (from >= buffer.size()) {
        return 0.0;
    }
    double sum = 0.0;
    for (std::size_t i = from; i < buffer.size(); ++i) {
        sum += buffer[i] * buffer[i];
    }
    return std::sqrt(sum / static_cast<double>(buffer.size() - from));
}

}  // namespace

TEST(mixer, an_insert_runs_its_dsp_on_that_channel_only) {
    Mixer mixer;
    Channel low;
    low.name = "low";
    Channel high;
    high.name = "high";
    // The second channel gets a 4 kHz high-pass insert.
    dsp::Biquad filter;
    dsp::BiquadSettings eq;
    eq.kind = dsp::FilterKind::HighPass;
    eq.frequency_hz = 4000.0;
    eq.q = 0.707;
    std::string error;
    CHECK(filter.configure(eq, 48000.0, &error));
    Insert insert;
    insert.plugin = "hp";
    insert.effect = dsp::Effect{filter};
    high.inserts.push_back(insert);
    CHECK(mixer.add_channel(low) >= 0);
    CHECK(mixer.add_channel(high) >= 0);

    MixerProcessor processor;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    CHECK_EQ(processor.prepared_channels(), 2);
    CHECK_EQ(processor.chain_size(0), static_cast<std::size_t>(0));
    CHECK_EQ(processor.chain_size(1), static_cast<std::size_t>(1));

    const std::size_t frames = 4800;
    const auto tone = sine_buffer(0.5, 200.0, 48000.0, frames);
    std::vector<Source> sources(2);
    sources[0] = Source{tone.data(), tone.data(), frames};
    sources[1] = Source{tone.data(), tone.data(), frames};

    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    CHECK_EQ(left.size(), frames);

    // The channel with the high-pass is almost silent at 200 Hz; the plain one
    // passes the tone at its own level. Both are centred, so each is 3 dB down
    // on each side, and the master is their sum.
    const double plain = processor.channel_meter(0).rms_db();
    const double filtered = processor.channel_meter(1).rms_db();
    CHECK(filtered < plain - 30.0);
    CHECK_NEAR(plain, 10.0 * std::log10(0.125 * 0.5), 0.5);   // 0.5 sine, equal-power centre
    CHECK(rms(left, 1000) > 0.0);
    CHECK_NEAR(processor.master_meter().correlation(), 1.0, 1e-3);   // left and right are the same signal

    // Bypassing the insert puts the tone back.
    mixer.mutable_channel(1)->inserts[0].bypassed = true;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK_NEAR(processor.channel_meter(1).rms_db(), plain, 0.5);
}

TEST(mixer, a_hosted_plugin_insert_is_reported_and_skipped_rather_than_faked) {
    Mixer mixer;
    Channel channel;
    channel.name = "vst";
    Insert hosted;
    hosted.plugin = "com.example.some-synth";
    channel.inserts.push_back(hosted);
    CHECK(mixer.add_channel(channel) >= 0);
    MixerProcessor processor;
    std::string error;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    CHECK(!error.empty());
    CHECK_EQ(processor.chain_size(0), static_cast<std::size_t>(0));
}

TEST(mixer, mute_and_fader_change_what_reaches_the_master) {
    Mixer mixer;
    Channel channel;
    channel.name = "one";
    CHECK(mixer.add_channel(channel) >= 0);
    MixerProcessor processor;
    std::string error;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    const std::size_t frames = 4800;
    const auto tone = sine_buffer(0.5, 440.0, 48000.0, frames);
    std::vector<Source> sources(1);
    sources[0] = Source{tone.data(), tone.data(), frames};
    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    const double open_level = rms(left, 1000);

    // -6 dB on the fader is half the amplitude.
    mixer.mutable_channel(0)->volume_db = -6.0;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    const double quieter = rms(left, 1000);
    CHECK_NEAR(quieter / open_level, 0.501, 0.02);

    // Muted is silent, and the meter says so rather than the buffer being stale.
    mixer.mutable_channel(0)->mute = true;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK_NEAR(rms(left), 0.0, 1e-12);
    CHECK(processor.channel_meter(0).peak_db() < -200.0);
}

TEST(mixer, a_post_fader_send_carries_audio_to_a_return_and_follows_the_fader) {
    Mixer mixer;
    Channel source;
    source.name = "synth";
    Channel ret;
    ret.name = "reverb return";
    ret.kind = ChannelKind::Bus;
    Send send;
    send.destination = 1;
    send.level = 0.5;
    send.pre_fader = false;
    source.sends.push_back(send);
    CHECK(mixer.add_channel(source) >= 0);
    CHECK(mixer.add_channel(ret) >= 0);

    MixerProcessor processor;
    std::string error;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    const std::size_t frames = 4800;
    const auto tone = sine_buffer(0.5, 440.0, 48000.0, frames);
    std::vector<Source> sources(2);
    sources[0] = Source{tone.data(), tone.data(), frames};

    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    const double return_level = processor.channel_meter(1).rms_db();
    const double direct_level = processor.channel_meter(0).rms_db();
    // 0.5 send on a centred channel is another 6 dB down from the channel itself.
    CHECK_NEAR(return_level, direct_level - 6.0, 0.6);

    // Halving the fader halves both the direct signal and the post-fader send.
    mixer.mutable_channel(0)->volume_db = -6.0;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK_NEAR(processor.channel_meter(1).rms_db(), return_level - 6.0, 0.6);

    // A muted channel sends nothing at all.
    mixer.mutable_channel(0)->mute = true;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK(processor.channel_meter(1).peak_db() < -200.0);
}

TEST(mixer, a_pre_fader_send_ignores_the_fader_and_mute_still_closes_it) {
    Mixer mixer;
    Channel source;
    source.name = "synth";
    Channel ret;
    ret.name = "cue";
    ret.kind = ChannelKind::Bus;
    Send send;
    send.destination = 1;
    send.level = 1.0;
    send.pre_fader = true;
    source.sends.push_back(send);
    CHECK(mixer.add_channel(source) >= 0);
    CHECK(mixer.add_channel(ret) >= 0);

    MixerProcessor processor;
    std::string error;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    const std::size_t frames = 4800;
    const auto tone = sine_buffer(0.5, 440.0, 48000.0, frames);
    std::vector<Source> sources(2);
    sources[0] = Source{tone.data(), tone.data(), frames};
    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    const double before = processor.channel_meter(1).rms_db();
    const double direct_before = processor.channel_meter(0).rms_db();
    // A pre-fader send at unity reaches the return at the channel's own level,
    // because both are centred and the fader is at unity.
    CHECK_NEAR(before, direct_before, 0.5);

    // Pulling the fader down does not touch the pre-fader send.
    mixer.mutable_channel(0)->volume_db = -20.0;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK_NEAR(processor.channel_meter(1).rms_db(), before, 0.3);
    CHECK(processor.channel_meter(0).rms_db() < direct_before - 15.0);
}

TEST(mixer, a_return_bus_runs_its_own_insert_and_feeds_the_master) {
    Mixer mixer;
    Channel source;
    source.name = "synth";
    Channel ret;
    ret.name = "return";
    ret.kind = ChannelKind::Bus;
    dsp::Biquad filter;
    dsp::BiquadSettings eq;
    eq.kind = dsp::FilterKind::HighPass;
    eq.frequency_hz = 4000.0;
    eq.q = 0.707;
    std::string error;
    CHECK(filter.configure(eq, 48000.0, &error));
    Insert insert;
    insert.plugin = "return hp";
    insert.effect = dsp::Effect{filter};
    ret.inserts.push_back(insert);
    Send send;
    send.destination = 1;
    send.level = 1.0;
    send.pre_fader = true;
    source.sends.push_back(send);
    CHECK(mixer.add_channel(source) >= 0);
    CHECK(mixer.add_channel(ret) >= 0);

    MixerProcessor processor;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    const std::size_t frames = 4800;
    const auto tone = sine_buffer(0.5, 200.0, 48000.0, frames);
    std::vector<Source> sources(2);
    sources[0] = Source{tone.data(), tone.data(), frames};
    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    // The return's high-pass removes the 200 Hz tone it was sent, so the bus
    // meter is far below the channel that fed it.
    CHECK(processor.channel_meter(1).rms_db() < processor.channel_meter(0).rms_db() - 30.0);
    // And the master still carries the dry channel.
    CHECK(processor.master_meter().rms_db() > -20.0);
}

TEST(mixer, a_sidechain_compressor_ducks_the_target_from_another_channel) {
    Mixer mixer;
    Channel pad;
    pad.name = "pad";
    Channel key;
    key.name = "kick key";
    dsp::Compressor compressor;
    dsp::CompressorSettings settings;
    settings.threshold_db = -20.0;
    settings.ratio = 8.0;
    settings.attack_ms = 1.0;
    settings.release_ms = 80.0;
    settings.knee_db = 0.0;
    std::string error;
    CHECK(compressor.configure(settings, 48000.0, &error));
    Insert insert;
    insert.plugin = "sc comp";
    insert.effect = dsp::Effect{compressor};
    insert.sidechain = 1;   // the detector reads channel 1
    pad.inserts.push_back(insert);
    CHECK(mixer.add_channel(pad) >= 0);
    CHECK(mixer.add_channel(key) >= 0);

    MixerProcessor processor;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    const std::size_t frames = 4800;
    // The pad is a quiet steady tone; the key is loud, so the pad must be pulled
    // down even though its own level is under the threshold.
    const auto pad_tone = sine_buffer(0.02, 300.0, 48000.0, frames);
    const auto loud_key = sine_buffer(0.8, 60.0, 48000.0, frames);
    const auto quiet_key = sine_buffer(0.0005, 60.0, 48000.0, frames);
    std::vector<Source> sources(2);
    sources[0] = Source{pad_tone.data(), pad_tone.data(), frames};
    sources[1] = Source{loud_key.data(), loud_key.data(), frames};
    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    const double ducked = processor.channel_meter(0).rms_db();

    // A fresh processor for the quiet key, so the compressor's release from the
    // loud run cannot colour the measurement.
    sources[1] = Source{quiet_key.data(), quiet_key.data(), frames};
    MixerProcessor quiet_run;
    CHECK(quiet_run.prepare(mixer, 48000.0, &error));
    quiet_run.process(mixer, sources, left, right);
    const double open = quiet_run.channel_meter(0).rms_db();

    CHECK(ducked < open - 12.0);   // the pad is more than 12 dB down while the key hits
}

TEST(mixer, a_parallel_insert_sums_with_the_dry_signal_instead_of_replacing_it) {
    Mixer mixer;
    Channel channel;
    channel.name = "parallel";
    dsp::Compressor compressor;
    dsp::CompressorSettings settings;
    settings.threshold_db = -30.0;
    settings.ratio = 20.0;
    settings.attack_ms = 1.0;
    settings.release_ms = 50.0;
    settings.knee_db = 0.0;
    std::string error;
    CHECK(compressor.configure(settings, 48000.0, &error));
    Insert insert;
    insert.plugin = "parallel comp";
    insert.effect = dsp::Effect{compressor};
    insert.parallel = true;
    insert.wet = 1.0;
    channel.inserts.push_back(insert);
    CHECK(mixer.add_channel(channel) >= 0);

    MixerProcessor processor;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    const std::size_t frames = 4800;
    const auto tone = sine_buffer(0.5, 440.0, 48000.0, frames);
    std::vector<Source> sources(1);
    sources[0] = Source{tone.data(), tone.data(), frames};
    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    const double parallel_level = processor.channel_meter(0).rms_db();

    // In series the same compressor would take the tone far down; in parallel the
    // dry signal is still there, so the level stays close to the dry one.
    mixer.mutable_channel(0)->inserts[0].parallel = false;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    const double series_level = processor.channel_meter(0).rms_db();
    CHECK(parallel_level > series_level + 10.0);
    const double dry_level = 10.0 * std::log10(0.125 * 0.5);
    CHECK(parallel_level > dry_level - 6.0);
}

namespace {

Mixer one_channel_mixer() {
    Mixer mixer;
    Channel channel;
    channel.name = "automated";
    Send send;
    send.destination = 0;
    send.level = 0.5;
    channel.sends.push_back(send);
    mixer.add_channel(channel);
    return mixer;
}

AutomationLane volume_lane(AutomationMode mode) {
    AutomationLane lane;
    lane.target = AutomationTarget::Volume;
    lane.channel = 0;
    lane.mode = mode;
    lane.points = {{0, -20.0}, {3840, 0.0}};
    return lane;
}

}  // namespace

TEST(mixer, a_read_lane_drives_its_parameter_along_the_transport) {
    Mixer mixer = one_channel_mixer();
    AutomationEngine automation;
    CHECK_EQ(automation.add_lane(volume_lane(AutomationMode::Read)), 0);

    CHECK(automation.advance(0, mixer, true) > 0);
    CHECK_NEAR(mixer.channel(0).volume_db, -20.0, 1e-9);
    CHECK(automation.advance(1920, mixer, true) > 0);
    CHECK_NEAR(mixer.channel(0).volume_db, -10.0, 0.01);   // half way between the points
    CHECK(automation.advance(3840, mixer, true) > 0);
    CHECK_NEAR(mixer.channel(0).volume_db, 0.0, 1e-9);
    // Past the last point the lane holds its value instead of snapping back.
    CHECK(automation.advance(9000, mixer, true) > 0);
    CHECK_NEAR(mixer.channel(0).volume_db, 0.0, 1e-9);

    // A lane with no points leaves the parameter alone.
    AutomationEngine empty;
    AutomationLane blank;
    blank.target = AutomationTarget::Pan;
    blank.channel = 0;
    CHECK_EQ(empty.add_lane(blank), 0);
    mixer.mutable_channel(0)->pan = 0.25;
    CHECK_EQ(empty.advance(480, mixer, true), 0);
    CHECK_NEAR(mixer.channel(0).pan, 0.25, 1e-12);
}

TEST(mixer, write_records_the_current_value_and_touch_only_while_held) {
    Mixer mixer = one_channel_mixer();
    AutomationEngine automation;
    CHECK_EQ(automation.add_lane(volume_lane(AutomationMode::Write)), 0);
    mixer.mutable_channel(0)->volume_db = -6.0;
    CHECK(automation.advance(960, mixer, true) > 0);
    CHECK(automation.advance(1920, mixer, true) > 0);
    // Two points recorded at the transport positions, with the value that was on
    // the fader, and the original lane's points are still there behind them.
    const AutomationLane& lane = automation.lane(0);
    bool found_960 = false;
    bool found_1920 = false;
    for (const auto& point : lane.points) {
        if (point.tick == 960) {
            found_960 = point.value == -6.0;
        }
        if (point.tick == 1920) {
            found_1920 = point.value == -6.0;
        }
    }
    CHECK(found_960);
    CHECK(found_1920);

    // Touch: nothing is recorded while the control is not held, and the lane reads
    // back over the parameter instead.
    Mixer touch_mixer = one_channel_mixer();
    AutomationEngine touch;
    CHECK_EQ(touch.add_lane(volume_lane(AutomationMode::Touch)), 0);
    touch_mixer.mutable_channel(0)->volume_db = 3.0;
    touch.advance(1920, touch_mixer, true);
    CHECK_NEAR(touch_mixer.channel(0).volume_db, -10.0, 0.01);   // read, not the 3 dB on the fader
    touch.lane(0).touching = true;
    touch_mixer.mutable_channel(0)->volume_db = 3.0;
    touch.advance(2000, touch_mixer, true);
    bool recorded = false;
    for (const auto& point : touch.lane(0).points) {
        if (point.tick == 2000 && point.value == 3.0) {
            recorded = true;
        }
    }
    CHECK(recorded);
}

TEST(mixer, latch_keeps_writing_after_release_until_the_transport_stops) {
    Mixer mixer = one_channel_mixer();
    AutomationEngine automation;
    CHECK_EQ(automation.add_lane(volume_lane(AutomationMode::Latch)), 0);
    mixer.mutable_channel(0)->volume_db = -3.0;
    automation.lane(0).touching = true;
    automation.advance(1000, mixer, true);
    automation.lane(0).touching = false;
    // Still writing after the release, which is the difference from Touch.
    mixer.mutable_channel(0)->volume_db = -9.0;
    automation.advance(2000, mixer, true);
    bool written_after_release = false;
    for (const auto& point : automation.lane(0).points) {
        if (point.tick == 2000 && point.value == -9.0) {
            written_after_release = true;
        }
    }
    CHECK(written_after_release);

    // Stopping the transport ends the latch, so the lane reads again.
    automation.advance(2500, mixer, false);
    mixer.mutable_channel(0)->volume_db = -9.0;
    automation.advance(3000, mixer, true);
    CHECK(mixer.channel(0).volume_db > -9.0);   // the lane's own shape, not the fader
}

TEST(mixer, automation_targets_cover_sends_and_the_master_and_bad_lanes_are_refused) {
    Mixer mixer = one_channel_mixer();
    AutomationEngine automation;
    AutomationLane send_lane;
    send_lane.target = AutomationTarget::SendLevel;
    send_lane.channel = 0;
    send_lane.send = 0;
    send_lane.points = {{0, 0.0}, {960, 1.0}};
    CHECK_EQ(automation.add_lane(send_lane), 0);
    automation.advance(480, mixer, true);
    CHECK_NEAR(mixer.channel(0).sends[0].level, 0.5, 0.01);

    AutomationLane master;
    master.target = AutomationTarget::MasterVolume;
    master.points = {{0, -6.0}};
    CHECK_EQ(automation.add_lane(master), 1);
    automation.advance(480, mixer, true);
    CHECK_NEAR(mixer.master_volume_db(), -6.0, 1e-9);

    AutomationLane bad;
    bad.target = AutomationTarget::Volume;
    bad.channel = -1;
    std::string error;
    CHECK(!bad.validate(&error));
    CHECK_EQ(automation.add_lane(bad), -1);
    AutomationLane bad_send;
    bad_send.target = AutomationTarget::SendLevel;
    bad_send.channel = 0;
    CHECK(!bad_send.validate(&error));
    CHECK(automation_target_name(AutomationTarget::SendLevel) == "send_level");
    CHECK(automation_mode_name(AutomationMode::Latch) == "latch");
}

TEST(mixer, the_master_chain_runs_on_the_summed_output_and_bypass_is_an_ab_switch) {
    Mixer mixer;
    Channel channel;
    channel.name = "lead";
    CHECK(mixer.add_channel(channel) >= 0);
    // A 4 kHz high-pass on the master, with a 200 Hz tone going in.
    dsp::Biquad filter;
    dsp::BiquadSettings eq;
    eq.kind = dsp::FilterKind::HighPass;
    eq.frequency_hz = 4000.0;
    eq.q = 0.707;
    std::string error;
    CHECK(filter.configure(eq, 48000.0, &error));
    Insert insert;
    insert.plugin = "master_hp";
    insert.effect = dsp::Effect{filter};
    mixer.master_inserts().push_back(insert);

    MixerProcessor processor;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    CHECK_EQ(processor.master_chain_size(), static_cast<std::size_t>(1));
    const std::size_t frames = 4800;
    const auto tone = sine_buffer(0.5, 200.0, 48000.0, frames);
    const std::vector<Source> sources{Source{tone.data(), tone.data(), frames}};

    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    const double filtered = processor.master_meter().rms_db();
    const double filtered_rms = rms(left, 1000);

    // The A/B switch skips the chain without losing it: the tone comes back.
    mixer.master_monitor_bypass() = true;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    const double open = processor.master_meter().rms_db();
    CHECK(filtered < open - 30.0);
    CHECK(filtered_rms < rms(left, 1000) * 0.05);

    // And the chain is still there when the switch goes back.
    mixer.master_monitor_bypass() = false;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK_NEAR(processor.master_meter().rms_db(), filtered, 0.01);
}

TEST(mixer, the_master_fader_applies_to_the_output_and_the_meter_reads_it) {
    Mixer mixer;
    Channel channel;
    channel.name = "lead";
    CHECK(mixer.add_channel(channel) >= 0);
    MixerProcessor processor;
    std::string error;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    const std::size_t frames = 4800;
    const auto tone = sine_buffer(0.5, 200.0, 48000.0, frames);
    const std::vector<Source> sources{Source{tone.data(), tone.data(), frames}};

    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    const double unity_rms = rms(left, 1000);
    const double unity_meter = processor.master_meter().rms_db();
    CHECK(unity_rms > 0.0);

    // -6 dB on the master is half the amplitude, and the meter must agree with the
    // buffer rather than reading the level that went into the chain.
    mixer.master_volume_db() = -6.0;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK_NEAR(rms(left, 1000), unity_rms * 0.5011872, 1e-3);
    CHECK_NEAR(processor.master_meter().rms_db(), unity_meter - 6.0, 0.02);

    // A master automation lane drives the same fader the processor reads.
    AutomationEngine automation;
    AutomationLane lane;
    lane.target = AutomationTarget::MasterVolume;
    lane.points = {{0, 0.0}, {960, -12.0}};
    CHECK_EQ(automation.add_lane(lane), 0);
    automation.advance(480, mixer, true);
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK_NEAR(processor.master_meter().rms_db(), unity_meter - 6.0, 0.05);
}

TEST(mixer, master_metering_reports_peak_rms_clipping_and_correlation_of_what_left) {
    Mixer mixer;
    Channel a;
    a.name = "a";
    Channel b;
    b.name = "b";
    CHECK(mixer.add_channel(a) >= 0);
    CHECK(mixer.add_channel(b) >= 0);
    // Two centred channels at 0.9 sum past full scale, so the meter has to see
    // clipping in the output rather than in either channel.
    MixerProcessor processor;
    std::string error;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    const std::size_t frames = 4800;
    const auto tone = sine_buffer(0.9, 200.0, 48000.0, frames);
    std::vector<Source> sources(2);
    sources[0] = Source{tone.data(), tone.data(), frames};
    sources[1] = Source{tone.data(), tone.data(), frames};

    std::vector<double> left;
    std::vector<double> right;
    processor.process(mixer, sources, left, right);
    const dsp::Meter& meter = processor.master_meter();
    CHECK_EQ(meter.frames(), frames);
    CHECK(meter.peak_db() > -0.5);
    CHECK(meter.clip_count() > 0);
    CHECK_NEAR(meter.correlation(), 1.0, 1e-3);
    CHECK_NEAR(meter.rms_db(), 20.0 * std::log10(rms(left)), 0.01);   // the whole block, as the meter saw it

    // Pulling the master down clears the clipping, and the peak follows.
    mixer.master_volume_db() = -12.0;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK_EQ(processor.master_meter().clip_count(), static_cast<std::size_t>(0));
    CHECK(processor.master_meter().peak_db() < -1.0);

    // One channel hard left and one hard right with opposite polarity reads as
    // negative correlation. (Two centred channels cannot: equal-power pan puts the
    // same mono signal on both sides, so flipping one source flips both sides.)
    mixer.mutable_channel(0)->pan = -1.0;
    mixer.mutable_channel(1)->pan = 1.0;
    const auto flipped = sine_buffer(-0.25, 200.0, 48000.0, frames);
    sources[1] = Source{flipped.data(), flipped.data(), frames};
    sources[0] = Source{tone.data(), tone.data(), frames};
    CHECK(processor.prepare(mixer, 48000.0, &error));
    processor.process(mixer, sources, left, right);
    CHECK(rms(right, 1000) > 0.0);                    // the right side really carries audio
    CHECK(processor.master_meter().correlation() < -0.9);
}

TEST(mixer, the_mixer_process_loop_allocates_nothing_with_a_master_chain) {
    Mixer mixer;
    Channel lead;
    lead.name = "lead";
    Channel pad;
    pad.name = "pad";
    CHECK(mixer.add_channel(lead) >= 0);
    CHECK(mixer.add_channel(pad) >= 0);
    mixer.mutable_channel(0)->sends.push_back(Send{0, 0.5, true});
    // A compressor on the channel and a limiter on the master, so both chains and
    // the master fader are inside the measured loop.
    std::string error;
    dsp::CompressorSettings compressor;
    compressor.threshold_db = -18.0;
    compressor.ratio = 4.0;
    dsp::Compressor channel_compressor;
    CHECK(channel_compressor.configure(compressor, 48000.0, &error));
    Insert channel_insert;
    channel_insert.plugin = "comp";
    channel_insert.effect = dsp::Effect{channel_compressor};
    mixer.mutable_channel(0)->inserts.push_back(channel_insert);
    dsp::Limiter limiter;
    dsp::LimiterSettings limiter_settings;
    limiter_settings.ceiling_db = -1.0;
    CHECK(limiter.configure(limiter_settings, 48000.0, &error));
    Insert master_insert;
    master_insert.plugin = "limiter";
    master_insert.effect = dsp::Effect{limiter};
    mixer.master_inserts().push_back(master_insert);
    mixer.master_volume_db() = -3.0;

    MixerProcessor processor;
    CHECK(processor.prepare(mixer, 48000.0, &error));
    const std::size_t frames = 256;
    const auto tone = sine_buffer(0.6, 220.0, 48000.0, frames);
    const std::vector<Source> sources{Source{tone.data(), tone.data(), frames},
                                      Source{tone.data(), tone.data(), frames}};
    std::vector<double> left;
    std::vector<double> right;
    // The first block of a given length sizes the block buffers; a host holds the
    // block size, so steady state is what has to be allocation free.
    processor.process(mixer, sources, left, right);
    long long allocations = 0;
    {
        genesis_test::AllocationProbe probe;
        for (int block = 0; block < 400; ++block) {
            processor.process(mixer, sources, left, right);
        }
        allocations = probe.count();
    }
    CHECK_EQ(allocations, 0);
    CHECK_EQ(left.size(), frames);
    CHECK_EQ(processor.master_meter().frames(), frames);
}

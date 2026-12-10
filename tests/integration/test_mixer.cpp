// The mixer model and its routing graph. No audio: these are the rules the audio
// engine will depend on, checked on the graph itself.
#include "genesis/mixer/mixer.hpp"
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

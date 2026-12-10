// The session half of a project file: mixer, scanned plugins and plugin
// instances, saved and read back without losing anything.
#include "genesis/project/project.hpp"
#include "genesis/project/session.hpp"
#include "harness.hpp"

#include <string>
#include <vector>

using namespace genesis;
using namespace genesis::project;

namespace {

Session sample_session() {
    Session session;
    const int bus = session.mixer.add_channel([] {
        mixer::Channel channel;
        channel.name = "bus";
        channel.kind = mixer::ChannelKind::Bus;
        channel.volume_db = -3.0;
        return channel;
    }());
    const int lead = session.mixer.add_channel([] {
        mixer::Channel channel;
        channel.name = "lead";
        channel.volume_db = -6.5;
        channel.pan = -0.25;
        channel.solo = true;
        return channel;
    }());
    auto* channel = session.mixer.mutable_channel(lead);
    channel->output = bus;
    mixer::Insert insert;
    insert.plugin = "vst3:com.vendor.synth";
    insert.wet = 0.75;
    channel->inserts = {insert};
    mixer::Send send;
    send.destination = bus;
    send.level = 0.4;
    send.pre_fader = true;
    channel->sends = {send};

    plugins::Descriptor synth;
    synth.id = "vst3:com.vendor.synth";
    synth.name = "Synth";
    synth.vendor = "Vendor";
    synth.version = "1.2.3";
    synth.format = plugins::Format::VST3;
    synth.architecture = plugins::Architecture::Universal;
    synth.audio_outputs = 2;
    synth.is_instrument = true;
    session.known_plugins.push_back(synth);

    plugins::Descriptor broken;
    broken.id = "vst3:com.vendor.broken";
    broken.name = "Broken";
    broken.status = plugins::ScanStatus::Crashed;
    broken.failure = "crashed while scanning";
    broken.architecture = plugins::Architecture::Arm64;
    session.known_plugins.push_back(broken);

    PluginInstance instance;
    instance.instance_id = "inst-1";
    instance.descriptor_id = synth.id;
    instance.state_base64 = base64_encode(std::string("\x00\x01state\xff", 8));
    instance.parameters = {{"cutoff", 1200.5}, {"resonance", 0.35}};
    session.instances.push_back(instance);
    return session;
}

}  // namespace

TEST(session, base64_survives_binary_bytes_and_is_refused_when_malformed) {
    const std::string bytes("\x00\x01\x02\xff\xfe\x7f\x80", 7);
    const std::string text = base64_encode(bytes);
    std::string back;
    std::string error;
    CHECK(base64_decode(text, &back, &error));
    CHECK_EQ(back.size(), bytes.size());
    CHECK(back == bytes);
    CHECK_EQ(base64_encode(""), std::string(""));
    CHECK_EQ(base64_encode("a"), std::string("YQ=="));
    CHECK_EQ(base64_encode("ab"), std::string("YWI="));
    CHECK_EQ(base64_encode("abc"), std::string("YWJj"));
    CHECK(!base64_decode("!!!!", &back, &error));
}

TEST(session, the_mixer_comes_back_exactly_as_it_went_in) {
    const Session original = sample_session();
    const json::Value json = session_to_json(original);
    Session restored;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(session_from_json(json, restored, &error, &warnings));
    CHECK(warnings.empty());
    CHECK_EQ(restored.mixer.channel_count(), original.mixer.channel_count());
    for (int i = 0; i < original.mixer.channel_count(); ++i) {
        const auto& before = original.mixer.channel(i);
        const auto& after = restored.mixer.channel(i);
        CHECK_EQ(after.name, before.name);
        CHECK(after.kind == before.kind);
        CHECK_NEAR(after.volume_db, before.volume_db, 1e-12);
        CHECK_NEAR(after.pan, before.pan, 1e-12);
        CHECK_EQ(after.mute, before.mute);
        CHECK_EQ(after.solo, before.solo);
        CHECK_EQ(after.output, before.output);
        CHECK_EQ(after.inserts.size(), before.inserts.size());
        CHECK_EQ(after.sends.size(), before.sends.size());
        // And the routing still resolves to the same gain.
        CHECK_NEAR(restored.mixer.output_gain(i).left, original.mixer.output_gain(i).left, 1e-12);
        CHECK_NEAR(restored.mixer.output_gain(i).right, original.mixer.output_gain(i).right, 1e-12);
    }
    CHECK(restored.mixer.validate(&error));
}

TEST(session, scanned_plugins_and_instance_state_come_back_including_the_failures) {
    const Session original = sample_session();
    Session restored;
    std::string error;
    CHECK(session_from_json(session_to_json(original), restored, &error, nullptr));
    CHECK_EQ(restored.known_plugins.size(), 2u);
    CHECK_EQ(restored.known_plugins[0].name, std::string("Synth"));
    CHECK_EQ(restored.known_plugins[0].version, std::string("1.2.3"));
    CHECK(restored.known_plugins[0].is_instrument);
    CHECK(restored.known_plugins[1].status == plugins::ScanStatus::Crashed);
    CHECK_EQ(restored.known_plugins[1].failure, std::string("crashed while scanning"));
    CHECK(restored.known_plugins[1].architecture == plugins::Architecture::Arm64);
    CHECK_EQ(restored.instances.size(), 1u);
    CHECK_EQ(restored.instances[0].instance_id, std::string("inst-1"));
    CHECK_EQ(restored.instances[0].descriptor_id, std::string("vst3:com.vendor.synth"));
    std::string state;
    CHECK(base64_decode(restored.instances[0].state_base64, &state, &error));
    CHECK(state == std::string("\x00\x01state\xff", 8));
    CHECK_EQ(restored.instances[0].parameters.size(), 2u);
    CHECK_EQ(restored.instances[0].parameters[0].first, std::string("cutoff"));
    CHECK_NEAR(restored.instances[0].parameters[0].second, 1200.5, 1e-9);
}

TEST(session, a_project_keeps_its_session_and_still_generates_the_same_music) {
    Project project;
    project.name = "session test";
    project.seed = 20261210;
    project.melody.bars = 4;
    project.harmony.bars = 4;
    project.rhythm.bars = 4;
    project.arpeggiator.bars = 4;
    project.bassline.bars = 4;
    regenerate(project);
    const auto before = build_sequence(project);
    const std::string before_bytes = json::Value::string(to_json(project)).as_string();

    // Attach a session, save, load, and check both halves survived.
    project.session = sample_session();
    const std::string saved = to_json(project);
    Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(from_json(saved, loaded, &error, &warnings));
    CHECK(warnings.empty());
    CHECK_EQ(loaded.session.mixer.channel_count(), project.session.mixer.channel_count());
    CHECK_EQ(loaded.session.instances.size(), 1u);
    CHECK_EQ(loaded.session.known_plugins.size(), 2u);
    const auto after = build_sequence(loaded);
    CHECK_EQ(after.tracks.size(), before.tracks.size());
    CHECK_NEAR(loaded.bpm, project.bpm, 1e-12);
    CHECK_EQ(loaded.seed, project.seed);
    // Saving the loaded project produces the same bytes: no drift on a round trip.
    CHECK_EQ(to_json(loaded), saved);
}

TEST(session, a_broken_session_is_refused_with_a_reason) {
    Session out;
    std::string error;
    CHECK(!session_from_json(json::Value::string("not an object"), out, &error, nullptr));
    CHECK(!error.empty());

    json::Value root = json::Value::object();
    json::Value mixer_object = json::Value::object();
    json::Value channels = json::Value::array();
    json::Value channel = json::Value::object();
    channel.set("name", json::Value::string("orphan"));
    channel.set("output", json::Value::integer(7));   // no such channel
    channels.push(std::move(channel));
    mixer_object.set("channels", std::move(channels));
    root.set("mixer", std::move(mixer_object));
    CHECK(!session_from_json(root, out, &error, nullptr));
    CHECK(error.find("does not exist") != std::string::npos);

    // An unknown session key is reported, not silently dropped.
    json::Value plain = json::Value::object();
    plain.set("future_thing", json::Value::integer(1));
    std::vector<std::string> warnings;
    CHECK(session_from_json(plain, out, &error, &warnings));
    CHECK_EQ(warnings.size(), 1u);
}

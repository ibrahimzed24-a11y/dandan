// The session half of a project file: mixer, scanned plugins and plugin
// instances, saved and read back without losing anything.
#include "genesis/project/project.hpp"
#include "genesis/mixer/processor.hpp"
#include "genesis/project/session.hpp"
#include "harness.hpp"

#include <cmath>
#include <cstdio>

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

TEST(session, the_master_chain_routing_and_automation_come_back_exactly_as_they_went_in) {
    Session original;
    mixer::Channel bus;
    bus.name = "bus";
    bus.kind = mixer::ChannelKind::Bus;
    mixer::Channel lead;
    lead.name = "lead";
    mixer::Channel key;
    key.name = "key";
    CHECK_EQ(original.mixer.add_channel(bus), 0);
    CHECK_EQ(original.mixer.add_channel(lead), 1);
    CHECK_EQ(original.mixer.add_channel(key), 2);
    original.mixer.mutable_channel(1)->output = 0;
    // An insert with a sidechain keyed off channel 1 and a parallel blend, so the
    // two per-insert rules have to survive the file, not just the plugin name.
    mixer::Insert duck;
    duck.plugin = "compressor";
    duck.wet = 0.6;
    duck.sidechain = 2;
    duck.parallel = true;
    original.mixer.mutable_channel(1)->inserts.push_back(duck);
    original.mixer.mutable_channel(1)->sends.push_back(mixer::Send{0, 0.35, false});
    original.mixer.master_volume_db() = -4.5;
    original.mixer.master_monitor_bypass() = true;
    mixer::Insert glue;
    glue.plugin = "master_limiter";
    glue.wet = 0.9;
    original.mixer.master_inserts().push_back(glue);

    mixer::AutomationLane volume;
    volume.target = mixer::AutomationTarget::Volume;
    volume.channel = 1;
    volume.mode = mixer::AutomationMode::Touch;
    volume.points = {{0, -20.0}, {960, 0.0}, {1920, -6.0}};
    CHECK_EQ(original.automation.add_lane(volume), 0);
    mixer::AutomationLane master;
    master.target = mixer::AutomationTarget::MasterVolume;
    master.mode = mixer::AutomationMode::Latch;
    master.points = {{480, -3.0}};
    CHECK_EQ(original.automation.add_lane(master), 1);

    const json::Value json = session_to_json(original);
    Session restored;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(session_from_json(json, restored, &error, &warnings));
    CHECK(warnings.empty());
    CHECK_NEAR(restored.mixer.master_volume_db(), -4.5, 1e-12);
    CHECK_EQ(restored.mixer.master_monitor_bypass(), true);
    CHECK_EQ(restored.mixer.master_inserts().size(), static_cast<std::size_t>(1));
    CHECK_EQ(restored.mixer.master_inserts()[0].plugin, std::string("master_limiter"));
    CHECK_NEAR(restored.mixer.master_inserts()[0].wet, 0.9, 1e-12);
    CHECK_EQ(restored.mixer.channel(1).inserts.size(), static_cast<std::size_t>(1));
    CHECK_EQ(restored.mixer.channel(1).inserts[0].sidechain, 2);
    CHECK_EQ(restored.mixer.channel(1).inserts[0].parallel, true);
    CHECK_NEAR(restored.mixer.channel(1).inserts[0].wet, 0.6, 1e-12);
    CHECK_EQ(restored.mixer.channel(1).sends.size(), static_cast<std::size_t>(1));
    CHECK_EQ(restored.mixer.channel(1).sends[0].pre_fader, false);

    CHECK_EQ(restored.automation.lane_count(), 2);
    CHECK(restored.automation.lane(0).target == mixer::AutomationTarget::Volume);
    CHECK(restored.automation.lane(0).mode == mixer::AutomationMode::Touch);
    CHECK_EQ(restored.automation.lane(0).channel, 1);
    CHECK_EQ(restored.automation.lane(0).points.size(), static_cast<std::size_t>(3));
    CHECK_EQ(restored.automation.lane(0).points[1].tick, static_cast<Tick>(960));
    CHECK_NEAR(restored.automation.lane(0).points[1].value, 0.0, 1e-12);
    CHECK(restored.automation.lane(1).target == mixer::AutomationTarget::MasterVolume);
    CHECK(restored.automation.lane(1).mode == mixer::AutomationMode::Latch);

    // Saving the restored session produces the same bytes. Compared before the
    // transport moves, because moving it writes to the mixer on purpose.
    CHECK_EQ(json.dump(), session_to_json(restored).dump());

    // The restored lanes drive the restored mixer: the transport moves the same
    // parameter it moved before the save.
    CHECK(restored.automation.advance(480, restored.mixer, true) > 0);
    CHECK(restored.mixer.channel(1).volume_db < -9.0);   // between -20 dB and 0 dB
    CHECK_NEAR(restored.mixer.master_volume_db(), -3.0, 1e-9);
}

TEST(session, an_automation_lane_that_cannot_run_is_refused_with_a_reason) {
    // A file from a bigger board: one channel, a lane on channel 7. Refusing it is
    // the point - loading it and dropping the lane silently would lose automation.
    json::Value broken = json::Value::object();
    json::Value mixer_object = json::Value::object();
    json::Value channels = json::Value::array();
    json::Value channel = json::Value::object();
    channel.set("name", json::Value::string("lead"));
    channel.set("kind", json::Value::string("instrument"));
    channels.push(std::move(channel));
    mixer_object.set("channels", std::move(channels));
    json::Value lanes = json::Value::array();
    json::Value item = json::Value::object();
    item.set("target", json::Value::string("volume"));
    item.set("mode", json::Value::string("read"));
    item.set("channel", json::Value::integer(7));
    lanes.push(std::move(item));
    mixer_object.set("automation", std::move(lanes));
    broken.set("mixer", std::move(mixer_object));

    Session restored;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(!session_from_json(broken, restored, &error, &warnings));
    CHECK(error.find("automation") != std::string::npos);
}

TEST(session, native_effect_settings_survive_the_file) {
    Session original;
    original.sample_rate = 48000.0;
    mixer::Channel lead;
    lead.name = "lead";
    CHECK_EQ(original.mixer.add_channel(lead), 0);
    std::string error;

    dsp::BiquadSettings eq;
    eq.kind = dsp::FilterKind::HighPass;
    eq.frequency_hz = 1200.0;
    eq.q = 0.9;
    dsp::Biquad biquad;
    CHECK(biquad.configure(eq, 48000.0, &error));
    mixer::Insert eq_slot;
    eq_slot.plugin = "biquad";
    eq_slot.effect = dsp::Effect{biquad};
    original.mixer.mutable_channel(0)->inserts.push_back(eq_slot);

    dsp::CompressorSettings compressor_settings;
    compressor_settings.threshold_db = -22.0;
    compressor_settings.ratio = 5.0;
    compressor_settings.attack_ms = 3.0;
    compressor_settings.release_ms = 90.0;
    compressor_settings.knee_db = 3.0;
    compressor_settings.makeup_db = 2.0;
    dsp::Compressor compressor;
    CHECK(compressor.configure(compressor_settings, 48000.0, &error));
    mixer::Insert comp_slot;
    comp_slot.plugin = "compressor";
    comp_slot.effect = dsp::Effect{compressor};
    original.mixer.mutable_channel(0)->inserts.push_back(comp_slot);

    dsp::DelaySettings delay_settings;
    delay_settings.mode = dsp::DelayMode::PingPong;
    delay_settings.left_ms = 210.0;
    delay_settings.right_ms = 330.0;
    delay_settings.feedback = 0.42;
    delay_settings.wet = 0.28;
    delay_settings.damping_hz = 5200.0;
    dsp::StereoDelay delay;
    CHECK(delay.configure(delay_settings, 48000.0, &error));
    mixer::Insert delay_slot;
    delay_slot.plugin = "stereo_delay";
    delay_slot.effect = dsp::Effect{delay};
    original.mixer.mutable_channel(0)->inserts.push_back(delay_slot);

    dsp::ReverbSettings reverb_settings;
    reverb_settings.pre_delay_ms = 12.0;
    reverb_settings.decay_seconds = 2.4;
    reverb_settings.size = 0.7;
    reverb_settings.damping_hz = 4800.0;
    reverb_settings.diffusion = 0.62;
    reverb_settings.wet = 0.31;
    dsp::Reverb reverb;
    CHECK(reverb.configure(reverb_settings, 48000.0, &error));
    mixer::Insert reverb_slot;
    reverb_slot.plugin = "reverb";
    reverb_slot.effect = dsp::Effect{reverb};
    original.mixer.mutable_channel(0)->inserts.push_back(reverb_slot);

    dsp::LimiterSettings limiter_settings;
    limiter_settings.ceiling_db = -2.5;
    limiter_settings.lookahead_ms = 3.0;
    limiter_settings.release_ms = 65.0;
    dsp::Limiter limiter;
    CHECK(limiter.configure(limiter_settings, 48000.0, &error));
    mixer::Insert limiter_slot;
    limiter_slot.plugin = "master_limiter";
    limiter_slot.effect = dsp::Effect{limiter};
    original.mixer.master_inserts().push_back(limiter_slot);

    const json::Value json = session_to_json(original);
    Session restored;
    std::vector<std::string> warnings;
    CHECK(session_from_json(json, restored, &error, &warnings));
    CHECK(warnings.empty());
    CHECK_NEAR(restored.sample_rate, 48000.0, 1e-12);

    // The settings came back, not just the type: a filter's cutoff, a compressor's
    // ratio, a delay's times and a limiter's ceiling.
    const auto& restored_inserts = restored.mixer.channel(0).inserts;
    CHECK_EQ(restored_inserts.size(), static_cast<std::size_t>(4));
    CHECK(restored_inserts[0].effect.has_value());
    const auto& restored_eq = std::get<dsp::Biquad>(*restored_inserts[0].effect).settings();
    CHECK(restored_eq.kind == dsp::FilterKind::HighPass);
    CHECK_NEAR(restored_eq.frequency_hz, 1200.0, 1e-12);
    CHECK_NEAR(restored_eq.q, 0.9, 1e-12);
    const auto& restored_comp = std::get<dsp::Compressor>(*restored_inserts[1].effect).settings();
    CHECK_NEAR(restored_comp.threshold_db, -22.0, 1e-12);
    CHECK_NEAR(restored_comp.ratio, 5.0, 1e-12);
    CHECK_NEAR(restored_comp.attack_ms, 3.0, 1e-12);
    CHECK_NEAR(restored_comp.release_ms, 90.0, 1e-12);
    CHECK_NEAR(restored_comp.knee_db, 3.0, 1e-12);
    CHECK_NEAR(restored_comp.makeup_db, 2.0, 1e-12);
    const auto& restored_delay = std::get<dsp::StereoDelay>(*restored_inserts[2].effect).settings();
    CHECK(restored_delay.mode == dsp::DelayMode::PingPong);
    CHECK_NEAR(restored_delay.left_ms, 210.0, 1e-12);
    CHECK_NEAR(restored_delay.right_ms, 330.0, 1e-12);
    CHECK_NEAR(restored_delay.feedback, 0.42, 1e-12);
    const auto& restored_reverb = std::get<dsp::Reverb>(*restored_inserts[3].effect).settings();
    CHECK_NEAR(restored_reverb.decay_seconds, 2.4, 1e-12);
    CHECK_NEAR(restored_reverb.diffusion, 0.62, 1e-12);
    CHECK_EQ(restored.mixer.master_inserts().size(), static_cast<std::size_t>(1));
    CHECK(restored.mixer.master_inserts()[0].effect.has_value());
    const auto& restored_limiter = std::get<dsp::Limiter>(*restored.mixer.master_inserts()[0].effect).settings();
    CHECK_NEAR(restored_limiter.ceiling_db, -2.5, 1e-12);
    CHECK_NEAR(restored_limiter.lookahead_ms, 3.0, 1e-12);
    CHECK_NEAR(restored_limiter.release_ms, 65.0, 1e-12);

    // The restored limiter behaves like the one that was saved, sample for sample,
    // which is the point of storing settings instead of coefficients.
    dsp::Limiter again;
    CHECK(again.configure(restored_limiter, 48000.0, &error));
    dsp::Limiter fresh;
    CHECK(fresh.configure(limiter_settings, 48000.0, &error));
    for (int i = 0; i < 4000; ++i) {
        const double sample = 1.8 * std::sin(2.0 * 3.14159265358979323846 * 220.0 * static_cast<double>(i) / 48000.0);
        double left_a = sample;
        double right_a = sample;
        double left_b = sample;
        double right_b = sample;
        fresh.process(left_a, right_a);
        again.process(left_b, right_b);
        CHECK_NEAR(left_a, left_b, 1e-12);
        CHECK_NEAR(right_a, right_b, 1e-12);
    }

    // And a re-save is the same bytes.
    CHECK_EQ(json.dump(), session_to_json(restored).dump());
}

TEST(session, an_effect_state_naming_an_effect_this_build_lacks_is_refused) {
    json::Value broken = json::Value::object();
    broken.set("sample_rate", json::Value::number(48000.0));
    json::Value mixer_object = json::Value::object();
    json::Value channels = json::Value::array();
    json::Value channel = json::Value::object();
    channel.set("name", json::Value::string("lead"));
    json::Value inserts = json::Value::array();
    json::Value slot = json::Value::object();
    slot.set("plugin", json::Value::string("from_the_future"));
    json::Value effect = json::Value::object();
    effect.set("type", json::Value::string("spectral_shimmer"));
    slot.set("effect", std::move(effect));
    inserts.push(std::move(slot));
    channel.set("inserts", std::move(inserts));
    channels.push(std::move(channel));
    mixer_object.set("channels", std::move(channels));
    broken.set("mixer", std::move(mixer_object));

    Session restored;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(!session_from_json(broken, restored, &error, &warnings));
    CHECK(error.find("spectral_shimmer") != std::string::npos);
}

TEST(session, a_project_renders_the_same_audio_after_a_save_and_reload) {
    // The point of the whole session format, checked the only way that means
    // anything: save the board, load it, render from the reloaded session, and
    // compare the audio to the render that was made before the save.
    project::Project original;
    original.seed = 20261210;
    original.session.sample_rate = 48000.0;
    mixer::Mixer& board = original.session.mixer;
    mixer::Channel lead;
    lead.name = "lead";
    mixer::Channel bus;
    bus.name = "bus";
    bus.kind = mixer::ChannelKind::Bus;
    CHECK_EQ(board.add_channel(lead), 0);
    CHECK_EQ(board.add_channel(bus), 1);
    board.mutable_channel(0)->output = 1;
    board.mutable_channel(0)->volume_db = -4.0;
    board.mutable_channel(0)->pan = 0.3;
    std::string error;

    dsp::BiquadSettings eq;
    eq.kind = dsp::FilterKind::HighPass;
    eq.frequency_hz = 900.0;
    eq.q = 0.8;
    dsp::Biquad filter;
    CHECK(filter.configure(eq, 48000.0, &error));
    mixer::Insert filter_slot;
    filter_slot.plugin = "biquad";
    filter_slot.effect = dsp::Effect{filter};
    board.mutable_channel(0)->inserts.push_back(filter_slot);

    dsp::CompressorSettings compressor_settings;
    compressor_settings.threshold_db = -20.0;
    compressor_settings.ratio = 4.0;
    dsp::Compressor compressor;
    CHECK(compressor.configure(compressor_settings, 48000.0, &error));
    mixer::Insert compressor_slot;
    compressor_slot.plugin = "compressor";
    compressor_slot.effect = dsp::Effect{compressor};
    board.mutable_channel(0)->inserts.push_back(compressor_slot);

    dsp::LimiterSettings limiter_settings;
    limiter_settings.ceiling_db = -3.0;
    dsp::Limiter limiter;
    CHECK(limiter.configure(limiter_settings, 48000.0, &error));
    mixer::Insert limiter_slot;
    limiter_slot.plugin = "master_limiter";
    limiter_slot.effect = dsp::Effect{limiter};
    board.master_inserts().push_back(limiter_slot);
    board.master_volume_db() = -2.0;

    mixer::AutomationLane lane;
    lane.target = mixer::AutomationTarget::Volume;
    lane.channel = 0;
    lane.mode = mixer::AutomationMode::Read;
    lane.points = {{0, -4.0}, {1920, -12.0}};
    CHECK_EQ(original.session.automation.add_lane(lane), 0);

    const std::string path = "/tmp/genesis-session-reopen.genesis";
    CHECK(project::save_project(original, path, &error));
    project::Project reopened;
    std::vector<std::string> warnings;
    CHECK(project::load_project(path, reopened, &error, &warnings));
    CHECK(warnings.empty());
    std::remove(path.c_str());

    // Render both boards from the same source and compare every sample.
    const std::size_t frames = 8192;
    const std::size_t block = 512;
    std::vector<double> source(frames, 0.0);
    for (std::size_t i = 0; i < frames; ++i) {
        // 1.5 kHz, above the 900 Hz high-pass, so the chain passes something audible.
        source[i] = 0.9 * std::sin(2.0 * 3.14159265358979323846 * 1500.0 * static_cast<double>(i) / 48000.0);
    }
    auto render = [&](project::Project& target, std::vector<double>& left, std::vector<double>& right) {
        mixer::MixerProcessor processor;
        if (!processor.prepare(target.session.mixer, target.session.sample_rate, &error)) {
            return false;
        }
        mixer::AutomationEngine automation;
        for (const auto& entry : target.session.automation.lanes()) {
            if (automation.add_lane(entry) < 0) {
                return false;
            }
        }
        left.assign(frames, 0.0);
        right.assign(frames, 0.0);
        std::vector<double> block_left;
        std::vector<double> block_right;
        for (std::size_t start = 0; start < frames; start += block) {
            const std::size_t here = std::min(block, frames - start);
            const std::vector<mixer::Source> slice{mixer::Source{source.data() + start, source.data() + start, here}};
            const auto tick = static_cast<Tick>(static_cast<double>(start) * 480.0 * 124.0 / (60.0 * 48000.0));
            automation.advance(tick, target.session.mixer, true);
            processor.process(target.session.mixer, slice, block_left, block_right);
            for (std::size_t i = 0; i < here; ++i) {
                left[start + i] = block_left[i];
                right[start + i] = block_right[i];
            }
        }
        return true;
    };
    std::vector<double> before_left;
    std::vector<double> before_right;
    std::vector<double> after_left;
    std::vector<double> after_right;
    CHECK(render(original, before_left, before_right));
    CHECK(render(reopened, after_left, after_right));
    double peak = 0.0;
    double max_diff = 0.0;
    for (std::size_t i = 0; i < frames; ++i) {
        peak = std::max(peak, std::fabs(before_left[i]));
        max_diff = std::max(max_diff, std::fabs(before_left[i] - after_left[i]));
        max_diff = std::max(max_diff, std::fabs(before_right[i] - after_right[i]));
    }
    CHECK(peak > 0.05);                    // something was actually rendered
    CHECK_NEAR(max_diff, 0.0, 1e-12);      // and the reload produced the same samples
}

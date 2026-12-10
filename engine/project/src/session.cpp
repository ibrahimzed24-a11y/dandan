#include "genesis/project/session.hpp"

#include <algorithm>
#include <cstdint>

namespace genesis::project {
namespace {

const char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int decode_char(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

json::Value descriptor_to_json(const plugins::Descriptor& descriptor) {
    json::Value item = json::Value::object();
    item.set("id", json::Value::string(descriptor.id));
    item.set("name", json::Value::string(descriptor.name));
    item.set("vendor", json::Value::string(descriptor.vendor));
    item.set("version", json::Value::string(descriptor.version));
    item.set("format", json::Value::string(plugins::format_name(descriptor.format)));
    item.set("architecture", json::Value::string(plugins::architecture_name(descriptor.architecture)));
    item.set("audio_inputs", json::Value::integer(descriptor.audio_inputs));
    item.set("audio_outputs", json::Value::integer(descriptor.audio_outputs));
    item.set("instrument", json::Value::boolean(descriptor.is_instrument));
    item.set("sidechain", json::Value::boolean(descriptor.supports_sidechain));
    item.set("status", json::Value::string(plugins::status_name(descriptor.status)));
    item.set("failure", json::Value::string(descriptor.failure));
    return item;
}

plugins::ScanStatus parse_status(const std::string& text) {
    if (text == "ok") return plugins::ScanStatus::Ok;
    if (text == "crashed") return plugins::ScanStatus::Crashed;
    if (text == "incompatible") return plugins::ScanStatus::Incompatible;
    return plugins::ScanStatus::Failed;
}

plugins::Descriptor descriptor_from_json(const json::Value& item) {
    plugins::Descriptor descriptor;
    if (const auto* value = item.find("id")) descriptor.id = value->as_string();
    if (const auto* value = item.find("name")) descriptor.name = value->as_string();
    if (const auto* value = item.find("vendor")) descriptor.vendor = value->as_string();
    if (const auto* value = item.find("version")) descriptor.version = value->as_string();
    if (const auto* value = item.find("format")) descriptor.format = plugins::parse_format(value->as_string());
    if (const auto* value = item.find("architecture")) {
        descriptor.architecture = plugins::parse_architecture(value->as_string());
    }
    if (const auto* value = item.find("audio_inputs")) descriptor.audio_inputs = value->as_int();
    if (const auto* value = item.find("audio_outputs")) descriptor.audio_outputs = value->as_int();
    if (const auto* value = item.find("instrument")) descriptor.is_instrument = value->as_bool();
    if (const auto* value = item.find("sidechain")) descriptor.supports_sidechain = value->as_bool();
    if (const auto* value = item.find("status")) descriptor.status = parse_status(value->as_string());
    if (const auto* value = item.find("failure")) descriptor.failure = value->as_string();
    return descriptor;
}

json::Value insert_to_json(const mixer::Insert& insert) {
    json::Value slot = json::Value::object();
    slot.set("plugin", json::Value::string(insert.plugin));
    slot.set("bypassed", json::Value::boolean(insert.bypassed));
    slot.set("wet", json::Value::number(insert.wet));
    slot.set("parallel", json::Value::boolean(insert.parallel));
    slot.set("sidechain", json::Value::integer(insert.sidechain));
    // The effect's own settings, tagged with its type. A plugin insert has no
    // native effect here, so the member is simply absent.
    if (insert.effect.has_value()) {
        slot.set("effect", effect_to_json(*insert.effect));
    }
    return slot;
}

mixer::AutomationTarget parse_target(const std::string& text) {
    for (const mixer::AutomationTarget target : {mixer::AutomationTarget::Volume, mixer::AutomationTarget::Pan,
                                                 mixer::AutomationTarget::SendLevel,
                                                 mixer::AutomationTarget::MasterVolume}) {
        if (mixer::automation_target_name(target) == text) {
            return target;
        }
    }
    return mixer::AutomationTarget::Volume;
}

mixer::AutomationMode parse_mode(const std::string& text) {
    for (const mixer::AutomationMode mode : {mixer::AutomationMode::Off, mixer::AutomationMode::Read,
                                             mixer::AutomationMode::Write, mixer::AutomationMode::Touch,
                                             mixer::AutomationMode::Latch}) {
        if (mixer::automation_mode_name(mode) == text) {
            return mode;
        }
    }
    return mixer::AutomationMode::Off;
}

json::Value lane_to_json(const mixer::AutomationLane& lane) {
    json::Value item = json::Value::object();
    item.set("target", json::Value::string(mixer::automation_target_name(lane.target)));
    item.set("mode", json::Value::string(mixer::automation_mode_name(lane.mode)));
    item.set("channel", json::Value::integer(lane.channel));
    item.set("send", json::Value::integer(lane.send));
    json::Value points = json::Value::array();
    for (const auto& point : lane.points) {
        json::Value entry = json::Value::object();
        entry.set("tick", json::Value::integer(point.tick));
        entry.set("value", json::Value::number(point.value));
        points.push(std::move(entry));
    }
    item.set("points", std::move(points));
    return item;
}

json::Value channel_to_json(const mixer::Channel& channel) {
    json::Value item = json::Value::object();
    item.set("name", json::Value::string(channel.name));
    item.set("kind", json::Value::string(mixer::kind_name(channel.kind)));
    item.set("volume_db", json::Value::number(channel.volume_db));
    item.set("pan", json::Value::number(channel.pan));
    item.set("mute", json::Value::boolean(channel.mute));
    item.set("solo", json::Value::boolean(channel.solo));
    item.set("output", json::Value::integer(channel.output));
    json::Value inserts = json::Value::array();
    for (const auto& insert : channel.inserts) {
        inserts.push(insert_to_json(insert));
    }
    item.set("inserts", std::move(inserts));
    json::Value sends = json::Value::array();
    for (const auto& send : channel.sends) {
        json::Value entry = json::Value::object();
        entry.set("destination", json::Value::integer(send.destination));
        entry.set("level", json::Value::number(send.level));
        entry.set("pre_fader", json::Value::boolean(send.pre_fader));
        sends.push(std::move(entry));
    }
    item.set("sends", std::move(sends));
    return item;
}

mixer::ChannelKind parse_kind(const std::string& text) {
    if (text == "audio") return mixer::ChannelKind::Audio;
    if (text == "bus") return mixer::ChannelKind::Bus;
    return mixer::ChannelKind::Instrument;
}

}  // namespace

std::string base64_encode(const std::string& bytes) {
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    std::size_t i = 0;
    while (i + 2 < bytes.size()) {
        const auto a = static_cast<unsigned char>(bytes[i]);
        const auto b = static_cast<unsigned char>(bytes[i + 1]);
        const auto c = static_cast<unsigned char>(bytes[i + 2]);
        out.push_back(kAlphabet[a >> 2]);
        out.push_back(kAlphabet[((a & 0x03u) << 4) | (b >> 4)]);
        out.push_back(kAlphabet[((b & 0x0Fu) << 2) | (c >> 6)]);
        out.push_back(kAlphabet[c & 0x3Fu]);
        i += 3;
    }
    const std::size_t left = bytes.size() - i;
    if (left == 1) {
        const auto a = static_cast<unsigned char>(bytes[i]);
        out.push_back(kAlphabet[a >> 2]);
        out.push_back(kAlphabet[(a & 0x03u) << 4]);
        out.append("==");
    } else if (left == 2) {
        const auto a = static_cast<unsigned char>(bytes[i]);
        const auto b = static_cast<unsigned char>(bytes[i + 1]);
        out.push_back(kAlphabet[a >> 2]);
        out.push_back(kAlphabet[((a & 0x03u) << 4) | (b >> 4)]);
        out.push_back(kAlphabet[(b & 0x0Fu) << 2]);
        out.push_back('=');
    }
    return out;
}

bool base64_decode(const std::string& text, std::string* out, std::string* error) {
    if (out == nullptr) {
        return false;
    }
    out->clear();
    std::uint32_t buffer = 0;
    int bits = 0;
    for (const char c : text) {
        if (c == '=' || c == '\n' || c == '\r' || c == ' ') {
            continue;
        }
        const int value = decode_char(c);
        if (value < 0) {
            if (error != nullptr) {
                *error = "invalid base64 character";
            }
            return false;
        }
        buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out->push_back(static_cast<char>((buffer >> bits) & 0xFFu));
        }
    }
    return true;
}
namespace {

bool insert_from_json(const json::Value& slot, double sample_rate, mixer::Insert& insert, std::string* error) {
    if (const auto* value = slot.find("plugin")) insert.plugin = value->as_string();
    if (const auto* value = slot.find("bypassed")) insert.bypassed = value->as_bool();
    if (const auto* value = slot.find("wet")) insert.wet = value->as_double(1.0);
    if (const auto* value = slot.find("parallel")) insert.parallel = value->as_bool();
    if (const auto* value = slot.find("sidechain")) insert.sidechain = value->as_int(-1);
    if (const auto* effect = slot.find("effect")) {
        dsp::Effect configured;
        std::string effect_error;
        if (!effect_from_json(*effect, sample_rate, configured, &effect_error)) {
            if (error != nullptr) {
                *error = "insert '" + insert.plugin + "': " + effect_error;
            }
            return false;
        }
        insert.effect = std::move(configured);
    }
    return true;
}

bool channel_from_json(const json::Value& item, double sample_rate, mixer::Channel& channel, std::string* error) {
    if (!item.is_object()) {
        if (error != nullptr) {
            *error = "mixer channel is not an object";
        }
        return false;
    }
    if (const auto* value = item.find("name")) channel.name = value->as_string();
    if (const auto* value = item.find("kind")) channel.kind = parse_kind(value->as_string());
    if (const auto* value = item.find("volume_db")) channel.volume_db = value->as_double();
    if (const auto* value = item.find("pan")) channel.pan = value->as_double();
    if (const auto* value = item.find("mute")) channel.mute = value->as_bool();
    if (const auto* value = item.find("solo")) channel.solo = value->as_bool();
    if (const auto* value = item.find("output")) channel.output = value->as_int(mixer::Channel::kMaster);
    channel.inserts.clear();
    if (const auto* inserts = item.find("inserts")) {
        if (!inserts->is_array()) {
            if (error != nullptr) {
                *error = "mixer inserts is not an array";
            }
            return false;
        }
        for (const auto& slot : inserts->elements()) {
            mixer::Insert insert;
            if (!insert_from_json(slot, sample_rate, insert, error)) {
                return false;
            }
            channel.inserts.push_back(std::move(insert));
        }
    }
    channel.sends.clear();
    if (const auto* sends = item.find("sends")) {
        if (!sends->is_array()) {
            if (error != nullptr) {
                *error = "mixer sends is not an array";
            }
            return false;
        }
        for (const auto& entry : sends->elements()) {
            mixer::Send send;
            if (const auto* value = entry.find("destination")) send.destination = value->as_int(-1);
            if (const auto* value = entry.find("level")) send.level = value->as_double();
            if (const auto* value = entry.find("pre_fader")) send.pre_fader = value->as_bool();
            channel.sends.push_back(send);
        }
    }
    return true;
}

}  // namespace

json::Value session_to_json(const Session& session) {
    json::Value root = json::Value::object();
    root.set("sample_rate", json::Value::number(session.sample_rate));

    json::Value channels = json::Value::array();
    for (const auto& channel : session.mixer.channels()) {
        channels.push(channel_to_json(channel));
    }
    json::Value master = json::Value::object();
    master.set("volume_db", json::Value::number(session.mixer.master_volume_db()));
    master.set("monitor_bypass", json::Value::boolean(session.mixer.master_monitor_bypass()));
    json::Value master_inserts = json::Value::array();
    for (const auto& insert : session.mixer.master_inserts()) {
        master_inserts.push(insert_to_json(insert));
    }
    master.set("inserts", std::move(master_inserts));

    json::Value lanes = json::Value::array();
    for (const auto& lane : session.automation.lanes()) {
        lanes.push(lane_to_json(lane));
    }

    json::Value mixer_object = json::Value::object();
    mixer_object.set("channels", std::move(channels));
    mixer_object.set("master", std::move(master));
    mixer_object.set("automation", std::move(lanes));

    json::Value known = json::Value::array();
    for (const auto& descriptor : session.known_plugins) {
        known.push(descriptor_to_json(descriptor));
    }
    json::Value instances = json::Value::array();
    for (const auto& instance : session.instances) {
        json::Value item = json::Value::object();
        item.set("instance_id", json::Value::string(instance.instance_id));
        item.set("descriptor_id", json::Value::string(instance.descriptor_id));
        item.set("state", json::Value::string(instance.state_base64));
        json::Value parameters = json::Value::object();
        for (const auto& parameter : instance.parameters) {
            parameters.set(parameter.first, json::Value::number(parameter.second));
        }
        item.set("parameters", std::move(parameters));
        instances.push(std::move(item));
    }
    json::Value plugins_object = json::Value::object();
    plugins_object.set("known", std::move(known));
    plugins_object.set("instances", std::move(instances));

    root.set("mixer", std::move(mixer_object));
    root.set("plugins", std::move(plugins_object));
    return root;
}

bool session_from_json(const json::Value& object, Session& out, std::string* error,
                       std::vector<std::string>* warnings) {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (!object.is_object()) {
        return fail("session is not an object");
    }
    out = Session{};
    if (const auto* value = object.find("sample_rate")) {
        const double rate = value->as_double(48000.0);
        if (rate <= 0.0) {
            return fail("session sample_rate must be positive");
        }
        out.sample_rate = rate;
    }
    if (const auto* mixer_object = object.find("mixer")) {
        const json::Value* channels = mixer_object->find("channels");
        if (channels == nullptr || !channels->is_array()) {
            return fail("session mixer has no channel array");
        }
        for (const auto& item : channels->elements()) {
            mixer::Channel channel;
            if (!channel_from_json(item, out.sample_rate, channel, error)) {
                return false;
            }
            if (out.mixer.add_channel(std::move(channel)) < 0) {
                return fail("session has more mixer channels than this build supports");
            }
        }
        if (const auto* master = mixer_object->find("master")) {
            if (const auto* value = master->find("volume_db")) {
                out.mixer.master_volume_db() = value->as_double();
            }
            if (const auto* value = master->find("monitor_bypass")) {
                out.mixer.master_monitor_bypass() = value->as_bool();
            }
            if (const auto* inserts = master->find("inserts")) {
                if (!inserts->is_array()) {
                    return fail("session mixer master inserts is not an array");
                }
                for (const auto& slot : inserts->elements()) {
                    mixer::Insert insert;
                    if (!insert_from_json(slot, out.sample_rate, insert, error)) {
                        return false;
                    }
                    out.mixer.master_inserts().push_back(std::move(insert));
                }
            }
        }
        if (const auto* lanes = mixer_object->find("automation")) {
            if (!lanes->is_array()) {
                return fail("session mixer automation is not an array");
            }
            for (const auto& item : lanes->elements()) {
                mixer::AutomationLane lane;
                if (const auto* value = item.find("target")) lane.target = parse_target(value->as_string());
                if (const auto* value = item.find("mode")) lane.mode = parse_mode(value->as_string());
                if (const auto* value = item.find("channel")) lane.channel = value->as_int(-1);
                if (const auto* value = item.find("send")) lane.send = value->as_int(-1);
                if (const auto* points = item.find("points")) {
                    for (const auto& entry : points->elements()) {
                        mixer::AutomationPoint point;
                        if (const auto* value = entry.find("tick")) point.tick = value->as_int64();
                        if (const auto* value = entry.find("value")) point.value = value->as_double();
                        lane.points.push_back(point);
                    }
                }
                std::string lane_error;
                if (!lane.validate(&lane_error)) {
                    return fail("session automation lane refused: " + lane_error);
                }
                // A lane that names a channel or a send this session does not have
                // is refused rather than quietly ignored: that is a file from a
                // bigger board, and the automation would be lost without a word.
                if (lane.target != mixer::AutomationTarget::MasterVolume) {
                    if (lane.channel < 0 || lane.channel >= out.mixer.channel_count()) {
                        return fail("session automation lane targets a channel this session does not have");
                    }
                    if (lane.target == mixer::AutomationTarget::SendLevel) {
                        const int sends = static_cast<int>(out.mixer.channel(lane.channel).sends.size());
                        if (lane.send < 0 || lane.send >= sends) {
                            return fail("session automation lane targets a send this session does not have");
                        }
                    }
                }
                if (out.automation.add_lane(std::move(lane)) < 0) {
                    return fail("session automation lane refused");
                }
            }
        }
        if (!out.mixer.validate(error)) {
            return false;
        }
    }
    if (const auto* plugins_object = object.find("plugins")) {
        if (const auto* known = plugins_object->find("known")) {
            if (!known->is_array()) {
                return fail("session plugins.known is not an array");
            }
            for (const auto& item : known->elements()) {
                out.known_plugins.push_back(descriptor_from_json(item));
            }
        }
        if (const auto* instances = plugins_object->find("instances")) {
            if (!instances->is_array()) {
                return fail("session plugins.instances is not an array");
            }
            for (const auto& item : instances->elements()) {
                PluginInstance instance;
                if (const auto* value = item.find("instance_id")) instance.instance_id = value->as_string();
                if (const auto* value = item.find("descriptor_id")) instance.descriptor_id = value->as_string();
                if (const auto* value = item.find("state")) instance.state_base64 = value->as_string();
                if (instance.instance_id.empty()) {
                    return fail("a plugin instance has no instance_id");
                }
                if (const auto* parameters = item.find("parameters")) {
                    for (const auto& member : parameters->members()) {
                        instance.parameters.emplace_back(member.first, member.second.as_double());
                    }
                }
                out.instances.push_back(std::move(instance));
            }
        }
    }
    for (const auto& member : object.members()) {
        if (member.first != "mixer" && member.first != "plugins" && member.first != "sample_rate" &&
            warnings != nullptr) {
            warnings->push_back("session." + member.first + " is not understood by this build");
        }
    }
    return true;
}

}  // namespace genesis::project

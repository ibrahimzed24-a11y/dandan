// The session half of a project file: the mixer, the plugins that were scanned
// and the plugin instances a project depends on.
//
// A project has to reopen as it was closed. That means the routing graph and
// every fader, plus for each plugin instance its descriptor id and the opaque
// state blob the plugin itself produced. The blob is stored as base64 so binary
// state survives a text file byte for byte.
#pragma once

#include "genesis/mixer/automation.hpp"
#include "genesis/mixer/mixer.hpp"
#include "genesis/plugins/descriptor.hpp"
#include "genesis/project/json.hpp"

#include <string>
#include <vector>

namespace genesis::project {

struct PluginInstance {
    std::string instance_id;     // unique inside the project
    std::string descriptor_id;   // which scanned plugin this instance runs
    std::string state_base64;    // the plugin's own state, opaque here
    std::vector<std::pair<std::string, double>> parameters;   // values the host set
};

struct Session {
    mixer::Mixer mixer;
    // The rate the effects were configured at. Effect settings are numbers, not
    // coefficients, so they are configured again at this rate on load.
    double sample_rate = 48000.0;
    // The automation lanes, kept next to the mixer they drive. Restoring them
    // means the transport moves the same parameters it moved when the file was
    // saved.
    mixer::AutomationEngine automation;
    std::vector<PluginInstance> instances;
    std::vector<plugins::Descriptor> known_plugins;
};

std::string base64_encode(const std::string& bytes);
bool base64_decode(const std::string& text, std::string* out, std::string* error);

json::Value session_to_json(const Session& session);

// One effect's settings, tagged with its type so the slot can be rebuilt on load.
json::Value effect_to_json(const dsp::Effect& effect);
bool effect_from_json(const json::Value& value, double sample_rate, dsp::Effect& out, std::string* error);
bool session_from_json(const json::Value& object, Session& out, std::string* error,
                       std::vector<std::string>* warnings);

}  // namespace genesis::project

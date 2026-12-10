// Voice presets: named starting points for the whole voice.
//
// A preset is a name, a one-line description and a complete PolySettings - pool,
// oscillators, filter, both envelopes, both LFOs and the matrix routes. It is a
// starting point, not a locked box: loading one and then changing anything is the
// normal way to use it, and the project file stores the settings, not the name.
//
// The table is carried by name because wavetables cannot be saved yet; a preset
// says "bell" and the caller resolves it.
#pragma once

#include "genesis/voice/polyphony.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace genesis::voice {

struct VoicePreset {
    std::string name;
    std::string description;
    PolySettings settings;
};

// The built-in presets, in the order a menu would show them.
std::vector<std::string> preset_names();

// Finds a preset by name. An unknown name returns false and leaves `out` alone.
bool find_preset(std::string_view name, VoicePreset* out);

// The preset a new voice starts from.
std::string default_preset_name();

}  // namespace genesis::voice

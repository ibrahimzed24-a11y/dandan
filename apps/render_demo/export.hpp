// The visualization bundle: the render's own data, written as JSON and MIDI so a
// separate tool can draw it without touching the engine.
//
// Everything here comes from the model the render used - the groove patterns, the
// mixer session, the effect settings - plus the meters measured on the rendered
// audio. Nothing is re-typed by hand, and the files are written next to the WAV
// they describe.
#pragma once

#include "genesis/dsp/dynamics.hpp"
#include "genesis/groove/groove.hpp"
#include "genesis/instrument/synth.hpp"
#include "genesis/midi/sequence.hpp"
#include "genesis/midi/tempo_map.hpp"
#include "genesis/mixer/automation.hpp"
#include "genesis/mixer/mixer.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace genesis::app {

// One channel's measured output over the whole render.
struct MeterReading {
    double peak_db = -120.0;
    double rms_db = -120.0;
    std::size_t clips = 0;
    double correlation = 0.0;
};

struct VizBundle {
    std::string out_dir;
    std::string file_prefix = "genesis-groove";

    double bpm = 124.0;
    int bars = 0;
    int ppq = 480;
    std::string key_name;
    std::string scale_name;
    std::string bass_type;
    std::uint64_t seed = 0;
    double sample_rate = 48000.0;
    std::size_t frames = 0;

    const groove::Groove* groove = nullptr;
    const midi::MidiSequence* sequence = nullptr;
    // The project's tempo map, when it has one. Null means the sequence's single bpm,
    // which is what the export wrote before the map existed.
    const midi::TempoMap* tempo = nullptr;
    const mixer::Mixer* mixer = nullptr;

    std::vector<std::string> channel_names;
    std::vector<MeterReading> channel_meters;
    MeterReading master;
    double master_fader_db = 0.0;

    // The automation lanes the session carries, with the values the render ran
    // with. Exported as the lanes themselves, not as the fader values they set.
    std::vector<mixer::AutomationLane> lanes;

    instrument::Settings tonal{};
    instrument::Settings drums{};
    dsp::LimiterSettings limiter{};
    dsp::CompressorSettings compressor{};
    bool has_compressor = false;

    std::vector<std::string> written;   // filled in with the paths it wrote
};

// Writes <prefix>-patterns.json, <prefix>-mixer.json, <prefix>-effects.json and
// <prefix>.mid into out_dir. Returns false with a reason on the first failure.
bool write_viz_bundle(VizBundle& bundle, std::string* error);

}  // namespace genesis::app

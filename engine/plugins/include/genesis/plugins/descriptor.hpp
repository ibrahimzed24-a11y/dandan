// What a plugin is, and what happened when it was scanned, as data.
//
// No hosting happens here: this environment has no audio device, no third-party
// plugins and no macOS. What can be built and tested honestly is the model the
// host will use: how a plugin is identified, whether it can run on this machine,
// and what a failed scan records. The native side fills these in.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace genesis::plugins {

enum class Format : std::uint8_t { VST3 = 0, AudioUnit, CLAP, Unknown };
enum class Architecture : std::uint8_t { X86_64 = 0, Arm64, Universal, Unknown };
enum class ScanStatus : std::uint8_t { Ok = 0, Failed, Incompatible, Crashed };

std::string format_name(Format format);
std::string architecture_name(Architecture architecture);
std::string status_name(ScanStatus status);
Format parse_format(const std::string& text);
Architecture parse_architecture(const std::string& text);

// Why a plugin cannot be loaded on this machine, or an empty string when it can.
// A universal binary runs anywhere; an unknown architecture is never assumed good.
std::string incompatibility(const struct Descriptor& descriptor, Architecture host);

struct Descriptor {
    std::string id;          // stable identifier, e.g. "vst3:com.vendor.synth"
    std::string name;
    std::string vendor;
    std::string version;
    Format format = Format::VST3;
    Architecture architecture = Architecture::Unknown;
    int audio_inputs = 0;
    int audio_outputs = 2;
    bool is_instrument = false;
    bool supports_sidechain = false;
    ScanStatus status = ScanStatus::Ok;
    std::string failure;     // why the scan failed, kept verbatim for the log

    bool loads_audio() const { return status == ScanStatus::Ok && audio_outputs > 0; }
};

// The result of scanning a directory or a format's plugin folder.
struct ScanReport {
    std::vector<Descriptor> plugins;
    int scanned = 0;
    int usable = 0;
    int failed = 0;

    void recount();
    const Descriptor* find(const std::string& id) const;
};

// Adds a descriptor unless the same id is already known; a newer version replaces
// an older one and keeps the count honest.
bool add(ScanReport& report, Descriptor descriptor);

// Case-insensitive search over name and vendor.
std::vector<const Descriptor*> search(const ScanReport& report, const std::string& text, bool instruments_only);

}  // namespace genesis::plugins

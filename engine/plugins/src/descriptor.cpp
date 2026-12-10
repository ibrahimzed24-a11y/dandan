#include "genesis/plugins/descriptor.hpp"

#include <algorithm>
#include <cctype>

namespace genesis::plugins {
namespace {

std::string lowered(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool contains(const std::string& haystack, const std::string& needle) {
    return lowered(haystack).find(lowered(needle)) != std::string::npos;
}

}  // namespace

std::string format_name(Format format) {
    switch (format) {
        case Format::VST3: return "VST3";
        case Format::AudioUnit: return "AU";
        case Format::CLAP: return "CLAP";
        case Format::Unknown: return "unknown";
    }
    return "unknown";
}

std::string architecture_name(Architecture architecture) {
    switch (architecture) {
        case Architecture::X86_64: return "x86_64";
        case Architecture::Arm64: return "arm64";
        case Architecture::Universal: return "universal";
        case Architecture::Unknown: return "unknown";
    }
    return "unknown";
}

std::string status_name(ScanStatus status) {
    switch (status) {
        case ScanStatus::Ok: return "ok";
        case ScanStatus::Failed: return "failed";
        case ScanStatus::Incompatible: return "incompatible";
        case ScanStatus::Crashed: return "crashed";
    }
    return "failed";
}

Format parse_format(const std::string& text) {
    const std::string lower = lowered(text);
    if (lower == "vst3" || lower == "vst") return Format::VST3;
    if (lower == "au" || lower == "audiounit" || lower == "audio_unit") return Format::AudioUnit;
    if (lower == "clap") return Format::CLAP;
    return Format::Unknown;
}

Architecture parse_architecture(const std::string& text) {
    const std::string lower = lowered(text);
    if (lower == "x86_64" || lower == "x86-64" || lower == "intel") return Architecture::X86_64;
    if (lower == "arm64" || lower == "aarch64" || lower == "apple_silicon") return Architecture::Arm64;
    if (lower == "universal" || lower == "universal2" || lower == "fat") return Architecture::Universal;
    return Architecture::Unknown;
}

std::string incompatibility(const Descriptor& descriptor, Architecture host) {
    if (descriptor.status == ScanStatus::Crashed) {
        return "the plugin crashed while it was being scanned";
    }
    if (descriptor.status == ScanStatus::Failed) {
        return descriptor.failure.empty() ? "the scan failed" : descriptor.failure;
    }
    if (descriptor.architecture == Architecture::Unknown) {
        return "architecture unknown, so compatibility cannot be claimed";
    }
    if (descriptor.architecture == Architecture::Universal) {
        return {};
    }
    if (host == Architecture::Unknown) {
        return "host architecture unknown";
    }
    if (descriptor.architecture != host) {
        return "built for " + architecture_name(descriptor.architecture) + ", this host is " +
               architecture_name(host);
    }
    return {};
}

void ScanReport::recount() {
    scanned = static_cast<int>(plugins.size());
    usable = 0;
    failed = 0;
    for (const auto& plugin : plugins) {
        if (plugin.status == ScanStatus::Ok) {
            ++usable;
        } else {
            ++failed;
        }
    }
}

const Descriptor* ScanReport::find(const std::string& id) const {
    for (const auto& plugin : plugins) {
        if (plugin.id == id) {
            return &plugin;
        }
    }
    return nullptr;
}

bool add(ScanReport& report, Descriptor descriptor) {
    if (descriptor.id.empty()) {
        return false;
    }
    for (auto& existing : report.plugins) {
        if (existing.id == descriptor.id) {
            // Same plugin seen again: a newer version replaces it, an older one
            // does not. The report counts stay honest either way.
            if (descriptor.version >= existing.version) {
                existing = std::move(descriptor);
                report.recount();
            }
            return false;
        }
    }
    report.plugins.push_back(std::move(descriptor));
    report.recount();
    return true;
}

std::vector<const Descriptor*> search(const ScanReport& report, const std::string& text, bool instruments_only) {
    std::vector<const Descriptor*> found;
    for (const auto& plugin : report.plugins) {
        if (instruments_only && !plugin.is_instrument) {
            continue;
        }
        if (text.empty() || contains(plugin.name, text) || contains(plugin.vendor, text) ||
            contains(plugin.id, text)) {
            found.push_back(&plugin);
        }
    }
    return found;
}

}  // namespace genesis::plugins

// The plugin descriptor and scan-result model. No hosting: these are the facts a
// host has to record before it can honestly say a plugin will load here.
#include "genesis/plugins/descriptor.hpp"
#include "harness.hpp"

#include <string>

using namespace genesis;
using namespace genesis::plugins;

namespace {

Descriptor make(const std::string& id, const std::string& name, bool instrument) {
    Descriptor descriptor;
    descriptor.id = id;
    descriptor.name = name;
    descriptor.vendor = "Vendor";
    descriptor.version = "1.0.0";
    descriptor.format = Format::VST3;
    descriptor.architecture = Architecture::Universal;
    descriptor.audio_inputs = instrument ? 0 : 2;
    descriptor.audio_outputs = 2;
    descriptor.is_instrument = instrument;
    return descriptor;
}

}  // namespace

TEST(plugins, format_and_architecture_names_parse_both_ways) {
    CHECK_EQ(format_name(parse_format("VST3")), std::string("VST3"));
    CHECK_EQ(format_name(parse_format("au")), std::string("AU"));
    CHECK_EQ(format_name(parse_format("CLAP")), std::string("CLAP"));
    CHECK_EQ(format_name(parse_format("dx")), std::string("unknown"));
    CHECK(parse_architecture("intel") == Architecture::X86_64);
    CHECK(parse_architecture("Apple_Silicon") == Architecture::Arm64);
    CHECK(parse_architecture("universal2") == Architecture::Universal);
    CHECK(parse_architecture("mips") == Architecture::Unknown);
    CHECK_EQ(status_name(ScanStatus::Crashed), std::string("crashed"));
}

TEST(plugins, compatibility_is_refused_when_it_cannot_be_proven) {
    const Architecture host = Architecture::X86_64;
    Descriptor universal = make("vst3:a", "A", true);
    CHECK(incompatibility(universal, host).empty());

    Descriptor arm = universal;
    arm.architecture = Architecture::Arm64;
    const std::string reason = incompatibility(arm, host);
    CHECK(!reason.empty());
    CHECK(reason.find("arm64") != std::string::npos);
    CHECK(reason.find("x86_64") != std::string::npos);

    Descriptor unknown = universal;
    unknown.architecture = Architecture::Unknown;
    CHECK(!incompatibility(unknown, host).empty());

    Descriptor crashed = universal;
    crashed.status = ScanStatus::Crashed;
    CHECK(incompatibility(crashed, host).find("crashed") != std::string::npos);

    Descriptor failed = universal;
    failed.status = ScanStatus::Failed;
    failed.failure = "no executable code found";
    CHECK_EQ(incompatibility(failed, host), std::string("no executable code found"));
}

TEST(plugins, the_scan_report_counts_what_it_has) {
    ScanReport report;
    CHECK(add(report, make("vst3:synth", "Synth", true)));
    CHECK(add(report, make("vst3:reverb", "Reverb", false)));
    Descriptor broken = make("vst3:broken", "Broken", false);
    broken.status = ScanStatus::Failed;
    broken.failure = "load failed";
    CHECK(add(report, broken));
    CHECK_EQ(report.scanned, 3);
    CHECK_EQ(report.usable, 2);
    CHECK_EQ(report.failed, 1);
    CHECK(report.find("vst3:reverb") != nullptr);
    CHECK(report.find("vst3:nothing") == nullptr);
    CHECK(!add(report, Descriptor{}));   // no id, no entry
}

TEST(plugins, scanning_the_same_plugin_twice_keeps_one_entry_and_the_newer_version) {
    ScanReport report;
    add(report, make("vst3:synth", "Synth", true));
    Descriptor newer = make("vst3:synth", "Synth", true);
    newer.version = "2.0.0";
    CHECK(!add(report, newer));          // not a new plugin
    CHECK_EQ(report.scanned, 1);
    CHECK_EQ(report.find("vst3:synth")->version, std::string("2.0.0"));

    Descriptor older = make("vst3:synth", "Synth", true);
    older.version = "0.9.0";
    add(report, older);
    CHECK_EQ(report.find("vst3:synth")->version, std::string("2.0.0"));
}

TEST(plugins, search_is_case_insensitive_and_can_ask_for_instruments_only) {
    ScanReport report;
    add(report, make("vst3:Serumish", "Serumish", true));
    add(report, make("vst3:RoomVerb", "Room Verb", false));
    CHECK_EQ(search(report, "serum", false).size(), 1u);
    CHECK_EQ(search(report, "SERUM", false).size(), 1u);
    CHECK_EQ(search(report, "verb", false).size(), 1u);
    CHECK_EQ(search(report, "verb", true).size(), 0u);
    CHECK_EQ(search(report, "", true).size(), 1u);
    CHECK_EQ(search(report, "", false).size(), 2u);
}

TEST(plugins, a_plugin_with_no_outputs_does_not_load_audio) {
    Descriptor silent = make("vst3:midi-effect", "MIDI Effect", false);
    silent.audio_outputs = 0;
    CHECK(!silent.loads_audio());
    Descriptor failed = make("vst3:synth", "Synth", true);
    failed.status = ScanStatus::Failed;
    CHECK(!failed.loads_audio());
    CHECK(make("vst3:synth", "Synth", true).loads_audio());
}

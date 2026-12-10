// Voice presets and the voice half of a project file.
#include "genesis/voice/preset.hpp"
#include "genesis/project/project.hpp"

#include "harness.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace genesis::voice;

namespace {

constexpr double kSampleRate = 48000.0;

double rms(const std::vector<double>& buffer, std::size_t from, std::size_t to) {
    double sum = 0.0;
    for (std::size_t i = from; i < to; ++i) sum += buffer[i] * buffer[i];
    return std::sqrt(sum / static_cast<double>(to - from));
}

// Crude brightness: the energy of the first difference, which rises with high
// frequency content. Enough to say a hit is brighter than another hit.
double brightness(const std::vector<double>& buffer, std::size_t from, std::size_t to) {
    double sum = 0.0;
    for (std::size_t i = from + 1; i < to; ++i) {
        const double difference = buffer[i] - buffer[i - 1];
        sum += difference * difference;
    }
    return std::sqrt(sum / static_cast<double>(to - from));
}

// One hit of a preset, rendered for a second with no note-off, so what comes back is
// the envelope's own decay and nothing else.
std::vector<double> hit(const std::string& preset_name, int note) {
    VoicePreset preset;
    CHECK(find_preset(preset_name, &preset));
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(preset.settings.table);
    Polyphony pool;
    pool.prepare(preset.settings, &table);
    pool.note_on(note, 1.0);
    std::vector<double> left(48000, 0.0);
    std::vector<double> right(48000, 0.0);
    for (int done = 0; done + 256 <= 48000; done += 256) {
        pool.render(left.data() + done, right.data() + done, 256);
    }
    return left;
}

}  // namespace

TEST(presets, every_named_preset_exists_validates_and_names_a_table_that_exists) {
    const std::vector<std::string> names = preset_names();
    CHECK_EQ(static_cast<int>(names.size()), 7);
    std::set<std::string> unique;
    for (const std::string& name : names) {
        VoicePreset preset;
        CHECK(find_preset(name, &preset));
        CHECK_EQ(preset.name, name);
        CHECK(!preset.description.empty());
        std::string error;
        CHECK(preset.settings.validate(&error));
        CHECK(error.empty());
        // The table name a preset carries is a table this build can make.
        const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(preset.settings.table);
        CHECK(!table.empty());
        unique.insert(name);
    }
    CHECK_EQ(static_cast<int>(unique.size()), 7);
    CHECK(!find_preset("supersaw", nullptr));
    VoicePreset untouched;
    untouched.name = "before";
    CHECK(!find_preset("supersaw", &untouched));
    CHECK_EQ(untouched.name, std::string("before"));
    CHECK(find_preset(default_preset_name(), &untouched));
}

TEST(presets, no_two_presets_are_the_same_sound) {
    std::set<std::string> seen;
    for (const std::string& name : preset_names()) {
        VoicePreset preset;
        CHECK(find_preset(name, &preset));
        const std::string text = genesis::project::voice_to_json(preset.settings, preset.name).dump(0);
        CHECK(seen.insert(text).second);
    }
}

TEST(presets, the_warm_pad_preset_swells_instead_of_starting_at_full_level) {
    VoicePreset preset;
    CHECK(find_preset("warm_pad", &preset));
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(preset.settings.table);
    Polyphony pool;
    pool.prepare(preset.settings, &table);
    pool.note_on(57, 0.9);
    std::vector<double> left(96000, 0.0);
    std::vector<double> right(96000, 0.0);
    for (int done = 0; done + 256 <= 96000; done += 256) {
        pool.render(left.data() + done, right.data() + done, 256);
    }
    const double early = rms(left, 0, 2400);         // first 50 ms, still in the attack
    const double later = rms(left, 33600, 43200);    // 0.7 to 0.9 s, attack finished
    CHECK(later > early * 2.0);
}

TEST(presets, the_acid_bass_preset_is_monophonic_and_steals_its_own_note) {
    VoicePreset preset;
    CHECK(find_preset("acid_bass", &preset));
    CHECK_EQ(preset.settings.max_voices, 1);
    const genesis::oscillator::Wavetable table = genesis::oscillator::Wavetable::preset(preset.settings.table);
    Polyphony pool;
    pool.prepare(preset.settings, &table);
    pool.note_on(40, 0.9);
    pool.note_on(43, 0.9);
    CHECK_EQ(pool.active_voices(), 1);
    CHECK_EQ(static_cast<int>(pool.stats().stolen), 1);
    CHECK_EQ(pool.voice_note(0), 43);
}

TEST(presets, the_perc_preset_is_a_hit_that_stops_and_brightens_with_the_pad) {
    // A drum voice has to behave like a hit: loud at once, gone in a moment, and
    // bright enough on a high pad that a hat is not a kick. Measured, not asserted by
    // construction.
    for (const int note : {36, 38, 42, 46, 70}) {
        const std::vector<double> left = hit("perc", note);
        double peak = 0.0;
        for (const double sample : left) peak = std::max(peak, std::fabs(sample));
        CHECK(peak > 0.2);       // it sounds
        CHECK(peak < 0.9);       // one hit at full velocity stays under full scale
        const double early = rms(left, 0, 960);           // first 20 ms
        const double late = rms(left, 19200, 21600);      // 0.4 to 0.45 s
        CHECK(early > 0.1);
        CHECK(late < early * 0.01);   // the envelope, not the note-off, ends the hit
    }
    // The filter follows the pad, so a shaker is brighter than a kick.
    const std::vector<double> kick = hit("perc", 36);
    const std::vector<double> shaker = hit("perc", 70);
    const double kick_brightness = brightness(kick, 96, 480);
    const double shaker_brightness = brightness(shaker, 96, 480);
    CHECK(shaker_brightness > kick_brightness * 1.4);
}

TEST(presets, a_voice_survives_a_project_round_trip_byte_for_byte) {
    genesis::project::Project project;
    project.name = "voice round trip";
    VoicePreset preset;
    CHECK(find_preset("glass_bell", &preset));
    project.voice = preset.settings;
    project.voice_preset = preset.name;

    const std::string first = genesis::project::to_json(project);
    genesis::project::Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(genesis::project::from_json(first, loaded, &error, &warnings));
    CHECK(error.empty());
    CHECK(warnings.empty());
    CHECK_EQ(loaded.voice_preset, std::string("glass_bell"));
    CHECK_EQ(loaded.voice.max_voices, preset.settings.max_voices);
    CHECK_NEAR(loaded.voice.voice.filter.cutoff_hz, preset.settings.voice.filter.cutoff_hz, 1e-9);
    CHECK_EQ(loaded.voice.voice.matrix.route_count(), preset.settings.voice.matrix.route_count());
    CHECK_EQ(genesis::project::to_json(loaded), first);
}

TEST(presets, the_voice_each_part_plays_is_saved_with_the_project_and_reopens_unchanged) {
    genesis::project::Project project;
    project.name = "per part voices";
    VoicePreset lead;
    CHECK(find_preset("glass_bell", &lead));
    project.voice = lead.settings;
    project.voice_preset = lead.name;

    const std::vector<std::string> parts = {"drums", "bass", "arp", "pad"};
    const std::vector<std::string> presets = {"acid_bass", "pluck", "glass_bell", "warm_pad"};
    for (std::size_t i = 0; i < parts.size(); ++i) {
        VoicePreset preset;
        CHECK(find_preset(presets[i], &preset));
        genesis::project::Project::PartVoice part;
        part.part = parts[i];
        part.preset = preset.name;
        part.settings = preset.settings;
        project.voice_parts.push_back(part);
    }

    const std::string first = genesis::project::to_json(project);
    genesis::project::Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(genesis::project::from_json(first, loaded, &error, &warnings));
    CHECK(error.empty());
    CHECK(warnings.empty());
    CHECK_EQ(static_cast<int>(loaded.voice_parts.size()), 4);
    for (std::size_t i = 0; i < parts.size() && i < loaded.voice_parts.size(); ++i) {
        CHECK_EQ(loaded.voice_parts[i].part, parts[i]);
        CHECK_EQ(loaded.voice_parts[i].preset, presets[i]);
    }
    CHECK_EQ(genesis::project::to_json(loaded), first);
}

TEST(presets, a_part_with_no_voice_of_its_own_plays_the_project_voice) {
    genesis::project::Project project;
    VoicePreset project_preset;
    CHECK(find_preset("glass_bell", &project_preset));
    project.voice = project_preset.settings;
    project.voice_preset = project_preset.name;

    VoicePreset bass;
    CHECK(find_preset("acid_bass", &bass));
    genesis::project::Project::PartVoice part;
    part.part = "bass";
    part.preset = bass.name;
    part.settings = bass.settings;
    project.voice_parts.push_back(part);

    // The part that has one gets its own sound.
    const genesis::project::Project::PartVoice& saved = project.voice_parts.front();
    CHECK_NEAR(project.voice_for_part("bass").voice.filter.cutoff_hz, bass.settings.voice.filter.cutoff_hz, 1e-9);
    CHECK_EQ(project.voice_for_part("bass").max_voices, bass.settings.max_voices);
    CHECK_NEAR(project.voice_for_part("bass").voice.filter.cutoff_hz, saved.settings.voice.filter.cutoff_hz, 1e-9);
    // A part with no entry falls back to the project voice, not to a default.
    CHECK_NEAR(project.voice_for_part("arp").voice.filter.cutoff_hz, project_preset.settings.voice.filter.cutoff_hz, 1e-9);
    CHECK_EQ(project.voice_for_part("arp").max_voices, project_preset.settings.max_voices);
    CHECK(project.voice_for_part("bass").max_voices != project.voice_for_part("arp").max_voices);
}

TEST(presets, a_tweaked_preset_reopens_as_the_tweak_not_as_the_preset) {
    genesis::project::Project project;
    VoicePreset preset;
    CHECK(find_preset("warm_pad", &preset));
    project.voice = preset.settings;
    project.voice_preset = preset.name;
    project.voice.voice.filter.cutoff_hz = 1234.0;   // the tweak

    genesis::project::Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(genesis::project::from_json(genesis::project::to_json(project), loaded, &error, &warnings));
    CHECK_NEAR(loaded.voice.voice.filter.cutoff_hz, 1234.0, 1e-9);
    CHECK_EQ(loaded.voice_preset, std::string("warm_pad"));
    // And the rest of the preset survived with it.
    CHECK_EQ(loaded.voice.voice.stack.unison, preset.settings.voice.stack.unison);
}

TEST(presets, a_project_without_a_voice_section_still_loads) {
    genesis::project::Project project;
    const std::string full = genesis::project::to_json(project);
    // Strip the voice member the way an older build would have written the file:
    // find its opening brace and walk to the matching close, then drop the comma.
    const std::size_t key = full.find("\"voice\": {");
    CHECK(key != std::string::npos);
    const std::size_t open = full.find('{', key);
    CHECK(open != std::string::npos);
    int depth = 0;
    std::size_t close = std::string::npos;
    for (std::size_t i = open; i < full.size(); ++i) {
        if (full[i] == '{') ++depth;
        if (full[i] == '}') {
            --depth;
            if (depth == 0) {
                close = i;
                break;
            }
        }
    }
    CHECK(close != std::string::npos);
    std::size_t start = key;
    while (start > 0 && (full[start - 1] == ' ' || full[start - 1] == '\n')) --start;
    if (start > 0 && full[start - 1] == ',') --start;
    std::size_t end = close + 1;
    if (end < full.size() && full[end] == ',') ++end;
    const std::string older = full.substr(0, start) + full.substr(end);
    CHECK(older.find("\"voice\"") == std::string::npos);

    genesis::project::Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(genesis::project::from_json(older, loaded, &error, &warnings));
    CHECK(error.empty());
    CHECK(warnings.empty());
    // The defaults are the ones a new voice starts from.
    CHECK_EQ(loaded.voice_preset, default_preset_name());
    CHECK_EQ(loaded.voice.max_voices, kMaxPoolVoices);
    CHECK_EQ(loaded.voice.table, std::string("basic"));
}

TEST(presets, an_unknown_key_inside_the_voice_is_reported_rather_than_dropped) {
    genesis::project::Project project;
    VoicePreset preset;
    CHECK(find_preset("pluck", &preset));
    project.voice = preset.settings;
    project.voice_preset = preset.name;

    std::string text = genesis::project::to_json(project);
    // Add a member this build does not know about, inside the voice object.
    const std::string anchor = "\"preset\": \"pluck\",";
    const std::size_t at = text.find(anchor);
    CHECK(at != std::string::npos);
    text.insert(at + anchor.size(), "\n      \"formant\": 3,\n");

    genesis::project::Project loaded;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(genesis::project::from_json(text, loaded, &error, &warnings));
    CHECK(error.empty());
    CHECK_EQ(static_cast<int>(warnings.size()), 1);
    if (!warnings.empty()) {
        CHECK(warnings.front().find("voice.formant") != std::string::npos);
    }
    // Everything else still loaded.
    CHECK_EQ(loaded.voice_preset, std::string("pluck"));
}

#include "genesis/profiles/profiles.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::profiles {
namespace {

Profile make(const char* id, const char* name) {
    Profile profile;
    profile.id = id;
    profile.name = name;
    return profile;
}

}  // namespace


namespace {

DrumStyle drum_style(const char* id, const char* name) {
    DrumStyle style;
    style.id = id;
    style.name = name;
    return style;
}

}  // namespace

std::vector<DrumStyle> builtin_drum_styles() {
    std::vector<DrumStyle> list;

    DrumStyle progressive = drum_style("progressive_house", "Progressive House");
    progressive.kick_pulses = 4;
    progressive.hat_pulses = 8;
    progressive.open_hat_every = 4;
    progressive.clap_pulses = 2;
    progressive.conga_pulses = 3;
    progressive.ghost_probability = 0.25;
    list.push_back(progressive);

    DrumStyle melodic = drum_style("melodic_techno", "Melodic Techno");
    melodic.kick_pulses = 4;
    melodic.hat_pulses = 6;
    melodic.open_hat_every = 8;
    melodic.clap_pulses = 2;
    melodic.conga_pulses = 0;
    melodic.ghost_probability = 0.15;
    melodic.accent = 0.2;
    list.push_back(melodic);

    DrumStyle organic = drum_style("organic_house", "Organic House");
    organic.kick_pulses = 4;
    organic.hat_pulses = 11;
    organic.shaker_pulses = 9;
    organic.open_hat_every = 0;
    organic.clap_pulses = 3;
    organic.conga_pulses = 6;
    organic.tom_pulses = 3;
    organic.ghost_probability = 0.45;
    organic.swing = 0.16;
    organic.velocity = 98;
    list.push_back(organic);

    DrumStyle deep = drum_style("deep_house", "Deep House");
    deep.kick_pulses = 4;
    deep.hat_pulses = 5;
    deep.shaker_pulses = 7;
    deep.open_hat_every = 8;
    deep.clap_pulses = 2;
    deep.conga_pulses = 2;
    deep.ghost_probability = 0.3;
    deep.swing = 0.12;
    deep.velocity = 100;
    list.push_back(deep);

    DrumStyle tech = drum_style("tech_house", "Tech House");
    tech.kick_pulses = 4;
    tech.hat_pulses = 12;
    tech.shaker_pulses = 6;
    tech.open_hat_every = 2;
    tech.clap_pulses = 2;
    tech.conga_pulses = 4;
    tech.ghost_probability = 0.35;
    tech.ratchet = 2;
    tech.swing = 0.08;
    tech.velocity = 108;
    list.push_back(tech);

    DrumStyle trance = drum_style("trance", "Trance");
    trance.kick_pulses = 4;
    trance.hat_pulses = 12;
    trance.open_hat_every = 4;
    trance.clap_pulses = 2;
    trance.conga_pulses = 0;
    trance.ghost_probability = 0.1;
    trance.accent = 0.35;
    trance.velocity = 110;
    list.push_back(trance);

    DrumStyle psy = drum_style("psytrance", "Psytrance");
    psy.kick_pulses = 4;
    psy.hat_pulses = 9;
    psy.shaker_pulses = 11;
    psy.open_hat_every = 2;
    psy.clap_pulses = 3;
    psy.conga_pulses = 0;
    psy.ghost_probability = 0.2;
    psy.ratchet = 2;
    psy.accent = 0.4;
    psy.velocity = 112;
    list.push_back(psy);

    DrumStyle downtempo = drum_style("downtempo", "Downtempo");
    downtempo.kick_feel = drums::KickFeel::Broken;
    downtempo.kick_pulses = 3;
    downtempo.hat_pulses = 4;
    downtempo.shaker_pulses = 5;
    downtempo.open_hat_every = 0;
    downtempo.clap_pulses = 2;
    downtempo.conga_pulses = 4;
    downtempo.tom_pulses = 4;
    downtempo.ghost_probability = 0.4;
    downtempo.swing = 0.2;
    downtempo.velocity = 92;
    downtempo.fill_last_bar = false;
    downtempo.polyrhythm_steps = 12;
    list.push_back(downtempo);

    DrumStyle ambient = drum_style("ambient", "Ambient");
    ambient.kick_feel = drums::KickFeel::HalfTime;
    ambient.kick_pulses = 1;
    ambient.hat_pulses = 2;
    ambient.shaker_pulses = 3;
    ambient.open_hat_every = 0;
    ambient.clap_pulses = 0;
    ambient.conga_pulses = 1;
    ambient.tom_pulses = 0;
    ambient.ghost_probability = 0.1;
    ambient.step_probability = 0.7;
    ambient.accent = 0.1;
    ambient.velocity = 74;
    ambient.fill_last_bar = false;
    ambient.polyrhythm_steps = 16;
    list.push_back(ambient);

    DrumStyle experimental = drum_style("experimental_electronic", "Experimental Electronic");
    experimental.kick_feel = drums::KickFeel::Broken;
    experimental.kick_pulses = 5;
    experimental.hat_pulses = 7;
    experimental.shaker_pulses = 13;
    experimental.open_hat_every = 3;
    experimental.clap_pulses = 5;
    experimental.conga_pulses = 7;
    experimental.tom_pulses = 5;
    experimental.ghost_probability = 0.5;
    experimental.step_probability = 0.8;
    experimental.accent = 0.3;
    experimental.velocity = 96;
    experimental.ratchet = 3;
    experimental.polyrhythm_steps = 7;
    list.push_back(experimental);

    return list;
}

const DrumStyle* find_drum_style(std::string_view id) {
    static const std::vector<DrumStyle> list = builtin_drum_styles();
    for (const auto& style : list) {
        if (style.id == id) {
            return &style;
        }
    }
    return nullptr;
}

bool valid(const DrumStyle& style, std::string* error) {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (style.id.empty()) return fail("drum style has no id");
    if (style.name.empty()) return fail("drum style has no name");
    if (style.kick_pulses < 0 || style.kick_pulses > 32) return fail("drum style kick pulses out of range");
    if (style.hat_pulses < 0 || style.hat_pulses > 32) return fail("drum style hat pulses out of range");
    if (style.ghost_probability < 0.0 || style.ghost_probability > 1.0) {
        return fail("drum style ghost probability must be in [0,1]");
    }
    if (style.step_probability < 0.0 || style.step_probability > 1.0) {
        return fail("drum style step probability must be in [0,1]");
    }
    if (style.swing < 0.0 || style.swing > 0.75) return fail("drum style swing must be in [0, 0.75]");
    if (style.velocity < kMinVelocity || style.velocity > kMaxVelocity) return fail("drum style velocity out of range");
    if (style.ratchet < 1 || style.ratchet > 4) return fail("drum style ratchet must be 1..4");
    if (style.polyrhythm_steps < 0 || style.polyrhythm_steps > 64) {
        return fail("drum style polyrhythm steps out of range");
    }
    return true;
}

bool apply(const DrumStyle& style, drums::Settings& settings, std::string* error) {
    if (!valid(style, error)) {
        return false;
    }
    // Tempo, meter, ppq, bars and resolution belong to the project.
    settings.kick_feel = style.kick_feel;
    settings.kick_pulses = style.kick_pulses;
    settings.hat_pulses = style.hat_pulses;
    settings.shaker_pulses = style.shaker_pulses;
    settings.open_hat_every = style.open_hat_every;
    settings.clap_pulses = style.clap_pulses;
    settings.conga_pulses = style.conga_pulses;
    settings.tom_pulses = style.tom_pulses;
    settings.ghost_probability = style.ghost_probability;
    settings.step_probability = style.step_probability;
    settings.accent = style.accent;
    settings.swing = style.swing;
    settings.velocity = style.velocity;
    settings.ratchet = style.ratchet;
    settings.fill_last_bar = style.fill_last_bar;
    settings.polyrhythm_steps = style.polyrhythm_steps;
    return drums::validate(settings, error);
}

std::vector<Profile> builtin_profiles() {
    std::vector<Profile> list;

    // Progressive house: steady four on the floor, sixteenth arps, wide melody.
    Profile progressive = make("progressive_house", "Progressive House");
    progressive.density = 0.55;
    progressive.low_pitch = 55;
    progressive.high_pitch = 84;
    progressive.phrase_bars = 4;
    progressive.motif_repeat = 0.6;
    progressive.variation = 0.45;
    progressive.syncopation = 0.15;
    progressive.velocity = 94;
    progressive.arp_division = 4;
    progressive.arp_gate = 0.45;
    progressive.arp_octaves = 2;
    progressive.bass_division = 2;
    progressive.bass_density = 0.7;
    progressive.swing = 0.0;
    progressive.kick_pulses = 4;
    progressive.hat_pulses = 8;
    list.push_back(progressive);

    // Melodic techno: sparser melody, longer phrases, offbeat bass movement.
    Profile melodic = make("melodic_techno", "Melodic Techno");
    melodic.density = 0.4;
    melodic.low_pitch = 57;
    melodic.high_pitch = 81;
    melodic.phrase_bars = 8;
    melodic.motif_repeat = 0.7;
    melodic.variation = 0.35;
    melodic.syncopation = 0.3;
    melodic.velocity = 88;
    melodic.arp_division = 4;
    melodic.arp_gate = 0.7;
    melodic.arp_octaves = 2;
    melodic.bass_division = 2;
    melodic.bass_density = 0.55;
    melodic.kick_pulses = 4;
    melodic.hat_pulses = 6;
    list.push_back(melodic);

    // Organic house: swing, low density, softer velocities, busier percussion.
    Profile organic = make("organic_house", "Organic House");
    organic.density = 0.5;
    organic.low_pitch = 53;
    organic.high_pitch = 79;
    organic.phrase_bars = 4;
    organic.motif_repeat = 0.65;
    organic.variation = 0.4;
    organic.syncopation = 0.35;
    organic.velocity = 84;
    organic.probability = 0.9;
    organic.arp_division = 2;
    organic.arp_gate = 0.6;
    organic.bass_division = 2;
    organic.bass_density = 0.65;
    organic.swing = 0.16;
    organic.kick_pulses = 4;
    organic.hat_pulses = 11;
    list.push_back(organic);

    // Deep house: restrained, few notes, long notes, laid-back hats.
    Profile deep = make("deep_house", "Deep House");
    deep.density = 0.35;
    deep.low_pitch = 50;
    deep.high_pitch = 76;
    deep.phrase_bars = 4;
    deep.motif_repeat = 0.75;
    deep.variation = 0.3;
    deep.syncopation = 0.25;
    deep.velocity = 80;
    deep.arp_division = 2;
    deep.arp_gate = 0.8;
    deep.bass_division = 1;
    deep.bass_density = 0.5;
    deep.swing = 0.12;
    deep.kick_pulses = 4;
    deep.hat_pulses = 5;
    list.push_back(deep);

    // Trance: dense sixteenths, high register, triplet option off but fast.
    Profile trance = make("trance", "Trance");
    trance.density = 0.8;
    trance.low_pitch = 60;
    trance.high_pitch = 91;
    trance.phrase_bars = 8;
    trance.motif_repeat = 0.5;
    trance.variation = 0.55;
    trance.syncopation = 0.1;
    trance.velocity = 100;
    trance.arp_division = 8;
    trance.arp_gate = 0.35;
    trance.arp_octaves = 3;
    trance.bass_division = 4;
    trance.bass_density = 0.85;
    trance.kick_pulses = 4;
    trance.hat_pulses = 12;
    list.push_back(trance);

    // Psytrance: rolling bass, high density, triplet feel.
    Profile psy = make("psytrance", "Psytrance");
    psy.density = 0.7;
    psy.low_pitch = 57;
    psy.high_pitch = 88;
    psy.phrase_bars = 4;
    psy.motif_repeat = 0.45;
    psy.variation = 0.6;
    psy.syncopation = 0.2;
    psy.velocity = 104;
    psy.arp_division = 8;
    psy.arp_gate = 0.3;
    psy.arp_triplets = true;
    psy.arp_octaves = 2;
    psy.bass_division = 4;
    psy.bass_density = 0.9;
    psy.kick_pulses = 4;
    psy.hat_pulses = 9;
    list.push_back(psy);

    // Ambient: very sparse, slow, long notes, no swing, few drums.
    Profile ambient = make("ambient", "Ambient");
    ambient.density = 0.15;
    ambient.low_pitch = 48;
    ambient.high_pitch = 84;
    ambient.phrase_bars = 8;
    ambient.motif_repeat = 0.4;
    ambient.variation = 0.7;
    ambient.syncopation = 0.0;
    ambient.velocity = 64;
    ambient.probability = 0.6;
    ambient.arp_division = 1;
    ambient.arp_gate = 0.95;
    ambient.bass_division = 1;
    ambient.bass_density = 0.2;
    ambient.kick_pulses = 1;
    ambient.hat_pulses = 2;
    list.push_back(ambient);

    // Cinematic and experimental: wide range, unpredictable, odd pulse counts.
    Profile cinematic = make("cinematic_experimental", "Cinematic and Experimental");
    cinematic.density = 0.3;
    cinematic.low_pitch = 36;
    cinematic.high_pitch = 96;
    cinematic.phrase_bars = 8;
    cinematic.motif_repeat = 0.2;
    cinematic.variation = 0.9;
    cinematic.syncopation = 0.5;
    cinematic.velocity = 78;
    cinematic.probability = 0.75;
    cinematic.arp_division = 3;
    cinematic.arp_gate = 0.9;
    cinematic.arp_triplets = true;
    cinematic.bass_division = 1;
    cinematic.bass_density = 0.3;
    cinematic.kick_pulses = 3;
    cinematic.hat_pulses = 7;
    list.push_back(cinematic);

    return list;
}

const Profile* find_profile(std::string_view id) {
    static const std::vector<Profile> list = builtin_profiles();
    for (const auto& profile : list) {
        if (profile.id == id) {
            return &profile;
        }
    }
    return nullptr;
}

bool valid(const Profile& profile, std::string* error) {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (profile.id.empty()) return fail("profile has no id");
    if (profile.density < 0.0 || profile.density > 1.0) return fail("profile density must be in [0,1]");
    if (profile.probability < 0.0 || profile.probability > 1.0) return fail("profile probability must be in [0,1]");
    if (profile.variation < 0.0 || profile.variation > 1.0) return fail("profile variation must be in [0,1]");
    if (profile.motif_repeat < 0.0 || profile.motif_repeat > 1.0) return fail("profile motif_repeat must be in [0,1]");
    if (profile.syncopation < 0.0 || profile.syncopation > 1.0) return fail("profile syncopation must be in [0,1]");
    if (profile.swing < 0.0 || profile.swing > 0.75) return fail("profile swing must be in [0, 0.75]");
    if (profile.low_pitch < 0 || profile.high_pitch > 127 || profile.low_pitch >= profile.high_pitch) {
        return fail("profile pitch range is invalid");
    }
    if (profile.phrase_bars < 1 || profile.phrase_bars > 32) return fail("profile phrase length must be 1..32 bars");
    if (profile.velocity < 1 || profile.velocity > 127) return fail("profile velocity out of range");
    if (profile.arp_division < 1 || profile.arp_division > 16) return fail("profile arpeggiator division must be 1..16");
    if (profile.arp_gate <= 0.0 || profile.arp_gate > 1.0) return fail("profile arpeggiator gate must be in (0,1]");
    if (profile.arp_octaves < 1 || profile.arp_octaves > 4) return fail("profile arpeggiator octaves must be 1..4");
    if (profile.bass_division < 1 || profile.bass_division > 16) return fail("profile bass division must be 1..16");
    if (profile.bass_density < 0.0 || profile.bass_density > 1.0) return fail("profile bass density must be in [0,1]");
    if (profile.kick_pulses < 0 || profile.kick_pulses > 16) return fail("profile kick pulses must be 0..16");
    if (profile.hat_pulses < 0 || profile.hat_pulses > 16) return fail("profile hat pulses must be 0..16");
    return true;
}

bool apply(const Profile& profile, project::Project& project, std::string* error) {
    if (!valid(profile, error)) {
        return false;
    }
    // Key, scale, tempo, meter, seed and bar count belong to the project, not to
    // the style, so they are left exactly as they are.
    auto& melody = project.melody;
    melody.density = profile.density;
    melody.low_pitch = profile.low_pitch;
    melody.high_pitch = profile.high_pitch;
    melody.phrase_bars = profile.phrase_bars;
    melody.motif_repeat = profile.motif_repeat;
    melody.note_probability = profile.probability;
    melody.base_velocity = profile.velocity;

    auto& arp = project.arpeggiator;
    arp.division = profile.arp_division;
    arp.gate = profile.arp_gate;
    arp.octaves = profile.arp_octaves;
    arp.division_kind = profile.arp_triplets ? arpeggiator::DivisionKind::Triplet
                                             : arpeggiator::DivisionKind::Straight;
    arp.velocity = profile.velocity;

    auto& bass = project.bassline;
    bass.division = profile.bass_division;
    bass.density = profile.bass_density;
    bass.syncopation = profile.syncopation;
    bass.velocity = profile.velocity;

    auto& rhythm = project.rhythm;
    rhythm.swing = profile.swing;
    rhythm.lanes.clear();
    rhythm::Lane kick;
    kick.name = "Kick";
    kick.mode = rhythm::LaneMode::Euclidean;
    kick.steps = 16;
    kick.pulses = profile.kick_pulses;
    kick.pitch = 36;
    kick.velocity = profile.velocity;
    rhythm.lanes.push_back(kick);

    rhythm::Lane clap;
    clap.name = "Clap";
    clap.mode = rhythm::LaneMode::Euclidean;
    clap.steps = 16;
    clap.pulses = profile.kick_pulses > 0 ? 2 : 0;
    clap.rotation = 4;
    clap.pitch = 39;
    clap.velocity = static_cast<int>(std::llround(profile.velocity * 0.9));
    rhythm.lanes.push_back(clap);

    rhythm::Lane hat;
    hat.name = "Hat";
    hat.mode = rhythm::LaneMode::Euclidean;
    hat.steps = 16;
    hat.pulses = profile.hat_pulses;
    hat.pitch = 42;
    hat.velocity = static_cast<int>(std::llround(profile.velocity * 0.7));
    rhythm.lanes.push_back(hat);

    if (!melody.validate(error) || !arp.validate(error) || !bass.validate(error) || !rhythm.validate(error)) {
        return false;
    }
    return true;
}

}  // namespace genesis::profiles

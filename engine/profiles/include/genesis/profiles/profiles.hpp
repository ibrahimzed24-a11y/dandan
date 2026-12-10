// Musical style profiles.
//
// A profile is not a label on a preset: it is a set of generation parameters that
// the engines actually read, so two profiles produce measurably different music.
// The names are the styles the product's specification asks for; the numbers are
// what make them different, and every one of them is editable.
//
// Applying a profile never touches the key, the scale, the tempo, the meter or
// the seed: those belong to the project, not to the style.
#pragma once

#include "genesis/project/project.hpp"

#include <string>
#include <vector>

namespace genesis::profiles {

struct Profile {
    std::string id;      // "progressive_house"
    std::string name;    // "Progressive House"

    // Melody and phrase behaviour.
    double density = 0.6;          // share of the grid that carries a note
    int low_pitch = 60;
    int high_pitch = 84;
    int phrase_bars = 2;
    double motif_repeat = 0.6;     // repetition across phrases
    double variation = 0.5;        // 0 repeats itself, 1 never repeats
    double syncopation = 0.0;      // off-beat push, passed to the bassline
    int velocity = 96;
    double probability = 1.0;      // per-step chance a step plays

    // Arpeggiator shape.
    int arp_division = 4;          // notes per beat
    double arp_gate = 0.5;
    bool arp_triplets = false;
    int arp_octaves = 1;

    // Bass and rhythm weight.
    int bass_division = 2;
    double bass_density = 0.6;
    double swing = 0.0;
    int kick_pulses = 4;           // Euclidean pulses over 16 steps
    int hat_pulses = 6;
};

std::vector<Profile> builtin_profiles();
const Profile* find_profile(std::string_view id);

// Writes the profile's parameters into the project's engine settings. Returns
// false and a reason when the profile would produce settings the engines refuse.
bool apply(const Profile& profile, project::Project& project, std::string* error);

// True when every field is inside the range the engines accept.
bool valid(const Profile& profile, std::string* error);

}  // namespace genesis::profiles

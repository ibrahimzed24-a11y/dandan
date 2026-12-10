#include "genesis/theory/scale.hpp"

#include "genesis/core/types.hpp"
#include "genesis/theory/pitch.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <utility>

namespace genesis::theory {
namespace {

// Floor division / modulo for possibly negative numerators.
int floor_div12(int value) noexcept {
    const int q = value / 12;
    return (value % 12 < 0) ? q - 1 : q;
}

std::string normalise(std::string_view name) {
    std::string out;
    out.reserve(name.size());
    for (char c : name) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc)) {
            out.push_back(static_cast<char>(std::tolower(uc)));
        }
    }
    return out;
}

struct ScaleEntry {
    ScaleId id;
    const char* name;
    std::vector<int> degrees;
};

const std::vector<ScaleEntry>& catalogue() {
    static const std::vector<ScaleEntry> entries = {
        {ScaleId::Major, "major", {0, 2, 4, 5, 7, 9, 11}},
        {ScaleId::NaturalMinor, "natural_minor", {0, 2, 3, 5, 7, 8, 10}},
        {ScaleId::HarmonicMinor, "harmonic_minor", {0, 2, 3, 5, 7, 8, 11}},
        {ScaleId::MelodicMinor, "melodic_minor", {0, 2, 3, 5, 7, 9, 11}},
        {ScaleId::Dorian, "dorian", {0, 2, 3, 5, 7, 9, 10}},
        {ScaleId::Phrygian, "phrygian", {0, 1, 3, 5, 7, 8, 10}},
        {ScaleId::Lydian, "lydian", {0, 2, 4, 6, 7, 9, 11}},
        {ScaleId::Mixolydian, "mixolydian", {0, 2, 4, 5, 7, 9, 10}},
        {ScaleId::Locrian, "locrian", {0, 1, 3, 5, 6, 8, 10}},
        {ScaleId::MajorPentatonic, "major_pentatonic", {0, 2, 4, 7, 9}},
        {ScaleId::MinorPentatonic, "minor_pentatonic", {0, 3, 5, 7, 10}},
        {ScaleId::Blues, "blues", {0, 3, 5, 6, 7, 10}},
        {ScaleId::WholeTone, "whole_tone", {0, 2, 4, 6, 8, 10}},
        {ScaleId::Chromatic, "chromatic", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
        {ScaleId::DiminishedWholeHalf, "diminished_whole_half", {0, 2, 3, 5, 6, 8, 9, 11}},
        {ScaleId::DiminishedHalfWhole, "diminished_half_whole", {0, 1, 3, 4, 6, 7, 9, 10}},
        {ScaleId::PhrygianDominant, "phrygian_dominant", {0, 1, 4, 5, 7, 8, 10}},
        {ScaleId::HungarianMinor, "hungarian_minor", {0, 2, 3, 6, 7, 8, 11}},
    };
    return entries;
}

const std::vector<std::pair<const char*, const char*>>& aliases() {
    static const std::vector<std::pair<const char*, const char*>> table = {
        {"ionian", "major"},
        {"maj", "major"},
        {"aeolian", "natural_minor"},
        {"minor", "natural_minor"},
        {"min", "natural_minor"},
        {"harmonicminor", "harmonic_minor"},
        {"melodicminor", "melodic_minor"},
        {"pentatonicmajor", "major_pentatonic"},
        {"pentatonic", "major_pentatonic"},
        {"majorpentatonic", "major_pentatonic"},
        {"pentatonicminor", "minor_pentatonic"},
        {"minorpentatonic", "minor_pentatonic"},
        {"bluesminor", "blues"},
        {"whole", "whole_tone"},
        {"chromatic_scale", "chromatic"},
        {"wholetone", "whole_tone"},
        {"diminished", "diminished_whole_half"},
        {"octatonic", "diminished_whole_half"},
        {"spanish", "phrygian_dominant"},
        {"spanishphrygian", "phrygian_dominant"},
        {"gypsy", "hungarian_minor"},
        {"hungarian", "hungarian_minor"},
    };
    return table;
}

}  // namespace

bool valid_degrees(const std::vector<int>& degrees) noexcept {
    if (degrees.empty() || degrees.size() > static_cast<std::size_t>(kPitchClassCount)) {
        return false;
    }
    if (degrees.front() != 0) {
        return false;
    }
    for (std::size_t i = 0; i < degrees.size(); ++i) {
        if (degrees[i] < 0 || degrees[i] >= kPitchClassCount) {
            return false;
        }
        if (i > 0 && degrees[i] <= degrees[i - 1]) {
            return false;
        }
    }
    return true;
}

Scale make_scale(std::string name, std::vector<int> degrees) {
    if (!valid_degrees(degrees)) {
        throw std::invalid_argument("genesis: invalid scale degrees for scale '" + name + "'");
    }
    Scale scale;
    scale.name = std::move(name);
    scale.degrees = std::move(degrees);
    return scale;
}

const std::vector<Scale>& all_scales() {
    static const std::vector<Scale> scales = [] {
        std::vector<Scale> out;
        out.reserve(catalogue().size());
        for (const auto& entry : catalogue()) {
            out.push_back(make_scale(entry.name, entry.degrees));
        }
        return out;
    }();
    return scales;
}

const Scale& builtin_scale(ScaleId id) {
    const auto& entries = catalogue();
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].id == id) {
            return all_scales()[i];
        }
    }
    throw std::invalid_argument("genesis: Custom is not a built-in scale; supply degrees instead");
}

std::string scale_id_name(ScaleId id) {
    for (const auto& entry : catalogue()) {
        if (entry.id == id) {
            return entry.name;
        }
    }
    return "custom";
}

const Scale* find_scale(std::string_view name) {
    const std::string key = normalise(name);
    for (const auto& scale : all_scales()) {
        if (normalise(scale.name) == key) {
            return &scale;
        }
    }
    for (const auto& alias : aliases()) {
        if (key == alias.first) {
            for (const auto& scale : all_scales()) {
                if (normalise(scale.name) == normalise(alias.second)) {
                    return &scale;
                }
            }
        }
    }
    return nullptr;
}

bool is_in_scale(const Scale& scale, int tonic_pc, int midi_note) noexcept {
    const int rel = pitch_class(midi_note - tonic_pc);
    return std::find(scale.degrees.begin(), scale.degrees.end(), rel) != scale.degrees.end();
}

int scale_degree(const Scale& scale, int tonic_midi, int midi_note) noexcept {
    const int diff = midi_note - tonic_midi;
    const int octave = floor_div12(diff);
    const int rel = diff - octave * 12;
    for (std::size_t i = 0; i < scale.degrees.size(); ++i) {
        if (scale.degrees[i] == rel) {
            return octave * scale.size() + static_cast<int>(i);
        }
    }
    return -1;
}

int pitch_at_degree(const Scale& scale, int root_midi, int degree) noexcept {
    const int n = scale.size();
    if (n <= 0) {
        return root_midi;
    }
    int octave = degree / n;
    int index = degree % n;
    if (index < 0) {
        index += n;
        --octave;
    }
    return root_midi + octave * 12 + scale.degrees[static_cast<std::size_t>(index)];
}

std::vector<int> scale_pitches(const Scale& scale, int tonic_pc, int low, int high) {
    std::vector<int> out;
    const int from = std::max(low, kMinMidiNote);
    const int to = std::min(high, kMaxMidiNote);
    for (int note = from; note <= to; ++note) {
        if (is_in_scale(scale, tonic_pc, note)) {
            out.push_back(note);
        }
    }
    return out;
}

int snap_to_scale(const Scale& scale, int tonic_pc, int midi_note) noexcept {
    if (is_in_scale(scale, tonic_pc, midi_note)) {
        return midi_note;
    }
    for (int distance = 1; distance <= 6; ++distance) {
        const int down = midi_note - distance;
        if (down >= kMinMidiNote && is_in_scale(scale, tonic_pc, down)) {
            return down;
        }
        const int up = midi_note + distance;
        if (up <= kMaxMidiNote && is_in_scale(scale, tonic_pc, up)) {
            return up;
        }
    }
    return midi_note;  // a 12-note chromatic scale never reaches here
}

std::vector<int> scale_pitch_classes(const Scale& scale, int tonic_pc) {
    std::vector<int> out;
    out.reserve(scale.degrees.size());
    for (int degree : scale.degrees) {
        out.push_back(pitch_class(tonic_pc + degree));
    }
    return out;
}

}  // namespace genesis::theory

// Voice leading between successive chords.
//
// The rule is deliberately simple and explainable: pick the inversion whose
// voicing moves the smallest total distance from the previous voicing, staying
// inside the requested register. That is enough to stop progressions from
// jumping around, and it is fully deterministic, which matters because the
// harmony generator must reproduce byte-identical output from a seed.
#pragma once

#include "genesis/theory/chord.hpp"

#include <vector>

namespace genesis::theory {

// Total semitone movement between two voicings. Voicings of different sizes are
// compared on their shared voices and charged 12 semitones per extra voice, so
// a four-note voicing never scores better than an equivalent three-note one by
// accident.
int voicing_distance(const std::vector<int>& a, const std::vector<int>& b) noexcept;

struct VoicingChoice {
    std::vector<int> notes;
    int inversion = 0;
    int cost = 0;
};

// Best voicing of `chord` in [low, high] relative to `previous` (empty means
// "first chord": root position, lowest placement). Ties prefer the lower
// inversion, then the lower register.
VoicingChoice voice_lead(const std::vector<int>& previous, const Chord& chord, int low, int high);

}  // namespace genesis::theory

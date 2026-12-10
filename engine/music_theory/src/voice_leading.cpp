#include "genesis/theory/voice_leading.hpp"

#include <algorithm>
#include <cstdlib>

namespace genesis::theory {

int voicing_distance(const std::vector<int>& a, const std::vector<int>& b) noexcept {
    if (a.empty() || b.empty()) {
        return 0;
    }
    const std::size_t shared = std::min(a.size(), b.size());
    int total = 0;
    for (std::size_t i = 0; i < shared; ++i) {
        total += std::abs(a[i] - b[i]);
    }
    const int size_penalty = static_cast<int>(a.size() > b.size() ? a.size() - b.size() : b.size() - a.size());
    return total + size_penalty * 12;
}

VoicingChoice voice_lead(const std::vector<int>& previous, const Chord& chord, int low, int high) {
    VoicingChoice best;
    bool have_best = false;
    const int inversions = std::max(1, chord.size());
    for (int inversion = 0; inversion < inversions; ++inversion) {
        std::vector<int> notes = voicing_in_range(chord, low, high, inversion);
        if (notes.empty()) {
            continue;
        }
        for (int octave_shift : {0, -12, 12}) {
            std::vector<int> candidate = notes;
            bool ok = true;
            for (int& note : candidate) {
                note += octave_shift;
                if (note < low || note > high) {
                    ok = false;
                    break;
                }
            }
            if (!ok) {
                continue;
            }
            const int cost = voicing_distance(previous, candidate);
            const bool better = !have_best || cost < best.cost ||
                                (cost == best.cost &&
                                 (inversion < best.inversion ||
                                  (inversion == best.inversion && !candidate.empty() && !best.notes.empty() &&
                                   candidate.front() < best.notes.front())));
            if (better) {
                best.notes = candidate;
                best.inversion = inversion;
                best.cost = cost;
                have_best = true;
            }
        }
    }
    return best;
}

}  // namespace genesis::theory

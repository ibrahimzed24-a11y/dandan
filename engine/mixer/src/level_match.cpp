#include "genesis/mixer/level_match.hpp"

#include <algorithm>

namespace genesis::mixer {

PartLevelMatch match_part_level(double reference_rms, double reference_peak, double part_rms, double part_peak,
                                const PartLevelTargets& targets) {
    PartLevelMatch match;
    if (part_rms > 0.0) match.rms_factor = targets.rms_ratio * reference_rms / part_rms;
    if (part_peak > 0.0) match.peak_factor = targets.peak_ratio * reference_peak / part_peak;
    match.factor = std::clamp(std::min(match.rms_factor, match.peak_factor), targets.min_factor, targets.max_factor);
    return match;
}

}  // namespace genesis::mixer

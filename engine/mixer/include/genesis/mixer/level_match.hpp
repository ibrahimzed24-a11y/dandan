// Level matching between parts before they are mixed.
//
// Two measurements, because one is not enough. RMS says how loud a part is over its
// whole length; peak says how much of the master's ceiling it takes. A sustained part
// and a percussive one can have the same RMS and behave nothing alike: the percussive
// one's transients reach the limiter first, the fader comes down to hold the ceiling,
// and the whole mix ends up quieter.
//
// So a part is matched against a reference by whichever rule asks for the smaller
// factor. The ratios are the mix's taste; the rule that combines them is here, where
// it can be tested.
#pragma once

namespace genesis::mixer {

struct PartLevelTargets {
    // The part's RMS as a fraction of the reference's RMS.
    double rms_ratio = 0.55;
    // The part's peak as a multiple of the reference's peak.
    double peak_ratio = 1.5;
    double min_factor = 0.05;
    double max_factor = 8.0;
};

struct PartLevelMatch {
    double rms_factor = 1.0;
    double peak_factor = 1.0;
    double factor = 1.0;   // the smaller of the two, clamped
};

// `reference_*` is what the part is matched against (the tonal half of the mix), and
// `part_*` is the part itself. A silent part (zero RMS and zero peak) is left alone.
PartLevelMatch match_part_level(double reference_rms, double reference_peak, double part_rms, double part_peak,
                                const PartLevelTargets& targets = {});

}  // namespace genesis::mixer

// Level matching between parts: the smaller of the RMS rule and the peak rule wins.
#include "genesis/mixer/level_match.hpp"

#include "harness.hpp"

#include <cmath>

using namespace genesis::mixer;

namespace {

// A part whose crest factor is roughly `crest_db` above its RMS, for making the two
// rules disagree the way they do between a pad and a drum hit.
struct Part {
    double rms = 0.0;
    double peak = 0.0;
};

Part part_with_crest(double rms, double crest_db) { return Part{rms, rms * std::pow(10.0, crest_db / 20.0)}; }

}  // namespace

TEST(level_match, a_sustained_part_is_matched_by_rms_and_the_peak_rule_stays_out_of_the_way) {
    // The reference: a pad at 0.1 RMS peaking at 0.4 (12 dB crest).
    const double reference_rms = 0.1;
    const double reference_peak = 0.4;
    // A part with a similar crest: the RMS rule asks for less, so it wins.
    const Part part = part_with_crest(0.2, 12.0);
    const PartLevelMatch match = match_part_level(reference_rms, reference_peak, part.rms, part.peak);
    CHECK_NEAR(match.rms_factor, 0.275, 1e-9);
    CHECK_NEAR(match.peak_factor, 2.0095, 1e-4);
    CHECK_NEAR(match.factor, 0.275, 1e-9);
    CHECK(match.factor == match.rms_factor);
}

TEST(level_match, a_percussive_part_is_held_back_by_its_peak_not_its_rms) {
    // Same RMS as the part above, but 24 dB of crest: a hit, not a pad. The default
    // peak guard is loose on purpose, so this asks for a tight one.
    PartLevelTargets targets;
    targets.peak_ratio = 1.5;
    const Part part = part_with_crest(0.2, 24.0);
    const PartLevelMatch match = match_part_level(0.1, 0.4, part.rms, part.peak, targets);
    CHECK_NEAR(match.rms_factor, 0.275, 1e-9);
    CHECK_NEAR(match.peak_factor, 0.1893, 1e-4);
    CHECK(match.factor == match.peak_factor);
    CHECK(match.factor < match.rms_factor);
}

TEST(level_match, applying_the_factor_delivers_the_promise_the_rule_that_won_made) {
    PartLevelTargets targets;
    targets.peak_ratio = 1.5;
    const Part part = part_with_crest(0.2, 24.0);
    const PartLevelMatch match = match_part_level(0.1, 0.4, part.rms, part.peak, targets);
    const double matched_rms = part.rms * match.factor;
    const double matched_peak = part.peak * match.factor;
    CHECK(matched_peak <= 1.5 * 0.4 + 1e-12);      // the peak rule's ceiling holds
    CHECK(matched_rms < 0.55 * 0.1);               // and it is quieter than the RMS rule wanted
}

TEST(level_match, the_factor_is_clamped_at_both_ends) {
    const PartLevelMatch tiny = match_part_level(0.001, 0.001, 1.0, 1.0);
    CHECK_NEAR(tiny.factor, 0.05, 1e-12);
    const PartLevelMatch huge = match_part_level(1.0, 1.0, 0.0001, 0.0001);
    CHECK_NEAR(huge.factor, 8.0, 1e-12);
}

TEST(level_match, a_silent_part_is_left_alone_rather_than_divided_by_zero) {
    const PartLevelMatch silent = match_part_level(0.1, 0.4, 0.0, 0.0);
    CHECK_NEAR(silent.rms_factor, 1.0, 1e-12);
    CHECK_NEAR(silent.peak_factor, 1.0, 1e-12);
    CHECK_NEAR(silent.factor, 1.0, 1e-12);
}

TEST(level_match, the_targets_can_be_changed_and_the_rule_follows_them) {
    PartLevelTargets targets;
    targets.rms_ratio = 1.0;
    targets.peak_ratio = 4.0;
    const Part part = part_with_crest(0.2, 24.0);
    const PartLevelMatch match = match_part_level(0.1, 0.4, part.rms, part.peak, targets);
    CHECK_NEAR(match.rms_factor, 0.5, 1e-9);
    CHECK_NEAR(match.peak_factor, 0.5048, 1e-4);
    // Loosening the peak ceiling to 4x lets the RMS rule decide again.
    CHECK(match.factor == match.rms_factor);
}

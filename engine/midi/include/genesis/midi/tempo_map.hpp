// A tempo map: tempo as a function of musical position.
//
// The scheduler used to have one tempo for the whole piece. A tempo map is the
// piecewise version: a sorted list of (tick, bpm) points, each one holding until
// the next. Conversion between ticks and samples integrates the segments rather
// than scaling by a single tempo, so a piece that speeds up stays in time.
//
// Storage is a fixed-capacity array so the map can live next to the audio thread
// without allocating; building it (set) is an off-thread operation.
#pragma once

#include "genesis/core/types.hpp"

#include <string>
#include <vector>

namespace genesis::midi {

struct TempoPoint {
    Tick tick = 0;
    double bpm = 120.0;
    // When true, the tempo moves in a straight line from this point's bpm to the next
    // point's bpm across the segment, instead of stepping at this point. A ramp on the
    // last point has nothing to ramp to and is refused.
    bool ramp = false;
};

class TempoMap {
public:
    static constexpr int kMaxPoints = 64;

    // Replaces the map. Points must be sorted by tick, the first must start at
    // tick 0, bpm must be positive, and there can be at most kMaxPoints.
    bool set(const std::vector<TempoPoint>& points, std::string* error);
    void set_constant(double bpm);
    void clear();

    bool empty() const noexcept { return count_ == 0; }
    int point_count() const noexcept { return count_; }
    const TempoPoint& point(int index) const noexcept { return points_[index]; }

    double bpm_at(Tick tick) const noexcept;
    // The tempo at a fractional tick, interpolating inside a ramp segment.
    double bpm_for(double tick) const noexcept;

    // Samples elapsed from tick 0 to `tick` at the given resolution and rate.
    double samples_at(Tick tick, int ppq, double sample_rate) const noexcept;

    // The same, for a fractional tick. The scheduler needs this to place an
    // event exactly when the map says it happens.
    double samples_for(double tick, int ppq, double sample_rate) const noexcept;

    // Inverse of samples_at. Returns a fractional tick.
    double tick_at(double samples, int ppq, double sample_rate) const noexcept;

    // True and fills `out` when a tempo change starts after `tick`.
    bool next_change_after(Tick tick, Tick* out) const noexcept;

private:
    TempoPoint points_[kMaxPoints]{};
    int count_ = 0;
};

}  // namespace genesis::midi

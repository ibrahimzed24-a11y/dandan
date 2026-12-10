// Mixer automation: lanes of points, and the four modes that decide who is in
// charge of a parameter at any moment.
//
// Read means the lane drives the parameter. Write means the parameter's current
// value is recorded into the lane as the transport moves. Touch records only
// while the control is held, and reads the lane when it is released. Latch starts
// recording on the first touch and keeps recording until the transport stops,
// which is the difference between the two that matters in use.
#pragma once

#include "genesis/core/types.hpp"
#include "genesis/mixer/mixer.hpp"

#include <string>
#include <vector>

namespace genesis::mixer {

enum class AutomationTarget { Volume = 0, Pan, SendLevel, MasterVolume };

std::string automation_target_name(AutomationTarget target);

enum class AutomationMode { Off = 0, Read, Write, Touch, Latch };

std::string automation_mode_name(AutomationMode mode);

struct AutomationPoint {
    Tick tick = 0;
    double value = 0.0;
};

struct AutomationLane {
    AutomationTarget target = AutomationTarget::Volume;
    int channel = -1;      // ignored by MasterVolume
    int send = -1;         // used by SendLevel
    AutomationMode mode = AutomationMode::Read;
    std::vector<AutomationPoint> points;   // sorted by tick

    // Set by the caller while a control is being held.
    bool touching = false;
    // Set by the engine once a Latch lane has been touched.
    bool latched = false;

    bool validate(std::string* error) const;
};

class AutomationEngine {
public:
    int add_lane(AutomationLane lane);      // returns the lane index
    int lane_count() const noexcept { return static_cast<int>(lanes_.size()); }
    const std::vector<AutomationLane>& lanes() const noexcept { return lanes_; }
    AutomationLane& lane(int index);
    const AutomationLane& lane(int index) const;

    // The lane's value at a transport position: linear between points, holding the
    // first and last value outside the recorded range. A lane with no points has no
    // opinion and leaves the parameter alone.
    static bool value_at(const AutomationLane& lane, Tick tick, double& out);

    // Advances every lane to `tick` and applies it to the mixer. `rolling` is
    // whether the transport is running, which is what ends a Latch. Returns how
    // many parameters were written, so a caller can see that Read lanes acted.
    int advance(Tick tick, Mixer& mixer, bool rolling);

    // Records a point into a lane at `tick`, replacing any point already there at
    // the same tick and keeping the lane sorted.
    static void record(AutomationLane& lane, Tick tick, double value);

private:
    std::vector<AutomationLane> lanes_;
};

}  // namespace genesis::mixer

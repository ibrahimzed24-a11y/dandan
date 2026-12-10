#include "genesis/mixer/automation.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::mixer {

std::string automation_target_name(AutomationTarget target) {
    switch (target) {
        case AutomationTarget::Volume: return "volume";
        case AutomationTarget::Pan: return "pan";
        case AutomationTarget::SendLevel: return "send_level";
        case AutomationTarget::MasterVolume: return "master_volume";
    }
    return "volume";
}

std::string automation_mode_name(AutomationMode mode) {
    switch (mode) {
        case AutomationMode::Off: return "off";
        case AutomationMode::Read: return "read";
        case AutomationMode::Write: return "write";
        case AutomationMode::Touch: return "touch";
        case AutomationMode::Latch: return "latch";
    }
    return "read";
}

bool AutomationLane::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (target == AutomationTarget::MasterVolume) {
        // No channel needed.
    } else if (channel < 0) {
        return fail("automation lane needs a channel");
    }
    if (target == AutomationTarget::SendLevel && send < 0) {
        return fail("a send lane needs a send index");
    }
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (points[i].tick < points[i - 1].tick) {
            return fail("automation points must be sorted by tick");
        }
    }
    return true;
}

int AutomationEngine::add_lane(AutomationLane lane) {
    std::string error;
    if (!lane.validate(&error)) {
        return -1;
    }
    std::sort(lane.points.begin(), lane.points.end(),
              [](const AutomationPoint& a, const AutomationPoint& b) { return a.tick < b.tick; });
    lanes_.push_back(std::move(lane));
    return static_cast<int>(lanes_.size()) - 1;
}

AutomationLane& AutomationEngine::lane(int index) { return lanes_[static_cast<std::size_t>(index)]; }

const AutomationLane& AutomationEngine::lane(int index) const {
    return lanes_[static_cast<std::size_t>(index)];
}

bool AutomationEngine::value_at(const AutomationLane& lane, Tick tick, double& out) {
    if (lane.points.empty()) {
        return false;
    }
    if (tick <= lane.points.front().tick) {
        out = lane.points.front().value;
        return true;
    }
    if (tick >= lane.points.back().tick) {
        out = lane.points.back().value;
        return true;
    }
    for (std::size_t i = 1; i < lane.points.size(); ++i) {
        const AutomationPoint& next = lane.points[i];
        if (tick > next.tick) {
            continue;
        }
        const AutomationPoint& previous = lane.points[i - 1];
        const Tick span = next.tick - previous.tick;
        if (span <= 0) {
            out = next.value;
            return true;
        }
        const double position = static_cast<double>(tick - previous.tick) / static_cast<double>(span);
        out = previous.value + (next.value - previous.value) * position;
        return true;
    }
    out = lane.points.back().value;
    return true;
}

void AutomationEngine::record(AutomationLane& lane, Tick tick, double value) {
    for (auto& point : lane.points) {
        if (point.tick == tick) {
            point.value = value;
            return;
        }
    }
    lane.points.push_back(AutomationPoint{tick, value});
    std::sort(lane.points.begin(), lane.points.end(),
              [](const AutomationPoint& a, const AutomationPoint& b) { return a.tick < b.tick; });
}

namespace {

double* parameter_of(Mixer& mixer, const AutomationLane& lane) {
    if (lane.target == AutomationTarget::MasterVolume) {
        return &mixer.master_volume_db();
    }
    if (lane.channel < 0 || lane.channel >= mixer.channel_count()) {
        return nullptr;
    }
    Channel* channel = mixer.mutable_channel(lane.channel);
    switch (lane.target) {
        case AutomationTarget::Volume:
        case AutomationTarget::MasterVolume:
            return &channel->volume_db;
        case AutomationTarget::Pan:
            return &channel->pan;
        case AutomationTarget::SendLevel:
            if (lane.send < 0 || lane.send >= static_cast<int>(channel->sends.size())) {
                return nullptr;
            }
            return &channel->sends[static_cast<std::size_t>(lane.send)].level;
    }
    return nullptr;
}

}  // namespace

int AutomationEngine::advance(Tick tick, Mixer& mixer, bool rolling) {
    int written = 0;
    for (auto& lane : lanes_) {
        double* parameter = parameter_of(mixer, lane);
        if (parameter == nullptr || lane.mode == AutomationMode::Off) {
            continue;
        }
        if (lane.mode == AutomationMode::Latch) {
            if (lane.touching) {
                lane.latched = true;
            }
            if (!rolling) {
                lane.latched = false;   // the transport stopping ends a latch
            }
        }
        const bool recording = lane.mode == AutomationMode::Write ||
                               ((lane.mode == AutomationMode::Touch || lane.mode == AutomationMode::Latch) &&
                                (lane.touching || lane.latched));
        if (recording && rolling) {
            record(lane, tick, *parameter);
            ++written;
            continue;
        }
        double value = 0.0;
        if (value_at(lane, tick, value)) {
            *parameter = value;
            ++written;
        }
    }
    return written;
}

}  // namespace genesis::mixer

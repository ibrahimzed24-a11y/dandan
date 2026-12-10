#include "genesis/mixer/mixer.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::mixer {
namespace {

double db_to_linear(double db) {
    return std::pow(10.0, db / 20.0);
}

Gain panned(double linear, double pan) {
    const double clamped = std::clamp(pan, -1.0, 1.0);
    const double angle = (clamped + 1.0) * 0.25 * 3.14159265358979323846;
    Gain gain;
    gain.left = linear * std::cos(angle);
    gain.right = linear * std::sin(angle);
    gain.audible = linear > 0.0;
    return gain;
}

}  // namespace

std::string kind_name(ChannelKind kind) {
    switch (kind) {
        case ChannelKind::Instrument: return "instrument";
        case ChannelKind::Audio: return "audio";
        case ChannelKind::Bus: return "bus";
    }
    return "instrument";
}

int Mixer::add_channel(Channel channel) {
    if (static_cast<int>(channels_.size()) >= kMaxChannels) {
        return -1;
    }
    channels_.push_back(std::move(channel));
    return static_cast<int>(channels_.size()) - 1;
}

const Channel& Mixer::channel(int index) const {
    static const Channel empty;
    if (index < 0 || index >= channel_count()) {
        return empty;
    }
    return channels_[static_cast<std::size_t>(index)];
}

Channel* Mixer::mutable_channel(int index) {
    if (index < 0 || index >= channel_count()) {
        return nullptr;
    }
    return &channels_[static_cast<std::size_t>(index)];
}

bool Mixer::feeds(int from, int to) const noexcept {
    int current = from;
    for (int step = 0; step < kMaxDepth + 1; ++step) {
        if (current == to) {
            return true;
        }
        if (current < 0) {
            return false;
        }
        if (current >= channel_count()) {
            return false;
        }
        current = channels_[static_cast<std::size_t>(current)].output;
    }
    return false;
}

bool Mixer::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    for (int i = 0; i < channel_count(); ++i) {
        const Channel& channel_value = channels_[static_cast<std::size_t>(i)];
        if (channel_value.output != Channel::kMaster &&
            (channel_value.output < 0 || channel_value.output >= channel_count())) {
            return fail("channel " + std::to_string(i) + " routes to a channel that does not exist");
        }
        if (channel_value.output == i) {
            return fail("channel " + std::to_string(i) + " routes to itself");
        }
        if (channel_value.output >= 0 && feeds(channel_value.output, i)) {
            return fail("routing cycle through channel " + std::to_string(i));
        }
        if (channel_value.volume_db < -120.0 || channel_value.volume_db > 24.0) {
            return fail("channel " + std::to_string(i) + " volume out of range");
        }
        if (channel_value.pan < -1.0 || channel_value.pan > 1.0) {
            return fail("channel " + std::to_string(i) + " pan out of range");
        }
        for (const auto& insert : channel_value.inserts) {
            if (insert.wet < 0.0 || insert.wet > 1.0) {
                return fail("channel " + std::to_string(i) + " insert wet out of range");
            }
        }
        for (const auto& send : channel_value.sends) {
            if (send.destination < 0 || send.destination >= channel_count()) {
                return fail("channel " + std::to_string(i) + " sends to a channel that does not exist");
            }
            if (send.destination == i) {
                return fail("channel " + std::to_string(i) + " sends to itself");
            }
            if (send.level < 0.0 || send.level > 2.0) {
                return fail("channel " + std::to_string(i) + " send level out of range");
            }
            // A send that feeds back into the channel that owns it is a cycle too.
            if (feeds(send.destination, i)) {
                return fail("send cycle through channel " + std::to_string(i));
            }
        }
    }
    return true;
}

bool Mixer::any_solo() const noexcept {
    for (const auto& channel_value : channels_) {
        if (channel_value.solo) {
            return true;
        }
    }
    return false;
}

bool Mixer::is_audible(int index) const {
    if (index < 0 || index >= channel_count()) {
        return false;
    }
    const Channel& self = channels_[static_cast<std::size_t>(index)];
    if (self.mute) {
        return false;
    }
    if (!any_solo()) {
        return true;
    }
    if (self.solo) {
        return true;
    }
    // A bus stays audible when a soloed channel passes through it, otherwise the
    // solo would silence the very path it needs.
    for (int i = 0; i < channel_count(); ++i) {
        if (channels_[static_cast<std::size_t>(i)].solo && feeds(i, index)) {
            return true;
        }
    }
    return false;
}

Gain Mixer::channel_gain(int index) const {
    if (index < 0 || index >= channel_count()) {
        return Gain{};
    }
    const Channel& self = channels_[static_cast<std::size_t>(index)];
    if (!is_audible(index)) {
        return Gain{};
    }
    return panned(db_to_linear(self.volume_db), self.pan);
}

Gain Mixer::output_gain(int index) const {
    Gain gain = channel_gain(index);
    if (!gain.audible) {
        return Gain{};
    }
    int current = channels_[static_cast<std::size_t>(index)].output;
    for (int step = 0; step < kMaxDepth && current >= 0; ++step) {
        if (current >= channel_count()) {
            return Gain{};
        }
        const Channel& bus = channels_[static_cast<std::size_t>(current)];
        if (bus.mute) {
            return Gain{};
        }
        gain.left *= db_to_linear(bus.volume_db);
        gain.right *= db_to_linear(bus.volume_db);
        current = bus.output;
    }
    return gain;
}

double Mixer::send_gain(int index, int send_index) const {
    if (index < 0 || index >= channel_count()) {
        return 0.0;
    }
    const Channel& self = channels_[static_cast<std::size_t>(index)];
    if (send_index < 0 || send_index >= static_cast<int>(self.sends.size())) {
        return 0.0;
    }
    if (!is_audible(index)) {
        return 0.0;
    }
    const Send& send = self.sends[static_cast<std::size_t>(send_index)];
    double level = send.level;
    if (!send.pre_fader) {
        level *= db_to_linear(self.volume_db);
    }
    return level;
}

}  // namespace genesis::mixer

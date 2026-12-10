#include "genesis/mixer/processor.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::mixer {
namespace {

double db_to_linear(double db) { return std::pow(10.0, db / 20.0); }

int hops_to_master(const Mixer& mixer, int index) {
    int hops = 0;
    int current = index;
    for (int step = 0; step < Mixer::kMaxDepth && current >= 0 && current < mixer.channel_count(); ++step) {
        current = mixer.channel(current).output;
        ++hops;
    }
    return hops;
}

}  // namespace

bool MixerProcessor::prepare(const Mixer& mixer, double sample_rate, std::string* error) {
    if (sample_rate < 8000.0 || sample_rate > 384000.0) {
        if (error != nullptr) {
            *error = "mixer sample rate out of range";
        }
        return false;
    }
    sample_rate_ = sample_rate;
    inserts_.assign(static_cast<std::size_t>(mixer.channel_count()), {});
    channel_meters_.assign(static_cast<std::size_t>(mixer.channel_count()), dsp::Meter{});
    for (int index = 0; index < mixer.channel_count(); ++index) {
        const Channel& channel = mixer.channel(index);
        for (const Insert& insert : channel.inserts) {
            if (!insert.effect.has_value()) {
                // A hosted plugin: nothing here can run it, so the slot stays in
                // the model and is skipped in audio with a reason available to
                // the caller.
                if (!insert.plugin.empty() && error != nullptr && error->empty()) {
                    *error = "insert '" + insert.plugin + "' is a hosted plugin and is not processed here";
                }
                continue;
            }
            PreparedInsert prepared;
            prepared.effect = *insert.effect;
            prepared.bypassed = insert.bypassed;
            prepared.parallel = insert.parallel;
            prepared.wet = insert.wet;
            prepared.sidechain = insert.sidechain;
            inserts_[static_cast<std::size_t>(index)].push_back(std::move(prepared));
        }
    }
    // The master chain, built the same way as a channel's.
    master_inserts_.clear();
    for (const Insert& insert : mixer.master_inserts()) {
        if (!insert.effect.has_value()) {
            continue;
        }
        PreparedInsert prepared;
        prepared.effect = *insert.effect;
        prepared.bypassed = insert.bypassed;
        prepared.parallel = insert.parallel;
        prepared.wet = insert.wet;
        prepared.sidechain = insert.sidechain;
        master_inserts_.push_back(std::move(prepared));
    }
    return true;
}

const dsp::Meter& MixerProcessor::channel_meter(int index) const {
    static const dsp::Meter empty;
    if (index < 0 || index >= static_cast<int>(channel_meters_.size())) {
        return empty;
    }
    return channel_meters_[static_cast<std::size_t>(index)];
}

std::size_t MixerProcessor::chain_size(int channel) const {
    if (channel < 0 || channel >= static_cast<int>(inserts_.size())) {
        return 0;
    }
    return inserts_[static_cast<std::size_t>(channel)].size();
}

void MixerProcessor::run_inserts(int index, const std::vector<Source>& sources, std::size_t frames) {
    for (auto& prepared : inserts_[static_cast<std::size_t>(index)]) {
        if (prepared.bypassed) {
            continue;
        }
        for (std::size_t i = 0; i < frames; ++i) {
            double left = scratch_left_[i];
            double right = scratch_right_[i];
            const double dry_left = left;
            const double dry_right = right;
            if (prepared.sidechain >= 0 && prepared.sidechain < static_cast<int>(sources.size())) {
                const auto& key = sources[static_cast<std::size_t>(prepared.sidechain)];
                if (key.frames > 0) {
                    const std::size_t key_index = std::min(i, key.frames - 1);
                    const double key_level =
                        std::max(std::fabs(key.left[key_index]), std::fabs(key.right[key_index]));
                    dsp::run_effect_with_detector(prepared.effect, left, right, key_level);
                } else {
                    dsp::run_effect(prepared.effect, left, right);
                }
            } else {
                dsp::run_effect(prepared.effect, left, right);
            }
            if (prepared.parallel) {
                left = dry_left + left * prepared.wet;
                right = dry_right + right * prepared.wet;
            } else {
                left = dry_left * (1.0 - prepared.wet) + left * prepared.wet;
                right = dry_right * (1.0 - prepared.wet) + right * prepared.wet;
            }
            scratch_left_[i] = left;
            scratch_right_[i] = right;
        }
    }
}

void MixerProcessor::process(const Mixer& mixer, const std::vector<Source>& sources,
                             std::vector<double>& master_left, std::vector<double>& master_right) {
    std::size_t frames = 0;
    for (const Source& source : sources) {
        frames = std::max(frames, source.frames);
    }
    const int channels = std::min(mixer.channel_count(), static_cast<int>(inserts_.size()));
    master_left.assign(frames, 0.0);
    master_right.assign(frames, 0.0);
    master_meter_.reset();
    for (auto& meter : channel_meters_) {
        meter.reset();
    }

    // One accumulation buffer per channel, so a bus can be fed by sends and by
    // direct outputs before it is processed. These are the only buffers a block
    // touches and they are reused across blocks of the same length.
    bus_left_.resize(static_cast<std::size_t>(channels));
    bus_right_.resize(static_cast<std::size_t>(channels));
    for (int index = 0; index < channels; ++index) {
        bus_left_[static_cast<std::size_t>(index)].assign(frames, 0.0);
        bus_right_[static_cast<std::size_t>(index)].assign(frames, 0.0);
    }
    scratch_left_.assign(frames, 0.0);
    scratch_right_.assign(frames, 0.0);
    pre_left_.assign(frames, 0.0);
    pre_right_.assign(frames, 0.0);

    for (int index = 0; index < channels; ++index) {
        const Channel& channel = mixer.channel(index);
        if (channel.kind == ChannelKind::Bus) {
            continue;   // buses are processed below, once everything has fed them
        }
        const Source* source = index < static_cast<int>(sources.size()) ? &sources[static_cast<std::size_t>(index)]
                                                                       : nullptr;
        const std::size_t count = source != nullptr ? std::min(frames, source->frames) : 0;
        std::fill(scratch_left_.begin(), scratch_left_.end(), 0.0);
        std::fill(scratch_right_.begin(), scratch_right_.end(), 0.0);
        for (std::size_t i = 0; i < count; ++i) {
            scratch_left_[i] = source->left != nullptr ? source->left[i] : 0.0;
            scratch_right_[i] = source->right != nullptr ? source->right[i] : 0.0;
        }

        // Inserts first, then the fader: an insert works on the channel's own
        // signal, so a compressor's threshold means the same thing whatever the
        // fader is doing.
        run_inserts(index, sources, frames);

        // Pre-fader sends take the signal as the inserts left it, before the
        // fader: that is what "pre" means and it is why the level comes from the
        // model rather than from the fader being applied first.
        for (int send_index = 0; send_index < static_cast<int>(channel.sends.size()); ++send_index) {
            const Send& send = channel.sends[static_cast<std::size_t>(send_index)];
            if (!send.pre_fader || send.destination < 0 || send.destination >= channels) {
                continue;
            }
            // A muted or soloed-out channel sends nothing, pre-fader or not.
            const double level = mixer.channel_gain(index).audible ? send.level : 0.0;
            auto& target_left = bus_left_[static_cast<std::size_t>(send.destination)];
            auto& target_right = bus_right_[static_cast<std::size_t>(send.destination)];
            for (std::size_t i = 0; i < frames; ++i) {
                target_left[i] += scratch_left_[i] * level;
                target_right[i] += scratch_right_[i] * level;
            }
        }

        std::copy(scratch_left_.begin(), scratch_left_.end(), pre_left_.begin());
        std::copy(scratch_right_.begin(), scratch_right_.end(), pre_right_.begin());

        const Gain gain = mixer.output_gain(index);
        for (std::size_t i = 0; i < frames; ++i) {
            scratch_left_[i] *= gain.left;
            scratch_right_[i] *= gain.right;
        }
        channel_meters_[static_cast<std::size_t>(index)].process(scratch_left_, scratch_right_);

        // Post-fader sends and the direct output both take the faded signal.
        for (int send_index = 0; send_index < static_cast<int>(channel.sends.size()); ++send_index) {
            const Send& send = channel.sends[static_cast<std::size_t>(send_index)];
            if (send.pre_fader || send.destination < 0 || send.destination >= channels) {
                continue;
            }
            // The send takes the channel's own signal, not the panned one: a send
            // is a mono tap, and the return's own pan places it. The fader is
            // applied here once, which is what "post-fader" means; the model's
            // send_gain already folds the fader in for the post case, so the
            // level is taken from the send and the fader separately to avoid
            // applying it twice.
            const double level = mixer.channel_gain(index).audible
                                     ? send.level * db_to_linear(channel.volume_db)
                                     : 0.0;
            auto& target_left = bus_left_[static_cast<std::size_t>(send.destination)];
            auto& target_right = bus_right_[static_cast<std::size_t>(send.destination)];
            // The pre-fader snapshot, so the send carries the channel's signal and
            // the fader once, not the panned version as well.
            for (std::size_t i = 0; i < frames; ++i) {
                target_left[i] += pre_left_[i] * level;
                target_right[i] += pre_right_[i] * level;
            }
        }

        if (channel.output == Channel::kMaster) {
            for (std::size_t i = 0; i < frames; ++i) {
                master_left[i] += scratch_left_[i];
                master_right[i] += scratch_right_[i];
            }
        } else if (channel.output >= 0 && channel.output < channels) {
            auto& target_left = bus_left_[static_cast<std::size_t>(channel.output)];
            auto& target_right = bus_right_[static_cast<std::size_t>(channel.output)];
            for (std::size_t i = 0; i < frames; ++i) {
                target_left[i] += scratch_left_[i];
                target_right[i] += scratch_right_[i];
            }
        }
    }

    // Buses, in order of how far they are from the master, so a bus that feeds
    // another bus is always processed before the one it feeds.
    std::vector<int> order;
    for (int index = 0; index < channels; ++index) {
        if (mixer.channel(index).kind == ChannelKind::Bus) {
            order.push_back(index);
        }
    }
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        return hops_to_master(mixer, a) > hops_to_master(mixer, b);
    });
    for (const int index : order) {
        const Channel& bus = mixer.channel(index);
        auto& left = bus_left_[static_cast<std::size_t>(index)];
        auto& right = bus_right_[static_cast<std::size_t>(index)];
        // A bus runs its own inserts on the summed signal it received.
        for (auto& prepared : inserts_[static_cast<std::size_t>(index)]) {
            if (prepared.bypassed) {
                continue;
            }
            for (std::size_t i = 0; i < frames; ++i) {
                double l = left[i];
                double r = right[i];
                const double dry_left = l;
                const double dry_right = r;
                if (prepared.sidechain >= 0) {
                    const auto& key = sources[static_cast<std::size_t>(prepared.sidechain)];
                    const std::size_t key_index = std::min(i, key.frames > 0 ? key.frames - 1 : 0);
                    const double key_level = key.frames > 0
                                                 ? std::max(std::fabs(key.left[key_index]),
                                                            std::fabs(key.right[key_index]))
                                                 : 0.0;
                    dsp::run_effect_with_detector(prepared.effect, l, r, key_level);
                } else {
                    dsp::run_effect(prepared.effect, l, r);
                }
                if (prepared.parallel) {
                    l = dry_left + l * prepared.wet;
                    r = dry_right + r * prepared.wet;
                } else {
                    l = dry_left * (1.0 - prepared.wet) + l * prepared.wet;
                    r = dry_right * (1.0 - prepared.wet) + r * prepared.wet;
                }
                left[i] = l;
                right[i] = r;
            }
        }
        const Gain gain = mixer.channel_gain(index);
        for (std::size_t i = 0; i < frames; ++i) {
            left[i] *= gain.left;
            right[i] *= gain.right;
        }
        channel_meters_[static_cast<std::size_t>(index)].process(left, right);
        if (bus.output == Channel::kMaster) {
            for (std::size_t i = 0; i < frames; ++i) {
                master_left[i] += left[i];
                master_right[i] += right[i];
            }
        } else if (bus.output >= 0 && bus.output < channels) {
            auto& target_left = bus_left_[static_cast<std::size_t>(bus.output)];
            auto& target_right = bus_right_[static_cast<std::size_t>(bus.output)];
            for (std::size_t i = 0; i < frames; ++i) {
                target_left[i] += left[i];
                target_right[i] += right[i];
            }
        }
    }

    // The master fader comes first, then the master chain, then the meter. The
    // order matters: a limiter in the master chain has to be the last thing the
    // signal meets, or the fader after it pushes the peak back over the ceiling.
    // The meter reads what leaves the mixer, not what went into it.
    const double master_gain = db_to_linear(mixer.master_volume_db());
    if (master_gain != 1.0) {
        for (std::size_t i = 0; i < frames; ++i) {
            master_left[i] *= master_gain;
            master_right[i] *= master_gain;
        }
    }
    if (!mixer.master_monitor_bypass()) {
        for (auto& prepared : master_inserts_) {
            if (prepared.bypassed) {
                continue;
            }
            for (std::size_t i = 0; i < frames; ++i) {
                double l = master_left[i];
                double r = master_right[i];
                const double dry_left = l;
                const double dry_right = r;
                dsp::run_effect(prepared.effect, l, r);
                if (prepared.parallel) {
                    l = dry_left + l * prepared.wet;
                    r = dry_right + r * prepared.wet;
                } else {
                    l = dry_left * (1.0 - prepared.wet) + l * prepared.wet;
                    r = dry_right * (1.0 - prepared.wet) + r * prepared.wet;
                }
                master_left[i] = l;
                master_right[i] = r;
            }
        }
    }
    master_meter_.process(master_left, master_right);
}

}  // namespace genesis::mixer

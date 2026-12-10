#include "genesis/mixer/processor.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::mixer {

bool MixerProcessor::prepare(const Mixer& mixer, double sample_rate, std::string* error) {
    if (sample_rate < 8000.0 || sample_rate > 384000.0) {
        if (error != nullptr) {
            *error = "mixer sample rate out of range";
        }
        return false;
    }
    sample_rate_ = sample_rate;
    chains_.assign(static_cast<std::size_t>(mixer.channel_count()), dsp::Chain{});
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
            dsp::Slot slot;
            slot.name = insert.plugin.empty() ? "native" : insert.plugin;
            slot.bypassed = insert.bypassed;
            slot.effect = *insert.effect;
            chains_[static_cast<std::size_t>(index)].slots().push_back(std::move(slot));
        }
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
    if (channel < 0 || channel >= static_cast<int>(chains_.size())) {
        return 0;
    }
    return chains_[static_cast<std::size_t>(channel)].size();
}

void MixerProcessor::process(const Mixer& mixer, const std::vector<Source>& sources,
                             std::vector<double>& master_left, std::vector<double>& master_right) {
    std::size_t frames = 0;
    for (const Source& source : sources) {
        frames = std::max(frames, source.frames);
    }
    master_left.assign(frames, 0.0);
    master_right.assign(frames, 0.0);
    master_meter_.reset();
    for (auto& meter : channel_meters_) {
        meter.reset();
    }

    scratch_left_.assign(frames, 0.0);
    scratch_right_.assign(frames, 0.0);

    const int channels = std::min(mixer.channel_count(), static_cast<int>(chains_.size()));
    for (int index = 0; index < channels; ++index) {
        const Channel& channel = mixer.channel(index);
        if (channel.kind == ChannelKind::Bus) {
            continue;   // buses are handled by the routing pass, not as sources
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
        dsp::Chain& chain = chains_[static_cast<std::size_t>(index)];
        for (std::size_t i = 0; i < frames; ++i) {
            double left = scratch_left_[i];
            double right = scratch_right_[i];
            chain.process(left, right);
            scratch_left_[i] = left;
            scratch_right_[i] = right;
        }

        const Gain gain = mixer.output_gain(index);
        for (std::size_t i = 0; i < frames; ++i) {
            scratch_left_[i] *= gain.left;
            scratch_right_[i] *= gain.right;
        }
        channel_meters_[static_cast<std::size_t>(index)].process(scratch_left_, scratch_right_);

        for (std::size_t i = 0; i < frames; ++i) {
            master_left[i] += scratch_left_[i];
            master_right[i] += scratch_right_[i];
        }
    }

    master_meter_.process(master_left, master_right);
}

}  // namespace genesis::mixer

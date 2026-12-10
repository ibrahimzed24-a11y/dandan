// The mixer and its routing graph.
//
// Channels, insert chains, sends, buses and a master. Nothing here touches audio:
// this is the model the audio engine will read, kept separate so the routing can
// be reasoned about and tested without an audio device. The rules that matter:
// a routing graph cannot contain a cycle, a channel cannot point at a bus that
// does not exist, and solo is resolved over the whole graph rather than per
// channel.
#pragma once

#include "genesis/dsp/chain.hpp"

#include <optional>
#include <string>
#include <vector>

namespace genesis::mixer {

enum class ChannelKind { Instrument = 0, Audio, Bus };
std::string kind_name(ChannelKind kind);

// An insert slot. It holds either a native effect, already configured, or the
// identifier of a hosted plugin for the plugin layer to resolve. The mixer model
// does not care which: it keeps the order, the bypass and the wet amount, and
// MixerProcessor runs whatever is there.
struct Insert {
    std::string plugin;
    bool bypassed = false;
    double wet = 1.0;   // 0 dry .. 1 fully processed
    std::optional<dsp::Effect> effect;   // a native effect, configured and ready
    // A sidechain: the effect's detector reads this channel's source instead of
    // the channel it is inserted on. -1 means none.
    int sidechain = -1;
    // Parallel processing: when true the dry signal is summed with the processed
    // one by `wet`, instead of the processed signal replacing it. That is what
    // makes a heavily compressed parallel bus usable.
    bool parallel = false;
};

struct Send {
    int destination = -1;
    double level = 0.0;      // linear, 0..2
    bool pre_fader = false;
};

struct Channel {
    std::string name;
    ChannelKind kind = ChannelKind::Instrument;
    double volume_db = 0.0;
    double pan = 0.0;        // -1 hard left .. +1 hard right
    bool mute = false;
    bool solo = false;
    std::vector<Insert> inserts;
    std::vector<Send> sends;
    int output = kMaster;    // a channel index, or kMaster
    static constexpr int kMaster = -1;
};

// Equal-power pan law, so a centred channel is 3 dB down on each side rather than
// 6 dB down in total.
struct Gain {
    double left = 0.0;
    double right = 0.0;
    bool audible = false;
};

class Mixer {
public:
    static constexpr int kMaxChannels = 32;
    static constexpr int kMaxDepth = 8;

    int add_channel(Channel channel);      // returns the index, or -1 when full
    int channel_count() const noexcept { return static_cast<int>(channels_.size()); }
    const Channel& channel(int index) const;
    Channel* mutable_channel(int index);
    const std::vector<Channel>& channels() const noexcept { return channels_; }

    // Checks the graph: no cycles, no dangling destinations, send levels in range.
    bool validate(std::string* error) const;

    // Gain at the channel's own output, before its output bus. Mute, solo, fader
    // and pan only; the routing gain is applied by gain_at_output.
    Gain channel_gain(int index) const;

    // Gain at the master for this channel, including every bus it passes through.
    Gain output_gain(int index) const;

    // Sends are independent of the channel's own path.
    double send_gain(int index, int send_index) const;

    // The master fader. The processor applies it to the summed output.
    double& master_volume_db() noexcept { return master_volume_db_; }
    double master_volume_db() const noexcept { return master_volume_db_; }

    // The master chain: the same insert type as a channel, applied to the summed
    // output. `master_monitor_bypass` is the A/B switch a mastering chain needs:
    // it skips the chain without losing it.
    std::vector<Insert>& master_inserts() noexcept { return master_inserts_; }
    const std::vector<Insert>& master_inserts() const noexcept { return master_inserts_; }
    bool& master_monitor_bypass() noexcept { return master_monitor_bypass_; }
    bool master_monitor_bypass() const noexcept { return master_monitor_bypass_; }

    bool any_solo() const noexcept;
    bool is_audible(int index) const;

private:
    bool feeds(int from, int to) const noexcept;   // follows the output chain
    std::vector<Channel> channels_;
    double master_volume_db_ = 0.0;
    std::vector<Insert> master_inserts_;
    bool master_monitor_bypass_ = false;
};

}  // namespace genesis::mixer

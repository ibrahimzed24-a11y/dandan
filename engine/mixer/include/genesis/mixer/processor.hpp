// The mixer, running audio.
//
// The model in mixer.hpp decides what the gains are; this turns those decisions
// into samples. It builds one insert chain per channel when it is prepared, so
// the block path never allocates and never resolves anything: it multiplies,
// runs the chains and sums.
//
// What it deliberately does not do: hosted plugins (there is no host here), and
// any claim about a real-time callback against a device. It processes buffers
// that are handed to it, offline or in a callback, and it is tested offline.
#pragma once

#include "genesis/dsp/chain.hpp"
#include "genesis/mixer/mixer.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace genesis::mixer {

// One channel's source for one block: a stereo buffer of equal-length channels.
struct Source {
    const double* left = nullptr;
    const double* right = nullptr;
    std::size_t frames = 0;
};

class MixerProcessor {
public:
    // Reads the mixer's channels and builds their insert chains. Called whenever
    // the routing or an effect changes, never per block.
    bool prepare(const Mixer& mixer, double sample_rate, std::string* error = nullptr);

    // Renders one block. `sources[i]` is channel i's audio; a null source is
    // silence. The output buffers are resized to the block length and the master
    // is written into them. Everything a channel does - inserts, fader, pan,
    // sends, buses - happens here.
    void process(const Mixer& mixer, const std::vector<Source>& sources, std::vector<double>& master_left,
                 std::vector<double>& master_right);

    const dsp::Meter& channel_meter(int index) const;
    const dsp::Meter& master_meter() const noexcept { return master_meter_; }
    int prepared_channels() const noexcept { return static_cast<int>(inserts_.size()); }
    std::size_t chain_size(int channel) const;
    std::size_t master_chain_size() const noexcept { return master_inserts_.size(); }

private:
    void run_inserts(int index, const std::vector<Source>& sources, std::size_t frames);

    // One prepared insert: the configured effect plus the two per-insert rules
    // the chain type does not carry (parallel blend and sidechain source).
    struct PreparedInsert {
        dsp::Effect effect;
        bool bypassed = false;
        bool parallel = false;
        double wet = 1.0;
        int sidechain = -1;
    };
    std::vector<std::vector<PreparedInsert>> inserts_;
    std::vector<PreparedInsert> master_inserts_;
    std::vector<dsp::Meter> channel_meters_;
    std::vector<double> scratch_left_;
    std::vector<double> scratch_right_;
    std::vector<double> pre_left_;
    std::vector<double> pre_right_;
    std::vector<std::vector<double>> bus_left_;
    std::vector<std::vector<double>> bus_right_;
    dsp::Meter master_meter_;
    double sample_rate_ = 48000.0;
};

}  // namespace genesis::mixer

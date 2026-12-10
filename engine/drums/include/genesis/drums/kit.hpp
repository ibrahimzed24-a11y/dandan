// Drum kits: which sample each pad plays, and the player that plays them.
//
// The drum machine generates a grid; a kit is what makes that grid audible. A pad
// maps one instrument to one sample with its own gain, pan, tuning and decay, and
// the player reads those samples one-shot - a drum is hit, not held, so there is no
// sustain stage and no note-off to wait for.
//
// Same real-time rules as the rest of the engine: fixed voice array, no allocation
// and no file access inside render(). Loading happens once, before playback.
#pragma once

#include "genesis/drums/drums.hpp"
#include "genesis/sampler/sampler.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace genesis::drums {

struct Pad {
    Instrument instrument = Instrument::Kick;
    std::string sample;          // the name of the sample in the kit
    double gain_db = 0.0;
    double pan = 0.0;            // -1 hard left .. +1 hard right
    int tune_semitones = 0;      // -24..24, changes the playback rate
    double decay_ms = 0.0;       // 0 plays the sample as recorded; >0 fades the tail

    bool validate(std::string* error) const;
};

struct Kit {
    std::string name = "Kit";
    std::vector<Pad> pads;

    bool validate(std::string* error) const;
    const Pad* pad_for(Instrument instrument) const;
    // A kit with one pad per instrument it has a sample for, at unity.
    static Kit from_instruments(const std::vector<Instrument>& instruments, const std::string& name);
};

// A pad with its audio loaded.
struct LoadedPad {
    Pad pad;
    sampler::Sample sample;
};

// Reads one WAV per pad from `directory`, named after the pad's sample, and returns
// the samples with their names set. A missing or unreadable file is an error with
// the path in it, not a pad that plays silence.
bool read_kit_samples(const Kit& kit, const std::string& directory, std::vector<sampler::Sample>* out,
                      std::string* error);

class KitPlayer {
public:
    static constexpr int kMaxVoices = 64;

    // Resolves every pad's sample by name and keeps its own copy of the audio.
    // Returns false with a reason when a pad names a sample the kit does not have,
    // rather than playing silence and letting it pass for a mix problem.
    bool load(const Kit& kit, const std::vector<sampler::Sample>& samples, double sample_rate,
              std::string* error = nullptr);
    void reset() noexcept;

    // A drum note by MIDI number: the pad whose instrument's default note matches
    // fires. A note no pad covers is ignored, which is what a keyboard sends when
    // it plays a note the kit does not have.
    void trigger(int note, double velocity01) noexcept;
    void render(float* left, float* right, int frames) noexcept;

    int active_voices() const noexcept;
    std::size_t pad_count() const noexcept { return pads_.size(); }
    const Pad* pad_for_note(int note) const noexcept;

    // The playback rate a pad's tuning and the two sample rates imply, exposed so
    // the maths can be checked without measuring a waveform.
    double rate_for(std::size_t pad) const noexcept;

private:
    struct Voice {
        const sampler::Sample* sample = nullptr;
        double position = 0.0;
        double step = 1.0;
        double level = 0.0;
        double decay = 1.0;      // multiplier per frame, 1 = no fade
        bool active = false;
    };

    std::vector<LoadedPad> pads_;
    Voice voices_[kMaxVoices];
    double sample_rate_ = 48000.0;
    int next_voice_ = 0;
    int active_ = 0;
};

}  // namespace genesis::drums

// The sampler: the built-in instrument's second voice type.
//
// A sample is mono float audio plus the note it was recorded at. A note played on
// the sampler reads that audio at the rate the interval implies, so one recorded
// pitch covers the keyboard, and an optional loop holds a sustained sound for as
// long as the note is held.
//
// Same real-time rules as the synth: fixed voice array, no allocation, no locks,
// no file access inside render(). Reading a WAV happens once, before playback.
#pragma once

#include "genesis/instrument/synth.hpp"
#include "genesis/midi/sequence.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace genesis::sampler {

struct Sample {
    std::vector<float> frames;
    double sample_rate = 48000.0;
    int root_note = 60;          // the note the audio was recorded at
    std::size_t loop_start = 0;
    std::size_t loop_end = 0;    // exclusive; equal to loop_start means no loop
    std::string name;

    bool has_loop() const { return loop_end > loop_start; }
    bool valid(std::string* error) const;
};

// Reads a 16-bit PCM WAV (mono or stereo, downmixed to mono) into a Sample.
bool read_wav_mono(const std::string& path, Sample* out, std::string* error);

struct Settings {
    double sample_rate = 48000.0;
    int max_voices = 32;
    instrument::Adsr adsr{0.002, 0.04, 0.9, 0.08};
    double gain = 0.5;
    double master_gain = 1.0;
    bool loop = false;           // honour the sample's loop points

    bool validate(std::string* error) const;
};

using RenderResult = instrument::RenderResult;
using Stats = instrument::Stats;

class Sampler {
public:
    static constexpr int kMaxVoices = 64;

    void prepare(const Settings& settings, const Sample* sample);   // allocates nothing
    void reset() noexcept;

    void note_on(int note, double velocity01) noexcept;
    void note_off(int note) noexcept;
    void all_notes_off() noexcept;

    void render(float* left, float* right, int frames) noexcept;    // allocation free

    int active_voices() const noexcept;
    const Settings& settings() const noexcept { return settings_; }
    const Stats& stats() const noexcept { return stats_; }

    // Playback rate for a note, exposed so a test can check the interval maths
    // without measuring a waveform.
    double rate_for(int note) const noexcept;

private:
    struct Voice {
        bool active = false;
        bool held = false;
        int note = -1;
        double position = 0.0;
        double step = 0.0;
        double level = 0.0;
        int stage = 0;   // 0 attack, 1 decay, 2 sustain, 3 release, 4 finished
        double attack_inc = 0.0;
        double decay_dec = 0.0;
        double release_dec = 0.0;
        double velocity = 0.0;
        std::uint64_t age = 0;
    };

    int allocate_voice() noexcept;
    double read_frame(double position) const noexcept;
    void enter_release(Voice& voice) noexcept;

    Settings settings_{};
    const Sample* sample_ = nullptr;
    Voice voices_[kMaxVoices]{};
    Stats stats_{};
    std::uint64_t age_counter_ = 0;
};

RenderResult render_sequence(const midi::MidiSequence& sequence, const Sample& sample,
                             const Settings& settings, double tail_seconds = 0.5);

}  // namespace genesis::sampler

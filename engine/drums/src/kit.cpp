#include "genesis/drums/kit.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::drums {
namespace {

constexpr double kPi = 3.14159265358979323846;

bool fail(std::string* error, const std::string& message) {
    if (error != nullptr) {
        *error = message;
    }
    return false;
}

double db_to_linear(double db) {
    return std::pow(10.0, db / 20.0);
}

}  // namespace

bool Pad::validate(std::string* error) const {
    if (sample.empty()) {
        return fail(error, "a pad needs a sample");
    }
    if (gain_db < -60.0 || gain_db > 24.0) {
        return fail(error, "pad gain must be in [-60, 24] dB");
    }
    if (pan < -1.0 || pan > 1.0) {
        return fail(error, "pad pan must be in [-1, 1]");
    }
    if (tune_semitones < -24 || tune_semitones > 24) {
        return fail(error, "pad tuning must be in [-24, 24] semitones");
    }
    if (decay_ms < 0.0 || decay_ms > 10000.0) {
        return fail(error, "pad decay must be in [0, 10000] ms");
    }
    return true;
}

bool Kit::validate(std::string* error) const {
    if (pads.empty()) {
        return fail(error, "a kit needs at least one pad");
    }
    for (std::size_t i = 0; i < pads.size(); ++i) {
        std::string reason;
        if (!pads[i].validate(&reason)) {
            return fail(error, "pad " + std::to_string(i) + ": " + reason);
        }
        for (std::size_t j = i + 1; j < pads.size(); ++j) {
            if (pads[i].instrument == pads[j].instrument) {
                return fail(error, "two pads play the same instrument: " + instrument_name(pads[i].instrument));
            }
        }
    }
    return true;
}

const Pad* Kit::pad_for(Instrument instrument) const {
    for (const Pad& pad : pads) {
        if (pad.instrument == instrument) {
            return &pad;
        }
    }
    return nullptr;
}

Kit Kit::from_instruments(const std::vector<Instrument>& instruments, const std::string& name) {
    Kit kit;
    kit.name = name;
    for (const Instrument instrument : instruments) {
        Pad pad;
        pad.instrument = instrument;
        pad.sample = instrument_name(instrument);
        kit.pads.push_back(std::move(pad));
    }
    return kit;
}

bool read_kit_samples(const Kit& kit, const std::string& directory, std::vector<sampler::Sample>* out,
                      std::string* error) {
    if (out == nullptr) {
        return fail(error, "no place to put the kit samples");
    }
    if (!kit.validate(error)) {
        return false;
    }
    out->clear();
    for (const Pad& pad : kit.pads) {
        const std::string path = directory + "/" + pad.sample + ".wav";
        sampler::Sample sample;
        std::string read_error;
        if (!sampler::read_wav_mono(path, &sample, &read_error)) {
            return fail(error, "pad " + instrument_name(pad.instrument) + ": " + path + ": " + read_error);
        }
        sample.name = pad.sample;
        out->push_back(std::move(sample));
    }
    return true;
}

bool KitPlayer::load(const Kit& kit, const std::vector<sampler::Sample>& samples, double sample_rate,
                     std::string* error) {
    if (sample_rate <= 0.0) {
        return fail(error, "kit player sample rate must be positive");
    }
    if (!kit.validate(error)) {
        return false;
    }
    pads_.clear();
    for (const Pad& pad : kit.pads) {
        const sampler::Sample* found = nullptr;
        for (const sampler::Sample& sample : samples) {
            if (sample.name == pad.sample) {
                found = &sample;
                break;
            }
        }
        if (found == nullptr) {
            return fail(error, "pad " + instrument_name(pad.instrument) + " names a sample the kit does not have: " +
                                   pad.sample);
        }
        if (found->frames.empty()) {
            return fail(error, "sample '" + pad.sample + "' is empty");
        }
        LoadedPad loaded;
        loaded.pad = pad;
        loaded.sample = *found;
        pads_.push_back(std::move(loaded));
    }
    sample_rate_ = sample_rate;
    reset();
    return true;
}

void KitPlayer::reset() noexcept {
    for (Voice& voice : voices_) {
        voice = Voice{};
    }
    next_voice_ = 0;
    active_ = 0;
}

double KitPlayer::rate_for(std::size_t pad) const noexcept {
    if (pad >= pads_.size()) {
        return 0.0;
    }
    const LoadedPad& loaded = pads_[pad];
    const double tune = std::pow(2.0, static_cast<double>(loaded.pad.tune_semitones) / 12.0);
    const double rate_ratio = loaded.sample.sample_rate > 0.0 ? loaded.sample.sample_rate / sample_rate_ : 1.0;
    return tune * rate_ratio;
}

const Pad* KitPlayer::pad_for_note(int note) const noexcept {
    for (const LoadedPad& loaded : pads_) {
        if (default_midi_note(loaded.pad.instrument) == note) {
            return &loaded.pad;
        }
    }
    return nullptr;
}

void KitPlayer::trigger(int note, double velocity01) noexcept {
    for (const LoadedPad& loaded : pads_) {
        if (default_midi_note(loaded.pad.instrument) != note) {
            continue;
        }
        // Oldest voice first, so a fast roll on one pad never silences the pad
        // that is already sounding.
        Voice& voice = voices_[next_voice_];
        next_voice_ = (next_voice_ + 1) % kMaxVoices;
        if (!voice.active) {
            ++active_;
        }
        voice.sample = &loaded.sample;
        voice.position = 0.0;
        const std::size_t index = static_cast<std::size_t>(&loaded - pads_.data());
        voice.step = rate_for(index);
        voice.level = std::clamp(velocity01, 0.0, 1.0) * db_to_linear(loaded.pad.gain_db);
        if (loaded.pad.decay_ms > 0.0) {
            const double frames = loaded.pad.decay_ms * sample_rate_ / 1000.0;
            voice.decay = frames > 0.0 ? std::pow(0.001, 1.0 / frames) : 0.0;
        } else {
            voice.decay = 1.0;
        }
        voice.active = true;
        return;
    }
}

void KitPlayer::render(float* left, float* right, int frames) noexcept {
    if (left == nullptr || right == nullptr || frames <= 0) {
        return;
    }
    for (int i = 0; i < frames; ++i) {
        left[i] = 0.0f;
        right[i] = 0.0f;
    }
    for (Voice& voice : voices_) {
        if (!voice.active || voice.sample == nullptr) {
            continue;
        }
        const std::vector<float>& audio = voice.sample->frames;
        const auto length = static_cast<double>(audio.size());
        double level = voice.level;
        for (int i = 0; i < frames; ++i) {
            if (voice.position >= length - 1.0) {
                voice.active = false;
                --active_;
                break;
            }
            const auto index = static_cast<std::size_t>(voice.position);
            const double fraction = voice.position - static_cast<double>(index);
            const double sample = static_cast<double>(audio[index]) * (1.0 - fraction) +
                                  static_cast<double>(audio[index + 1]) * fraction;
            left[i] += static_cast<float>(sample * level);
            right[i] += static_cast<float>(sample * level);
            voice.position += voice.step;
            level *= voice.decay;
        }
        voice.level = level;
    }
}

int KitPlayer::active_voices() const noexcept {
    return active_;
}

}  // namespace genesis::drums

#include "genesis/sampler/sampler.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>

namespace genesis::sampler {
namespace {

std::uint32_t read_u32(const unsigned char* bytes) {
    return static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8) |
           (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
}

std::uint16_t read_u16(const unsigned char* bytes) {
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[0]) |
                                      (static_cast<std::uint16_t>(bytes[1]) << 8));
}

}  // namespace

bool Sample::valid(std::string* error) const {
    if (frames.empty()) {
        if (error != nullptr) {
            *error = "sample has no frames";
        }
        return false;
    }
    if (sample_rate <= 0.0) {
        if (error != nullptr) {
            *error = "sample rate must be positive";
        }
        return false;
    }
    if (root_note < 0 || root_note > 127) {
        if (error != nullptr) {
            *error = "root note out of MIDI range";
        }
        return false;
    }
    if (loop_end > frames.size()) {
        if (error != nullptr) {
            *error = "loop end past the end of the sample";
        }
        return false;
    }
    if (loop_end != 0 && loop_end <= loop_start) {
        if (error != nullptr) {
            *error = "loop end must be after loop start";
        }
        return false;
    }
    return true;
}

bool Settings::validate(std::string* error) const {
    if (sample_rate < 8000.0 || sample_rate > 384000.0) {
        if (error != nullptr) {
            *error = "sample rate out of range";
        }
        return false;
    }
    if (max_voices < 1 || max_voices > Sampler::kMaxVoices) {
        if (error != nullptr) {
            *error = "max voices out of range";
        }
        return false;
    }
    if (adsr.attack < 0.0 || adsr.decay < 0.0 || adsr.release < 0.0) {
        if (error != nullptr) {
            *error = "envelope times must not be negative";
        }
        return false;
    }
    if (adsr.sustain < 0.0 || adsr.sustain > 1.0) {
        if (error != nullptr) {
            *error = "sustain must be between 0 and 1";
        }
        return false;
    }
    if (gain < 0.0 || master_gain < 0.0) {
        if (error != nullptr) {
            *error = "gain must not be negative";
        }
        return false;
    }
    return true;
}

bool read_wav_mono(const std::string& path, Sample* out, std::string* error) {
    if (out == nullptr) {
        if (error != nullptr) {
            *error = "no destination";
        }
        return false;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (error != nullptr) {
            *error = "cannot open " + path;
        }
        return false;
    }
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (bytes.size() < 44 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        if (error != nullptr) {
            *error = "not a RIFF/WAVE file";
        }
        return false;
    }
    std::uint16_t channels = 0;
    std::uint16_t bits = 0;
    std::uint32_t rate = 0;
    std::size_t data_offset = 0;
    std::size_t data_bytes = 0;
    std::size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        const unsigned char* chunk = bytes.data() + pos;
        const std::uint32_t size = read_u32(chunk + 4);
        const std::size_t body = pos + 8;
        if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16 && body + 16 <= bytes.size()) {
            channels = read_u16(bytes.data() + body + 2);
            rate = read_u32(bytes.data() + body + 4);
            bits = read_u16(bytes.data() + body + 14);
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            data_offset = body;
            data_bytes = std::min<std::size_t>(size, bytes.size() - body);
        }
        pos = body + size + (size & 1u);
    }
    if (channels == 0 || bits != 16 || rate == 0 || data_bytes == 0) {
        if (error != nullptr) {
            *error = "expected 16-bit PCM with a data chunk";
        }
        return false;
    }
    const std::size_t frames = data_bytes / (2u * channels);
    out->frames.assign(frames, 0.0f);
    for (std::size_t i = 0; i < frames; ++i) {
        double sum = 0.0;
        for (std::uint16_t channel = 0; channel < channels; ++channel) {
            const std::size_t at = data_offset + (i * channels + channel) * 2;
            const std::int16_t value = static_cast<std::int16_t>(read_u16(bytes.data() + at));
            sum += static_cast<double>(value) / 32768.0;
        }
        out->frames[i] = static_cast<float>(sum / static_cast<double>(channels));
    }
    out->sample_rate = static_cast<double>(rate);
    out->loop_start = 0;
    out->loop_end = 0;
    return out->valid(error);
}

void Sampler::prepare(const Settings& settings, const Sample* sample) {
    settings_ = settings;
    sample_ = sample;
    for (auto& voice : voices_) {
        voice = Voice{};
    }
    stats_ = Stats{};
    age_counter_ = 0;
}

void Sampler::reset() noexcept {
    for (auto& voice : voices_) {
        voice = Voice{};
    }
    age_counter_ = 0;
}

double Sampler::rate_for(int note) const noexcept {
    if (sample_ == nullptr) {
        return 0.0;
    }
    const double semitones = static_cast<double>(note - sample_->root_note);
    return std::pow(2.0, semitones / 12.0) * (sample_->sample_rate / settings_.sample_rate);
}

int Sampler::allocate_voice() noexcept {
    const int limit = std::min(settings_.max_voices, kMaxVoices);
    for (int i = 0; i < limit; ++i) {
        if (!voices_[i].active) {
            return i;
        }
    }
    // Steal the oldest released voice first; if every voice is held, the oldest.
    int chosen = -1;
    std::uint64_t best_age = 0;
    for (int i = 0; i < limit; ++i) {
        if (voices_[i].held) {
            continue;
        }
        if (chosen < 0 || voices_[i].age < best_age) {
            chosen = i;
            best_age = voices_[i].age;
        }
    }
    if (chosen < 0) {
        for (int i = 0; i < limit; ++i) {
            if (chosen < 0 || voices_[i].age < best_age) {
                chosen = i;
                best_age = voices_[i].age;
            }
        }
    }
    if (chosen >= 0) {
        ++stats_.voices_stolen;
    }
    return chosen;
}

void Sampler::enter_release(Voice& voice) noexcept {
    if (voice.stage == 4) {
        return;
    }
    voice.held = false;
    voice.stage = 3;
    voice.release_dec =
        settings_.adsr.release > 0.0 ? voice.level / (settings_.adsr.release * settings_.sample_rate) : voice.level;
    ++stats_.note_offs;
}

void Sampler::note_on(int note, double velocity01) noexcept {
    if (sample_ == nullptr || note < 0 || note > 127) {
        return;
    }
    const int index = allocate_voice();
    if (index < 0) {
        ++stats_.note_ons_dropped;
        return;
    }
    Voice& voice = voices_[index];
    voice = Voice{};
    voice.active = true;
    voice.held = true;
    voice.note = note;
    voice.position = 0.0;
    voice.step = rate_for(note);
    voice.velocity = std::clamp(velocity01, 0.0, 1.0);
    voice.stage = 0;
    voice.age = ++age_counter_;
    voice.attack_inc = settings_.adsr.attack > 0.0 ? 1.0 / (settings_.adsr.attack * settings_.sample_rate) : 1.0;
    voice.decay_dec = settings_.adsr.decay > 0.0
                          ? (1.0 - settings_.adsr.sustain) / (settings_.adsr.decay * settings_.sample_rate)
                          : 1.0;
    voice.level = 0.0;
    ++stats_.note_ons;
}

void Sampler::note_off(int note) noexcept {
    for (auto& voice : voices_) {
        if (voice.active && voice.held && voice.note == note) {
            enter_release(voice);
        }
    }
}

void Sampler::all_notes_off() noexcept {
    for (auto& voice : voices_) {
        if (voice.active && voice.held) {
            enter_release(voice);
        }
    }
}

double Sampler::read_frame(double position) const noexcept {
    const auto index = static_cast<std::size_t>(position);
    if (index + 1 >= sample_->frames.size()) {
        return index < sample_->frames.size() ? static_cast<double>(sample_->frames[index]) : 0.0;
    }
    const double fraction = position - static_cast<double>(index);
    const double a = static_cast<double>(sample_->frames[index]);
    const double b = static_cast<double>(sample_->frames[index + 1]);
    return a + (b - a) * fraction;
}

void Sampler::render(float* left, float* right, int frames) noexcept {
    for (int i = 0; i < frames; ++i) {
        left[i] = 0.0f;
    }
    if (sample_ == nullptr) {
        for (int i = 0; i < frames; ++i) {
            right[i] = 0.0f;
        }
        return;
    }
    int peak_voices = 0;
    const bool loop = settings_.loop && sample_->has_loop();
    const double loop_start = static_cast<double>(sample_->loop_start);
    const double loop_end = static_cast<double>(sample_->loop_end);
    const double end = static_cast<double>(sample_->frames.size());
    const int limit = std::min(settings_.max_voices, kMaxVoices);
    for (int v = 0; v < limit; ++v) {
        Voice& voice = voices_[v];
        if (!voice.active) {
            continue;
        }
        ++peak_voices;
        for (int i = 0; i < frames; ++i) {
            if (!voice.active) {
                break;
            }
            switch (voice.stage) {
                case 0:
                    voice.level += voice.attack_inc;
                    if (voice.level >= 1.0) {
                        voice.level = 1.0;
                        voice.stage = 1;
                    }
                    break;
                case 1:
                    voice.level -= voice.decay_dec;
                    if (voice.level <= settings_.adsr.sustain) {
                        voice.level = settings_.adsr.sustain;
                        voice.stage = 2;
                    }
                    break;
                case 2:
                    break;
                default:
                    voice.level -= voice.release_dec;
                    if (voice.level <= 0.0) {
                        voice.level = 0.0;
                        voice.active = false;
                        voice.stage = 4;
                        continue;
                    }
                    break;
            }
            const double value = read_frame(voice.position);
            left[i] = static_cast<float>(static_cast<double>(left[i]) +
                                         value * voice.level * voice.velocity * settings_.gain);
            voice.position += voice.step;
            if (loop && voice.position >= loop_end) {
                const double span = loop_end - loop_start;
                voice.position = span > 0.0 ? loop_start + std::fmod(voice.position - loop_end, span) : loop_start;
            } else if (!loop && voice.position >= end) {
                // The recording ran out: the note stops even while it is held.
                voice.active = false;
                voice.stage = 4;
            }
        }
    }
    if (peak_voices > stats_.peak_voices) {
        stats_.peak_voices = peak_voices;
    }
    for (int i = 0; i < frames; ++i) {
        left[i] = static_cast<float>(static_cast<double>(left[i]) * settings_.master_gain);
        right[i] = left[i];
    }
    stats_.frames_rendered += static_cast<std::uint64_t>(frames);
}

int Sampler::active_voices() const noexcept {
    int count = 0;
    for (const auto& voice : voices_) {
        if (voice.active) {
            ++count;
        }
    }
    return count;
}

RenderResult render_sequence(const midi::MidiSequence& sequence, const Sample& sample,
                             const Settings& settings, double tail_seconds) {
    RenderResult result;
    result.sample_rate = settings.sample_rate;
    const Tick length_ticks = sequence.length_ticks();
    const double seconds = (static_cast<double>(length_ticks) / static_cast<double>(sequence.ppq)) *
                           (60.0 / std::max(1e-9, sequence.bpm));
    const std::size_t frames = static_cast<std::size_t>(
        std::llround((seconds + std::max(0.0, tail_seconds)) * settings.sample_rate));
    result.left.assign(frames, 0.0f);
    result.right.assign(frames, 0.0f);
    result.frames = frames;

    Sampler sampler;
    sampler.prepare(settings, &sample);
    std::vector<midi::MidiEvent> events = sequence.flatten();
    std::stable_sort(events.begin(), events.end(), midi::event_less);

    const double ticks_per_second = (sequence.bpm / 60.0) * static_cast<double>(sequence.ppq);
    std::size_t cursor = 0;
    const int block = 256;
    float left[256];
    float right[256];
    std::size_t frame = 0;
    while (frame < frames) {
        const int count = static_cast<int>(std::min<std::size_t>(block, frames - frame));
        while (cursor < events.size()) {
            const auto& event = events[cursor];
            const double event_seconds = static_cast<double>(event.tick) / ticks_per_second;
            const auto event_frame = static_cast<std::size_t>(event_seconds * settings.sample_rate);
            if (event_frame >= frame + static_cast<std::size_t>(count)) {
                break;
            }
            if (event.type == midi::MidiEventType::NoteOn) {
                sampler.note_on(event.note, static_cast<double>(event.velocity) / 127.0);
            } else if (event.type == midi::MidiEventType::NoteOff) {
                sampler.note_off(event.note);
            }
            ++cursor;
        }
        sampler.render(left, right, count);
        for (int i = 0; i < count; ++i) {
            const std::size_t at = frame + static_cast<std::size_t>(i);
            result.left[at] = left[i];
            result.right[at] = right[i];
            const double magnitude = std::fabs(static_cast<double>(left[i]));
            if (magnitude > result.peak) {
                result.peak = magnitude;
            }
            if (!std::isfinite(left[i]) || !std::isfinite(right[i])) {
                result.all_finite = false;
            }
            if (std::fpclassify(left[i]) == FP_SUBNORMAL) {
                result.has_subnormals = true;
            }
        }
        frame += static_cast<std::size_t>(count);
    }
    result.note_ons = sampler.stats().note_ons;
    result.note_offs = sampler.stats().note_offs;
    result.peak_voices = sampler.stats().peak_voices;
    return result;
}

}  // namespace genesis::sampler

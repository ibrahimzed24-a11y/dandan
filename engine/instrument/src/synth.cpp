#include "genesis/instrument/synth.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace genesis::instrument {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDenormalFloor = 1e-18;

inline double flush(double value) noexcept {
    return std::fabs(value) < kDenormalFloor ? 0.0 : value;
}

inline double poly_blep(double t, double dt) noexcept {
    if (t < dt) {
        const double x = t / dt;
        return x + x - x * x - 1.0;
    }
    if (t > 1.0 - dt) {
        const double x = (t - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

double note_frequency(int note) noexcept {
    return 440.0 * std::pow(2.0, (static_cast<double>(note) - 69.0) / 12.0);
}

}  // namespace

std::string waveform_name(Waveform wave) {
    switch (wave) {
        case Waveform::Sine: return "sine";
        case Waveform::Saw: return "saw";
        case Waveform::Square: return "square";
        case Waveform::Triangle: return "triangle";
        case Waveform::Noise: return "noise";
    }
    return "saw";
}

bool Settings::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (!(sample_rate >= 8000.0 && sample_rate <= 384000.0)) return fail("sample rate out of range");
    if (max_voices < 1 || max_voices > Synth::kMaxVoices) {
        return fail("max_voices must be 1.." + std::to_string(Synth::kMaxVoices));
    }
    if (adsr.attack < 0.0 || adsr.decay < 0.0 || adsr.release < 0.0) {
        return fail("envelope times must not be negative");
    }
    if (adsr.sustain < 0.0 || adsr.sustain > 1.0) return fail("sustain must be in [0,1]");
    if (filter.cutoff_hz <= 20.0 || filter.cutoff_hz > sample_rate * 0.45) {
        return fail("filter cutoff must be above 20 Hz and below 0.45 of the sample rate");
    }
    if (filter.resonance < 0.0 || filter.resonance > 0.95) return fail("resonance must be in [0, 0.95]");
    if (!(gain > 0.0) || gain > 4.0) return fail("gain must be in (0, 4]");
    if (!(master_gain >= 0.0) || master_gain > 4.0) return fail("master gain must be in [0, 4]");
    return true;
}

void Synth::prepare(const Settings& settings) {
    settings_ = settings;
    reset();
    filter_k_ = 2.0 - 2.0 * std::clamp(settings_.filter.resonance, 0.0, 0.95);
}

void Synth::reset() noexcept {
    for (auto& voice : voices_) {
        voice = Voice{};
    }
    age_counter_ = 0;
    dc_blocker_x1_ = 0.0;
    dc_blocker_y1_ = 0.0;
    stats_ = Stats{};
}

int Synth::allocate_voice() noexcept {
    // Free voice first, then the oldest released voice, then the oldest voice.
    for (int i = 0; i < settings_.max_voices && i < kMaxVoices; ++i) {
        if (!voices_[i].active) {
            return i;
        }
    }
    int oldest_released = -1;
    std::uint64_t oldest_released_age = ~0ull;
    int oldest = 0;
    std::uint64_t oldest_age = ~0ull;
    for (int i = 0; i < settings_.max_voices && i < kMaxVoices; ++i) {
        if (!voices_[i].held && voices_[i].age < oldest_released_age) {
            oldest_released_age = voices_[i].age;
            oldest_released = i;
        }
        if (voices_[i].age < oldest_age) {
            oldest_age = voices_[i].age;
            oldest = i;
        }
    }
    if (oldest_released >= 0) {
        ++stats_.voices_stolen;
        return oldest_released;
    }
    ++stats_.voices_stolen;
    return oldest;
}

void Synth::note_on(int note, double velocity01) noexcept {
    if (note < kMinMidiNote || note > kMaxMidiNote) {
        ++stats_.note_ons_dropped;
        return;
    }
    const int index = allocate_voice();
    if (index < 0 || index >= kMaxVoices) {
        ++stats_.note_ons_dropped;
        return;
    }
    Voice& voice = voices_[index];
    voice = Voice{};
    voice.active = true;
    voice.held = true;
    voice.note = note;
    voice.phase = 0.0;
    voice.phase_inc = note_frequency(note) / settings_.sample_rate;
    voice.velocity = std::clamp(velocity01, 0.0, 1.0);
    voice.level = 0.0;
    voice.stage = 0;
    voice.age = ++age_counter_;
    voice.noise = 0x9E3779B9u ^ static_cast<std::uint32_t>(note * 2654435761u);
    const double rate = settings_.sample_rate;
    voice.attack_inc = settings_.adsr.attack > 0.0 ? 1.0 / (settings_.adsr.attack * rate) : 1.0;
    const double decay_range = 1.0 - settings_.adsr.sustain;
    voice.decay_dec = (settings_.adsr.decay > 0.0 && decay_range > 0.0)
        ? decay_range / (settings_.adsr.decay * rate)
        : decay_range;
    voice.release_dec = settings_.adsr.release > 0.0 ? 1.0 / (settings_.adsr.release * rate) : 1.0;
    ++stats_.note_ons;
    int active = 0;
    for (const auto& v : voices_) {
        if (v.active) {
            ++active;
        }
    }
    stats_.peak_voices = std::max(stats_.peak_voices, active);
}

void Synth::note_off(int note) noexcept {
    for (auto& voice : voices_) {
        if (voice.active && voice.held && voice.note == note) {
            voice.held = false;
            voice.stage = 3;
        }
    }
    ++stats_.note_offs;
}

void Synth::all_notes_off() noexcept {
    for (auto& voice : voices_) {
        if (voice.active) {
            voice.held = false;
            voice.stage = 3;
        }
    }
}

double Synth::oscillator(Voice& voice) noexcept {
    const double t = voice.phase;
    const double dt = voice.phase_inc;
    double value = 0.0;
    switch (settings_.wave) {
        case Waveform::Sine:
            value = std::sin(2.0 * kPi * t);
            break;
        case Waveform::Saw:
            value = 2.0 * t - 1.0 - poly_blep(t, dt);
            break;
        case Waveform::Square:
            value = (t < 0.5 ? 1.0 : -1.0) + poly_blep(t, dt) - poly_blep(std::fmod(t + 0.5, 1.0), dt);
            break;
        case Waveform::Triangle: {
            const double square = (t < 0.5 ? 1.0 : -1.0);
            // Integrate a band-limited square for a band-limited triangle.
            voice.ic2 = flush(0.9995 * voice.ic2 + 4.0 * dt * square);
            value = voice.ic2;
            break;
        }
        case Waveform::Noise:
            voice.noise ^= voice.noise << 13;
            voice.noise ^= voice.noise >> 17;
            voice.noise ^= voice.noise << 5;
            value = (static_cast<double>(voice.noise) / 2147483648.0) - 1.0;
            break;
    }
    voice.phase += dt;
    if (voice.phase >= 1.0) {
        voice.phase -= 1.0;
    }
    return value;
}

void Synth::render(float* left, float* right, int frames) noexcept {
    if (frames <= 0) {
        return;
    }
    for (int i = 0; i < frames; ++i) {
        double mix = 0.0;
        for (int v = 0; v < settings_.max_voices && v < kMaxVoices; ++v) {
            Voice& voice = voices_[v];
            if (!voice.active) {
                continue;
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
                case 3:
                    voice.level -= voice.release_dec;
                    if (voice.level <= 0.0) {
                        voice.level = 0.0;
                        voice.active = false;
                        voice.stage = 4;
                        continue;
                    }
                    break;
                default:
                    voice.active = false;
                    continue;
            }
            const double raw = oscillator(voice);
            // State variable low-pass (Cytomic topology): stable at any cutoff.
            const double cutoff = std::clamp(settings_.filter.cutoff_hz + settings_.filter.env_amount * voice.level,
                                             20.0, settings_.sample_rate * 0.45);
            const double g = std::tan(kPi * cutoff / settings_.sample_rate);
            const double a1 = 1.0 / (1.0 + g * (g + filter_k_));
            const double a2 = g * a1;
            const double a3 = g * a2;
            const double v3 = raw - voice.ic2;
            const double v1 = a1 * voice.ic1 + a2 * v3;
            const double v2 = voice.ic2 + a2 * voice.ic1 + a3 * v3;
            voice.ic1 = flush(2.0 * v1 - voice.ic1);
            voice.ic2 = flush(2.0 * v2 - voice.ic2);
            mix += v1 * voice.level * voice.velocity;
        }
        mix *= settings_.gain;
        // DC blocker, then soft clip. Both keep the output finite and bounded.
        const double blocked = mix - dc_blocker_x1_ + 0.999 * dc_blocker_y1_;
        dc_blocker_x1_ = flush(mix);
        dc_blocker_y1_ = flush(blocked);
        const double clipped = std::tanh(blocked * settings_.master_gain);
        const double value = std::isfinite(clipped) ? clipped : 0.0;
        if (left != nullptr) {
            left[i] = static_cast<float>(value);
        }
        if (right != nullptr) {
            right[i] = static_cast<float>(value);
        }
    }
    stats_.frames_rendered += static_cast<std::uint64_t>(frames);
}

int Synth::active_voices() const noexcept {
    int count = 0;
    for (const auto& voice : voices_) {
        if (voice.active) {
            ++count;
        }
    }
    return count;
}

RenderResult render_sequence(const midi::MidiSequence& sequence, const Settings& settings,
                             double tail_seconds) {
    RenderResult result;
    result.sample_rate = settings.sample_rate;
    const Tick length_ticks = sequence.length_ticks();
    const double seconds = (static_cast<double>(length_ticks) / static_cast<double>(sequence.ppq)) *
                           (60.0 / std::max(1e-9, sequence.bpm));
    const std::size_t frames = static_cast<std::size_t>(std::llround((seconds + std::max(0.0, tail_seconds)) *
                                                                     settings.sample_rate));
    result.left.assign(frames, 0.0f);
    result.right.assign(frames, 0.0f);
    result.frames = frames;

    Synth synth;
    synth.prepare(settings);

    // Events are compiled and sorted off the audio thread, so the render loop
    // only walks a list.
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
        // Apply every event due at or before this block.
        while (cursor < events.size()) {
            const double event_seconds = static_cast<double>(events[cursor].tick) / ticks_per_second;
            const std::size_t event_frame = static_cast<std::size_t>(event_seconds * settings.sample_rate);
            if (event_frame >= frame + static_cast<std::size_t>(count)) {
                break;
            }
            const auto& event = events[cursor];
            if (event.type == midi::MidiEventType::NoteOn) {
                synth.note_on(event.note, static_cast<double>(event.velocity) / 127.0);
            } else if (event.type == midi::MidiEventType::NoteOff) {
                synth.note_off(event.note);
            }
            ++cursor;
        }
        synth.render(left, right, count);
        for (int i = 0; i < count; ++i) {
            result.left[frame + static_cast<std::size_t>(i)] = left[i];
            result.right[frame + static_cast<std::size_t>(i)] = right[i];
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
    result.note_ons = synth.stats().note_ons;
    result.note_offs = synth.stats().note_offs;
    result.peak_voices = synth.stats().peak_voices;
    return result;
}

bool write_wav(const std::string& path, const RenderResult& render, std::string* error) {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return fail("cannot open '" + path + "' for writing");
    }
    const std::uint16_t channels = 2;
    const std::uint16_t bits = 16;
    const std::uint32_t sample_rate = static_cast<std::uint32_t>(std::llround(render.sample_rate));
    const std::uint32_t data_bytes = static_cast<std::uint32_t>(render.frames * channels * (bits / 8));
    auto write_u32 = [&](std::uint32_t value) {
        const std::uint8_t bytes[4] = {static_cast<std::uint8_t>(value & 0xFF),
                                       static_cast<std::uint8_t>((value >> 8) & 0xFF),
                                       static_cast<std::uint8_t>((value >> 16) & 0xFF),
                                       static_cast<std::uint8_t>((value >> 24) & 0xFF)};
        file.write(reinterpret_cast<const char*>(bytes), 4);
    };
    auto write_u16 = [&](std::uint16_t value) {
        const std::uint8_t bytes[2] = {static_cast<std::uint8_t>(value & 0xFF),
                                       static_cast<std::uint8_t>((value >> 8) & 0xFF)};
        file.write(reinterpret_cast<const char*>(bytes), 2);
    };
    file.write("RIFF", 4);
    write_u32(36 + data_bytes);
    file.write("WAVE", 4);
    file.write("fmt ", 4);
    write_u32(16);
    write_u16(1);  // PCM
    write_u16(channels);
    write_u32(sample_rate);
    write_u32(sample_rate * channels * (bits / 8));
    write_u16(static_cast<std::uint16_t>(channels * (bits / 8)));
    write_u16(bits);
    file.write("data", 4);
    write_u32(data_bytes);
    for (std::size_t i = 0; i < render.frames; ++i) {
        for (int channel = 0; channel < 2; ++channel) {
            const float sample = channel == 0 ? render.left[i] : render.right[i];
            const double clamped = std::clamp(static_cast<double>(sample), -1.0, 1.0);
            const std::int16_t value = static_cast<std::int16_t>(std::llround(clamped * 32767.0));
            const std::uint8_t bytes[2] = {static_cast<std::uint8_t>(static_cast<std::uint16_t>(value) & 0xFF),
                                           static_cast<std::uint8_t>((static_cast<std::uint16_t>(value) >> 8) & 0xFF)};
            file.write(reinterpret_cast<const char*>(bytes), 2);
        }
    }
    if (!file) {
        return fail("failed while writing '" + path + "'");
    }
    return true;
}

double measure_frequency(const std::vector<float>& samples, double sample_rate, std::size_t from,
                         std::size_t to) {
    if (samples.size() < 2 || from >= to || to > samples.size() || sample_rate <= 0.0) {
        return 0.0;
    }
    std::size_t crossings = 0;
    std::size_t first = 0;
    std::size_t last = 0;
    bool have_first = false;
    for (std::size_t i = from + 1; i < to; ++i) {
        if (samples[i - 1] <= 0.0f && samples[i] > 0.0f) {
            if (!have_first) {
                first = i;
                have_first = true;
            } else {
                last = i;
            }
            ++crossings;
        }
    }
    if (crossings < 2 || last <= first) {
        return 0.0;
    }
    const double periods = static_cast<double>(crossings - 1);
    const double seconds = static_cast<double>(last - first) / sample_rate;
    return periods / seconds;
}

}  // namespace genesis::instrument

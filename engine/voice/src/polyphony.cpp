#include "genesis/voice/polyphony.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace genesis::voice {

std::string stealing_name(Stealing stealing) {
    switch (stealing) {
        case Stealing::Quietest: return "quietest";
        case Stealing::Oldest: return "oldest";
        case Stealing::Nearest: return "nearest";
    }
    return "quietest";
}

bool parse_stealing(std::string_view name, Stealing* out) {
    if (out == nullptr) return false;
    if (name == "quietest") { *out = Stealing::Quietest; return true; }
    if (name == "oldest") { *out = Stealing::Oldest; return true; }
    if (name == "nearest") { *out = Stealing::Nearest; return true; }
    return false;
}

bool PolySettings::validate(std::string* error) const {
    if (max_voices < 1 || max_voices > kMaxPoolVoices) {
        if (error != nullptr) *error = "the pool holds between 1 and " + std::to_string(kMaxPoolVoices) + " voices";
        return false;
    }
    return voice.validate(error);
}

void Polyphony::prepare(const PolySettings& settings, const oscillator::Wavetable* table) {
    settings_ = settings;
    table_ = table;
    sample_rate_ = settings_.voice.stack.sample_rate > 0.0 ? settings_.voice.stack.sample_rate : 48000.0;
    for (int i = 0; i < kMaxPoolVoices; ++i) {
        voices_[i].prepare(settings_.voice, table_);
        start_order_[i] = 0;
    }
    counter_ = 0;
    stats_ = PolyStats{};
}

void Polyphony::set_table(const oscillator::Wavetable* table) noexcept {
    table_ = table;
    for (auto& voice : voices_) voice.set_table(table);
}

void Polyphony::set_mod_wheel(double value01) noexcept {
    for (auto& voice : voices_) voice.set_mod_wheel(value01);
}

void Polyphony::set_pitch_bend(double semitones) noexcept {
    for (auto& voice : voices_) voice.set_pitch_bend(semitones);
}

void Polyphony::reset() noexcept {
    for (auto& voice : voices_) voice.reset();
    counter_ = 0;
    stats_ = PolyStats{};
}

int Polyphony::active_voices() const noexcept {
    int active = 0;
    for (int i = 0; i < settings_.max_voices; ++i) {
        if (voices_[i].active()) ++active;
    }
    return active;
}

int Polyphony::voice_note(int index) const noexcept {
    if (index < 0 || index >= settings_.max_voices) return -1;
    return voices_[index].midi_note();
}

double Polyphony::voice_level(int index) const noexcept {
    if (index < 0 || index >= settings_.max_voices) return 0.0;
    return voices_[index].output_level();
}

int Polyphony::find_free_voice() const noexcept {
    for (int i = 0; i < settings_.max_voices; ++i) {
        if (!voices_[i].active()) return i;
    }
    return -1;
}

int Polyphony::find_held_voice(int midi_note) const noexcept {
    for (int i = 0; i < settings_.max_voices; ++i) {
        if (voices_[i].active() && voices_[i].midi_note() == midi_note) return i;
    }
    return -1;
}

int Polyphony::choose_victim(int midi_note) const noexcept {
    int best = 0;
    switch (settings_.stealing) {
        case Stealing::Oldest: {
            std::uint64_t oldest = start_order_[0];
            for (int i = 1; i < settings_.max_voices; ++i) {
                if (start_order_[i] < oldest) {
                    oldest = start_order_[i];
                    best = i;
                }
            }
            break;
        }
        case Stealing::Nearest: {
            int best_distance = 1 << 30;
            for (int i = 0; i < settings_.max_voices; ++i) {
                const int distance = std::abs(voices_[i].midi_note() - midi_note);
                if (distance < best_distance) {
                    best_distance = distance;
                    best = i;
                }
            }
            break;
        }
        case Stealing::Quietest: {
            // The amplifier envelope's level right now, so a voice already in its
            // release is the first to go and a loud held note keeps its slot.
            double quietest = 2.0;
            for (int i = 0; i < settings_.max_voices; ++i) {
                const double level = voices_[i].output_level();
                if (level < quietest) {
                    quietest = level;
                    best = i;
                }
            }
            break;
        }
    }
    return best;
}

void Polyphony::note_on(int midi_note, double velocity01) noexcept {
    if (settings_.max_voices <= 0) {
        ++stats_.note_ons;
        return;
    }
    // A repeated note retriggers its own voice instead of spending another.
    const int held = find_held_voice(midi_note);
    if (held >= 0) {
        voices_[held].note_on(midi_note, velocity01);
        start_order_[held] = ++counter_;
        ++stats_.note_ons;
        ++stats_.retriggered;
        return;
    }
    int index = find_free_voice();
    if (index < 0) {
        index = choose_victim(midi_note);
        ++stats_.stolen;
    }
    voices_[index].note_on(midi_note, velocity01);
    start_order_[index] = ++counter_;
    ++stats_.note_ons;
    const int active = active_voices();
    if (active > stats_.peak_voices) stats_.peak_voices = active;
}

void Polyphony::note_off(int midi_note) noexcept {
    for (int i = 0; i < settings_.max_voices; ++i) {
        if (voices_[i].active() && voices_[i].midi_note() == midi_note) {
            voices_[i].note_off();
            ++stats_.note_offs;
        }
    }
}

void Polyphony::all_notes_off() noexcept {
    for (int i = 0; i < settings_.max_voices; ++i) {
        if (voices_[i].active()) {
            voices_[i].note_off();
            ++stats_.note_offs;
        }
    }
}

void Polyphony::render(double* left, double* right, int frames) noexcept {
    if (left == nullptr || right == nullptr || frames <= 0) return;
    for (int i = 0; i < settings_.max_voices; ++i) {
        if (voices_[i].active()) voices_[i].render(left, right, frames);
    }
}

}  // namespace genesis::voice

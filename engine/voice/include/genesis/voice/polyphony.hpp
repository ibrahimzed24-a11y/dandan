// Polyphony: a fixed pool of voices, note allocation and voice stealing.
//
// A synth that can only play one note is a test fixture. This is the part that makes
// the voice an instrument: sixteen (by default) voices in a fixed array, so nothing
// allocates while notes arrive, and a stealing rule for the moment more notes are
// held than there are voices.
//
// Three stealing rules, because they sound different:
//   Quietest - take the voice that is currently the quietest. A held chord keeps its
//              loud notes and gives up the one that was played softly.
//   Oldest   - take the voice that started longest ago, the classic first-in-first-out.
//   Nearest  - take the voice whose note is closest to the new one, which keeps a
//              chord's spread intact and steals its own doubles.
//
// Repeating a note that is already held retriggers that voice rather than spending a
// second one, which is what a player expects from a repeated key.
#pragma once

#include "genesis/voice/voice.hpp"

#include <cstdint>
#include <string>

namespace genesis::voice {

inline constexpr int kMaxPoolVoices = 16;

enum class Stealing { Quietest = 0, Oldest, Nearest };
std::string stealing_name(Stealing stealing);
bool parse_stealing(std::string_view name, Stealing* out);

struct PolySettings {
    VoiceSettings voice{};
    int max_voices = kMaxPoolVoices;   // 1..kMaxPoolVoices
    Stealing stealing = Stealing::Quietest;
    // The wavetable this voice reads, by name ("sine", "basic", "bell", ...). It is
    // a name and not a table so a project file can carry it; the caller resolves it
    // with oscillator::Wavetable::preset(name) and hands the pointer to prepare().
    std::string table = "basic";
    bool validate(std::string* error) const;
};

struct PolyStats {
    std::uint64_t note_ons = 0;
    std::uint64_t note_offs = 0;
    std::uint64_t stolen = 0;
    std::uint64_t retriggered = 0;
    int peak_voices = 0;
};

class Polyphony {
public:
    // Allocates every voice here and nowhere else.
    void prepare(const PolySettings& settings, const oscillator::Wavetable* table);
    void set_table(const oscillator::Wavetable* table) noexcept;
    void set_mod_wheel(double value01) noexcept;
    void set_pitch_bend(double semitones) noexcept;
    void reset() noexcept;

    void note_on(int midi_note, double velocity01) noexcept;
    void note_off(int midi_note) noexcept;
    void all_notes_off() noexcept;

    void render(double* left, double* right, int frames) noexcept;

    int active_voices() const noexcept;
    const PolyStats& stats() const noexcept { return stats_; }
    const PolySettings& settings() const noexcept { return settings_; }

    // For tests and meters: which note a voice is playing, and how loud it is now.
    int voice_note(int index) const noexcept;
    double voice_level(int index) const noexcept;

private:
    int find_free_voice() const noexcept;
    int find_held_voice(int midi_note) const noexcept;
    int choose_victim(int midi_note) const noexcept;

    PolySettings settings_{};
    const oscillator::Wavetable* table_ = nullptr;
    Voice voices_[kMaxPoolVoices]{};
    std::uint64_t start_order_[kMaxPoolVoices]{};
    std::uint64_t counter_ = 0;
    PolyStats stats_{};
    double sample_rate_ = 48000.0;
};

}  // namespace genesis::voice

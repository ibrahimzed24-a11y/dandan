// Offline render of a MIDI sequence through the voice pool.
//
// This is the bridge between the generators (which produce notes) and the new sound
// (which plays them). It is deliberately shaped like the instrument's own
// render_sequence so a caller can swap one for the other and get the same kind of
// result: stereo float buffers, the peak, the note counts and the voice statistics.
//
// Offline, so it allocates: the buffers are the output. Nothing here runs in a
// real-time callback.
#pragma once

#include "genesis/midi/sequence.hpp"
#include "genesis/midi/tempo_map.hpp"
#include "genesis/voice/polyphony.hpp"

#include <cstdint>
#include <vector>

namespace genesis::voice {

struct VoiceRender {
    std::vector<float> left;
    std::vector<float> right;
    std::size_t frames = 0;
    double sample_rate = 48000.0;
    double peak = 0.0;
    bool all_finite = true;
    std::uint64_t note_ons = 0;
    std::uint64_t note_offs = 0;
    std::uint64_t stolen = 0;
    int peak_voices = 0;
    // The table the render used, by name, so a caller can say what it heard.
    std::string table;
};

// `tail_seconds` is how long the render runs past the last event, so a release is not
// cut off. An empty or unplayable sequence still produces the buffer it promises.
VoiceRender render_sequence(const midi::MidiSequence& sequence, const PolySettings& settings,
                            const oscillator::Wavetable* table, double tail_seconds = 1.0);

// The same render, with the timing taken from a tempo map instead of the sequence's
// single bpm: every event lands where the map says its tick falls, and the render is as
// long as the map says the piece is. This is what makes a tempo ramp audible instead of
// only written into the MIDI file.
VoiceRender render_sequence(const midi::MidiSequence& sequence, const PolySettings& settings,
                            const oscillator::Wavetable* table, const midi::TempoMap& tempo,
                            double tail_seconds = 1.0);

}  // namespace genesis::voice

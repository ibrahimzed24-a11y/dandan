// GENESIS core scalar types and limits.
// The engine is headless: no UI, no framework, no I/O. Everything here is
// plain data that can be copied across a real-time boundary without allocation.
#pragma once

#include <cstdint>

namespace genesis {

// Musical time, in ticks. Resolution is the project's PPQ (pulses per quarter
// note), 960 by default: divisible by 2,3,4,5,6,8,16,32 and 64 subdivisions,
// and an exact multiple of 480 (1/8) and 240 (1/16).
using Tick = std::int64_t;

// Absolute audio time, in samples, counted from the start of the session.
using SampleTime = std::int64_t;

// Identifies the pattern/track an event came from, so a host or the standalone
// application can route MIDI per track and so regression tests can attribute
// every event.
using TrackId = std::int32_t;

inline constexpr int kDefaultPpq = 960;
inline constexpr int kMinPpq = 24;
inline constexpr int kMaxPpq = 9600;

inline constexpr int kMinMidiNote = 0;
inline constexpr int kMaxMidiNote = 127;
inline constexpr int kMidiChannelCount = 16;
inline constexpr int kMinMidiChannel = 1;
inline constexpr int kMaxMidiChannel = 16;
inline constexpr int kMinVelocity = 1;   // 0 is reserved for note-off semantics
inline constexpr int kMaxVelocity = 127;

// Bars/beats are expressed in the project's meter. A 4/4 bar at 960 PPQ is
// 3840 ticks; a 7/8 bar is 3360.
constexpr Tick ticks_per_beat(int ppq, int beat_unit) noexcept {
    return static_cast<Tick>(ppq) * 4 / (beat_unit > 0 ? beat_unit : 4);
}

constexpr Tick ticks_per_bar(int ppq, int beats_per_bar, int beat_unit) noexcept {
    return ticks_per_beat(ppq, beat_unit) * (beats_per_bar > 0 ? beats_per_bar : 4);
}

// Seconds -> samples, rounded to nearest.
constexpr SampleTime seconds_to_samples(double seconds, double sample_rate) noexcept {
    return static_cast<SampleTime>(seconds * sample_rate + 0.5);
}

}  // namespace genesis

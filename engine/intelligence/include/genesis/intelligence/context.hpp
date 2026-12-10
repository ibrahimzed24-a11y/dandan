// The shared musical context.
//
// Every generator used to work out its own answer to "what is happening here": the
// melody did not know what chord was under it, the bass took the progression and the
// arpeggiator took the chords, and each one counted bars its own way. This is the one
// object they can all ask, so a bar, a chord and a phrase mean the same thing in every
// engine.
//
// A moment carries what an engine needs to decide a note: which chord is sounding and
// where its root sits in the context's register, where the tick falls in the bar and in
// the phrase, and how far the harmony is from the tonic, which is what a tension curve
// is made of.
#pragma once

#include "genesis/harmony/harmony.hpp"
#include "genesis/theory/key.hpp"

#include <string>

namespace genesis::intelligence {

struct ContextSettings {
    int ppq = kDefaultPpq;
    int beats_per_bar = 4;
    int beat_unit = 4;
    int phrase_bars = 4;   // where a phrase starts over
    int low_pitch = 36;    // the register the context covers
    int high_pitch = 84;

    bool validate(std::string* error) const;
};

// One instant, resolved.
struct Moment {
    Tick tick = 0;
    int bar = 0;             // 0-based, from the start of the progression
    int beat = 0;            // 0-based beat inside the bar
    int phrase = 0;          // 0-based phrase index
    int beat_in_phrase = 0;  // 0-based beat inside the phrase
    const harmony::ChordSpan* chord = nullptr;   // null past the end of the progression
    int bass_root = -1;      // the chord root at or above the context's low pitch
    double tension = 0.0;    // 0 at the tonic triad, rising with distance from it
};

class MusicalContext {
public:
    bool prepare(const theory::Key& key, const harmony::Progression& progression,
                 const ContextSettings& settings, std::string* error);

    const theory::Key& key() const noexcept { return key_; }
    const harmony::Progression& progression() const noexcept { return progression_; }
    const ContextSettings& settings() const noexcept { return settings_; }
    bool ready() const noexcept { return ready_; }

    Moment at(Tick tick) const;
    double tension_at(Tick tick) const { return at(tick).tension; }

    // How far a chord is from the tonic triad: the share of its pitch classes that the
    // tonic triad does not contain, plus a penalty for a tritone anywhere inside it.
    // A plain measure, not a claim about how tense it sounds.
    static double tension_of(const theory::Key& key, const theory::Chord& chord);

private:
    theory::Key key_{};
    harmony::Progression progression_{};
    ContextSettings settings_{};
    bool ready_ = false;
};

}  // namespace genesis::intelligence

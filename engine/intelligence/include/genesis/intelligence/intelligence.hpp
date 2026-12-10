// Musical Intelligence Layer.
//
// The other engines generate independently: the melody does not know what the
// chord under it is. This layer is the referee. It reads the progression and the
// melody together and makes them agree, using the rule a listener hears:
//
//   * a note that starts on a strong beat must be a chord tone of the chord
//     sounding at that tick, unless it is a prepared suspension (it repeats the
//     previous note and then resolves down by step);
//   * a note anywhere else may be any tone of the key.
//
// `apply()` moves offending strong-beat notes to the nearest chord tone, no
// further than `max_snap_semitones`. `agrees()` is the independent check the
// tests use to prove the pass did what it claims.
#pragma once

#include "genesis/harmony/harmony.hpp"
#include "genesis/intelligence/context.hpp"
#include "genesis/pattern/pattern.hpp"
#include "genesis/theory/key.hpp"

#include <string>

namespace genesis::intelligence {

struct Settings {
    bool enabled = false;              // opt in: existing projects keep their notes
    bool allow_prepared_suspensions = true;
    int max_snap_semitones = 2;        // never drag a note further than this
    bool strong_beats_only = true;     // false checks every note, which is stricter

    // The context owns the register when this is on: a part's window is moved by
    // `register_octaves` and clamped inside the piece's register below. Off by
    // default, so a project written before this existed regenerates to the same notes.
    bool own_the_register = false;
    int register_low_pitch = 36;   // the register the piece is written in
    int register_high_pitch = 84;
    int register_octaves = 0;      // how far the part's own window is moved first

    bool validate(std::string* error) const;
};

struct Report {
    int notes_checked = 0;
    int notes_snapped = 0;
    int notes_exempt = 0;      // prepared suspensions left alone
    int notes_out_of_reach = 0;  // offending but no chord tone within reach
    int chord_tone_notes = 0;
};

// The chord sounding at `tick`, or nullptr when the tick is past the progression.
const harmony::ChordSpan* chord_at(const harmony::Progression& progression, Tick tick);

// True when `tick` is a strong beat: a beat start, weighted so the first beat of
// the bar counts and the rest of the bar's beats do too.
bool is_strong_beat(Tick tick, int ppq, int beat_unit);

Report apply(pattern::Pattern& melody, const theory::Key& key, const harmony::Progression& progression,
             const Settings& settings);

// The same pass, with the chord and the strong beat resolved through a shared context
// instead of being worked out again here. The signature above is kept for callers that
// hold a key and a progression; it builds a context from the melody's own metre and
// calls this one, so both paths run the same code.
Report apply(pattern::Pattern& melody, const MusicalContext& context, const Settings& settings);

// Independent check: false and `error` filled when a note that should agree does
// not. Shares no code with apply() beyond chord_at().
bool agrees(const pattern::Pattern& melody, const theory::Key& key,
            const harmony::Progression& progression, const Settings& settings, std::string* error);

}  // namespace genesis::intelligence

# Roadmap

The blueprint's phase order (section 13) is followed literally: no phase is
skipped, and a phase is only complete when it is implemented, tested and
documented.

## Phase 0 — Technical feasibility: partial

Done: environment inspected (GCC 11.4, CMake 3.22, Linux x86_64), dependency and
license review written (`LICENSES/THIRD_PARTY_NOTICES.md`), architecture
documented, repository laid out.

Blocked: iPlug2, VST3 SDK, AU and CLAP verification all need macOS with Xcode,
which this environment does not have. Nothing about the plugin layer is claimed.

## Phase 1 — Core engine: done

Music theory library, scale and key system, pattern model, seeded
randomisation, MIDI event model and scheduler, MIDI export, project
serialisation, all with tests. This is what this repository contains.

## Phase 2 — First playable engines: started

* Melody: first slice done (monophonic, contours, phrases, motif repeat,
  humanisation). Polyphony and per-note probability outstanding.
* Harmony: first slice done (diatonic progressions, triads to ninths, voice
  leading). Chromatic borrowing and modulation outstanding.
* Rhythm sequencer: done (16/32/64 steps, Euclidean rhythms, polyrhythm, swing,
  per-step probability, ratchets, ghost notes, accents).
* Arpeggiator: done (up/down/up-down/down-up/random/custom order, octave range,
  gate, division, velocity lanes, chord-triggered input).
* Bassline: done (ten types, root-aware, scale-aware, kick avoidance, per-slot
  locks, mutation). Glide and bass presets outstanding.
* Drums and groove: done as a first slice (multi-channel drum machine with kits
  as data, coordinated drums/bass/arp generation, per-layer locks). No sample kit
  ships and the drum voice is one percussive preset for every pad.

Phase 2 is not complete in the blueprint's sense: polyphony in the melody engine
and chromatic harmony are still open.

## Phase 3 — Musical Intelligence Layer: started

A shared musical context (key, scale, active chord, bar and beat, phrase,
register, density, tension) that the engines resolve against, so melody follows
chords and bass follows roots instead of each engine guessing.

Done: `intelligence::MusicalContext` (key, progression, metre, chord in force,
bar/beat/phrase, chord root in the register, tension, density), the melody
referee running through it, and the groove's bassline taking its per-bar density
from the context's tension curve (`groove::Request::context_density_lift`). The
context can also hand a part a register window clamped inside its own register.
The tension curve, the density multipliers and the bass notes per bar are
printed by `genesis_render`.

Outstanding: the register window is built and tested but no generator asks for
one yet; melody, arp and drums still take their own settings rather than
resolving against the context; the arp's gate is not driven by it; and both the
tension measure and the density lift are heuristics (share of pitch classes
outside the tonic triad plus a tritone penalty, lifted linearly and clamped at
1.0) with no listening behind them.

## Phase 4 — Evolution: not started

Mutation algorithms, lockable notes and motifs (the pattern model already
carries the lock flag and regeneration already preserves locked notes),
A/B comparison, section-aware evolution.

## Phase 5 — Standalone Studio: blocked

Needs macOS with Xcode (iPlug2 + iGraphics). No UI code has been written,
because it could not be compiled or seen here.

## Phase 6 — Plugin formats (VST3, AU, CLAP): blocked

Same reason. The engine is already framework-independent so the adapters can be
thin.

## Phase 7 — Sampler, modulation, advanced arrangement: partly started

Modulation, the sampler and the arrangement engine have first slices; the voice
engine (oscillators, filter, envelopes, matrix, polyphony, presets) and the DSP
rack with the mixer are built. FM, granular and the effects rack as a product
surface are not.

## Phase 8 — Commercial preparation: not started

## Immediate next steps

Done and no longer next: the rhythm engine, the arpeggiator on the harmony
voicings, the bassline on the chord roots, the shared context with the melody
referee and the bassline density, and the scheduler's tempo map (exact per tick,
see `docs/KNOWN_ISSUES.md` item 7 for what a tempo map still is not).

1. The melody taking its register window from the context (`register_for()`),
   with a test that the notes stay inside the window the context handed out.
2. The drums' density resolved through the context (the arpeggiator's gate now
   takes the curve; the drum engine still takes its own density and nothing
   else).
3. Smooth tempo ramps in the scheduler, so a tempo change can be a curve
   between two points rather than a step at a tick.
4. Phase 4: evolution, which the pattern model's lock flag already anticipates.

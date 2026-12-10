# Known issues and deliberate limitations

Everything here is a known gap, not a surprise. Nothing in this list is claimed
as working elsewhere in the repository.

## Engine behaviour

1. **Harmony progression table is major-oriented.** The functional transition
   table is written for a seven-note major scale and is reused by index for
   other scales. In a natural minor key the result is functional (i, v, VI, iv,
   iio, VII, III) but not idiomatic minor writing. A scale-aware weighting
   belongs in the Musical Intelligence layer.
2. **Motif transposition clamps at the register edge.** When a repeated phrase
   is transposed up or down, degrees that would leave the configured register
   are clamped, so a phrase at the edge of the range flattens instead of
   wrapping. Correct in pitch terms, musically a compromise.
3. **Harmony voicing fallback widens the register.** If a chord cannot fit the
   configured register, it is voiced an octave wider rather than dropped. The
   generator never silently loses a chord, but the register constraint is then
   not literal.
4. **Note ids are renumbered after regeneration.** The `locked` flag survives a
   regenerate; the numeric id does not. A UI must re-read ids after regeneration.
5. **Melody is monophonic.** Polyphonic generation, tension/resolution curves and
   per-note probability are not implemented.
6. **Melody density is a grid share, not a note count.** At density 0.6 roughly
   60% of the sixteenth grid carries a note; it is not a target note count.

## Rhythm engine

11. **Steps are sixteenths only.** A lane's resolution is fixed at a sixteenth
    note; there is no triplet or tuplet grid, so a swing feel is approximated by
    displacing every second sixteenth rather than by a true triplet grid.
12. **A lane plays one pitch.** Lanes carry a single MIDI note, so a melodic
    percussion lane (toms, congas) needs one lane per pitch. There are no choke
    groups, so an open hat and a closed hat cannot cut each other off.
13. **Ghost notes and ratchets consume randomness.** Turning either on shifts
    the rest of that lane's stream, so the pattern changes beyond the added
    notes. Determinism per seed still holds; the settings are not independent.
14. **Swing is per lane and global.** There are no per-lane swing amounts and no
    groove templates extracted from audio.

## Arpeggiator

15. **One voicing per chord.** The arpeggio walks the voicing the harmony engine
    chose and does not re-voice across bars, so a long chord span repeats the
    same shape. There is no latch/hold, no ratchet, and no per-step octave mode.
16. **Random order is uniform.** No weighting, and no "random except never the
    same note twice" constraint.

## Bassline

17. **Passing tones are not voice-led.** An off-beat passing note is a random
    in-key pitch in the register, not a note chosen to lead into the next chord
    root. Voice-led bass is Musical Intelligence Layer work.
18. **Kick avoidance does not read the drum lane.** It protects the beat-one and
    beat-three downbeats of a 4/4 bar by convention. A rhythm lane that puts its
    kick somewhere else is not consulted, so the two engines can still collide.
19. **No glide, no length styles, no sub-bass split.** Notes are one fixed gate
    length per setting.

## Cross-engine

20. **Engines share the seed, not the musical context.** Melody does not yet
    look at the chord that is sounding, so a melody note can be a non-chord tone
    against the harmony. The Musical Intelligence Layer that enforces agreement
    (with the integration test that proves it) is not built yet.
21. **The arpeggiator and bassline follow the harmony; the melody does not.**
    Until item 20 is built, only two of the five engines are chord-aware.

## Scheduler

7. **One tempo per playback.** There is no tempo map, so a piece cannot have
   tempo changes at specific bars yet. This is the next engine-level item after
   the Musical Intelligence Layer. `set_tempo()` re-anchors at the current
   position and is safe, but it is a global change.
8. **No time-signature changes during playback.** The meter is fixed per
   pattern and per file.
9. **Loop points are in ticks, not host transport.** Host sync arrives with the
   plugin layer.
10. **Pattern swap contract.** `set_events()` publishes through a double buffer;
    a caller that publishes twice before the audio thread consumes the first swap
    would overwrite a buffer being read. Callers must check `publish_ready()`.
    A command queue removes this constraint later.
11. **Dropped events are counted, not buffered.** If the caller's output buffer
    is too small, events are dropped and counted in `Stats`. The scheduler never
    allocates to avoid that.
12. **No MIDI input, recording or CC automation.** Only note and controller
    events can be represented and exported; nothing listens yet.

## Project files

13. **Unknown keys are reported, not preserved.** Loading a project with fields
    this build does not know about lists them as warnings and drops them. Saving
    that project therefore loses those fields. Explicit, but a real limitation.
14. **Version 1 only.** A newer version is refused with a migration message
    rather than half-read.

## Platform and scope

15. **Only Linux x86_64 has been compiled and run.** No macOS or Windows build
    exists; the UI and plugin work needs macOS with Xcode and has not been
    started.
16. **No audio.** There is no synthesizer, no sample playback, no audio callback
    in this build. The scheduler produces events; nothing renders sound yet.
17. **`ffmpeg`/`ffprobe` cannot read Standard MIDI Files**, so they are not a
    verification path. Verification is done by two independent parsers
    (`tests/support/smf_parse.hpp`, `tools/verify_midi.py`) and a golden byte
    file. No DAW was available to open the exported file.

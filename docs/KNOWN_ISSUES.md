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

## Evolution engine

24. **Mutation was note-local; two phrase-level operations now exist, and the layer
    is still not consulted.** Each step changes a pitch, a timing or a velocity, one
    note at a time; on top of that a section can transpose the phrase by scale degrees
    or invert its contour once when it starts. What is still missing: changing a
    chord's quality, inverting around anything but the first note, and any awareness of
    what the other engines are doing, so an evolved melody can still drift away from the
    progression it started on. The Musical Intelligence Layer can be run after
    evolution to pull it back, but that is a separate pass, not a constraint.
25. **Locked notes are preserved exactly, not contextually.** A locked note keeps
    its pitch, timing and velocity, which is what the user asked for, but a
    mutation can move a note right next to it, so the locked note's musical role
    can change even though its data did not.
26. **`compare()` is a distance heuristic, not a perceptual judgement.** It
    matches notes by nearest start within an eighth note and then scores overlap,
    pitch and timing. Two patterns a listener would call identical after a
    transposition score as different, and a pattern that changes one note in a
    dense texture scores close to zero.
27. **Sections are a fixed shape.** Each section has a length, a rate and a seed
    offset; there is no branching, no automatic call-and-response, and no
    section-level probability beyond that. `repeat_previous` exists so a section
    can hold still, which is the only structural control.
28. **Evolution is not real-time.** `mutate()` runs off the audio thread and
    rewrites a pattern; there is no incremental mutation while a note is
    sounding, and no undo beyond keeping the previous pattern.

## Modulation

29. **Only three parameters reach a generator, one bar at a time.** `melody.density`,
    `bass.density` and `arp.gate` are read by their generators, sampled once per
    bar, and scale the setting. Everything else is CC output only: there is no
    modulated filter, no modulated velocity, no per-note parameter sweep, and
    `evolution.rate` is applied by the evolution demo, not by the project layer,
    because evolution is not part of `project::generate` yet.
30. **Modulation is stored in the project file, and only the engine reads it.**
31. **Modulation is global, not per note.** Routes write one value per tick on a
    grid (four per beat by default), so a per-note sweep, a per-note envelope or
    a per-voice LFO is not possible. There is no pitch bend or aftertouch route,
    and no LFO retrigger per note.
32. **Only two-rate relationships are exact.** A synced rate is quantised to whole
    ticks, so a rate that does not divide the tick grid drifts by up to half a
    tick per cycle. Ramped values between two points in time are not supported;
    a change is a step at a tick.
33. **CC values are deduplicated.** The automation track drops a value that
    repeats the previous one, which keeps files small but means a renderer sees
    the last change, not a continuous stream.

## Cross-engine

20. **The Musical Intelligence Layer is opt in.** `engines.intelligence.enabled`
    defaults to false, so a project written before the layer existed still
    regenerates to the same notes. Turning it on is what enforces agreement.
21. **The layer's rule is a starting rule.** A strong-beat melody note must be a
    chord tone unless it is a prepared suspension (the same pitch as the previous
    note, resolving down by a step). That is a real rule, not the whole of
    harmony: there is no counterpoint, no voice-crossing check, no tension curve,
    and no melodic rewrite beyond moving a pitch by up to `max_snap_semitones`.
    Off-beat notes are only required to be in the key.
22. **Snapping can flatten a motif.** A repeated figure that lands on different
    chords can end up with different pitches, because agreement is decided per
    note against the chord in force. Motif identity is not preserved by the layer.
23. **The arpeggiator and bassline are not re-derived after the layer runs.** They
    follow the progression, which the layer never changes, so they are consistent
    with the chords; but if a future pass re-voices the harmony, they must be
    regenerated with it.

## Scheduler

7. **Tempo maps are exact, ramps included, but a project still stores one tempo.**
   The scheduler integrates a `TempoMap`, splits a block at every tempo change and
   places each event from the map, so an event in a block that straddles a change is
   within one sample (tested at a 61.7 bpm change mid-block). A segment can now ramp
   instead of stepping, and the conversion is closed form rather than approximated. What
   is now in place: the project file carries a tempo map, ramps included, and the render's
   MIDI export writes it, so a saved piece can carry a ramp and an exported file follows it.
   `genesis_render --tempo-ramp A:B` authors one, so it can be created, saved and exported
   without editing JSON. What is still missing: the audio render ignores the map. The renderer
   works from the patterns at the project's own bpm, so a ramped piece sounds at one tempo
   while its MIDI file carries the ramp, and nothing in the engine plays a map back to audio.
   `set_tempo()` re-anchors at the current position and is safe, but it is a global
   change.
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
16. **Audio is offline and unheard.** `engine/instrument` renders scheduled
    events to a WAV file; there is no audio device, no real-time callback and no
    plugin host in this build. Everything claimed about the sound is a
    measurement, not a listener's judgement (see the instrument section below).
17. **`ffmpeg`/`ffprobe` cannot read Standard MIDI Files**, so they are not a
    verification path. Verification is done by two independent parsers
    (`tests/support/smf_parse.hpp`, `tools/verify_midi.py`) and a golden byte
    file. No DAW was available to open the exported file.

## Built-in instrument

18. **One oscillator and one filter, no per-voice filter envelope.** A voice is a
    waveform (sine, saw, square, triangle, noise) through a linear ADSR and a
    state-variable low-pass whose cutoff offset is shared from the settings, not
    modulated per note. No pitch envelope, no pulse width, no unison, no
    detune, no oscillator drift.
19. **Mono signal, stereo file.** The render is one channel duplicated to both
    sides. There is no panning, no stereo width and no per-track routing.
20. **No anti-alias oversampling.** A saw or square at high pitch aliases; the
    filter reduces but does not remove it. This is audible in principle and
    measured only as "output stays finite and bounded".
21. **Soft clip colours the top.** The demo render drives the mix into `tanh`
    before writing, so loud material is compressed rather than clipped. The WAV
    the demo writes is not a flat rendering of the raw mix; the raw peak is
    printed before the drive.
22. **No effects.** No reverb, delay, chorus or EQ. A dry synth is what exists.
23. **16-bit PCM only.** `write_wav` writes 16-bit stereo; no 24-bit, no float
    files, no RF64 for very long renders.
24. **The instrument is not wired to a project by default.** `genesis_render`
    splits the sequence into a tonal part and a channel-10 drum part by hand and
    mixes them. There is no per-track instrument assignment in the project file
    yet, so an instrument setting is not saved with a project.
25. **Voice stealing is oldest-voice-first.** A note dropped or stolen is counted
    in `Stats`, but there is no release-priority stealing, so a long pad can lose
    a voice to a short note.

## Sampler

26. **One sample per voice, no key zones or velocity layers.** Every note reads
    the same recording, transposed by interval, so a wide range thins out: an
    octave up plays the recording twice as fast and an octave down twice as slow.
    There is no multisampling, no round robin and no velocity switching.
27. **Linear interpolation only.** Playback between samples is a straight line, so
    pitching a sample far up adds aliasing and dulls the top. No cubic or sinc
    interpolation, no oversampled playback.
28. **Loop points live in the Sample, not the project.** `read_wav_mono` reads a
    WAV but cannot read loop metadata from it, so a loop is set in code and is
    not saved with a project.
29. **16-bit PCM WAV only, mono after downmix.** No float files, no AIFF, no
    compressed formats, and a stereo file is summed to one channel on load.
30. **The sampler is not wired to the project or the sequence builder.** As with
    the synth, there is no per-track instrument assignment yet.

## Instrument: what the first voice architecture still lacks

31. **One filter, low-pass only.** A single state-variable low-pass per voice.
    No high-pass, band-pass or notch selection, no 12/24 dB slope choice, no
    drive and no key tracking yet. (Until 0.9.0 the voice returned this filter's
    band-pass output while the setting was called a cutoff; a test now measures
    that a note above the cutoff is attenuated and a note below it is not.)
32. **Pitch bend and mod wheel are audio-thread setters, not MIDI.** There is no
    MIDI input, so nothing feeds them yet; a host or the sequencer has to call
    `set_pitch_bend` / `set_mod_wheel`. Bend is smoothed and clamped to the
    configured range; the mod wheel adds vibrato and opens the cutoff.
33. **Smoothing is one-pole and only on bend, mod wheel and cutoff.** Gain,
    resonance, envelope times and waveform changes still step.
34. **No aftertouch, no per-note expression.** Velocity is per note-on only.

## Live MIDI input and the mixer

35. **No device layer.** `engine/midi_input` normalises messages, but nothing in
    this build enumerates MIDI devices or reads from one; the native side has to
    feed `RawMessage`s. Nothing has been tried with a physical keyboard.
36. **Poly aftertouch is counted, not carried.** The engine's event model has no
    per-note aftertouch event, so per-note pressure only updates the last-value
    readout. Channel pressure is the same: a value, not an event.
37. **The mixer sums audio, but there is no latency compensation.** The processor
    renders channels, buses and the master in one pass with per-channel metering
    (see "Mixer processing" below), so the model is now an engine. What is still
    missing is latency compensation: a lookahead limiter on a channel delays that
    channel against its neighbours and nothing lines it back up.
38. **A send is summed into its destination channel, which is how a bus works
    here.** There is no separate return strip: a bus is a channel kind, and a
    group bus that is not a return does not exist yet.
39. **A native insert carries an effect; a plugin insert does not.** The slot
    holds a string identifier for a plugin and a configured `dsp::Effect` for the
    built-in effects. There is still no plugin layer that resolves the string.

## Plugin hosting and session persistence

40. **Nothing hosts a plugin.** `engine/plugins` is a descriptor and scan-result
    model: format, architecture, I/O counts, status and failure text. There is no
    scanner, no loader, no GUI embedding and no crash isolation, because this
    environment has no third-party plugins and no macOS.
41. **Compatibility is a rule, not a test.** `incompatibility()` refuses an
    unknown architecture and a mismatch with the host, but no real plugin has
    been checked against it. Do not read it as tested compatibility.
42. **Plugin state is an opaque base64 blob.** The project stores what a plugin
    produced and never interprets it; there is no parameter mapping, no automation
    lanes for plugin parameters, and no preset browser.
43. **The session saves the effect settings, not the effect's running state.**
    The project file stores, for every insert on every channel and on the master,
    which effect it is and the settings it was configured with - a filter's kind,
    cutoff, Q and gain; a compressor's threshold, ratio, attack, release, knee and
    makeup; a delay's mode and times; a reverb's decay and diffusion; a limiter's
    ceiling, lookahead and release, and so on for all thirteen built-in effects.
    Loading configures them again at the session's sample rate. What is not stored
    is the running state itself - a delay's line, a reverb's tail, an envelope's
    position - so a reopened project starts with empty effects, which is what a
    transport stop does anyway. A plugin instance's state is still the opaque blob
    of item 42.

44. **No MIDI input assignments are persisted yet.** The MIDI normaliser exists
    and the mixer exists, but which device feeds which track is not in the project
    file.
45. **Transport state is tempo and meter only.** No playhead position, no loop
    range, no count-in, no recording takes.

## Arpeggiator

46. **No autonomous scale-based mode yet.** The arpeggiator walks a chord voicing
    it is handed, or a progression's voicings. It cannot generate a pattern from
    a key and scale with no chord, which the specification asks for as a mode of
    its own.
47. **As-played needs the caller's order.** `expand_order` keeps the voicing
    order it receives; whether that order is the player's depends on the caller,
    because live chord detection is on the platform side.
48. **Ratchet repeats share one velocity and pitch.** There is no per-repeat
    velocity shape, no ratchet probability, and ratchets do not cross steps.
49. **Step lanes are per step, not per note.** No probability lane per step, no
    per-step gate lane, and ties only extend the note immediately before them.
50. **The style profiles are a starting point, not a genre model.** Eight
    profiles exist as generation parameters and they do change the output
    measurably, but nobody has listened to them and there is no data behind the
    numbers beyond musical judgement. They set density, range, phrase length,
    repetition, syncopation, arpeggiator shape, bass movement, swing and drum
    pulse counts; they do not model arrangement, sound design or mixing.

## Drum machine

51. **A kit plays, but no kit ships and none is saved.** `drums::Kit` maps each
    instrument to a sample with its own gain, pan, tuning and decay,
    `drums::KitPlayer` plays them one-shot from drum notes, `read_kit_samples` reads
    one WAV per pad from a directory, and `genesis_render --kit DIR` plays the
    generated drum grid from those samples instead of the noise synth. What is
    missing: there is no kit in the repository and no kit generator, so the render
    path has only been exercised with synthesised test one-shots; a kit is not in
    the project file; there is no trimming, reverse, choke group or round-robin
    between pads; and the default render still uses the noise synth.
52. **Step probability is applied when generating, not when playing.** A step
    keeps its velocity, offset and ratchet, but the probability lane is decided at
    generation time so a pattern is reproducible as data.
53. **A song can be arranged, but not yet saved or heard.** `engine/arrangement`
    places patterns into sections with repeat counts and flattens or compiles the
    result, so a loop can become a song in code. What is missing: the arrangement
    is not in the project file, the renderer does not play one, and a section
    cannot be regenerated on its own - regenerating a pattern changes every
    section that uses it.
54. **The drum styles and the melody profiles are two tables.** The specification
    names ten styles; the melody profiles cover eight of them and the drum styles
    cover all ten, so Tech House, Downtempo and Experimental Electronic have a
    drum style and no melody profile. A style is also still only numbers: there is
    no sample kit behind any of them.
55. **A/B is a command line, not an interface.** `genesis_ab --project FILE
    --engine bassline --offset 1 [--keep]` asks one engine for a second version,
    prints the note counts and the distance, renders both to WAV and keeps the
    candidate only when told to. What is missing: there is no interface, the A/B
    render uses one built-in voice rather than the project's mixer, and the drum
    machine still does not read note locks (the pattern model and the evolution
    engine do).

## Bassline

56. **No glide, portamento, legato or note priority.** Those are playback
    behaviours of a monophonic instrument, not of a note list. The engine writes
    notes; the sound engine has pitch bend and smoothing, but no glide mode yet.
57. **No bass presets.** The specification asks for dedicated bass presets and
    sound-design starting points. The synth has one voice architecture and no
    preset library, so a bass sound is dialled in by hand.
58. **A type is a set of starting values, not a mode.** Choosing a type fills the
    controls once; every control can then be changed, and the generator reads the
    controls. Two types with identical controls produce identical lines.
59. **Locks are per slot, not per section.** A locked slot keeps the note the
    previous pattern had there. There is no way to lock a bar or a phrase, and no
    interface to set a lock by hand yet.
60. **Mutation only applies to a repeated phrase.** A freshly generated phrase is
    not mutated; development comes from repeating the first phrase with mutation.
61. **Chord-tone targeting is measured against the generated progression.** If a
    project's harmony is edited outside the harmony engine, the bass is not
    re-checked against it.

## Full groove generator

62. **The arpeggio is fixed by the progression, not by the seed.** With a stated
    progression, a fixed order and no probability there is nothing random left in
    the arpeggiator, so the groove seed cannot change the arpeggio. It moves with
    the seed only when the progression is generated or the order is random.
63. **Locks are per layer, not per bar or per step.** The groove generator locks a
    whole track. Per-bar and per-step locks exist in the bassline engine only.
64. **No A/B comparison.** Two grooves can be generated and compared in code, but
    there is no listening comparison, because there is no audio playback yet.
65. **A groove is still one loop.** `groove::generate` produces a single pass of up
    to 32 bars and knows nothing about sections. `arrangement::Song` can chain
    patterns into a song, but nothing builds one from a groove yet, and there is no
    timeline, no per-section variation and no intro, break or outro rule.
66. **The groove does not route to the internal synth.** It produces patterns and
    MIDI. Rendering a groove through the built-in instrument by hand is possible;
    a project-level routing is not wired to the groove generator.

## Project persistence

67. **The drum pattern is a sixth project pattern.** Regeneration produces it and
    the project stores it, but nothing edits it yet: there is no drum grid in any
    interface, and the pattern is regenerated from settings rather than kept as an
    edited grid.
68. **The groove generator is not wired into the project.** A groove is built by
    calling `groove::generate` directly. There is no project-level groove, no
    routing of a groove into the built-in instrument, and nothing in the project
    file that records one.

## Mixer processing

69. **The channel strip, the sends, the sidechain, the parallel path, the
    automation lanes and the master chain all run.** A channel's insert chain, its
    fader, pan, mute and solo, its pre and post-fader sends and the inserts and
    fader of the return bus it feeds are applied. An insert can take its detector
    from another channel instead of its own audio (a sidechain), and can be
    blended in parallel. Automation lanes in Read, Write, Touch and Latch drive
    volume, pan, send level and the master fader across the transport. The master
    chain runs the same insert type on the summed output with a monitor bypass for
    A/B. The master fader comes first, then the chain, then the meter, which is the
    order a limiter needs: with the fader after the chain, raising the fader pushed
    the peak back over the ceiling, which is exactly what happened when the render
    was first wired through it. The session saves all of it (item 43 names
    what it does not save). Still missing: group buses as their own strip type (a
    bus is a return today), and latency compensation for inserts that delay.
70. **A block allocates when its length changes.** The processor reuses its
    scratch and bus buffers, but it resizes them when a block arrives at a new
    length. A fixed-size block reuses them untouched - measured: a compressor on a
    channel, a limiter on the master and the master fader running 400 blocks of 256
    frames make zero allocations after the first block - but a device that changes
    buffer size would allocate on the change, which has to be fixed before any
    real-time claim.
71. **A hosted plugin insert is skipped, with a reason.** There is no plugin host
    here. `MixerProcessor::prepare` reports the plugin id it could not run instead
    of pretending the slot did something.

## Oscillators

72. **The oscillator system is a library, not yet the built-in voice.** The
    wavetable oscillators, the analogue shapes and the unison stack in
    `engine/oscillator` render on their own and are measured on their own, but the
    instrument in `engine/instrument` still plays its original single oscillator.
    Wiring the stack into a voice is the next stage, together with the filter,
    envelope and modulation matrix that would shape it; until then `genesis_osc`
    is the only thing that plays these oscillators.
73. **Wavetables are built from harmonic amplitudes, not loaded from files.** A
    table comes from a harmonic list, from a single cycle handed over as samples,
    or from one of seven built-in presets. There is no WAV or `.wt` table loader
    and no file format of its own, so a table cannot yet be saved with a project or
    shipped as a sound.
74. **Scanning is one dimension with four modes.** The read position moves through
    the frame stack statically, forward, ping-pong or in random steps, at a rate in
    hertz. There is no beat-synced scan, no per-note scan trigger beyond the note-on
    restart, and no second axis (a table is a line of frames, not a grid), so
    grid-based wavetable morphing is not here.
75. **Band-limiting is per octave, and the interpolation is linear.** Each frame is
    stored at eleven levels, one per octave, so the table never plays a harmonic
    above Nyquist: measured at 5 kHz, the 2 kHz fold-back bin holds nothing at all
    against 0.0340 for a naive saw. The remaining error is the linear interpolation
    between table points and between frames, which is a small high-frequency loss,
    not aliasing. There is no oversampled rendering and no cubic interpolation.
76. **The analogue oscillator has no sync, no PWM and no oscillator-level
    modulation.** Saw, square, pulse and triangle are band-limited with polyBLEP and
    that is all: no hard sync, no pulse-width modulation from an LFO, no FM or ring
    modulation between oscillators. The triangle is a leaky integration of the
    square, so its level is flat to about 1 kHz and about 17% down by 3 kHz.
77. **Unison drift is a slow random walk, not an analogue model.** Each oscillator
    gets a fresh random detune every 64 samples inside the drift window, seeded so a
    run reproduces. It is enough to stop unison sounding like one voice copied, and
    it is not a model of component tolerance or temperature.

78. **The drum part is one percussive voice for every pad.** `genesis_render` plays
    the drum part through the voice pool with the `perc` preset, so a hit is synthesised
    rather than sampled. One preset covers the whole part: kick, snare and hats share
    one envelope, one filter and one noise amount, and what separates them is the pad's
    note - the filter follows the note, so a hat is brighter than a kick (measured
    brightness 0.10 against 0.06 in the first 10 ms), but a kick cannot be a sine sweep
    and a clap cannot be a burst of noise on its own terms. A per-pad voice map is not
    built. The voice engine also has no sample playback at all, so the kit path
    (`--kit DIR`) remains the only way to hear real one-shots.
79. **The modulation matrix is arithmetic, not a running voice.** The oscillator
    stack can be swept, detuned and layered, but nothing filters it after the fact
    and nothing modulates its parameters per sample. `engine/dsp` has biquads and
    `engine/modulation` has LFOs, steps and macros for the generators; neither is
    attached to a voice. `engine/voice` has its own filter, matrix and voice; the
    generator-side modulation still talks to the old instrument.

80. **The pool is sixteen voices and it steals by retriggering.** `Polyphony` holds
    a fixed pool with three stealing rules, but a stolen voice is reused immediately:
    it attacks from its current level, which does not click, but there is no short
    fade-out of the stolen note either, so the old note stops abruptly rather than
    dissolving. There is also no sustain pedal (CC 64), no note-off velocity, and no
    way to grow the pool beyond sixteen.
81. **Pitch modulation runs once per block, not per sample.** The matrix's pitch
    route and pitch bend are applied at the start of each block, because moving the
    oscillators means recomputing every unison detune ratio. At 256-frame blocks that
    is 5.3 ms of resolution, which is fine for vibrato and audible on a fast pitch
    envelope.
82. **Presets are built in, and there is no glide or aftertouch.** Seven presets ship
    in the code and a project file stores a voice in full, but a preset cannot be
    saved to a file, listed from disk or shared, and there is no user preset folder.
    There is also no glide or portamento between notes and no aftertouch; the only
    per-voice random value is the one drawn at note-on.

83. **A project records a voice per part, but nothing renders from that record yet.**
    The project file now holds `voice.parts` - part name, preset name and the full
    settings for each - and `Project::voice_for_part` returns a part's settings or
    falls back to the project voice. What is not true: the mapping is written by
    `genesis_render` from its own command line (`--bass-preset`, `--arp-preset`,
    `--voice`) and no engine or tool reads it back to render, so a project says what
    each part plays without yet being the thing that decides it. A part voice also
    carries its wavetable by name, so an imported table would reopen on the wrong
    one (73).

84. **The drum part's level is a rule with a guard, and nobody has judged the balance by
    ear.** A part is matched against the tonal half of the mix by the smaller of two
    rules: its RMS at 0.55 of the tonal RMS, or its peak at 4 times the tonal peak
    (`mixer::match_part_level`). On the 8-bar groove the RMS rule decides for both drum
    sounds, so the drum part sits about 1 dB above the tonal half in RMS, which is where
    the previously accepted mix had it. What is not true: the ratios are numbers chosen
    to reproduce that balance, not numbers anyone has checked by listening, and the peak
    guard at 12 dB has never bound on a real render, so it is untested outside the unit
    tests.

    Two corrections to what this entry said before. The 2.3 dB master-level loss it
    blamed on the level rule was measured across two different builds and is withdrawn;
    on one build the difference is 1.4 dB (-20.0 dBFS RMS with the perc drums against
    -18.6 with the old noise synth, same -1.0 dBFS peak), and it comes from the drum
    sound's transients pushing the master fader down, not from the level rule. And the
    drum stem WAVs cannot be used to judge the balance at all: each stem is driven to its
    own peak and soft-clipped for listening, so a stem's level says nothing about where
    that part sits in the mix. The printed RMS numbers and the drum fader are the
    measurements that do.

85. **Two engines ask the shared context, the rest still guess.** `intelligence::MusicalContext`
    answers the chord in force, the bar, beat and phrase, the chord root in the register, a
    tension value and now a density. Two callers use it: the melody referee, and the
    groove's bassline, which takes a per-bar density multiplier built from the tension
    curve. Melody, arpeggiator and drums still take their own settings and count their own
    bars. Tension is a heuristic - the share of a chord's pitch classes outside the tonic
    triad plus a tritone penalty - and nobody has judged whether it matches what a listener
    hears.

86. **The density lift is a straight line with a ceiling, and it only bites where the bass
    writes fresh cells.** `density_multiplier(bar)` is `1 + tension_lift * tension`, and a
    slot's probability is clamped at 1.0, so the lift saturates: on the 8-bar groove, a lift
    of 0.5 takes the bass from 104 notes to 122 and a lift of 1.0 to 123. The bassline
    repeats its first phrase as a motif, so the curve changes the bars it generates and the
    repeated phrases inherit those notes rather than being lifted again; the tonic bars
    stayed at 14 notes at every lift because their tension is 0. What is not true: that a
    denser bar sounds better, or that the curve is the right shape. The line is a
    convenience, not a musical judgement, and nobody has listened to the pair.

87. **The register window exists and nothing asks for it.** `MusicalContext::register_for()`
    returns a part's pitch window moved by whole octaves and clamped inside the context's
    register, and the unit tests prove the clamping (including that a window pushed past the
    floor collapses instead of inverting). No generator calls it yet: the melody, bass, arp
    and drums still carry their own `low_pitch`/`high_pitch`, so "the context owns the
    register" is not true of any renderer today.

88. **The context owns the melody's register, not the other parts', and the layer can still
    push a note past it.** With `own_the_register` on, the melody's window is moved by
    `register_octaves` and clamped inside the piece's register before generation. Harmony,
    arp, bass and drums still carry their own windows, so "the context owns the register"
    is true of one part. And the window is applied to generation, not to the layer: on the
    16-bar piece the settings window was 60..84 and the melody wrote 69..86, because
    snapping a strong-beat note to a chord tone happens afterwards. The register is a
    starting constraint, not an enforced limit.

89. **The arp gate is a length, not a phrasing decision, and the drums still guess.**
    `context_gate_lift` multiplies the arpeggiator's gate by the bar's tension, which makes
    notes longer on tense bars. Whether a busier bar should be more legato is a musical
    choice nobody has made by listening; the setting exists because the arpeggiator already
    accepted a per-bar gate, not because the result was judged. The drum engine still takes
    its own density and does not ask the context at all, so of the four generators the
    melody and the bass ask the context, the arp takes one of its settings from it, and the
    drums take nothing.

90. **A density curve that saturates shifts the random stream.** `Rng::chance(p)` returns
    without drawing when `p` is 1.0 or less, so a bar whose step or ghost probability reaches
    1.0 consumes fewer draws and every later decision moves. The tests for the drum curve
    therefore pin the total and the bar the curve names, not bar-by-bar equality, and the
    bass tests pin per-bar counts only where they held. Nothing is wrong with the pattern
    that comes out, but "the curve only changes the bars it names" is not true, and it is
    the reason a lift can add a note to a bar with zero tension. Making it exactly local
    would need the generator to draw unconditionally and compare, which would change every
    existing pattern, so it is left named rather than fixed.

91. **The studio-quality standard is written down and mostly unproven.** `docs/MASTER_SOP.md`
    records the owner's professional audio requirement and splits it into gates: what this
    repository can prove with tests and numbers, what needs a Mac with Xcode, and what needs
    licensed content or a person listening. Almost none of the sound gates are closed. The
    effects, filters, library and metering gaps it lists are real gaps, not a plan dressed as
    progress, and no part of that document claims otherwise.

92. **The loudness meter is 0.22 LU low and only runs at 48 kHz.** `dsp::LoudnessMeter`
    implements BS.1770 with the standard's published 48 kHz K-weighting coefficients and the
    standard's gating. A full-scale 1 kHz sine in both channels reads -0.22 LUFS where the
    reference reads 0.0, so absolute readings carry that offset; it is pinned in a test
    rather than tuned away with a fudge factor. Other sample rates are refused outright
    because the coefficients are only the 48 kHz set, so a 44.1 kHz render cannot be
    measured yet. True peak is measured now (`dsp::true_peak`, 4x windowed-sinc
    reconstruction), and it shows the master at -0.5 dBTP against a -1.0 dBFS sample peak,
    which is exactly the overshoot a sample-peak limiter leaves behind. What is not
    verified: agreement with a reference implementation on real programme material, and the
    true-peak limiter itself, which does not exist.

93. **The desktop app is unsigned, Intel-only, and was proved on a runner, not on his Mac.**
    `app/` builds `Dandan-0.1.0.dmg` with electron-builder and the macOS workflow in
    `.github/workflows/macos-dmg.yml` builds it on a macOS runner, launches the app there,
    exports a WAV and screenshots the window. That is real evidence that the app opens,
    generates and writes a file on macOS. What it does not prove: that the dmg opens on his
    particular MacBook, that the audio he hears matches what the export contains (the app
    plays through WebAudio, and nothing compares the two), that Gatekeeper's first-run
    refusal is handled gracefully, or that the 1440-wide window is comfortable on his
    screen. The build is x64 only and unsigned; Apple silicon would run it under Rosetta.
    There is also no device selection, no MIDI in, and the export path is whatever the save
    dialog returns.

94. **The arrangement window is a first version, and its editing is thin.** What works: the
    transport, the click, a tempo change during playback, seeking, per-track mute, solo and
    level, drawing a note in the piano roll, dragging and resizing a note, dragging a note's
    velocity, dragging and trimming a clip, and a mixdown that renders the timeline. What is
    missing and named here rather than implied: no undo and no redo, no project save or open,
    clips cannot be split or duplicated, notes cannot be selected in groups or copied, the
    velocity lane edits one note at a time, there is no audio-file track, no recording, no
    automation, no sends or insert slots that do anything, no MIDI in, and no plugin host.
    The per-track meters are measured from the track buffers, but only while the worklet is
    running, so they read zero when stopped. The window is built for 1440x900 and holds at
    1180x720; below that it does not reflow.

95. **Projects are saved and undone, but not yet portable or versioned beyond a number.**
    A project is plain JSON with `version: 2` in it, and there is no migration path: a file
    written by a future version with a different shape will be refused rather than upgraded.
    Undo holds the last 100 steps and is memory-only, so it is lost when the app quits.
    Autosave writes one file per user, so two windows would fight over it. Audio tracks,
    recording, automation, inserts and sends are still absent, as item 94 says.

96. **Audio tracks play and export, but recording and editing them do not exist yet.** Import
    works for any format the Web Audio decoder accepts; the samples live in memory and the
    project stores the path, so a file that moves or is deleted leaves its clip silent with
    no repair offered. There is no recording from the input, no waveform editing, no fades,
    no time-stretching, and an audio clip cannot be trimmed at its edges the way a note clip
    can. Resampling is linear, so an imported 44.1 kHz file is not sample-rate converted with
    a proper filter; it is interpolated.

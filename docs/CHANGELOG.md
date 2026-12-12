# Changelog

## 0.4.0 — Audio tracks

An audio file can be imported onto the timeline: it becomes a track of its own with one
clip, drawn from the file's own peaks, played in place with the notes, and included in the
mixdown. The clip records where its samples came from, so opening the project later re-reads
the file instead of showing a silent block.

Verified on a macOS runner, in the build that produced the dmg: the workflow writes a two
second 330 Hz tone, imports it through the app, exports the timeline, and asserts that the
export is louder where the clip sits than later in the timeline. The run reports 8 tracks,
one audio clip at bar 1, one audio event from sample 0 to 96000, and an export peak of
-5.21 dBFS against -6.84 for the same project without the clip.

A twelfth test covers the engine side: an audio clip is silent before its start sample,
audible where it sits, and mixed by the same offline renderer that writes the export.

## 0.3.0 — The work survives the window closing

Save, open, undo, redo and autosave. Every edit is bracketed so one drag is one undo step,
and the document is written to disk immediately after each step rather than on a timer,
because a timer loses the last edit exactly when someone closes the window.

Checked by effect, not by the presence of a button: drawing a note takes the selected track
from 40 notes to 41, undo returns it to 40, redo returns it to 41; a save and a read-back
round-trip the same note counts; and a second launch of the app, with nothing else changed,
opens with 41 notes and reports "autosaved".

The project is plain JSON: version, tempo, signature, bars, key, scale, seed, click, and
every track with its clips, notes and mixer settings.

## 0.2.0 — Dandan is a DAW now, and it plays

He opened 0.1.0 and rejected it: a single faceplate with a play button is not a music
tool. The app is rebuilt as an arrangement window with the engine underneath it, built to
the GENESIS shell reference: transport, seven tracks with clips, a piano roll, a mixer with
a full Master strip and an inspector, and a mixdown that renders the timeline.

The audio core is new (`app/src/audio/core.mjs`) and there is one renderer, used by both the
AudioWorklet that plays and the offline pass that exports, so the WAV is what was heard and
not a second interpretation. The worklet owns the clock; the UI asks it where playback is.

Pinned by tests (11, `app/test/core.test.mjs`): a note lands on the exact sample the tempo
says; a tempo change moves only later notes; seeking during playback is sample-identical to
playing through, release tails included; a tempo change during playback hands over with no
seam; mute and solo; the click; the WAV header; the master ceiling; and a note with no pitch
is dropped instead of turning the mix into NaN, which is the bug that made the first export
silent.

Measured on the exported timeline: 768,000 frames, 16.000 s at 48 kHz, peak -6.84 dBFS,
RMS -22.34 dBFS, correlation 0.996, zero clipped samples.

What is not there yet: dragging a clip does not yet move its audio independently of its
notes, there is no undo, no project save or open, no audio-file tracks, and no plugin host.
`docs/KNOWN_ISSUES.md` item 94 lists the rest.

## 0.20.0 — There is a desktop app, and it makes a file on a Mac

The engine now ships with the first version of Dandan as a desktop app: one window, pick a
key and a scale, set a tempo and a seed, generate, play, export a WAV. Electron shell, the
engine compiled to JavaScript, no server, no network, no paid dependency. The source is in
`app/`.

Proven on a real macOS machine, not assumed: a macOS runner checked out the repo, ran the
app, and the app generated 191 events over 16.1 seconds at a peak of -1.00 dBFS and wrote a
3,088,148-byte WAV (RIFF, 16-bit stereo, 48 kHz) that `afinfo` accepted. The same run built
`Dandan-0.1.0.dmg` (102,975,336 bytes) and the app captured its own window at 1440x1030 in
that run, which is the picture the release points at.

Published as release v0.1.0: the dmg and the zip. The build is unsigned Intel x64, so macOS
refuses the first double-click and the app has to be opened from the right-click menu or
with `xattr -dr com.apple.quarantine`.

What this is not: notarized, not a universal binary, not tested on his machine, and not a
plugin. `docs/KNOWN_ISSUES.md` item 93 lists what that leaves open.

No engine test changed. 514 tests, 44 suites.

## 0.19.39 — The instrument's distortion is a number now

The `quality` suite measures total harmonic distortion of the built-in voice on a steady
A4: the energy in harmonics 2 to 10 against the fundamental, over the settled middle of a
two-bar note with a sine table.

Measured: 0.010 percent, which is the interpolation and the envelope rather than distortion.
That is the figure a "no unwanted distortion" claim now comes with, and it is pinned so a
regression shows up as a number.

1 new test (514 total, 44 suites).

## 0.19.38 — True peak, and the master is half a dB over its ceiling

`dsp::true_peak()` measures the peak of the reconstructed waveform by windowed-sinc
interpolation at four points per sample interval, which is the 4x oversampling BS.1770-4
asks for, and reports the sample peak, the true peak and the overshoot between them.
`genesis_render` prints dBTP next to dBFS for every master.

Measured: a sine at a quarter of the sample rate offset by 45 degrees sits at -3.01 dBFS on
every sample and reaches 0.0 dBTP, which is the overshoot a sample meter cannot see; a sine
whose peaks land on samples reads the same either way. On the 16-bar piece the master's
sample peak is -1.0 dBFS and its true peak is -0.5 dBTP, so the limiter holds the samples
and lets half a dB through between them. That is now measured rather than assumed, and it is
in KNOWN_ISSUES as the reason a true-peak limiter is still missing.

3 new tests (513 total, 44 suites).

## 0.19.37 — Loudness metering to BS.1770, and it shows up in every render

`dsp::LoudnessMeter` measures loudness the way broadcasters and mastering rooms do: the
signal is K-weighted with the standard's own published coefficients, squared, averaged over
400 ms blocks with 75% overlap, and gated at -70 LUFS absolute and 10 LU relative. The
channel energies are summed per sample rather than the signals being added first, which is
what the standard says and what stops a shared sine being counted twice. `genesis_render`
prints the integrated loudness of every master.

Measured: a full-scale 1 kHz sine in both channels reads -0.22 LUFS where the standard's
reference reads 0.0, so the meter is 0.22 LU low and that is the number the test pins. A sine
20 dB quieter reads exactly 20 LU lower, and silence is gated out rather than reported. The
16-bar piece in A natural minor at 124 bpm measures -16.2 LUFS integrated, peak -1.0 dBFS.

One limitation, named in the header and in KNOWN_ISSUES: the K-weighting coefficients are
the published 48 kHz set, so the meter refuses any other sample rate instead of silently
being wrong there.

3 new tests (510 total, 44 suites).

## 0.19.36 — The first SOP gates are measured, not asserted

New `quality` suite, which takes the measurements `docs/MASTER_SOP.md` asks for and puts
numbers on them: oscillator aliasing as the worst non-harmonic bin across four pitches (1, 5,
8 and 12 kHz) and three sample rates (44.1, 48 and 96 kHz), the filter staying finite and
bounded at each rate with resonance at its limit and a step input, and a silent sequence
rendering digital silence.

Measured: the worst non-harmonic energy across those cases is -108.7 dB relative to the
fundamental, which is below the floor of the measurement itself, so the band-limited table
has no folding energy to find at these pitches and the test pins that it has not started to
alias. The filter stays finite and below a peak of 50 at every rate and cutoff tested. A
render with no events is exactly zero, not merely quiet.

3 new tests (507 total, 44 suites). The SOP's gate table now has a number behind its
aliasing and stability rows.

## 0.19.35 — The audio render follows the tempo map, so a ramp is heard

`voice::render_sequence` takes a tempo map as well as the sequence's single bpm: every event
lands where the map says its tick falls and the render is as long as the map says the piece
is. The render app passes the project's map to the tonal parts, the drum part and a kit, so
`--tempo-ramp` now changes what comes out instead of only the MIDI file.

Measured on the 16-bar piece ramping 124 to 96 bpm: the render is 36.10 s where the same
piece at a flat 124 is 31.97 s, which is 35.10 s of piece plus the one-second tail, against
the map's own answer for the last tick. A render with no map is the same file as before
(identical SHA-256). In the unit tests a two-bar sequence at a flat 120 bpm renders 2.25 s
(the last event's end, not the bar count) and the same sequence over a 120-to-60 ramp renders
the map's length; a note on bar 2 starts where the map puts it, within one render block.

2 new tests (504 total, 43 suites).

## 0.19.34 — Phrase-level mutation in the evolution engine

Mutation was note-local: a step could move one note's pitch, timing or velocity, and nothing
could change the shape of a phrase. Two operations do now. `transpose_phrase` moves every
unlocked note by a number of scale degrees, so the phrase stays in the key instead of being
shifted by fixed semitones; `invert_phrase` mirrors the contour around the first unlocked
note, so a rising figure becomes a falling one and the axis note stays put. Both leave locked
notes exactly as they were and return how many notes they moved. A `Section` can ask for
either when it starts (`transpose_degrees`, `invert`), which is the first structural control
beyond rate and length.

Measured: an ascending A minor figure A3 C4 E4 A4 transposed by two degrees becomes C4 E4 G4
C5 with every note still in the key, timing and velocity untouched; inverted, the same figure
falls at every step and the first note stays at 57. A four-section evolution whose second
section transposes by two degrees has a higher mean pitch after that point, and a section
that asks for nothing produces exactly the same evolution as before.

3 new tests (502 total, 43 suites).

## 0.19.33 — A tempo ramp can be authored, saved and exported from the render app

`genesis_render` takes `--tempo-ramp A:B`, which writes a two-point tempo map into the
project (ramping from A to B across the piece), so the map is saved in the project file and
written into the exported MIDI.

Measured on the 16-bar piece, `--tempo-ramp 124:96`: the exported `.mid` carries 65 tempo
events, the first at 124.0 bpm and the last at 96.0, stepping by beat (124.0, 123.6, 123.1,
122.7, 122.2, 121.8 ... 96.9, 96.4, 96.0). What does not follow the map: the audio render.
The renderer works from the patterns at the project's own bpm, so the WAV is 31.97 s whether
or not a map is set, and the map reaches the MIDI file, not the audio. That gap is in
KNOWN_ISSUES 7.

No new tests: the map itself, its saving and its export are covered by the five tests added
with 0.19.32; this release is the flag that authors one.

## 0.19.32 — The project file carries a tempo map

`Project` gained `tempo`: a list of tempo points with the ramp flag, saved inside the existing
`tempo` object as `map`. Empty means one tempo, `bpm`, for the whole piece, and an empty map
adds nothing to the file, so older projects save exactly as they did. A map that breaks the
rules (not starting at tick 0, points out of order, a ramp on the last point) is refused on
load with the map's own error instead of being half-read. `project::tempo_map_of()` hands the
project's tempo to anything that takes a map, and the render's MIDI export now passes it to
`write_smf_file`, so an exported file carries the ramp.

Measured end to end: a project with a 120 to 60 ramp over sixteen beats, regenerated, exported
and parsed back, writes 17 or more tempo events, the first at 500000 microseconds per beat and
the last at 1000000, and at every bar line the tempo in the file is within 1 bpm of the map.

5 new tests (499 total, 43 suites).

## 0.19.31 — The MIDI export carries a tempo map, ramps included

`write_smf` takes a `TempoMap` as well as the sequence's single bpm. SMF has no ramps, so a
ramping segment is written as a run of tempo events, one per beat, each holding until the
next: the file's tempo then steps along the same line the map integrates. A map with no ramp
writes the same bytes as the single-bpm path, which a test pins.

Measured: a map ramping 120 to 60 across sixteen beats writes 17 or more tempo events, the
first at tick 0 at 500000 microseconds per beat and the last at tick 15360 at 1000000, and at
every bar line the tempo written in the file is within 1 bpm of `bpm_for()` at that tick.

2 new tests (494 total, 43 suites). The project file still stores one bpm, so a saved piece
cannot carry a tempo map yet; that is the next step and it is named in KNOWN_ISSUES 7.

## 0.19.30 — Tempo ramps in the tempo map

`TempoPoint` gained a `ramp` flag: with it set, the tempo moves in a straight line from that
point's bpm to the next point's bpm across the segment instead of stepping at the point. The
tempo is linear in ticks, not in seconds, so the time across a ramp is the integral of
60/(bpm*ppq) over a straight line, which is a logarithm; `samples_for()` and `tick_at()`
compute it in closed form, so the conversion is exact in both directions rather than
approximated. `bpm_for()` answers a fractional tick inside a ramp. A ramp on the last point
is refused, and a ramp whose ends are equal is exactly a hold, which the tests check against
a non-ramped map at every bar.

Measured: a map ramping 120 to 60 across four bars of 4/4 at ppq 960 puts the end of bar 4
at 11.09 s, against 8.0 s holding 120 throughout and 16.0 s holding 60 throughout, and the
closed form agrees with a 200 000-step numeric sum of the same integral to within 0.05
samples at 48 kHz. In the
scheduler a four-bar sequence over that ramp places every note-on within 1 sample of the
map's own answer, and the gap between consecutive bars grows every bar (a step at a bar line
would jump once instead).

6 new tests (492 total, 43 suites).

## 0.19.29 — The density curve reaches the drum engine

`drums::generate` takes an optional per-bar density multiplier, the same shape the bassline
and arpeggiator already take, applied to the step and ghost probabilities. Null means no
multiplier and the pattern the settings alone produce, which the tests pin channel by
channel. The groove hands the context's curve to it under the same `context_density_lift`
that drives the bass, so one setting now reaches the drums, the bass and the arp gate.
`genesis_render` prints the drum steps per bar.

Measured, 8-bar groove in A natural minor, seed 20261210, 124 bpm, lift 0.5: drum steps go
from 131 to 133, with the tonic bars unchanged and the gains on the tense bars. The effect
is small because the default drum settings keep every step they are allowed
(`step_probability` is 1.0), so the curve only adds ghost hats. With both lifts at 0.5 the
master sits at peak -1.0 dBFS, RMS -20.2 dBFS, fader +9.7 dB. A default render is the same
WAV hash as before the change.

One thing this exposed, now in KNOWN_ISSUES 90: a probability that reaches 1.0 consumes no
random draw, so a curve that saturates shifts the stream for everything drawn after it. The
gain is therefore not confined to the bars the curve names.

4 new tests (486 total, 43 suites).

## 0.19.28 — The same tension curve reaches the arpeggiator's gate

`groove::Request` gained `context_gate_lift`. The curve the context builds from the bar's
tension was already reaching the bass as a per-bar density; it now also reaches the
arpeggiator as a per-bar gate multiplier, so a bar further from the tonic holds its arp
notes longer. The two lifts are separate settings and both default to 0, where the curve is
never built and the generators are called exactly as before. `genesis_render` prints the arp
notes and mean note length per bar and takes `--context-gate X`.

Measured on the 8-bar groove in A natural minor, seed 20261210, 124 bpm, gate lift 0.5:
the arp keeps all 128 notes and its mean note length goes from 96 ticks on every bar to 96
on the tonic bars, 107 on the F bars and 118 on the Dm and Em bars. With both lifts at 0.5
the bass goes from 104 to 122 notes and the master sits at peak -1.0 dBFS, RMS -20.3 dBFS,
master fader +9.7 dB. A default render is the same WAV hash as before.

3 new tests (482 total, 43 suites).

## 0.19.27 — The context can own the melody's register

`intelligence::Settings` gained `own_the_register` (off by default), the register the
piece is written in (`register_low_pitch`, `register_high_pitch`) and `register_octaves`.
With the flag on, the project asks the context for the melody's window before generating
it: the window is moved by whole octaves and clamped inside the piece's register, so a
melody can no longer write outside the register the piece is written in. All four settings
are saved with the project and survive a round trip.

The harmony is now generated before the melody, because the melody asks the context for
its window and the context needs the chords. Each engine draws from its own seed stream,
so the order cannot change either one: a default render is the same WAV as before the
change (identical SHA-256).

Measured on the 16-bar piece in A natural minor, seed 20261210, 124 bpm: the melody
settings window is 60..84 and it wrote 171 notes spanning 69..86 - above its own ceiling,
because the layer snaps strong-beat notes to chord tones after generation. With
`--context-register -1` the same 171 notes land between 57 and 74, a mean of 12 semitones
lower, with individual notes from 0 to 14 semitones down because the degree pool moves with
the window and the layer still snaps.

`genesis_render` prints the melody's note count and pitch range against the window, and
takes `--context-register N`.

4 new tests (479 total, 43 suites).

## 0.19.26 — The context carries density and register, and the bass asks for them

`intelligence::ContextSettings` gained `density` (the density the context is asking for,
0..1) and `tension_lift` (how much a bar's tension raises it, 0..1, default 0). A
`Moment` now reports the resolved density at its tick, `density_multiplier(bar)` gives the
per-bar multiplier a generator can apply to its own density, `density_curve(bars)` gives
the whole shape, and `register_for(low, high, octaves)` returns a `PartRegister` clamped
inside the context's register instead of an inverted window at the edges.

The groove generator resolves its bass through the context. `groove::Request` gained
`context_density_lift`; when it is above zero the groove builds a context over the
progression it just generated and passes the curve to the bassline engine's per-bar
density, which that engine already accepted. At zero the curve is never built and the
bassline is called exactly as before, which the tests pin byte for byte, and a render at
the default settings is identical to the previous build's (same WAV hash).

Measured on the 8-bar groove in A natural minor, seed 20261210, 124 bpm:

* lift 0: density multipliers all 1.00, 104 bass notes, master peak 0.891, RMS 0.0996,
  bass channel -12.7/-30.9 dB, master fader +10.8 dB.
* lift 0.5: multipliers 1.00 on the tonic bars and 1.12/1.23 elsewhere, 122 bass notes
  (+18), master peak 0.891, RMS 0.0985, bass channel -11.0/-30.2 dB, master fader
  +10.1 dB.
* lift 1.0: 123 bass notes. The lift saturates because a slot's probability clamps at 1.

`genesis_render` prints the density multiplier and the bass notes per bar, and takes
`--context-lift X`.

7 new tests (475 total, 43 suites).

## 0.19.25 — The shared musical context

Added `intelligence::MusicalContext`: one object every engine can ask what is happening at
a tick, so a bar, a chord and a phrase mean the same thing everywhere. `prepare()` takes
the key, the progression and the metre; `at(tick)` returns the chord in force with the
chord root placed inside the context's register, the bar and beat, the phrase and the
beat inside it, and a tension value. `tension_of()` measures how far a chord sits from the
tonic triad: the share of its pitch classes the tonic triad does not contain, plus a
penalty for a tritone anywhere inside it.

The Musical Intelligence Layer now resolves through the context. `apply(melody, key,
progression, settings)` builds a context from the melody's own metre and calls
`apply(melody, context, settings)`, so there is one implementation of "which chord is
under this note" instead of two.

`genesis_render` prints the tension curve of the groove it rendered, bar by bar, with the
chord in force. On the 8-bar groove in A natural minor with the progression i-VI-iv-v:
bars 1 and 5 at 0.00 (Am), bars 2 and 6 at 0.23 (F), bars 3, 4, 7 and 8 at 0.47 (Dm, Em).

7 new tests (468 total, 43 suites).

## 0.19.24 — A part's level is matched by RMS, with a peak guard, and the drums got body

Added `mixer::match_part_level`: a part is matched against the tonal half of the mix by
whichever of two rules asks for the smaller factor - its RMS at 0.55 of the tonal RMS,
or its peak at 4 times the tonal peak (12 dB). The RMS rule is the one the mix was tuned
on; the peak guard only steps in when a part's transients would take more than 12 dB of
headroom over the tonal part, which a drum part can and a sustained part cannot.

`genesis_render` uses it for the drum part's fader and prints both factors plus the
tonal and drum peak, so the number on the fader can be checked against the rule.

The perc preset's amp decay went from 0.16 s to 0.25 s: a hit with no body leaves the
mix with the same RMS as before but a much higher peak, and that is what makes a master
come out quiet.

Measured on the 8-bar groove, both sides rendered from this same build so the comparison
is one build against one build: the RMS rule decided on both (0.65x for the perc drums,
5.63x for the old noise synth), so the drum part sits where the previously accepted mix
had it - about 1 dB above the tonal half in RMS. Master peak -1.0 dBFS both sides, no
clipped samples; master RMS -20.0 dBFS with the perc drums against -18.6 with the old
noise synth. That 1.4 dB is the drum sound's transients, not the level rule: the fader
that places the chain 6 dB into the limiter ends up 1.4 dB lower for the peakier drums.

An earlier draft of this entry, and of KNOWN_ISSUES 84, blamed a 2.3 dB loss on the level
rule and compared a new-drum render against an old-drum render made by a different build.
Both were wrong; the numbers above replace them.

6 new tests (461 total, 42 suites).

## 0.19.23 — The drums play the new voice too

Added the seventh preset, `perc`: noise and a square through a filter that shuts in
50 ms, an amp envelope that decays in 160 ms with no sustain, sixteen voices stealing
oldest-first, and the cutoff following the pad so a hat is not a kick. A single hit at
full velocity peaks between 0.55 and 0.79 depending on the pad.

Switched `genesis_render`'s drum part to the voice pool with that preset, so every part
of a rendered groove is the new sound. `--drum-preset NAME` chooses another preset for
the drums, `--old-instrument` still puts the old noise synth back for every part, and
`--kit DIR` still plays real one-shots. The drum voice is saved with the project as the
fifth part voice, and the printed header now names the drum voice as well as the tonal
one.

Measured on the same 8-bar groove: the drum stem's spectral centroid is 3069 Hz against
the old noise synth's 5557 Hz (median of the sounding windows), so the drums now have
body under the noise instead of being a bright wash. Master peak -1.0 dBFS, 0 clipped
samples, 407 notes, 8 voices at the peak. The master RMS came out lower than with the
old drums in this build (-20.9 against -18.6 dBFS), which was first blamed on the level
rule; the next entry corrects that, and the drum sound itself was given more body
(decay 0.16 s to 0.25 s) so a hit has some weight under its transient.

1 new test (455 total, 41 suites): the percussive preset measured on five pads.

## 0.19.22 — A voice for each part, saved with the project

The project file now holds `voice.parts`: one entry per part, with the part name, the
preset name and the part's full voice settings. `Project::voice_for_part(name)` returns
that part's settings and falls back to the project voice when a part has no entry of
its own, so a project can say "this bass is acid_bass and this arp is pluck" instead of
leaving that in the command line that rendered it.

`genesis_render` now writes the voice it actually played into the project it saves -
the project voice plus the four part voices (bass, arp, melody, harmony) - so the
session on disk describes the audio next to it rather than a default voice.

2 new tests (454 total, 41 suites): four part voices round-tripping through a project
file byte for byte, and a part with no voice of its own falling back to the project
voice while a named part keeps its own.

`genesis_osc --dump-json DIR` now writes the six presets and the per-part mapping as
JSON next to the WAVs, so the settings behind a render can be read without a build.

The rendered groove is unchanged: the master WAV is byte for byte the one the render
path produced before this change, and the reopen check still reports a max sample
difference of 0.000000000.

## 0.19.21 — The render path: a groove is now the new voice

Added `voice::render_sequence`, an offline render of a MIDI sequence through the voice
pool, shaped like the instrument's own render so a caller can swap one for the other.

Switched `genesis_render`: the tonal parts are played by the voice pool by default,
with a preset per part - `--bass-preset` (acid_bass), `--arp-preset` (pluck) and
`--voice` (warm_pad) for melody and harmony. `--old-instrument` keeps the previous
synth reachable. The tonal stem is now the sum of the tonal parts as they were played,
so a stem is the tonal half of the mix rather than a separate one-preset render. The
pitch calibration renders its solo A4 through the same voice.

Measured on the 8-bar groove: A4 measures back at 440.00 Hz (was 436.21 Hz when the
calibration still ran the unison and drift of the pad), master peak -1.0 dBFS with no
clipped samples, 407 notes, 8 voices at the peak, and the tonal stem is a different
sound - brightness 1086 Hz against the old instrument's 656 Hz, and the two WAVs have
different bytes.

6 new tests (452 total, 41 suites).

## 0.19.20 — Voice presets, and the voice in a project file

Added:

* `engine/voice/preset`: six named starting points - init, warm_pad, glass_bell,
  acid_bass, pluck, drone - each a complete `PolySettings` with its pool, oscillators,
  filter, both envelopes, both LFOs and its matrix routes, plus the table it reads by
  name.
* The voice in the project file: a `voice` object carrying the pool, the stack, the
  scan, both envelopes, the filter, both LFOs and the matrix routes, plus the preset
  name as a label and the table by name. A project saved from a tweaked preset reopens
  as the tweak, and a project with no voice section loads the defaults silently.
* `genesis_osc` now also renders `genesis-voice-presets.wav`, the six presets in order.

8 new tests (446 total, 40 suites).

## 0.19.19 — Polyphony

Added `Polyphony` to `engine/voice`: a fixed pool of up to sixteen voices, note
allocation with three stealing rules (quietest, oldest, nearest), a repeated note
retriggering its own voice rather than spending a second, and statistics for note-ons,
retriggers and steals. A voice that is stolen or retriggered keeps its filter state
and envelope level and attacks from where it is, so the change does not click.

`genesis_osc` now also renders `genesis-poly-chords.wav`, four held chords through
the pool.

10 new tests (438 total, 39 suites). The quietest rule looks at what a voice is
actually putting out (envelope times velocity), which the first version did not: it
compared envelope levels, so two voices at the same envelope level tied and the rule
picked the first slot rather than the quiet note. The test caught it.

## 0.19.18 — The voice (stage 3, fourth part)

Added `Voice` to `engine/voice`: the oscillator stack through the filter into the
amplifier envelope and the pan, with both envelopes, both LFOs and the modulation
matrix running per sample. Envelope 1 is the amplifier, envelope 2 the filter's, and
the matrix can send either envelope, either LFO, velocity, key, the mod wheel, a
per-note random value or a constant to pitch, cutoff, resonance, level, scan
position, pan or drive. Pitch modulation is applied once per block, which is written
down in the header rather than glossed over.

`genesis_osc` now also renders a four-note phrase played by the whole voice
(`genesis-voice-phrase.wav`), so the stage can be heard as one instrument rather than
as four demos.

8 new tests (428 total, 38 suites): a note sounding and then reaching exactly zero,
the amplifier envelope's attack, the filter envelope opening the filter at the start
of a note, an LFO routed through the matrix moving the cutoff, a pitch route tuning
the voice an octave, identical audio from identical settings, a full voice rendering
without allocating, and refused settings.

## 0.19.17 — The modulation matrix and its LFOs (stage 3, third part)

Added to `engine/voice`:

* `Lfo`: sine, triangle, saw, square and sample-and-hold, per sample, seeded so a
  sample-and-hold run reproduces.
* `ModMatrix`: up to 16 routes from nine sources (two envelopes, two LFOs, velocity,
  key, mod wheel, a seeded random value, a constant) to seven destinations (pitch in
  cents, cutoff, resonance, level, wavetable scan position, pan, drive). Every
  destination is an offset except level, which is a scale starting at 1.

9 new tests (420 total, 37 suites). The three parts of the stage exist and are
measured; assembling them into one playable voice is the next thing.

## 0.19.16 — The voice filter (stage 3, second part)

Added `Filter` to `engine/voice`: a two-pole state-variable section in
topology-preserving transform form, giving low-pass, high-pass, band-pass and notch
from one set of coefficients. Resonance runs from Butterworth (Q 0.707) to Q 12,
drive saturates the input, and `modulated_cutoff` adds the envelope's share and the
note's share (key tracking) before clamping to what the filter can do.

9 new tests (411 total, 36 suites): the four modes measured on rendered sines, the
corner at -3 dB and 12 dB an octave of slope, resonance lifting the corner by more
than 6 dB, a 95% resonance section swept every sample for five seconds staying finite
and bounded, key tracking an octave for octave, and the sample path allocating
nothing.

Still not wired to a voice: the filter, the envelope and the oscillator stack are
three separate pieces, and the modulation matrix between them does not exist yet.

## 0.19.15 — The voice envelope (stage 3, first part)

Added `engine/voice` with `Envelope`: attack, decay, sustain and release, linear or
exponential, computed from each segment's start level, end level and duration so a
segment always ends on the level and the sample it promised. Retriggering from inside
a release continues from the current level instead of clicking.

8 new tests (402 total, 35 suites): attack timing, sustain hold, release reaching
exact silence and going idle, the exponential curve ahead of the linear one and
monotonic, retrigger without a jump, zero-length stages, refused settings, and a
sample path that allocates nothing and never steps more than 0.01 a sample.

Not yet wired to anything: the oscillator stack from 0.19.14 is still played raw, and
the filter and modulation matrix are still to come.

## 0.19.14 — The oscillator system

Added `engine/oscillator`, the source half of a voice:

* `Wavetable`: a stack of up to 64 single-cycle frames, each stored at eleven
  band-limited mip levels (one per octave, down to a sine). Tables are built from
  harmonic amplitudes, imported from raw cycle samples through a radix-2 DFT, or
  taken from seven presets (`sine`, `saw`, `square`, `triangle`, `pulse_sweep`,
  `basic`, `bell`). Every level is normalised to peak 1 so a scan does not change
  level.
* `WavetableOscillator`: phase accumulation with linear interpolation inside a frame
  and between frames, mip level chosen from its own pitch, and a scan that walks the
  stack statically, forward, ping-pong or in seeded random steps.
* `AnalogOscillator`: polyBLEP saw, square, pulse and triangle.
* `OscillatorStack`: unison wavetable voices with detune and equal-power stereo
  spread, an analogue layer, a sub an octave down, noise, and slow per-oscillator
  drift, all from one seed.
* `genesis_osc`, which renders three WAVs and prints the numbers behind them.

18 new tests (394 total, 34 suites). Measured: a 5 kHz wavetable saw puts nothing
into the 2 kHz fold-back bin where a naive saw puts 0.0340, and a polyBLEP saw puts
more than 9 dB less there than the naive one; scanning a sine-to-square stack takes
the third harmonic from 0.0023 to 0.0329; a 440 Hz tone crosses zero upward exactly
440 times a second; a full sixteen-voice stack at MIDI 127 stays finite and bounded;
the render loop allocates nothing.

## 0.19.13 — A/B from the command line

Added:

* `genesis_ab`, a command-line A/B: `--project FILE --engine NAME --offset N`
  prints the note counts and the distance between the pattern the project has and
  the candidate that engine would make with the seed moved, renders both to WAV
  with the built-in voice, and keeps the candidate only with `--keep`, which saves
  the project back. Without `--keep` nothing is written but the two WAVs.
* `project::parse_engine`, so a command line can say "bassline".
* A test (376 total, 33 suites): a kept candidate surviving a save and reload with
  only that part changed, and the same candidate on the reloaded project reading
  identical.

Measured on the groove project: bassline A 44 notes against B 46 notes at distance
0.4746; after `--keep`, the same command reports distance 0.0000, and a JSON diff of
the project file before and after shows every change inside `patterns[4]` and
nothing else.

## 0.19.12 — A/B candidates and per-track regeneration

Added:

* `project::candidate_for`, `compare_patterns`, `keep` and `regenerate_engine`: one
  engine's pattern gets a second version generated from the seed moved by an
  offset, a distance between the two taken from the evolution engine's own metric,
  and a way to keep one. A candidate changes nothing until it is kept, and keeping
  one leaves the other five patterns byte-identical while preserving the locked
  notes that were already there.
* `project::Engine`, `engine_name` and `engine_pattern_index`, so "the bassline"
  is a named thing rather than an index somebody has to remember.
* Tests: 5 new tests (375 total, 33 suites).

Still open and named in item 55: nothing calls these yet - no interface, and the
command-line demo has no A/B mode.

## 0.19.11 — a kit from WAV files, and the renderer playing one

Added:

* `drums::read_kit_samples`: reads one WAV per pad from a directory, named after
  the pad's sample, and refuses a missing or unreadable file with the path in the
  reason.
* `genesis_render --kit DIR`: the generated drum grid is played from those samples
  instead of the noise synth, with each hit landing on the frame its tick falls on
  (the player is advanced up to the hit before it fires, so a sixteenth is where
  the grid says it is). The drum level match is re-measured on the sampled part,
  because a sampled kick is nothing like the synthesised one and carrying the old
  number over buried the tonal parts.
* A test (370 total, 32 suites): a kit read from WAVs on disk and played back at
  the sample's own pitch, and a pad whose file is missing refused with its path.

No kit ships with the repository yet, so the render path has only been exercised
with synthesised test one-shots.

## 0.19.10 — drum kits

Added:

* `drums::Pad` and `drums::Kit`: which sample each pad plays, with its own gain,
  pan, tuning and decay, plus a kit built from a list of instruments at unity.
  Validation refuses a pad with no sample, a pad whose numbers are out of range and
  two pads playing the same instrument.
* `drums::KitPlayer`: resolves each pad's sample by name, keeps its own copy of the
  audio, triggers one-shot voices from drum notes (the pad whose instrument's
  default note matches), and renders with interpolation, equal level, per-pad gain
  and a per-pad decay. A pad naming a sample the kit does not have is refused with
  the sample's name rather than playing silence.
* Tests: 7 new tests (369 total, 32 suites): the two pads measured at their own
  pitches, tuning at plus and minus an octave, velocity and pad gain scaling the
  amplitude, a pad ending at the end of its sample, a decay fading the tail, the
  refusals, and zero allocations across 400 blocks.

Still open: nothing builds a kit from files on disk yet, no choking or round-robin
between pads, and the renderer still plays drums through the noise synth.

## 0.19.9 — song arrangement

Added:

* `engine/arrangement`: `Section` (a pattern and how many times it plays) and
  `Song` (patterns, sections, tempo, meter). A song knows its length in bars and
  ticks, validates itself, flattens into one pattern with every section placed at
  its own start tick and fresh note ids, and compiles to a MIDI sequence that keeps
  each note's own channel so drums stay on channel 10.
* Tests: 5 new tests (362 total, 31 suites): the length arithmetic, the placement
  of each section and of a pattern's own last-bar note inside its repeat, the
  compiled sequence's tempo, track count, note-on and note-off counts and
  determinism, seven invalid songs refused with reasons, and channels surviving
  the arrangement.

Still open and named in `docs/KNOWN_ISSUES.md` items 53 and 65: the arrangement is
not in the project file, the renderer does not play one, a section cannot be
regenerated on its own, and nothing builds a song from a groove yet.

## 0.19.8 — the renderer saves and reopens its own session

Added:

* `genesis_render` writes `<prefix>.genesis` containing the session it just
  rendered, loads it back, renders again from the reloaded session and prints the
  largest sample difference. On the groove render that difference is 0.000000000:
  the audio from the reopened project is the audio that was written.
* A test of the same guarantee (357 total): a project with a high-pass, a
  compressor, a master limiter, a master fader and an automation lane, saved,
  reloaded and rendered again, matching the pre-save render to 1e-12.

## 0.19.7 — effect settings in the project file

Added:

* `effect_to_json` / `effect_from_json`: every one of the thirteen built-in
  effects writes its settings, tagged with its type, and configures itself again
  from them on load. The session records the sample rate the effects were
  configured at.
* `settings()` on the effects that did not expose it. `Biquad` now keeps the
  settings its coefficients came from, and `FilterCascade` keeps the kind,
  frequency, Q, gain and stage count it was built with.
* A session sample rate, validated on load, and an insert whose effect state names
  an effect this build does not have refused with the effect's name in the reason.
* Tests: 2 new tests (356 total): a high-pass filter, a compressor, a ping-pong
  delay, a reverb and a master limiter coming back with every setting intact, the
  restored limiter matching the saved one sample for sample on a 1.8x sine, a
  re-save producing identical bytes, and an unknown effect refused.

## 0.19.6 — the master fader before the chain, and a visualization bundle

Changed:

* The master fader now comes first, then the master chain, then the meter. With the
  fader after the chain, a limiter could not hold its ceiling: the render came out
  at +6 dBFS with 1002 clipped samples until the order was fixed. The mixer tests
  are unchanged and still pass.

Added:

* `genesis_render` renders every track as its own mixer channel and mixes through
  a board: Drums, Bass and Arp channels, Bass and Arp into a music bus, a
  compressor on the drums, a limiter on the master, and one Read automation lane
  moving the arp fader across the transport. A WAV per channel is written at the
  level that channel rendered at.
* `apps/render_demo/export.cpp`: a visualization bundle written next to the WAV,
  all of it from the model the render used rather than re-typed by hand -
  `<prefix>-patterns.json` (drums grid with velocity, probability, ratchet, accent
  and ghost per step; bass and arp notes; the progression with scale degrees),
  `<prefix>-mixer.json` (the session with per-channel and master peak, RMS, clip
  count and correlation measured on the render), `<prefix>-effects.json` (limiter,
  compressor and both synth voices with ADSR and filter), and `<prefix>.mid`.

## 0.19.5 — the mixer is saved in the project

Added:

* The session now carries the master fader, the master monitor bypass and the
  master insert chain, each insert's sidechain source and parallel flag, and the
  automation lanes with their target, mode, channel, send and points.
* `Session::automation`, an `AutomationEngine` restored alongside the mixer it
  drives, so a reopened project's transport moves the parameters it moved before
  the save.
* A lane naming a channel or a send the session does not have is refused with a
  reason rather than dropped without a word, which is what a file from a bigger
  board would otherwise do.
* Tests: 2 new tests (354 total): the master, the insert rules and the lanes
  coming back exactly with a re-save producing identical bytes and the restored
  lanes driving the restored mixer, and a lane on a missing channel refused.

Still not saved, and now named in `docs/KNOWN_ISSUES.md` item 43: the settings
inside a built-in effect, so an effect comes back at its defaults.

## 0.19.4 — master chain and metering

Added:

* `Mixer::master_inserts()`: the same insert type as a channel, applied to the
  summed output. `Mixer::master_monitor_bypass()` skips the chain without losing
  it, which is the A/B switch a mastering chain needs.
* The processor runs the master chain, then the master fader, then the meter, so
  the master meter reads what leaves the mixer rather than what went into it.
  `MixerProcessor::master_chain_size()` reports the prepared master chain.
* `genesis_render` now mixes its stems through the master chain instead of a
  `tanh` soft clip written in the app: the two stems are two mixer channels, the
  drum level match rides on that channel's fader, the master carries a limiter at
  -1.0 dB, and the master fader is set from a first measured pass. The printed
  level report is the mixer's master meter, and the two passes are why the file
  lands at the ceiling instead of at a guessed drive.
* Tests: 4 new tests (352 total): the master chain filtering the summed output and
  the monitor bypass restoring it with the chain intact, the master fader halving
  the output with the meter 6 dB down and a master automation lane driving the
  same fader, the master meter reporting peak, RMS, clip count and negative
  correlation of the output, and zero allocations across 400 blocks with a channel
  compressor, a master limiter and the master fader all running.

## 0.19.3 — automation lanes

Added:

* `mixer::AutomationEngine` and `AutomationLane`: points on the transport for
  channel volume, pan, send level and the master fader, with linear interpolation
  between points and the first and last values held outside the recorded range.
* The four modes. Read drives the parameter from the lane. Write records the
  parameter's current value at the transport position. Touch records only while
  the control is held and reads the lane otherwise. Latch starts recording on the
  first touch and keeps recording after release until the transport stops.
* `Mixer::master_volume_db()` so a master lane has something to write to.
* Tests: 4 new tests (348 total): a read lane interpolating -20 dB to 0 dB across a
  bar and holding after its last point, a lane with no points leaving the parameter
  alone, write recording the fader's value, touch reading over the fader until
  held, latch continuing after release and ending when the transport stops, and a
  send lane and a master lane each driving their parameter.

## 0.19.2 — sidechain and parallel processing

Added:

* `Insert::sidechain`: the effect's detector reads another channel's source
  instead of the channel it sits on. `Compressor::process_with_detector` is the
  same compressor with its gain following a key input, which is what a sidechain
  is.
* `Insert::parallel`: the dry signal is summed with the processed one by the wet
  amount instead of being replaced, so a heavily compressed parallel path stays
  usable.
* The processor now applies per-insert rules itself (`run_inserts`) rather than
  handing a whole chain to the chain type, because parallel and sidechain are
  per-insert decisions.
* Tests: 2 new tests (344 total). A sidechain compressor on a quiet pad is pulled
  more than 12 dB down by a loud key on another channel; a parallel compressor
  stays within 6 dB of the dry level where the same insert in series drops it more
  than 10 dB further.

## 0.19.1 — sends, returns, pre and post fader

Added:

* The processor now runs pre and post-fader sends into return buses, processes
  each return bus as its own strip (its inserts, then its fader), and sums buses
  into the master in order of how far they are from it, so a bus feeding a bus is
  always processed first.
* Sends take the channel's own signal, not the panned one: a send is a mono tap
  and the return's pan places it. A muted or soloed-out channel sends nothing.
* Tests: 3 new tests (342 total): a 0.5 post-fader send arriving 6 dB under the
  channel and following the fader, a pre-fader send ignoring the fader, mute
  closing both, and a return bus whose own high-pass removes the tone it was sent
  while the dry channel still reaches the master.
* Two real bugs found by those tests and fixed: the post-fader send applied the
  fader twice and used the panned signal, and a muted channel kept sending.

## 0.19.0 — the mixer runs its inserts

Added:

* `mixer::MixerProcessor`: builds one insert chain per channel from the mixer's
  own insert list, then renders a block: inserts first, then the fader, pan, mute,
  solo and the bus gains on the channel's path, summed into the master. Peak, RMS,
  clip and correlation meters per channel and on the master.
* `Insert` can now hold a configured native effect next to a hosted plugin id. A
  hosted plugin is skipped and reported by `prepare`, never faked.
* Tests: 3 new tests (339 total). A 4 kHz high-pass insert on one of two channels
  leaves that channel 30 dB quieter at 200 Hz while the other passes untouched;
  bypassing it restores the level; mute and a -6 dB fader change the master by the
  amount they should; a hosted plugin insert is reported and skipped.

## 0.18.4 — insert chain and meter

Added:

* `Chain`: an ordered list of bypassable insert slots holding any configured
  effect in a variant, so nothing allocates per sample and no virtual call sits in
  the sample loop. Adding an effect and configuring it are one step, so a chain
  cannot hold an unconfigured effect. Slots can be reordered and removed.
* `Meter`: peak, RMS, clip count and stereo correlation of what actually passed
  through, which is the meter the mixer channels and the master will read.
* Tests: 2 new tests (336 total). A bypassed slot leaves the signal bit-identical,
  a live one measurably quieter, and the meter reads the peak, RMS and correlation
  of a known sine, counts every sample past full scale, and reports silence.

## 0.18.3 — modulation, saturation, stereo utility

Added:

* Tremolo, chorus and flanger (one interpolated delay line with a different base
  delay and feedback), phaser (an allpass chain summed with the dry signal, which
  is where the notches come from), saturation (tanh with a tone filter),
  bitcrusher, and a stereo width utility with polarity inversion, mono summing and
  a correlation meter.
* Tests: 6 new tests (334 total): tremolo depth measured against its setting,
  chorus and flanger bounded with feedback, a phaser notch found by frequency
  scan, saturation putting more than 10% of its energy into the third harmonic
  where a clean sine has under 1%, every 4-bit sample landing on the grid, and the
  width utility collapsing, widening, inverting and reporting correlation.
* One real bug found and fixed: the phaser output the allpass alone, which has a
  flat magnitude and therefore no notches. It now sums the allpass with the dry
  signal, which is what a phaser is.

## 0.18.2 — delay and reverb

Added:

* `engine/dsp/delay.hpp`: a stereo delay with independent left and right times, a
  ping-pong mode where the taps cross over so the echoes alternate sides, feedback
  with a low-pass in the loop for the tape-style darkening, wet/dry, and
  `synced_ms()` for tempo sync (quarter, eighth, dotted, triplet).
* A reverb: four delay lines in a feedback network with a Hadamard mix, damping
  filters, pre-delay, allpass diffusion and a decay setting that is turned into
  loop gain so the tail length follows the knob. One algorithm, so a room, a hall
  and a plate differ in size, decay and damping rather than in code paths.
* Tests: 5 new tests (328 total). The delay's first echo lands exactly at its
  time with silence before it and the next at half the level on 0.5 feedback; the
  ping-pong's first echo is on the opposite side; a 3 s reverb tail holds more than
  four times the energy of a 0.5 s one at 1.5 s and is 60 dB down by its stated
  decay; damping removes measurable energy.
* One real bug found and fixed by the ping-pong test: the crossing taps were
  wired the wrong way round, so a left-hand signal echoed left first.

## 0.18.1 — dynamics

Added:

* `engine/dsp/dynamics.hpp`: a compressor with threshold, ratio, attack, release,
  soft knee and makeup, reporting its gain reduction; a gate with hysteresis and
  a range; a lookahead peak limiter that delays the signal so the gain comes down
  before the peak arrives; a clipper with hard and soft shapes, drive and ceiling,
  counting the samples it caught. All four work on one gain for both channels, so
  the stereo image is untouched.
* Tests: 6 new tests (323 total), all measured on rendered audio: a 4:1 ratio over
  a -20 dB threshold reducing a -6 dB sine by the 10.5 dB it should, a release
  recovering past 60% in one time constant, a limiter holding its ceiling on a
  signal four times over it.

## 0.18.0 — the first DSP: biquad filters

Added:

* `engine/dsp`: RBJ biquad filters in transposed direct form II, with peak, low
  shelf, high shelf, high pass and low pass, plus a cascade for steeper slopes.
  Coefficients are computed off the sample path; `process()` is four multiplies
  and no branches.
* `magnitude_db()` answers from the coefficients, and the tests check that answer
  against a rendered sine: 6 dB measured at the peak centre, -3 dB on a high-pass
  corner, -24 dB and -48 dB two octaves above a low-pass corner for two and four
  poles.
* `docs/MIXER_DSP_SPEC.md`: his mixer, routing and DSP specification, recorded
  unedited.
* Tests: 5 new tests (317 total, 30 suites).

## 0.17.2 — the drum pattern is part of the project

Changed:

* Project regeneration now generates the drum pattern as a sixth pattern, on the
  percussion channel, from its own seed stream. Changing the melody settings
  cannot move it; changing the seed does. `GenerationResult` carries the grid as
  well as the exported notes.
* Tests updated where they counted five patterns or five MIDI tracks, and the
  milestone test now skips channel 10 when it checks key compliance, because a
  drum key is not a pitch. One new test (312 total).

## 0.17.1 — the bassline and drum settings are saved

Fixed:

* The project file now carries the bassline type and the controls added in 0.15.0
  (octave range, rest probability, offbeat placement, phrase length, motif
  repeat, mutation, swing). Before this, a saved project reopened with those
  settings reset to their defaults while the pattern still claimed to be the type
  that was chosen. An unknown type name in a file is reported as a warning and
  leaves the loaded type alone.
* The drum machine's settings are in the project file as well: resolution, swing,
  kick feel and every pulse count, the probabilities, accent, velocity, ratchet,
  fill and polyrhythm length. `drums::kick_feel_name` and `parse_kick_feel` make
  the kick feel a readable name in the file.
* Tests: 2 new tests (311 total), a project round trip of every new field, and the
  reloaded drum settings generating the same pattern as the original.

## 0.17.0 — the ten drum styles

Added:

* `profiles::DrumStyle`: the ten styles the specification names, as the numbers
  the drum machine reads: kick feel and pulse count, hat, shaker, open hat, clap,
  conga and tom pulses, ghost and step probability, accent, swing, velocity,
  ratchet, fill and polyrhythm length. Tech House, Downtempo and Experimental
  Electronic are new; the other seven match the melody profiles.
* `apply(style, drums::Settings&)`: writes those numbers and leaves ppq, bars,
  meter and resolution to the project.
* Tests: 2 new tests (309 total, 29 suites), measuring that the styles produce
  different kick and hat counts rather than only different numbers in a table.

## 0.16.1 — the groove plays

Added:

* `genesis_render --groove`: renders a generated groove (drums, bass, arpeggio)
  through the built-in instrument and writes a WAV, with stems. The drum part is
  level-matched to the tonal part by a measured factor instead of being left
  buried under it.
* `docs/ACCEPTANCE.md`: the specification's acceptance list mapped to the test
  that covers each item, with the uncovered ones named.

## 0.16.0 — the full groove generator

Added:

* `engine/groove`: drums, bass and arpeggio generated together over one key, one
  meter, one grid, one swing setting and one chord progression. The progression is
  generated first, because the other two are written against it.
* Each layer gets its own seed stream (`layer_seed`), so regenerating one layer
  cannot change another.
* `generate(request, previous, locks)`: locked layers are copied from the previous
  groove and the rest are generated again.
* `mutate_layer(groove, request, layer, offset)`: one layer regenerated with a
  reproducible offset, other layers and the progression untouched.
* Tests: 9 new tests (307 total, 29 suites), including a full groove exported to a
  single MIDI file and parsed back by the independent reader, and the allocation
  and stuck-note check on a whole groove.

## 0.15.0 — the bassline engine

Added:

* Ten bassline types from the specification, as presets over the controls rather
  than hidden modes: sub, deep, rolling, offbeat, pulsating, syncopated, acid,
  melodic, arpeggiated and psytrance rolling. Names parse back and forth, and
  every preset validates.
* Octave range (low and high octave), rest probability, phrase length up to 32
  bars, motif repetition with mutation, swing, and offbeat-only placement.
* Motifs store intervals above the chord root, so a repeated phrase follows the
  chord that is sounding rather than replaying the pitches of the first one.
* `generate_locked`: regenerating with a per-slot lock mask keeps the notes the
  previous pattern had at locked slots and generates the rest.
* Chord-tone targeting for the arpeggiated type: it walks the chord in order
  instead of picking notes at random.
* Two real bugs found by the new tests and fixed: a syncopated push could cross
  the bar line and sound a note written for the previous chord, and a push of a
  full slot could land on the next slot's note and double the attack. A push is
  now at most a sixteenth and never more than half a slot, and never crosses the
  bar or the chord.
* Tests: 13 new tests (298 total, 28 suites), including the allocation and
  stuck-note check on a played bassline.

## 0.14.0 — the drum machine

Added:

* `engine/drums`: a multi-channel step grid (16, 32 or 64 steps, 1 to 64 bars) with
  per-step velocity, probability, timing offset, accent, ghost and ratchet, plus
  mute and solo per channel. Twelve instrument channels from kick to percussion.
* Generation from a seed: five kick feels (four on the floor, offbeat, broken,
  half time, double time), Euclidean hats, shakers, claps, congas and toms,
  ghost notes between the main hits, accents on the downbeats, ratchets on the
  hats, a polyrhythm channel that keeps its own step count, and an optional fill
  in the last bar.
* `to_pattern()` exports the grid as a `pattern::Pattern` (with swing applied and
  muted or non-soloed channels dropped) so it compiles to paired MIDI events and
  travels through the existing writer.
* Allocation and stuck-note checks on the drum export and on the generated
  arpeggio: the scheduler plays each compiled pattern for its whole length with
  zero heap allocations, every note-on paired with a note-off, nothing dropped.
* `docs/DRUMS_BASS_SPEC.md`: his drum and bassline specification, recorded
  unedited.
* Tests: 11 new tests (285 total, 28 suites).

## 0.13.0 — style profiles

Added:

* `engine/profiles`: eight editable style profiles (Progressive House, Melodic
  Techno, Organic House, Deep House, Trance, Psytrance, Ambient, Cinematic and
  Experimental) expressed as generation parameters the engines actually read:
  density, pitch range, phrase length, motif repetition, variation, syncopation,
  velocity, step probability, arpeggiator division/gate/octaves/triplets, bass
  division and density, swing, and Euclidean kick and hat pulse counts.
* `apply()` writes a profile into a project's engine settings and never touches
  the key, scale, tempo, meter, seed or bar count. `valid()` refuses a profile
  the engines would reject, and a refused profile leaves the project untouched.
* Tests: 6 new tests (273 total, 27 suites), including ambient and trance
  generating measurably different note counts from the same seed.

## 0.12.0 — arpeggiator step machinery and the chromatic scale

Added:

* `Order::AsPlayed`: the arpeggiator walks the voicing in the order it was given
  instead of sorting it, across the octave range.
* `DivisionKind` (straight, triplet, dotted): a triplet step is two thirds of a
  straight step and a dotted step three halves, so 24 triplet sixteenths fit in a
  4/4 bar where 16 straight ones do.
* Step lanes: `steps` (up to 64 entries of rest, note or tie), `velocity_steps`
  (a per-step velocity lane that replaces the accent rule) and `ratchet` (1 to 4
  repeats inside a step). A tie extends the note before it by a whole step, and a
  step pattern may not start with a tie.
* `ScaleId::Chromatic`, the 18th built-in scale, with snapping as the identity.
* The arpeggiator's new settings round trip through the project file, and a
  loaded project saves to identical bytes.
* Tests: 9 new tests (267 total, 26 suites).

## 0.11.0 — plugin descriptors and session persistence

Added:

* `engine/plugins`: the descriptor and scan-result model a host needs before it
  can honestly say a plugin will load: id, name, vendor, version, format
  (VST3/AU/CLAP), architecture, I/O counts, instrument flag, scan status and the
  failure text kept verbatim. `incompatibility()` refuses an unknown architecture
  and a host mismatch and names both sides; `add()` keeps one entry per id and a
  newer version wins; `search()` filters by text and instruments only.
* `engine/project/session`: the session half of the project file. The mixer
  (channels, buses, inserts, sends, faders, pan, mute, solo, routing) and the
  plugin instances with their descriptor ids and opaque state blobs, base64
  encoded so binary state survives a text file byte for byte. Loading validates
  the routing graph and reports unknown session keys as warnings.
* `Project::session` is saved and loaded with the rest of the project, and a
  loaded project still regenerates the same music and saves to identical bytes.
* Tests: 11 new tests (258 total, 25 suites).

## 0.10.0 — live MIDI input and the mixer model

Added:

* `engine/midi_input`: a normaliser that turns raw device messages into the
  engine's own events. Note-on with velocity zero is a note-off, a retrigger
  releases the old note first, the sustain pedal holds released keys and lifting
  it releases them, a channel filter is honoured, bend and mod wheel and
  aftertouch are kept as values, and `flush()` produces a note-off for everything
  still held so a device disappearing or a transport stop cannot leave a stuck
  note. A full held-note table drops the new note rather than forgetting an old
  one, and a short output buffer is never overrun.
* `engine/mixer`: channels, buses, master, insert slots with bypass and wet,
  pre- and post-fader sends, volume in dB, equal-power pan, mute and solo, and a
  `validate()` that refuses cycles (including a send that feeds back), dangling
  destinations, self-routes and out-of-range values.
* `docs/PLUGIN_HOSTING_SPEC.md`: his second specification, recorded unedited.
* Tests: 19 new tests (247 total, 23 suites).

## 0.9.0 — voice architecture: bend, mod wheel, smoothing

Added:

* Pitch bend (`set_pitch_bend`, clamped to `bend_range_semitones`, smoothed) and
  a mod wheel (`set_mod_wheel`) that adds vibrato and opens the cutoff. Both
  reach the oscillator as a playback-rate scale, so a note is retuned without
  restarting, and both are smoothed per sample.
* `set_cutoff_hz` with one-pole smoothing, so a knob or a host jump does not step
  the output. `pitch_scale()` exposes the current retune for diagnostics.

Fixed:

* **The voice was returning the band-pass output of its state-variable filter
  while the setting was called a low-pass cutoff.** A note well above the cutoff
  was not attenuated, and a note below it was. It went unnoticed for four commits
  because nothing measured the filter's shape; `the_filter_really_is_a_low_pass`
  now does, and the audio the engine renders is audibly different: the same
  project renders at 0.29 RMS instead of 0.0985 with the same peak.
* The mod wheel's cutoff contribution was applied once per block, so a wheel move
  could arrive a whole block late; it now follows the smoothed wheel value.

* `Waveform::Pulse` with a configurable duty cycle (`pulse_width`, 0.05 to 0.95),
  band-limited with two blep corrections so a quarter-duty pulse does not alias
  worse than the square does.

Tests: 6 new tests (228 total, 21 suites).

## 0.8.0 — the sampler

Added:

* `engine/sampler`: a one-sample player. A `Sample` is mono float audio plus the
  note it was recorded at; a note plays it at the rate its interval implies, with
  optional loop points, ADSR, and a fixed voice array with released voices stolen
  first. `read_wav_mono()` loads a 16-bit PCM WAV (stereo downmixed);
  `render_sequence()` renders a whole sequence offline using the same WAV writer
  as the synth.
* Same real-time rules as the synth: no allocation, no locks, no file access in
  `render()`, proven by the allocation counter.
* Tests: 10 new tests (222 total, 21 suites), including the playback rate for a
  24 kHz recording measured back at 440 Hz and a looped sample held for two
  seconds without a step at the wrap.
* Docs: README status, QA inventory and a new known-issues section with the five
  sampler gaps.

## 0.7.0 — the built-in instrument (audio, at last)

Added:

* `engine/instrument`: a polyphonic synthesiser that renders scheduled events to
  audio offline. Five waveforms (sine, saw, square, triangle, noise), linear ADSR,
  a Cytomic-style state-variable low-pass with optional envelope offset, a DC
  blocker, and oldest-voice stealing in a fixed voice array. `render_sequence()`
  turns a `MidiSequence` into float stereo at the settings' sample rate;
  `write_wav()` writes 16-bit PCM with the standard library only.
* Real-time rules in the render loop: no allocation, no locks, no file access,
  bounded loops. Tested with the allocation counter, not asserted.
* `measure_frequency()`: fundamental frequency from positive zero crossings, so
  the tests can prove a known note renders at its own pitch instead of assuming
  it.
* `apps/render_demo` (`genesis_render`): renders the five-engine project through
  the instrument, splits tonal and channel-10 percussion parts, mixes them with a
  `tanh` soft clip, writes the mix and both stems, and prints its own
  measurements including a solo A4 measured back through the same envelope and
  filter.
* Tests: 9 new tests (212 total, 20 suites).
* Docs: README status and "what this is not" rewritten (audio exists, nobody has
  heard it by ear), QA inventory and audio acceptance row, five new known issues
  covering the instrument's limits.

## 0.6.1 — modulation in the project and in the generators

Added:

* `engines.modulation` in the project file: LFOs, step sequences, macros and
  routes round trip, and a reloaded project regenerates the same notes.
* Modulation reaches three generators: `melody.density`, `bass.density` and
  `arp.gate` are sampled once per bar and scale the setting, so a routed LFO
  thins the melody, opens the bass and shortens the arpeggio. With no routes the
  multipliers are 1.0 and generation is bit-identical to before (tested).
* `project::build_sequence` appends an automation track when the project has CC
  routes.
* Tests: 6 new tests (203 total, 19 suites).

## 0.6.0 — modulation

Added:

* `engine/modulation`: six LFO waveforms (sine, triangle, saw, square, sample
  and hold, step), rates free-running in hertz or synced to beats or bars, step
  sequences with optional smoothing, seeded sample-and-hold random, macros, and
  a router that maps a source through depth and a min/max range to either a MIDI
  CC or a named engine parameter. Everything is a pure function of the tick, so
  it is seekable and identical in playback and export.
* Automation export: `cc_track()` and `add_to_sequence()` turn CC routes into a
  MIDI track, skipping values that do not change.
* `apps/evolution_demo`: `--modulation` adds a CC74 sweep, a CC1 wobble, a CC71
  sample-and-hold and a CC7 stepped shape across the 32 bars.
* Tests: 10 new tests (197 total, 19 suites).

## 0.5.0 — evolution engine

Added:

* `engine/evolution`: mutation of a pattern over time. Per note, per step, a
  pitch, timing or velocity change is chosen by weight; a section can also thin
  or thicken the pattern. Locked notes are never touched, moved or removed, and
  keep their ids so a caller can unlock them again. Sections carry their own
  length, rate and seed offset, so the piece develops in stages. `compare()`
  gives an A/B distance between two patterns.
* `apps/evolution_demo`: a 32-bar run that evolves a melody through eight
  sections with four locked motif notes per section, tiles the other four
  engines underneath, verifies the locked notes from the exported data and
  writes a `.mid` plus a project file.
* `MidiScheduler`: blocks are now split at tempo changes and each event is
  placed from the tempo map, so a tempo-mapped event is within one sample
  (previously up to one block).
* Tests: 10 new tests (187 total, 18 suites).

## 0.4.0 — tempo map

Added:

* `engine/midi/tempo_map.hpp`: piecewise tempo as a sorted list of (tick, bpm)
  points in fixed-capacity storage. Tick to sample conversion integrates the
  segments, and the inverse conversion is exact at segment boundaries.
* `MidiScheduler::set_tempo_map()`: the scheduler integrates the map for musical
  position instead of scaling by one tempo; the position is preserved across the
  change and `set_tempo()` replaces the map. In-block frame offsets are still
  derived from the current tempo, so an event inside a block that straddles a
  change can be up to one block late (KNOWN_ISSUES 7).
* Tests: 9 new tests (176 total, 17 suites) across the map and the scheduler.

## 0.3.0 — Musical Intelligence Layer

Added:

* `engine/intelligence`: the referee between the melody and the harmony. A
  strong-beat melody note must be a chord tone of the chord sounding at that
  tick, unless it is a prepared suspension. `apply()` moves offenders to the
  nearest chord tone in any octave within a configurable reach and keeps the
  melody in key; `agrees()` is the independent check the tests use. Reports what
  it checked, snapped, exempted and could not reach.
* `engine/project`: `engines.intelligence` settings block, off by default so
  every existing project still regenerates to the same notes; a five-engine
  project with the layer on agrees with its own chords (tested).
* `apps/demo`: `--intelligence` flag.
* Tests: 9 new tests (167 total, 16 suites), including the integration test that
  proves melody notes agree with the active chord and a negative test proving the
  checker fails on a melody that disagrees.

## 0.2.0 — rhythm, arpeggiator, bassline

Added:

* `engine/rhythm`: multi-lane drum generator. Euclidean distributions with
  rotation, probability grids, per-lane loop length (polymeter), swing, accents,
  ratchets and ghost notes. A lane's step count is its loop length, so a 12-step
  lane against a 16-step lane runs against the bar.
* `engine/arpeggiator`: walks a chord voicing in up, down, up-down, down-up,
  random or custom order, with octave expansion, note division, gate,
  probability and accents. Follows a progression chord by chord.
* `engine/bassline`: chord-root following bass with octave and fifth leaps,
  in-key passing tones, syncopation, and kick avoidance that keeps every
  non-root note off the downbeats.
* `engine/project`: all five engines in the project file (version stays 1; the
  new `engines.rhythm`, `engines.arpeggiator` and `engines.bassline` blocks are
  optional, so older files still load), five patterns per project, per-engine
  RNG streams so one engine's settings cannot move another's notes.
* `apps/demo`: flags for swing, arp order/division/octaves and bass register and
  density; prints a line per engine.
* Tests: 25 new tests (158 total, 15 suites), including a five-engine
  integration suite that parses the exported file with the independent parser,
  counts zero allocations while scheduling all five tracks, and checks that no
  note is left held.

## 0.1.0 — core engine, first milestone

First working slice of the GENESIS engine, headless, with tests.

Added:

* `engine/core`: scalar types, meter maths, seeded xoshiro256** generator with
  pinned known values, bounded lock-free SPSC queue.
* `engine/music_theory`: pitch and note names, 17-scale catalogue with aliases and
  custom scales, chord qualities with classification, inversions, register-aware
  voicings, keys that derive their own diatonic triads and sevenths, voice
  leading, roman numerals.
* `engine/pattern`: note and pattern model with stable ids, motif lock, meter
  maths, overlap queries and structural validation.
* `engine/midi`: event model with pair ids, pattern compilation with proven
  note-on/note-off pairing, sample-accurate scheduler (tempo, loop, seek, stop,
  panic, pattern swap, drift-free position), Standard MIDI File writer.
* `engine/melody`: monophonic scale-degree generator with contours, phrase and
  motif structure, density, probability, humanised timing and velocity.
* `engine/harmony`: diatonic progression generator with voice-led voicings.
* `engine/project`: dependency-free JSON, versioned project file with round-trip
  stability, generation orchestration, locked-note preservation, sequence build.
* `apps/demo`: command line driver that writes a `.mid` and a project file.
* `tests`: 133 tests in 12 suites, a golden MIDI file, an allocation counter for
  real-time safety, and an independent MIDI parser.
* `tools/verify_midi.py`: independent Python checker for exported files.
* Docs: PRD (the product blueprint), architecture, API, MIDI specification, QA,
  roadmap, known issues, build guide, third-party notices.

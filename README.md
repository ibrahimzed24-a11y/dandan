# GENESIS — core engine

Headless generative music engine for **Dandan** (working product name **GENESIS**).
This repository contains the music engine only: music theory, generation, pattern
model, timing, MIDI export and project files. No UI, no plugin shell, no audio
device. Those are clients of this library, per the blueprint's architecture rule
(`docs/PRD.md`, section 3).

Built and verified on Linux x86_64 with GCC 11.4 and CMake 3.22.


## The app

`app/` is the first version of Dandan as a desktop app: one window, pick a key and a scale,
set a tempo and a seed, generate, play, export a WAV. Download the installer from the
releases page (`Dandan-0.1.0.dmg`, unsigned Intel x64; macOS refuses the first double-click,
so open it from the right-click menu or run `xattr -dr com.apple.quarantine` on the app).

`npm ci && npm start` in `app/` runs it from source. `.github/workflows/macos-dmg.yml`
builds the dmg on a macOS runner and, before building, launches the app there and makes it
export a WAV, which is the evidence that the packaged thing works.

## Direction

The product moved from a MIDI generator to a generative music production and
sound design workstation. His specification is in `docs/SOUND_DESIGN_SPEC.md`
(Arabic, as written). It asks for four layers under one studio: a music engine
(what exists today), a sound engine (wavetable, analog, FM, granular, sampler),
a DSP and effects engine (filters, envelopes, modulation, effects rack) and
audio/MIDI output, with a separate instrument-plugin target.

His stated order for the first version: wavetable, analog synth, effects rack and
MIDI generation first; FM, granular and the advanced sampler after that.

Two more specifications are recorded: `docs/DRUMS_BASS_SPEC.md` (generative drum
machine and bassline engine) and the arpeggiator specification folded into the
theory and arpeggiator engines. `docs/ACCEPTANCE.md` maps the specification's own
acceptance list to the test that covers each item, or says what is missing.

A second specification, `docs/PLUGIN_HOSTING_SPEC.md`, asks for plugin hosting
(VST3, AU, CLAP), live MIDI keyboards, a mixer and audio engine, recording and
full project persistence. The parts that do not need hardware are here as models
and tests: the MIDI input normaliser and the mixer routing graph. The host, the
audio device, the GUI and recording are not started and cannot be tested in this
environment.

What exists so far is the music engine plus the sound half of it: a wavetable
and analogue oscillator stack with unison and wavetable scanning (`engine/oscillator`),
a voice built from it (filter, two envelopes, two LFOs, a modulation matrix), a
polyphonic pool with voice stealing (`engine/voice`), seven presets, and an offline
render of a MIDI sequence through that voice, which is what `genesis_render` now
plays a groove with - every part of it, drums included. The earlier subtractive synth (`engine/instrument`) and the
one-sample player (`engine/sampler`) are still here. FM, granular and the effects
rack are not built. The studio UI, the standalone application and the VST3,
AU and CLAP targets need macOS with Xcode and are not started.

## Status

| Area | State |
| --- | --- |
| Music theory: pitches, 18 scales, modes, chords, inversions, voicings, voice leading | Implemented, tested |
| Key system: diatonic triads/sevenths derived from the scale itself | Implemented, tested |
| Pattern model: notes, stable ids, motif lock, meter maths, validation | Implemented, tested |
| Seeded deterministic randomness (xoshiro256**, pinned by tests) | Implemented, tested |
| MIDI event model and compilation with note-on/note-off pairing | Implemented, tested |
| Sample-accurate scheduler: tempo, loop, seek, stop, panic, pattern swap | Implemented, tested, allocation-free |
| Standard MIDI File export (format 1) | Implemented, tested, golden file |
| Project serialisation (versioned JSON, round-trip stable) | Implemented, tested |
| Melody engine (monophonic) | First slice implemented, tested |
| Harmony engine (progressions, voice-led voicings) | First slice implemented, tested |
| Rhythm engine (lanes, Euclidean, polymeter, swing, ratchets, ghosts) | First slice implemented, tested |
| Arpeggiator (up/down/up-down/down-up/random/custom/as-played, octaves, gate, triplet and dotted divisions, rest/tie/velocity step lanes, ratchets) | Implemented, tested |
| Bassline engine (chord-root following, in-key passing tones, kick avoidance) | First slice implemented, tested |
| Musical Intelligence Layer (melody agrees with the active chord) | First slice implemented, tested, opt in |
| Evolution engine (mutation, locks, sections, A/B distance) | First slice implemented, tested |
| Modulation (LFOs, step and random sources, macros, routing, CC output, rate sync) | First slice implemented, tested; melody density, bass density and arp gate are modulated, the rest is CC only |
| Tempo map (tempo changes at bars, sample-exact placement) | Implemented, tested |
| Built-in instrument (polyphonic synth, ADSR, filter, pitch bend, mod wheel, parameter smoothing, offline WAV render) | Implemented, tested, allocation-free render loop; no longer the default sound of a rendered groove |
| Voice engine (wavetable and analogue oscillators, unison, wavetable scanning, resonant filter, two envelopes, two LFOs, modulation matrix, a polyphonic pool with three stealing rules, seven presets, offline render) | Implemented, tested, allocation-free render loop; it plays every part of a rendered groove including the drums, and a project file records a voice for each part |
| Live MIDI input normaliser (note on/off, velocity, sustain, bend, mod, aftertouch, CC, stuck-note protection) | Implemented, tested; no device layer behind it yet |
| Mixer and routing model (channels, buses, master, inserts, sends, mute, solo, cycle checks) | Implemented, tested; nothing renders through it yet |
| Plugin descriptor and scan-result model (format, architecture, compatibility, failures) | Implemented, tested; nothing hosts a plugin |
| Session persistence (mixer, scanned plugins, plugin instances and their state blobs) | Implemented, tested, round trip |
| Style profiles (eight styles as generation parameters, editable) | Implemented, tested; they change what the engines produce |
| Drum machine (multi-channel step grid, Euclidean and polyrhythm generation, ghosts, accents, ratchets, fills, mute/solo, MIDI export) | Implemented, tested; no sample playback |
| Bassline engine (ten types, chord-tone targeting, passing notes, octave range, rests, motifs with mutation, swing, per-slot locks) | Implemented, tested; no glide or bass presets |
| Drum styles (the ten the specification names, as drum-machine parameters) | Implemented, tested; they set the numbers, not a sample kit |
| DSP: EQ filters, dynamics, stereo and ping-pong delay with tempo sync, reverb, tremolo, chorus, flanger, phaser, saturation, bitcrusher, stereo width and polarity, an insert chain and a peak/RMS/clip/correlation meter | Implemented, tested on rendered audio; the mixer is not yet running this DSP, and multiband compression, transient shaping and the true-peak meter are not built |
| Full groove generator (drums, bass and arpeggio over one key, progression, grid and swing; per-layer seeds; lock a layer and regenerate the rest; reproducible mutation) | Implemented, tested |
| Sampler (mono sample, root note, interval playback, loop, ADSR, WAV read) | Implemented, tested, allocation-free render loop |
| Standalone Studio (iPlug2) | Not started — needs macOS + Xcode |
| VST3 / AU / CLAP | Not started — needs macOS + Xcode |

## What this is not, yet

* No UI and no plugin shell (VST3, AU, CLAP, standalone). Those need macOS with
  Xcode and cannot be built or verified in this environment.
* No one has heard this by ear. The built-in instrument renders to a WAV file and
  every claim about it is a measurement (fundamental frequency, click at note
  boundaries, denormals, allocation count, spectral content). Whether it sounds
  good is an open question and needs a listener.
* No audio device, no real-time audio callback, no plugin host. Rendering is
  offline and to disk only.
* No reverb, no delay, no oversampling, no per-voice filter envelope beyond the
  shared one. Two voice types only (a subtractive synth and a one-sample sampler),
  mono output duplicated to stereo.
* No macOS or Windows build. Built and tested on Linux x86_64 only.
* Not a finished product: `docs/KNOWN_ISSUES.md` lists every known gap, including
  the parts of each engine that are deliberately unfinished.

514 automated tests across 43 suites, 0 failures. Clean under
AddressSanitizer + UndefinedBehaviorSanitizer with leak detection. See
`docs/QA.md` for the test inventory, `docs/KNOWN_ISSUES.md` for what is
deliberately unfinished, and `docs/MASTER_SOP.md` for the professional
studio-quality standard the product is held to and which of its gates can be
proved here.

## Build

```sh
cmake -S . -B build
cmake --build build -j
cd build && ctest          # 29 suites
./genesis_demo --seed 20261210 --key C --scale natural_minor --bpm 124 --bars 8 --out /tmp/out
```

Render the engine's own audio (no external renderer, no DAW):

```sh
./build/genesis_render --seed 20261210 --bpm 124 --bars 8 --out /tmp/out
./build/genesis_render --groove --bass "Rolling Bass" --seed 20261210 --out /tmp/out   # a generated groove
# /tmp/out/genesis-instrument.wav plus tonal and drum stems
```

`genesis_demo` writes `/tmp/out/genesis-demo.mid` and
`/tmp/out/genesis-demo.project.json`. Verify them with the independent checker:

```sh
python3 tools/verify_midi.py /tmp/out/genesis-demo.mid /tmp/out/genesis-demo.project.json
```

Options: `-DGENESIS_SANITIZE=ON` for ASan/UBSan, `-DGENESIS_WERROR=OFF` to relax
warnings. No dependencies are downloaded at configure or build time.

## Layout

```
engine/core/          scalars, seeded RNG, lock-free SPSC queue
engine/music_theory/  pitch, scale, chord, key, voice leading
engine/pattern/       pattern and note model
engine/midi/          events, compilation, scheduler, SMF writer
engine/melody/        melody generator
engine/harmony/       harmony generator
engine/instrument/    built-in synth and offline WAV render
engine/sampler/       one-sample player with interval playback and looping
engine/midi_input/    live MIDI normaliser with stuck-note protection
engine/mixer/         mixer channels, buses, inserts, sends, routing checks, the processor that runs them, automation lanes, and the master chain with its meter
engine/drums/         multi-channel drum sequencer and generator
engine/groove/        coordinated drums, bass and arpeggio generation
engine/arrangement/   patterns placed into sections, flattened into a song and compiled
engine/drums/         the drum machine's grid, and kits: which sample each pad plays
engine/dsp/           audio DSP primitives (EQ, dynamics, delay, reverb, modulation, saturation, stereo)
engine/oscillator/    wavetables with band-limited mip levels and frame scanning, polyBLEP analogue shapes, and the unison stack a voice plays
engine/voice/         what shapes a voice: the envelope (attack, decay, sustain, release), the resonant filter, the modulation matrix with its LFOs, the voice that plays them together, the pool that plays several at once, the seven presets, and the offline render that plays a MIDI sequence through them
engine/profiles/      style profiles as generation parameters
engine/project/       JSON, project file, generation orchestration
apps/demo/            command line driver (no UI)
tests/                unit, midi, integration, golden files
docs/                 PRD, architecture, API, QA, roadmap, known issues
tools/verify_midi.py  independent MIDI + project checker (Python, stdlib only)
```

## Guarantees this core already makes

* **Deterministic.** The same seed, key and settings produce byte-identical MIDI.
  The RNG stream is pinned by tests, because changing it would silently change
  every saved project.
* **Scale-correct by construction.** Generators work in scale-degree space, so a
  note cannot leave the key without the caller asking for a register that
  contains no scale notes.
* **Real-time safe scheduling.** `MidiScheduler::process()` performs no heap
  allocation, no locking and no I/O; a test counts allocations around 2000
  blocks and requires zero. Every note-on is tracked so stop, seek, loop wrap
  and pattern swap close their notes instead of leaving them stuck.
* **Nothing claimed without a test.** Every module above has tests; the claims in
  this table are the ones those tests cover.

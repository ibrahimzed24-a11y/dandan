# GENESIS Master SOP

Status: adopted. The text in the first section is the owner's requirement, recorded
verbatim. The second section turns it into gates and says, item by item, which gates this
repository can prove today, which need a Mac with Xcode, and which need licensed content
or money. Nothing in the second section is a claim that a gate has been met. Where the
repository has not measured something, it says so.

This document is release-blocking in the sense the owner asked for: GENESIS does not ship
with a sophisticated interface wrapped around mediocre audio. The sound itself is the
product.

## 1. The requirement, as written by the owner

> This needs to be a core product-quality requirement for GENESIS, not an optional improvement. You're describing a professional music production workstation where the sounds, samples, instruments, effects, filters, and audio processing must meet genuine studio-production standards.
>
> There is an important distinction: having a large library of sounds does not automatically make a DAW professional. The audio engine, source recordings, sample quality, synthesis, DSP algorithms, signal routing, and processing all matter.
>
> I'd add the following requirements to the GENESIS Master SOP.
>
> GENESIS: Professional Studio-Quality Audio Standard
>
> 1. Professional drum and percussion library
>
> GENESIS must include a curated, professionally produced sample library covering:
> * Kick drums: acoustic, electronic, deep house, techno, progressive, trance, psytrance and sub kicks.
> * Snares, claps, rims and layered percussion.
> * Closed, open and pedal hi-hats.
> * Rides, crashes, cymbals and shakers.
> * Toms, congas, bongos and organic percussion.
> * Impacts, transitions, risers, sweeps and cinematic FX.
> * One-shots, loops, fills and percussion textures.
>
> Technical requirements:
> * High-quality WAV samples, with 24-bit source material where available.
> * 44.1 kHz and 48 kHz support, with higher sample rates where appropriate.
> * Properly edited starts, tails, fades and loop points.
> * Velocity layers and round-robin variations where appropriate.
> * Consistent loudness management without destroying dynamics.
> * Sample preview, trimming, pitch adjustment, reverse, layering and processing.
> * Clear categorization, tagging and searchable metadata.
>
> No low-quality placeholder samples, distorted conversions or random free sample packs presented as a professional factory library.
>
> 2. Professional synthesizers and instrument sounds
>
> GENESIS's internal instruments must create production-ready sounds, including:
> * Deep sub-bass and powerful bass.
> * Rolling and acid basslines.
> * Atmospheric pads and evolving textures.
> * Professional plucks and melodic sequences.
> * Leads, arpeggios and supersaws.
> * Organic instruments and cinematic soundscapes.
> * Risers, impacts, drones and transitions.
>
> The synthesis engines must support wavetable, analog/subtractive, FM, granular and advanced sampling.
>
> Sound quality requirements:
> * Clean oscillator generation without unwanted aliasing.
> * High-quality interpolation and resampling.
> * Oversampling where needed.
> * Professional filter behavior and modulation.
> * Smooth envelopes and parameter changes.
> * Polyphony, unison, detuning and stereo control.
> * No clicks, pops, unexpected distortion or stuck notes.
> * Presets designed and tested in actual musical contexts.
>
> 3. Studio-quality effects and audio processing
>
> Every built-in effect must be a real DSP implementation, not a visual control that merely changes a number.
>
> EQ and filters: Parametric EQ, shelving, HPF, LPF, notch, resonance
> Dynamics: Compressor, multiband compressor, gate, expander
> Limiting: Limiter, true-peak limiter, clipper
> Reverb: Room, hall, plate, spring, shimmer
> Delay: Stereo, ping-pong, tape, analog-style, tempo-synced
> Modulation: Chorus, flanger, phaser, tremolo
> Saturation: Tape, tube, analog-style saturation, distortion
> Creative FX: Bitcrusher, granular FX, frequency shifting
> Stereo: Width, Mid/Side, imaging, mono compatibility
> Transient: Transient shaper, envelope shaping
>
> Each effect must provide adjustable parameters, presets, automation, bypass, wet/dry, proper gain staging and reliable state recall.
>
> 4. Professional filters
>
> Filters deserve their own engineering requirements.
> * Low-pass, high-pass, band-pass and notch.
> * Multiple filter slopes.
> * Resonance and self-oscillation where appropriate.
> * Ladder, state-variable and other modeled filter types.
> * Analog-inspired nonlinearities where appropriate.
> * Key tracking and envelope modulation.
> * LFO and modulation-matrix integration.
> * Smooth cutoff/resonance automation.
> * Stable behavior at different sample rates.
> * No unwanted instability, zipper noise or aliasing.
>
> 5. Professional DAW capabilities
>
> GENESIS must function as a complete production environment.
> * Multitrack audio and MIDI recording.
> * Audio and MIDI editing.
> * Piano Roll and advanced MIDI editing.
> * Arrangement timeline and clip management.
> * Drum sequencing and generative composition.
> * Audio warping and time-stretching.
> * Pitch shifting and tuning.
> * Sample editing and slicing.
> * Automation lanes.
> * Mixer, buses, sends, returns and sidechain.
> * Plugin hosting for supported formats.
> * Low-latency MIDI keyboard performance.
> * Plugin delay compensation.
> * Undo/redo and project recovery.
> * Export WAV and other properly supported formats.
> * Professional mastering and loudness measurement.
>
> 6. Factory content and licensing
>
> This is especially important for a commercial product.
>
> GENESIS must have a legally distributable factory library.
> * Original recordings and original sound design are preferred.
> * Third-party samples must have licenses explicitly allowing commercial redistribution inside a paid software product.
> * Free-to-download does not mean free to redistribute.
> * No copyrighted presets, samples or recordings copied from commercial DAWs.
> * Maintain a sample and preset provenance register, including source, author, license, attribution requirements and redistribution permissions.
> * No external paid sample subscriptions or licensing commitments without approval.
>
> 7. Quality assurance: prove the sound is professional
>
> The agent must not declare audio quality based on attractive screenshots or the fact that a sound plays.
>
> Every engine must undergo:
> * Technical tests for clipping, aliasing, noise, latency, distortion and stability.
> * Audio rendering tests across supported sample rates and buffer sizes.
> * Listening tests using professional reference material.
> * A/B comparisons against established production tools.
> * Tests involving real projects, multiple instruments, effects and routing.
> * CPU and memory profiling on the actual target Mac.
>
> Acceptance requirement
>
> A feature is not complete until it produces, processes, or records real audio correctly and passes its relevant tests.
>
> One additional architectural decision
>
> I strongly recommend separating GENESIS's audio quality into three independent content and processing layers:
> 1. Factory Sound Library: Professionally curated drums, percussion, loops, samples, presets and sound effects.
> 2. Internal Sound Engine: Synthesizers, samplers, filters, modulation, instruments and original sound generation.
> 3. Audio Processing Engine: Effects, mixing, routing, mastering, metering and professional audio rendering.
>
> This separation makes it possible to improve the sound library without rewriting the synthesizers, and improve DSP without breaking the instruments.
>
> My recommendation: make professional studio-quality sound a release-blocking requirement. GENESIS should not ship with a sophisticated interface wrapped around mediocre audio. The sound itself is the product.

## 2. The gates, and where each one can be proved

Three kinds of gate. **Prove here** means this Linux box, with tests and numbers that
already run in `ctest`. **Needs a Mac** means macOS with Xcode, because the plugin formats,
the app, CoreAudio and the actual target hardware are not here. **Needs content or money**
means a licensed library, a purchased SDK, or a person listening, none of which a build
server can supply.

### 2.1 Drum and percussion library

| Gate | Where it can be proved | State today |
| --- | --- | --- |
| A kit loads, plays, and every pad maps to a real file with correct sample rate and bit depth | Prove here | Partly: `drums::Kit` loads WAVs and a test covers loading and mapping. No kit ships. |
| 24-bit source, 44.1 and 48 kHz, tails and fades respected on load | Prove here | Not built. The sampler reads the file; nothing checks bit depth or resamples. |
| Velocity layers and round-robin change which file plays | Prove here | Not built. |
| Loudness managed without destroying dynamics (measured crest factor per sample) | Prove here | Not built. |
| Tagging, categories, searchable metadata | Prove here (data and query tests) | Not built. |
| The library itself: curated acoustic, electronic, sub, percussion, one-shots, loops, risers | Needs content or money | Nothing recorded, nothing licensed. No sample pack is claimed as a factory library. |

### 2.2 Synthesizers and instruments

| Gate | Where it can be proved | State today |
| --- | --- | --- |
| Aliasing measured and bounded at the highest playable pitch | Prove here | Measured: the `quality` suite scans every non-harmonic bin at 1, 5, 8 and 12 kHz across 44.1, 48 and 96 kHz and finds the worst at -108.7 dB relative to the fundamental, below the measurement's own floor. The table is band-limited, so there is no folding energy to find at those pitches. |
| Interpolation and resampling quality | Prove here | Not built beyond the wavetable's own interpolation. |
| Oversampling where needed | Prove here | Not built. |
| Filter behaviour: slopes, resonance, self-oscillation, stability at 44.1/48/96 kHz | Prove here | Partly: the filter suite measures response and stability at one rate. No sweep across rates, no self-oscillation test. |
| Smooth parameter changes, no zipper noise | Prove here | Partly: parameter smoothing exists in the voice; no measurement of zipper noise. |
| No clicks, pops, stuck notes | Prove here | Yes: stuck-note and allocation checks run on the scheduler and the engines, and ASan/UBSan run over the whole suite. |
| Polyphony, unison, detune, stereo | Prove here | Polyphony and detune exist with tests; unison and stereo width do not. |
| Wavetable, subtractive, FM, granular, advanced sampling | Prove here for each engine | Wavetable and subtractive exist. FM, granular and advanced sampling do not exist. |
| Presets designed and tested in musical contexts | Prove here (renders) and needs a person to judge | Presets exist (7 voice presets); nobody has judged them against a reference. |

### 2.3 Effects and processing

| Gate | Where it can be proved | State today |
| --- | --- | --- |
| Each effect is real DSP with measured behaviour | Prove here | Partly, and more than the SOP's list assumes: `engine/dsp` holds a stereo and ping-pong delay, one reverb built from a delay network, a compressor, a gate, a peak limiter, a clipper, a biquad EQ with cascaded sections, chorus/flanger, phaser, tremolo, saturation, a bitcrusher and a mid/side stereo width, each with tests in the dsp suite. Missing entirely: multiband compressor, expander, true-peak limiter, plate/spring/shimmer reverbs, tape and analog-style delay variants, frequency shifting, granular FX, transient shaping, imaging beyond width, and LUFS metering. |
| Parameters, presets, automation, bypass, wet/dry, gain staging, state recall | Prove here | Partly: the mixer's inserts have bypass, wet/dry and state recall, and the dsp processors take settings structs with tests. Automation covers the parameters the mixer exposes, not every effect parameter. |
| True-peak limiting measured against the oversampled definition | Prove here | Measurement built, limiter not. `dsp::true_peak()` reconstructs the waveform at 4x and reports dBTP; on the 16-bar piece the master reads -0.5 dBTP against a -1.0 dBFS sample peak, so the limiter lets half a dB through between samples. A true-peak limiter does not exist yet. |
| Loudness measurement (LUFS) and mastering metering | Prove here | Built: `dsp::LoudnessMeter` implements BS.1770 with the standard's 48 kHz coefficients and gating, and every render prints integrated LUFS. Measured 0.22 LU low against the standard's reference value, 48 kHz only. |

### 2.4 Filters

| Gate | Where it can be proved | State today |
| --- | --- | --- |
| LP, HP, BP, notch | Prove here | Yes: the voice filter and the biquad both offer these modes, with tests. |
| Multiple slopes | Prove here | Partly: cascading biquads gives steeper slopes; a selectable ladder-style slope set does not exist. |
| Resonance and self-oscillation | Prove here | Resonance exists and is tested. Self-oscillation is not verified anywhere. |
| Ladder, state-variable and other modelled types | Prove here | The state-variable topology exists; no ladder model. |
| Analog-inspired nonlinearity | Prove here | Partly: saturation exists as a separate processor, not inside the filter. |
| Key tracking, envelope and LFO modulation, modulation matrix | Prove here | The modulation matrix and LFO exist with tests; filter key tracking does not. |
| Stable at every supported sample rate, no zipper noise | Prove here | Not measured as a matrix; stability is tested at one rate. |

### 2.5 DAW capabilities

| Gate | Where it can be proved | State today |
| --- | --- | --- |
| Multitrack audio and MIDI recording | Needs a Mac (device I/O) | Not started. No recording path exists. |
| Piano roll, editing, arrangement, clip management | Needs a Mac (UI) | Not started. No UI code is written, on purpose. |
| Time-stretching, pitch shifting, slicing | Prove here (DSP), needs a person to judge quality | Not built. |
| Mixer, buses, sends, returns, sidechain | Prove here | Partly: a mixer with channels, inserts, sends and automation exists. Groups are not yet their own strip type, and there is no sidechain and no latency compensation for delaying inserts (both named in KNOWN_ISSUES). |
| Plugin hosting (VST3, AU, CLAP) | Needs a Mac with Xcode and the SDKs | Not started. The engine is framework-independent so adapters can be thin. |
| Plugin delay compensation | Prove here once there is a host; the compensation itself is arithmetic and testable | Not built. |
| Low-latency performance on real hardware | Needs a Mac | Not measurable here. |
| Undo/redo and project recovery | Prove here | Partly: the project file round-trips byte for byte and re-renders identically; there is no undo stack. |
| Export WAV and other formats | Prove here | Yes for WAV and MIDI (with tempo maps, ramps included); no other formats. |
| Professional mastering and loudness measurement | Prove here | Not built (see 2.3). |

### 2.6 Factory content and licensing

| Gate | Where it can be proved | State today |
| --- | --- | --- |
| A provenance register: source, author, license, attribution, redistribution rights | Prove here (a file plus a test that every shipped asset has an entry) | Not built. `LICENSES/THIRD_PARTY_NOTICES.md` covers code dependencies only. |
| No third-party sample in the build without a redistributable licence | Prove here (a check that fails the build) | Not built, because no samples ship. |
| Original recordings and original sound design | Needs content or money | Nothing recorded. |
| No paid subscriptions or licensing commitments | Process, not a test | Nothing has been committed. |

### 2.7 Quality assurance

| Gate | Where it can be proved | State today |
| --- | --- | --- |
| Clipping, noise, distortion, stability | Prove here | Partly: peak and RMS are printed per render, ASan and UBSan run clean, the limiter is tested, the `quality` suite proves a silent render is exactly zero, and filter stability is measured across three rates. The instrument's THD on a steady A4 is measured at 0.010 percent. Still missing: a THD figure for the other engines and for the effects. |
| Aliasing | Prove here | Measured, see 2.2: -108.7 dB worst case across four pitches and three sample rates. |
| Rendering across sample rates and buffer sizes | Prove here | Not done as a matrix. Renders are 48 kHz; the scheduler is tested at 44.1 and 22.05 kHz block sizes. |
| Latency measurement | Prove here | Partly: the scheduler places events within one sample of the map; no round-trip latency figure exists because there is no device I/O. |
| Listening tests on professional reference material | Needs a person | Not done. Every preset and balance judgement so far is arithmetic, and the docs say so. |
| A/B against established production tools | Needs a person and licensed tools | Not done. |
| Real projects with many instruments, effects and routing | Prove here (renders) | Partly: a 16-bar piece renders six parts through the mixer; nothing with many inserts or buses. |
| CPU and memory profiling on the target Mac | Needs a Mac | Not done. The only performance facts here are allocation counters in the real-time path. |

### 2.8 The three-layer separation

| Gate | Where it can be proved | State today |
| --- | --- | --- |
| Library, sound engine and processing engine are separate layers with no upward dependency | Prove here (a dependency check) | Partly: `engine/` is split by concern and the core does not depend on the apps, but there is no automated check that the library layer cannot depend on the synthesis layer. |

## 3. What this means for the order of work

The gates this box can prove come first, because they are the ones that can be closed
honestly: measured aliasing and filter stability across sample rates, a true-peak limiter
and LUFS metering, the missing effects as real DSP with null tests, the drum library's
loading and metadata path, and the provenance register with a build check behind it. The
gates that need a Mac stay blocked until there is one, and the gates that need licensed
content or a person listening stay open and are not claimed anywhere in this repository.

A feature is not complete until it produces, processes or records real audio correctly and
passes its relevant tests. That is the acceptance rule this repository already follows for
the engines it has; this document extends it to the sound.

# Changelog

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

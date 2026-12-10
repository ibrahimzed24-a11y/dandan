# Acceptance criteria: where each one stands

The drum and bassline specification ends with a list of acceptance tests
(`docs/DRUMS_BASS_SPEC.md`, section E). This page maps each one to the code and
the test that covers it, or states plainly why it is not covered here.

"Covered" means an automated test in `tests/` fails if the behaviour breaks. It
does not mean the feature is finished: the gaps are in `docs/KNOWN_ISSUES.md`.

| # | Criterion | Status | Where |
|---|-----------|--------|-------|
| 1 | Generate a complete multi-channel drum pattern | Covered | `tests/integration/test_drums.cpp`, seven channels with per-step velocity and timing |
| 2 | Edit individual steps and velocity values | Covered | `test_drums.cpp`: steps are plain data; a test edits them and measures the change in the export |
| 3 | Genre-aware hi-hat and percussion variations | Covered | `test_drums.cpp` measures ghost notes, Euclidean hats, open hats, congas and a fill; `test_profiles.cpp` measures ambient, tech house and psytrance drum styles producing different kick and hat counts, with ambient setting no clap. The styles set numbers, not sample kits (`KNOWN_ISSUES` 54) |
| 4 | Generate a bassline in a selected key and scale | Covered | `tests/integration/test_bassline.cpp`: every note is in the key, and the octave range holds |
| 5 | Basslines that follow changing chord progressions | Covered | `test_bassline.cpp`: downbeats land on the chord root and a repeated motif re-spells itself over the new chord |
| 6 | Coordinated drums, bass and arpeggios | Covered | `tests/integration/test_groove.cpp`: one seed, one progression, all three layers at the same length, exported together |
| 7 | Regenerate one track without changing locked tracks | Covered | `test_groove.cpp`: a locked drum layer survives regeneration step for step while the bass changes; mutating one layer leaves the other two byte-identical |
| 8 | Route generated MIDI to an external instrument plugin | Not built | Needs a plugin host and a Mac. The descriptor model and the mixer graph are in place (`docs/PLUGIN_HOSTING_SPEC.md`) |
| 9 | Preview internal drum samples and bass instruments | Not built | Needs sample playback and a sound engine on a host. The sampler exists but is not wired to the drum machine |
| 10 | Export valid MIDI and preserve patterns in project save/load | Covered | `test_groove.cpp` writes a three-track file and parses it back with an independent reader; `tests/integration/test_session.cpp` covers the project round trip |

## Also tested, beyond the list

* Every new engine carries the allocation and stuck-note checks: the scheduler
  plays a compiled drum export, a generated arpeggio, a bassline and a whole
  groove with zero heap allocations and every note-on paired with a note-off.
* Determinism: the same seed reproduces the same patterns, and each layer of a
  groove has its own seed stream so regenerating one cannot disturb another.
* A rendered example exists: `genesis_render --groove` plays a generated groove
  through the built-in instrument and writes a WAV. No external renderer is
  involved.

# QA

## How to run

```sh
cmake --build build -j && cd build && ctest --output-on-failure
./build/genesis_tests              # all 133 tests
./build/genesis_tests scheduler    # one suite
```

## Test inventory (133 tests, 12 suites, 0 failures)

| Suite | Tests | Covers |
| --- | --- | --- |
| `rng` | 15 | Reproducibility, pinned known values, bounds, uniformity (60k draws per bucket), degenerate inputs, reseeding |
| `theory` | 24 | Pitch names and octaves, note-name parsing, 17 scales, aliases, degree maths, snapping, chord construction, quality classification for all 16 named qualities across 12 roots, inversions, voicing ranges, diatonic triads/sevenths in major/harmonic minor/modes/pentatonic, roman numerals, voice leading |
| `pattern` | 10 | Meter maths (4/4, 3/4, 7/8), id assignment, sorting, range queries, locking, validation of eight distinct defects, monophony |
| `json` | 9 | Scalars, nesting, number-literal round trip, 64-bit seed integrity, member order, escapes and unicode, eight malformed inputs |
| `project` | 12 | Byte-identical JSON round trip, large seed, determinism, seed sensitivity, save/load/regenerate, version refusal, foreign-file refusal, unknown-key warnings, locked-note preservation, sequence build |
| `sequence` | 10 | Pairing, ordering (note-off first), duration agreement, clipping, broken-pair detection, append, flatten, channel override, empty case |
| `scheduler` | 14 | Sample accuracy (±1 sample at 22050), every event once, note pairing, stop/seek/loop flush, tempo change, drift over 2000 blocks, active-table overflow, small buffers, pattern swap mid-playback, guards |
| `writer` | 7 | Header fields, tempo and meter meta, note round trip through an independent parser, determinism, disk write, golden file, multi-track long positions |
| `rt` | 6 | Zero heap allocations across 2000 process blocks, zero allocations in control calls, trivially copyable event types, SPSC FIFO, two-thread handoff of 200k items in order, MIDI event through the queue |
| `generators` | 21 | Melody scale compliance over 50 seeds, register, determinism, seed sensitivity, density, contours (ascending/descending/alternating), motif rhythm, humanisation, settings validation; harmony chord grid, explicit progressions, voicing/chord agreement, scale compliance, voice-leading movement, sevenths, determinism, exotic scales |
| `milestone` | 5 | The acceptance path: seed → patterns → events → `.mid` → parse back → identical bytes; save/reload/regenerate; seed and key sensitivity |

## Acceptance criteria from the blueprint (section 5) and where they stand

| Criterion | Status |
| --- | --- |
| Scale compliance | Tested: every generated note is in the key, across 50 seeds and 6 exotic scales |
| Chord correctness | Tested: voicing pitch classes equal the intended diatonic chord for every span |
| MIDI timing, no missing or duplicated events | Tested: exact event counts and monotonic sample positions over full passes |
| Note management, no stuck notes | Tested: stop, seek, loop wrap, panic and pattern swap all close sounding notes |
| Reproducibility | Tested: identical seed produces identical bytes, including after save/load |
| MIDI export preserves positions and durations | Tested through an independent parser, plus a golden byte file |
| State restoration | Tested: project reload plus regeneration reproduces the original file |
| Real-time safety | Tested: zero allocations in `process()`; bounded active-note table |
| Host synchronisation, plugin automation, sampler, UI | Not applicable yet — those layers do not exist |

## Extra verification beyond the C++ tests

* `tools/verify_midi.py` is a second, independent MIDI parser (Python, standard
  library). Given a `.mid` and the `.json` that produced it, it checks the note
  set, PPQ, tempo and that every pitch belongs to the project's key. Run against
  the demo output: all checks pass.
* The test suite has its own third parser in `tests/support/smf_parse.hpp`, used
  to read the written bytes back.
* Sanitizers: the whole suite is clean under `-fsanitize=address,undefined`
  with leak detection enabled.
* The build is warning-clean with `-Wall -Wextra -Wpedantic -Wshadow -Werror`.

## Golden files

`tests/golden/writer-golden.mid` (154 bytes) pins the exact writer output. It is
regenerated deliberately with `genesis_make_golden`; the test fails if the bytes
change, which is the point.

## Not tested, and not claimed

* Any macOS or Windows build (only Linux x86_64 has been compiled and run).
* Any DAW, host, plugin format or audio device.
* Polyphony in the melody engine, tension curves, per-note probability.
* Long-running stability beyond the block counts in the tests.

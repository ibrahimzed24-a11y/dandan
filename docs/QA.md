# QA

## How to run

```sh
cmake --build build -j && cd build && ctest --output-on-failure
./build/genesis_tests              # all 334 tests
./build/genesis_tests scheduler    # one suite
```

## Test inventory (334 tests, 30 suites, 0 failures)

| Suite | Tests | Covers |
| --- | --- | --- |
| `rng` | 15 | Reproducibility, pinned known values, bounds, uniformity (60k draws per bucket), degenerate inputs, reseeding |
| `theory` | 24 | Pitch names and octaves, note-name parsing, 18 scales, aliases, degree maths, snapping, chord construction, quality classification for all 16 named qualities across 12 roots, inversions, voicing ranges, diatonic triads/sevenths in major/harmonic minor/modes/pentatonic, roman numerals, voice leading |
| `pattern` | 10 | Meter maths (4/4, 3/4, 7/8), id assignment, sorting, range queries, locking, validation of eight distinct defects, monophony |
| `json` | 9 | Scalars, nesting, number-literal round trip, 64-bit seed integrity, member order, escapes and unicode, eight malformed inputs |
| `project` | 12 | Byte-identical JSON round trip, large seed, determinism, seed sensitivity, save/load/regenerate, version refusal, foreign-file refusal, unknown-key warnings, locked-note preservation, sequence build |
| `sequence` | 10 | Pairing, ordering (note-off first), duration agreement, clipping, broken-pair detection, append, flatten, channel override, empty case |
| `scheduler` | 17 | Sample accuracy (±1 sample at 22050), every event once, note pairing, stop/seek/loop flush, tempo change, drift over 2000 blocks, active-table overflow, small buffers, pattern swap mid-playback, guards |
| `tempo_map` | 7 | Constant map against plain tempo maths, segment integration across a tempo change, tick/sample round trip through three segments, monotonicity and continuity at a change, next-change lookup, six invalid maps, empty map behaviour |
| `writer` | 7 | Header fields, tempo and meter meta, note round trip through an independent parser, determinism, disk write, golden file, multi-track long positions |
| `rt` | 6 | Zero heap allocations across 2000 process blocks, zero allocations in control calls, trivially copyable event types, SPSC FIFO, two-thread handoff of 200k items in order, MIDI event through the queue |
| `generators` | 21 | Melody scale compliance over 50 seeds, register, determinism, seed sensitivity, density, contours (ascending/descending/alternating), motif rhythm, humanisation, settings validation; harmony chord grid, explicit progressions, voicing/chord agreement, scale compliance, voice-leading movement, sevenths, determinism, exotic scales |
| `rhythm` | 8 | Euclidean distributions against the known E(3,8)/E(5,8)/E(8,0) patterns and rotation, full-grid lane step count and placement, swing displacement of odd steps only, accents louder on beat starts, ratchet placement inside the step, polymeter lane looping on its own length, per-seed determinism and seed sensitivity, settings validation |
| `arpeggiator` | 6 | Order expansions (up, down, up-down, down-up, custom), octave expansion, division and gate arithmetic against the tick grid, probability bounds, per-chord arpeggiation agreeing with the chord in force, settings validation |
| `bassline` | 5 | Every note in the key and inside the configured register, kick avoidance (only the chord root on beats 1 and 3), density bounds, per-seed determinism, settings validation |
| `engines` | 7 | Five-engine project validity, note-on/note-off pairing across all five tracks, real `.mid` export parsed back by the independent parser (6 tracks: conductor + 5), identical bytes from the same seed, zero allocations while scheduling the full five-track sequence with no notes left held and no dropped note-offs, project round trip through JSON with identical regenerated notes |
| `intelligence` | 9 | Strong-beat non-chord tones moved to the nearest chord tone, the checker failing on a melody that disagrees (so the check is real), prepared suspensions left alone, out-of-reach notes reported rather than moved, idempotence on a second pass, a generated project that agrees with its own chords, the layer off leaving the melody byte-identical, strong-beat detection in 4/4 and 6/8, chord lookup across spans |
| `evolution` | 10 | Mutation changes unlocked notes and keeps them in key, locked notes survive 12 passes of mutation plus removal and addition, the lock can be turned off, per-seed determinism and seed sensitivity, removal and addition moving the note count the right way, the distance metric reading identical patterns as zero and a transposed one as different, a four-section evolve producing a 32-bar timeline whose sections line up, distance from the seed section growing as sections pass, settings validation, and a repeated section staying untouched |
| `modulation` | 16 | Sine shape at quarter points, bar-synced rate repeating on the bar, square producing only two levels and saw rising within a cycle, sample-and-hold deterministic per seed and holding inside a cycle, step sequences holding and wrapping and smoothing, a macro with a mapped output range, the automation track carrying valid CC values that never repeat and never go backwards, automation only added to a sequence when a CC route exists, eight invalid settings refused, and modulation being a function of the tick rather than of call order |
| `instrument` | 15 | A4 rendered and measured back at 440 Hz (±1 Hz) through the sine, saw, square and triangle oscillators; output finite and bounded for every waveform at extreme envelope settings; the step across a note boundary stays under a click threshold while the body of the note is louder; the tail decays to exact zeros with no subnormal floats; zero heap allocations inside the render loop across a full sequence; polyphony capped with oldest-voice stealing and no queued notes, note-off for an unknown note ignored, `all_notes_off` silent; envelope rising over attack and falling over release measured on the rendered samples; WAV header fields read back from disk (channels, rate, bit depth, frame count, data size); ten invalid settings refused; pitch bend retuning the note to 493.88 Hz for two semitones and clamping at the configured range; the mod wheel adding measurable vibrato and opening the filter; a cutoff jump not stepping the output; every released note gone after bend and mod wheel changes mid-note; and the filter measured to be a low-pass, which it was not until this test existed; and a quarter-duty pulse measuring 220 Hz with no DC offset after the blocker, changing shape with the duty cycle, and refusing a duty outside 0.05 to 0.95 |
| `sampler` | 10 | Equal-temperament playback rates for unison, octave up, octave down and a semitone, plus a 24 kHz recording played in a 48 kHz engine measured back at 440 Hz; a played note at the root measured at 440 Hz and an octave up at 880 Hz; a one-shot stopping at the end of the recording while the note is still held; a looped 0.25 s sample held for two seconds still at 440 Hz with no step at the loop wrap; attack rising, sustain holding and release falling to exact silence; zero heap allocations in the render loop; polyphony capped at the configured voice count with released voices stolen first; a WAV written by the engine read back sample-identical within 16-bit quantisation; a four-note sequence rendering with 4 note-ons, 4 note-offs, finite output and no subnormals; invalid samples and seven invalid settings refused |
| `midi_input` | 9 | A note-on and note-off pair up with nothing left held; a note-on with velocity zero is a note-off; retriggering a held note releases the old one first; the sustain pedal holds a released key and lifting it releases the note; a device disappearing flushes every held note and flushing twice is harmless; a channel filter ignores other channels; bend, mod wheel and aftertouch are kept as values with bend converted to semitones; a full held table drops the new note instead of forgetting an old one; a short output buffer is never overrun |
| `mixer` | 10 | Equal-power pan law at centre, in decibels on the fader and hard left and right; mute on a channel and on a bus that feeds it; solo keeping the soloed channel's path through its bus open while silencing neighbours; bus gain multiplying into the master; pre- and post-fader sends including a muted channel sending nothing; routing cycles, a channel routed to itself, dangling destinations and a send that feeds back all refused; out-of-range volume, pan, send level and insert wet refused; a full board refusing another channel; insert order, bypass and wet kept per slot |
| `plugins` | 6 | Format and architecture names parsing both ways; compatibility refused when it cannot be proven (wrong architecture with both sides named, unknown architecture, crashed scan, a failed scan's own reason kept); scan counts of usable and failed plugins; the same plugin scanned twice keeping one entry and the newer version; case-insensitive search with an instruments-only filter; a plugin with no outputs not counting as audio |
| `session` | 5 | Base64 round trip of binary bytes including NUL and 0xFF, and refusal of malformed text; the mixer restored channel for channel with identical gains and a valid graph; scanned plugins and instance state blobs restored including a crashed plugin's failure text; a project keeping its session while still generating the same music, with a second save producing identical bytes; a broken session refused with a reason and an unknown session key reported as a warning |
| `arpeggiator_steps` | 9 | As-played keeping the order the notes were given while up sorts them; triplet steps at two thirds of a straight step (24 in a 4/4 bar) and dotted at three halves, checked on note positions; a rest step silent and a tie extending the note before it; a velocity lane replacing the accent rule; a ratchet splitting a step into repeats inside it; step patterns longer than 64 refused and a tie at step 0 refused; determinism of the whole step machinery per seed; the step settings surviving a project round trip with identical bytes; the chromatic scale present, 12 degrees, and snapping as the identity over two octaves |
| `profiles` | 8 | All eight styles present once and valid, each findable by id; no two profiles carrying the same numbers under different names; applying every profile leaving key, scale, tempo, meter, seed and bar count untouched; ambient and trance generating measurably different note counts from the same seed and project (trance more than twice as many); the same profile applied twice producing identical project bytes; an impossible profile refused with a reason and leaving the project untouched; the ten drum styles present and valid, each findable by id, applying cleanly; ambient, tech house and psytrance generating measurably different kick and hat counts, with ambient setting no clap at all |
| `drums` | 13 | Grid length at 16, 32 and 64 steps with a channel per instrument; four on the floor placing a kick on every beat with accented downbeats; offbeat, half-time and double-time moving the kick where they say; a Euclidean hat spreading eight pulses evenly; ghost notes quieter than the hits around them; a polyrhythm channel keeping its own step count and repeating to fill the pattern on export; mute and solo deciding what reaches the export; the same seed producing the same pattern and a new seed changing it; a fill appearing in the last bar and invalid settings refused; the exported pattern landing on the grid and compiling to paired MIDI events with nothing left held; playing that export through the scheduler allocating nothing and leaving no note held; every drum setting surviving a project round trip and generating the same pattern afterwards; a regenerated project carrying its drum pattern on the percussion channel, unmoved by the melody settings and moved by the seed |
| `bassline` | 19 | Every type named by the specification has a name, a preset that validates and a round trip; the types produce measurably different lines (offbeat on no beat, pulsating and psytrance rolling filling every sixteenth, sub staying below MIDI 36); downbeats landing on the chord root with every other note a chord tone or a key tone; the octave range held by every type and an inverted range refused; a rest probability thinning the line; a repeated motif keeping its rhythm while following the new chord; mutation changing a repeated phrase; swing delaying exactly the off slots; a locked slot keeping its note while the rest regenerate; the arpeggiated type walking the chord upward; determinism per seed; no two notes sharing a start; the bass type and every new control surviving a project save and load with no warnings; playing a generated line through the scheduler allocating nothing and leaving nothing held |
| `groove` | 9 | A full groove generating all three layers at the same length; the layers agreeing on key, chord tones and grid; the same seed reproducing the groove exactly and a new seed changing the bass; each layer getting its own seed stream; a locked drum layer surviving regeneration untouched while the bass changes; mutating one layer leaving the other two byte-identical and staying reproducible from the groove, the layer and the offset; a full groove exporting to one valid MIDI file that parses back with the same note count; playing a full groove with zero allocations and nothing left held; impossible requests refused before generation |
| `dsp` | 22 | A peaking band measured on a rendered sine boosting its own frequency by 6 dB and leaving 50 Hz and 18 kHz alone, with the analytic response agreeing; a high-pass cutting 125 Hz by more than 35 dB while passing 8 kHz flat and sitting at -3 dB on its corner; a cascade of two low-passes twice as steep as one (-24 dB and -48 dB two octaves above the corner) with more than four stages refused; low and high shelves lifting and cutting their own end of the spectrum; an extreme setting (Q 38, +24 dB, 40 Hz) staying finite and bounded over ten seconds of noise, and out-of-band settings refused; a compressor pulling a -6 dB sine down by the 10.5 dB its 4:1 ratio over a -20 dB threshold asks for, with the gain-reduction meter agreeing, and leaving a signal under the threshold alone; a 100 ms release recovering past 60% in 100 ms; a gate opening above its threshold and closing to its range below; a limiter holding its ceiling on a sine four times over it while reporting more than 10 dB of reduction; soft and hard clippers staying under their ceiling and counting what they caught; every dynamics setting outside its range refused; a stereo delay placing its first echo exactly at its time with nothing before it and the next at half the level on 0.5 feedback; a ping-pong delay putting the first echo on the opposite side and the second back again; tempo sync landing quarter, eighth, dotted eighth and triplet on the grid; a reverb whose 3 s tail is still more than four times the energy of a 0.5 s one at 1.5 s, 60 dB down by its stated decay, with damping measurably removing energy; delay and reverb settings outside their range refused; a tremolo swinging from unity down to exactly 1 minus its depth; chorus and flanger staying finite and bounded with feedback; a phaser showing a clear notch by a frequency scan; saturation putting more than 10% of its energy into the third harmonic where a clean sine has under 1%; a 4-bit bitcrusher landing every sample on the 4-bit grid and holding samples between updates; stereo width collapsing to mono, doubling the side at width 2, inverting polarity, and the correlation meter reading +1 and -1; every effect setting outside its range refused |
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
| Real-time safety | Tested: zero allocations in `process()`; bounded active-note table; zero allocations in the instrument render loop |
| Audio output | Tested by measurement: fundamental frequency of a known note, no click at note boundaries, exact silence in the tail, no denormals, finite bounded output, allocation-free render. Not heard by ear. |
| Sample playback | Tested by measurement: interval maths, pitch read back from the rendered samples, loop wrap, one-shot end, envelope, allocation-free render. One sample at a time per voice, no multisampling, no key zones. |
| Live MIDI input | Tested by feeding raw message sequences: pairing, velocity zero, retrigger, sustain, device loss, channel filter, bend and wheel values. No OS MIDI device layer exists here, so no hardware has been touched. |
| Mixer routing | Tested on the graph: gain, pan, mute, solo, buses, sends, cycles. No audio is rendered through the mixer yet. |
| Plugin descriptor model | Tested as data: compatibility, failures, deduplication, search. No plugin has been scanned or loaded, because none exists in this environment. |
| Session persistence | Tested: mixer, plugin descriptors and instance state blobs survive a save and load, and the music regenerates identically. |
| Host synchronisation, plugin automation, plugin hosting, UI | Not applicable yet — those layers do not exist |

## Extra verification beyond the C++ tests

* `tools/verify_midi.py` is a second, independent MIDI parser (Python, standard
  library). Given a `.mid` and the `.json` that produced it, it checks the note
  set, PPQ, tempo and that every pitch belongs to the project's key. Run against
  the demo output: all checks pass.
* The test suite has its own third parser in `tests/support/smf_parse.hpp`, used
  to read the written bytes back.
* `apps/render_demo` (`genesis_render`) writes a WAV plus tonal and drum stems,
  prints its own measurements (note count, peak, RMS, peak voices, and a solo A4
  measured back through the same envelope and filter), and the file was checked
  again outside C++: header fields, peak, RMS, longest silence run and a spectral
  peak analysis whose strong partials all fall on the seven pitch classes of the
  project's key.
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
* How the instrument sounds. Spectral content and boundaries are measured; taste
  is not a test.
* Reverb, delay, oversampling, per-voice filter envelopes, multisampled or
  velocity-layered sample sets, which do not exist.
* Polyphony in the melody engine, tension curves, per-note probability.
* Long-running stability beyond the block counts in the tests.

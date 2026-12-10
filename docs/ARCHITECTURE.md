# Architecture

## The rule the whole design follows

The blueprint's central decision (section 3.2): the music engine is a library,
and both interfaces — the standalone Studio and the plugin formats — are clients
of it. Nothing in `engine/` knows about windows, buttons, audio devices or hosts.
That is why this repository can be built and tested on a machine with no DAW and
no Xcode.

## Layers and dependency graph

Arrows point at dependencies; nothing points upward.

```
                    apps/demo            (future) apps/standalone, plugins/*
                        |
                        v
  engine/project  --->  engine/melody, engine/harmony
        |                        |
        |                        v
        |                 engine/pattern, engine/music_theory
        v                        |
  engine/midi  ------------------+
        |
        v
  engine/core   (scalars, RNG, SPSC queue)
```

* `engine/core` depends on nothing but the standard library.
* `engine/music_theory` depends on `core`.
* `engine/pattern` depends on `core`.
* `engine/midi` depends on `core`, `pattern`.
* `engine/melody`, `engine/harmony` depend on `core`, `music_theory`, `pattern`.
* `engine/project` depends on all of the above and owns orchestration and files.
* No engine module includes anything from `apps/` or `tests/`.

Include paths mirror the layering (`genesis/core/...`, `genesis/theory/...`), so
an accidental upward include is visible in the first line of a file.

## Threading model

Three kinds of work, strictly separated:

1. **Preparation** (may allocate, may touch disk): building a `Project`,
   generating patterns, compiling them into a sorted `MidiSequence`, writing a
   `.mid`, saving a project. All of this happens on the caller's thread.
2. **Audio thread**: `MidiScheduler::process(frames, out, capacity)` only. It
   walks a pre-sorted event list, writes into the caller's buffer, and updates
   plain members. No allocation, no locks, no I/O, no unbounded loops. The
   active-note table is a fixed array (`kMaxActiveNotes = 512`), so even the
   pathological case has a bounded cost.
3. **Handoff**: `set_events()` publishes a new event buffer through an atomic
   index swap (double buffering). The audio thread picks the swap up at a block
   boundary, repositions its cursor and closes any note that was sounding from
   the previous pattern. The publisher waits for `publish_ready()` before
   overwriting the buffer the audio thread is still reading.

A bounded lock-free SPSC queue (`genesis/core/spsc_queue.hpp`) is provided for
the next stage (streaming generation output into the audio thread); it is tested
with a two-thread stress test but is not on the critical path yet.

## Time model

* Musical time is integer **ticks** at the project's PPQ (960 by default).
* Audio time is absolute **samples** from the start of the session.
* The scheduler keeps a reference pair (tick, sample) and recomputes the current
  tick from the absolute sample count each block, instead of accumulating a
  per-block delta. That removes drift: a test runs 2000 blocks and requires the
  position to be within one tick of the exact value.
* Tempo, sample-rate and PPQ changes re-anchor the reference pair at the current
  position, so changing tempo does not make the transport jump.
* Note-off sorts before note-on at the same tick, so a repeated note at the same
  position retriggers instead of being swallowed.

## Determinism

* One seeded generator per engine stream: melody uses `seed`, harmony uses
  `seed ^ 0x9E3779B97F4A7C15`. Changing melody settings therefore cannot change
  the chords, which a test checks.
* The RNG is xoshiro256** seeded through splitmix64: fixed-width integer
  arithmetic only, so the same seed gives the same stream on every platform and
  build type. Known values are pinned in `tests/unit/test_rng.cpp`.
* Generators work in scale-degree space. Scale compliance is structural rather
  than a filter applied afterwards.

## Error handling

* No exceptions cross the engine boundary in the hot path. Functions that can
  fail return `bool` and fill a `std::string* error`; the audio path returns
  counts and statistics instead.
* Invalid configuration is rejected at construction: `make_scale()` throws
  `std::invalid_argument` for malformed degrees so an invalid scale cannot
  exist at run time; `validate()` on settings, patterns and sequences reports
  problems before anything is exported.
* A project file from a newer version is refused with an explicit message rather
  than partially loaded. Unknown keys are reported to the caller as warnings.

## What is not here yet, and why

The UI and plugin layers need macOS with Xcode, which the current environment
does not have. Building them anyway would mean shipping code that has never been
compiled, which the blueprint forbids (section 2, principles 10 and 11). The
engine is written so those layers can be added without changing the music code.

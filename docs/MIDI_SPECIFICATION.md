# MIDI specification (as implemented)

## Event model

Every event carries: type, musical tick, absolute sample position (filled in at
playback), channel, note, velocity, duration (note-on only), track id, a priority
byte and a pair id. `MidiEvent` is trivially copyable so it can cross a queue or
sit in a ring buffer without construction cost.

Ordering at the same tick is fixed and total: note-off (priority 0) before
note-on (priority 1) before controllers (priority 2), then track, note, pair id.
That is what makes a repeated note at the same tick retrigger instead of being
swallowed by its own note-off.

## Pairing

`compile_pattern()` emits, for each note, a note-on and a note-off sharing one
`pair_id`. `MidiSequence::validate()` proves the invariants:

* every note-on has exactly one note-off with the same pair id, pitch and channel;
* the note-off is at or after the note-on;
* `note_off.tick - note_on.tick == note_on.duration`;
* no orphan note-offs, no duplicate pair ids;
* no note-on with a non-positive duration.

The scheduler additionally refuses to emit a note-off whose pair is not sounding
and refuses to start a note it could not track, so a stuck note cannot be
produced even by a malformed sequence.

## Playback semantics

| Action | Behaviour |
| --- | --- |
| `play(from)` | Anchors the position at `from`, closes anything still sounding, starts walking the event list. |
| `stop()` | Position stays where it is; the next `process()` emits note-offs for every sounding note at frame 0. |
| `seek(tick)` | Same flush, then continues from `tick`. Notes whose start was skipped are not retriggered; their note-offs are suppressed as unmatched. |
| `set_loop(true, start, end)` | At the loop end, sounding notes are closed at that frame, the position jumps to `start`, and the cursor resets. Notes crossing the boundary are therefore never left hanging. |
| `panic()` | Closes every sounding note on the next block. |
| `set_events()` | Published from another thread, picked up at a block boundary: old notes closed, cursor repositioned, new events from the current position. |
| tempo change | Re-anchors (tick, sample) at the current position, so the transport does not jump. |

Capacity limits are explicit: the active-note table holds 512 notes; beyond that
note-ons are dropped and counted rather than left untracked. Output events that
do not fit the caller's buffer are dropped and counted. Both counters are in
`MidiScheduler::Stats`.

## File format

Standard MIDI File, format 1:

* `MThd`: format 1, track count = 1 + number of tracks, division = project PPQ.
* Track 0 (conductor): track name, time signature (`FF 58 04 nn dd 24 08`),
  tempo (`FF 51 03 tttttt`, microseconds per quarter, rounded), end of track.
* Tracks 1..n: track name, then the compiled events with delta times as
  variable-length quantities, then end of track.
* Note-offs are written as explicit `0x8n` messages (not velocity-0 note-ons).
* No copyright, marker or timestamp meta events: output is byte-identical for
  identical input, which the golden-file test relies on.

# The audio core

`core.mjs` is the only implementation of the sound. Two callers use it:

- `worklet.mjs`, the AudioWorklet that plays the timeline. It owns the clock: a frame
  counter that moves only by the number of frames the device asks for. The UI asks where
  playback is; it never tells the audio where to be.
- `renderOffline()`, the mixdown. Same engine, same compiled schedule, no clock at all.

Because both call the same renderer with the same schedule, the export is what was heard
rather than a second interpretation of it. `test/core.test.mjs` holds that claim to account.

## What the tests pin

- A note lands on the exact sample the tempo says, and a tempo change moves only the notes
  after it.
- Seeking during playback produces sample-identical output to playing through to that
  point, including the release tails of notes that ended just before the seek.
- A tempo change during playback hands over without a seam: the block before the change
  comes from the old schedule, everything after from the new one, and the join is exact.
- Mute and solo, the click, the 16-bit WAV header, and the master ceiling.

## The schedule

`compileProject()` turns the plain-JSON project into absolute sample positions. Editing code
touches the project; the audio thread only ever sees a compiled schedule, swapped whole.

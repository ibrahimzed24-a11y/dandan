GENESIS — GENERATIVE DRUM MACHINE & BASSLINE ENGINE

Implement two professional, independent but interconnected music-generation engines: a Generative Drum Machine and a Generative Bassline Engine.

Both engines must integrate with the shared Music Intelligence Layer, Tempo Engine, Key & Scale Engine, Chord Progression Engine, MIDI Engine, Sound Engine and Arrangement Timeline.

A. GENERATIVE DRUM MACHINE

Drum Instrument Channels

Provide independent sequencer channels for:

* Kick
* Snare
* Clap
* Closed Hi-Hat
* Open Hi-Hat
* Ride
* Crash
* Shaker
* Toms
* Congas and Bongos
* Percussion
* User-loaded samples
* Additional user-defined drum channels

Sequencer

* 16, 32 and 64-step patterns.
* Adjustable pattern length and resolution.
* Per-step velocity, probability and timing offset.
* Swing and groove templates.
* Accents, ghost notes, rests and ratchets.
* Step repetition and fills.
* Independent channel mute and solo.
* Pattern chaining and variations.
* MIDI output and internal sample playback.
* MIDI note mapping and user-configurable drum assignments.

Generative Rhythm Intelligence

Generate coherent, editable drum patterns using:

* Four-on-the-floor rhythms.
* Broken beats.
* Syncopated rhythms.
* Offbeat patterns.
* Half-time and double-time variations.
* Polyrhythms and Euclidean rhythms.
* Groove-aware hi-hat patterns.
* Ghost notes and dynamic accents.
* Fills and transitions.
* Controlled variation and deterministic random seeds.

Genre Profiles

Provide editable profiles for:

* Progressive House
* Melodic Techno
* Organic House
* Deep House
* Tech House
* Trance
* Psytrance
* Downtempo
* Ambient
* Experimental Electronic

Profiles must influence actual rhythmic behavior, density, swing, accents, kick placement, percussion and pattern evolution.

Drum Sample Engine

* Import WAV and AIFF samples.
* Preview and audition samples.
* Assign samples to drum channels.
* Sample start/end and trimming.
* Pitch, gain, pan and envelope controls.
* Reverse playback.
* Choke groups.
* Velocity layers and sample variation.
* Save and recall kits.
* Support user-created kits and factory demonstration kits with properly licensed original content.

B. GENERATIVE BASSLINE ENGINE

Bassline Types

Generate:

* Sub Bass
* Deep Bass
* Rolling Bass
* Offbeat Bass
* Pulsating Bass
* Syncopated Bass
* Acid-style Bass
* Melodic Bass
* Arpeggiated Bass
* Psytrance Rolling Bass

Musical Intelligence

* Root note and scale awareness.
* Chord progression synchronization.
* Chord-tone targeting.
* Scale-aware passing notes.
* Voice-leading awareness.
* Harmonic tension and resolution.
* Octave control.
* Rhythmic variation.
* Motif repetition and development.
* Controlled mutation.
* Deterministic generation seeds.

Bassline Controls

* Note density.
* Pattern length: 1–32 bars.
* Note duration and gate.
* Velocity.
* Octave range.
* Syncopation.
* Swing and groove.
* Rhythmic divisions.
* Passing-note probability.
* Rest probability.
* Accent patterns.
* Phrase variation.
* Lock and mutate individual notes or sections.

Bass Sound Integration

* Route bass MIDI to internal synthesizers or external hosted instruments.
* Include dedicated bass presets and sound-design starting points.
* Support monophonic and configurable polyphonic modes.
* Support glide/portamento, legato and note priority where applicable.
* Allow MIDI export and direct Piano Roll editing.

C. SHARED GROOVE & ARRANGEMENT INTELLIGENCE

All generators must share:

* Project BPM.
* Time signature.
* Transport position.
* Key and scale.
* Chord progression.
* Musical grid.
* Groove and swing settings.
* Arrangement sections.

Implement a Full Groove Generator that can create coordinated drum, bass and melodic patterns.

The user must also be able to generate or regenerate individual elements without changing locked tracks.

Provide:

* Generate Drums.
* Generate Bassline.
* Generate Arpeggio.
* Generate Full Groove.
* Regenerate Selected Track.
* Mutate Selected Pattern.
* Lock Track / Pattern / Bar / Step.
* A/B comparison.
* Deterministic seeds.

D. OUTPUT & EDITING

* Every generated pattern must remain editable.
* Export standard MIDI files.
* Route MIDI to internal instruments and external plugins.
* Support audio preview and recording.
* Support sample-based drum playback.
* Synchronize all generators with the Arrangement Timeline.
* Preserve patterns, samples, parameters and routing in saved projects.

E. ACCEPTANCE TESTS

1. Generate a complete multi-channel drum pattern.
2. Edit individual steps and velocity values.
3. Generate genre-aware hi-hat and percussion variations.
4. Generate a bassline in a selected key and scale.
5. Generate basslines that follow changing chord progressions.
6. Generate coordinated drums, bass and arpeggios.
7. Regenerate one track without changing locked tracks.
8. Route generated MIDI to an external instrument plugin.
9. Preview internal drum samples and bass instruments.
10. Export valid MIDI and preserve all patterns in project save/load tests.

No mock generators, static patterns disguised as AI, or random notes without musical constraints. Implement deterministic, testable generation algorithms with editable user controls.

I want us to start a new project on the side : lets call it dandan : Generative Music Engine: Full Product Blueprint

We’re building an advanced generative music-production platform, not simply a Rhythmizer clone.

The central product idea is:

A musical intelligence engine that generates, transforms, performs, and evolves musical ideas in real time, while giving the producer complete creative control.

The product will have two interfaces sharing one underlying music engine:

* Standalone Studio: A complete desktop application for creating, editing, arranging, and exporting generative musical performances.
* Plugin Studio: A collection of DAW-compatible plugin formats using the same engine, synchronized to the host’s tempo, transport, timeline, and MIDI environment.

The important architectural decision is to build the music engine first and treat both interfaces as clients of that engine. This avoids developing two separate products that eventually disagree with each other. Humans already have enough ways to create technical debt.

Working product name: GENESIS. This is a temporary codename, not a cleared commercial brand.

1. Product specification (PRD)

1.1 Product identity and positioning

GENESIS

Generative Music Intelligence

Create less from scratch. Discover more than you imagined.

Product category: Generative MIDI instrument, intelligent sequencer and standalone music creation environment.

Target users:

* Electronic music producers.
* Progressive house and melodic techno producers.
* Trance and psytrance producers.
* Ambient and cinematic composers.
* Experimental electronic musicians.
* Sound designers and MIDI creators.

The product should compete in the creative workflow category occupied by products such as:

* Futurephonic Rhythmizer 5
* HY-SeqCollection
* Audiomodern Riffer
* Xfer Cthulhu
* Scaler 3
* InstaComposer

The reference product already demonstrates a useful feature set: scale-aware generation, evolving melodies, polyphonic transformations, groove presets, sampling, MIDI export and integrated instrument routing. Our differentiation should be the deeper interaction between musical engines, not simply having more knobs. Futurephonic

1.2 Core user experience

The main workflow:

* Set musical context
    Select BPM, key, scale, time signature and musical style.
* Choose an engine
    Melody, Harmony, Rhythm, Arpeggio, Bassline or Evolution.
* Generate musical material
    Generate one pattern or combine multiple engines.
* Control the result
    Adjust notes, probability, groove, velocity, timing, density and complexity.
* Evolve the composition
    Mutate, repeat, regenerate, layer and arrange patterns.
* Perform or export
    Play through a built-in instrument, send MIDI to another instrument, or export MIDI into a DAW.

1.3 The eight music engines

These are the functional specifications, not eight unrelated screens.

ENGINE 01 · MELODY

Core

Capabilities:

* Monophonic and polyphonic generation.
* Note density and melodic range.
* Ascending, descending, alternating and random contours.
* Stepwise movement and interval jumps.
* Repetition and motif development.
* Phrase lengths: 1, 2, 4, 8 and 16 bars.
* Rhythmic and pitch variation.
* Musical tension and resolution.
* Humanization and controlled imperfections.
* Motif preservation during regeneration.

ENGINE 02 · HARMONY

* Chord progression generation.
* Major, minor, modes and exotic scales.
* Triads, seventh, ninth, eleventh and extended chords.
* Chord inversions and voice leading.
* Chord progression probability.
* Tension and resolution controls.
* Parallel and contrary voice movement.
* Randomized chord voicings.
* Scale-aware harmonic transformations.

ENGINE 03 · RHYTHM

* 16/32/64-step sequencing.
* Euclidean rhythm generator.
* Polyrhythmic sequencing.
* Independent step lengths.
* Swing and groove.
* Probability per step.
* Ratchets and note repeats.
* Ghost notes and accents.
* Syncopation.
* Multiple rhythmic lanes.

ENGINE 04 · ARPEGGIATOR

* Up, down, up/down and random modes.
* Chord-triggered arpeggiation.
* Custom note ordering.
* Octave range.
* Gate length.
* Note division.
* Velocity patterns.
* Interval transformations.
* Polyphonic stacking.

ENGINE 05 · BASSLINE

* Root-note-based bass generation.
* Scale-aware melodic basslines.
* Offbeat and syncopated patterns.
* Sub-bass and mid-bass MIDI patterns.
* Kick-aware rhythmic avoidance rules.
* Octave and interval variation.
* Bass groove presets.

ENGINE 06 · EVOLUTION

* Continuous pattern mutation.
* Probability-controlled regeneration.
* Pattern evolution over time.
* Multiple mutation algorithms.
* Lockable musical elements.
* A/B pattern comparison.
* Deterministic random seeds.
* Section-based evolution.
* Controlled randomness from subtle to experimental.

ENGINE 07 · MODULATION

* LFO generators.
* Step modulation.
* Random modulation.
* Macro controls.
* MIDI CC output.
* Modulation routing.
* Rate synchronization.
* Parameter automation.

ENGINE 08 · SAMPLER

* 128 sample cells.
* WAV and AIFF import.
* Transient detection.
* Automatic loop slicing.
* Manual slice editing.
* Reverse playback.
* Pitch and gain controls.
* Pan and sample probability.
* Per-cell sequencing.
* MIDI-triggered sample playback.

1.4 The signature feature: Musical Intelligence Layer

This is where I would put the most development effort.

Instead of eight engines generating patterns independently, a central system understands their musical relationships.

For example:

* The Harmony Engine generates a four-bar progression.
* The Melody Engine creates a motif that follows the chord changes.
* The Bassline Engine follows the chord roots while maintaining rhythmic independence.
* The Rhythm Engine introduces syncopation without destroying the groove.
* The Evolution Engine creates variations while preserving selected motifs.

The system should understand:

Musical relationship	Required behavior
Melody vs harmony	Resolve notes against active chords
Bass vs harmony	Prioritize chord roots and selected passing notes
Bass vs rhythm	Respect kick-related rhythmic constraints
Melody vs bass	Avoid unnecessary register conflicts
Rhythm vs groove	Maintain a coherent rhythmic identity
Evolution vs composition	Preserve locked notes and motifs
Modulation vs arrangement	Change parameters according to musical sections

Important: This is rule-based musical intelligence, not mandatory generative AI. It should work offline, instantly, and predictably.

1.5 Advanced composition controls

Every generator should expose a common set of controls where applicable:

Control	Purpose
Complexity	Musical information density
Variation	How much the pattern changes
Probability	Likelihood of an event occurring
Density	Number of musical events
Humanization	Timing and velocity imperfections
Tension	Harmonic and melodic instability
Groove	Rhythmic character
Motif Lock	Preserve important musical material
Mutation	Controlled transformation
Seed	Reproduce a generated result

All controls must have audible or visible consequences. No decorative knobs.

2. Application and interface specification

2.1 Standalone Studio

The standalone application should be a self-contained creative environment, not a full multitrack DAW replacement.

Main screens:

* Home / Project Browser.
* Generative Studio.
* Piano Roll.
* Pattern Sequencer.
* Arrangement Timeline.
* Harmony Editor.
* Modulation Matrix.
* Sample Editor.
* Preset Browser.
* Settings and MIDI Routing.

Standalone-specific capabilities:

* Audio device selection.
* Audio input/output.
* MIDI input/output.
* Built-in synthesizer or sample instrument.
* Virtual MIDI routing where supported.
* Audio recording and bounce.
* MIDI file export.
* Project save and restore.
* Multiple pattern tracks.

A basic built-in synthesizer is necessary so users can hear generated notes without installing another product.

2.2 Plugin Studio

The plugin should expose the core generation engines inside the DAW.

Required behavior:

* Follow host BPM.
* Follow host play, stop and transport.
* Follow host timeline position.
* Follow host time signature.
* Generate MIDI in real time.
* Accept incoming MIDI notes and chords.
* Support MIDI output.
* Expose automatable parameters.
* Save complete state in the DAW project.
* Restore pattern and preset states.
* Export or drag MIDI where the host permits it.

The plugin must never depend on the standalone application being open.

2.3 Interface design system

Visual direction:

* Dark graphite interface.
* High-contrast piano roll.
* Subtle violet and amber accents.
* Clear waveform and MIDI visualization.
* Responsive panel layout.
* Resizable windows.
* Scalable typography.
* Smooth but restrained animations.
* Keyboard and mouse accessibility.

Avoid copying Rhythmizer’s visual layout, terminology, branding, presets or artwork.

3. Technical architecture

3.1 Recommended technology stack

My recommendation is C++20 + iPlug2 + a framework-independent music engine.

There is a reason for this choice: commercial distribution and licensing.

JUCE is excellent and widely used, but its current framework modules are dual-licensed under AGPLv3 and commercial terms. A closed-source commercial product needs an appropriate commercial JUCE license unless it complies with the AGPL. GitHub

iPlug2 provides a more attractive initial route for a budget-conscious commercial product. Its repository describes a permissive zlib-like license and support for standalone applications, VST3, AU and CLAP, among other formats. Its third-party dependencies still need individual license audits. GitHub +1

Proposed development stack

Layer	Technology
Core language	C++20
Plugin/application framework	iPlug2
Build system	CMake
UI rendering	iGraphics / NanoVG
MIDI processing	Custom C++
Audio DSP	Custom DSP + suitable libraries
Audio I/O	iPlug2 supported backends
Sample engine	Custom sample playback
State serialization	JSON + binary assets
Testing	Catch2 or GoogleTest
CI	GitHub Actions
Installer	Native platform packaging
Documentation	Markdown

Official technical references:

* iPlug2 source repository￼
* iPlug2 project template￼
* Steinberg VST3 SDK￼
* CLAP SDK and specification￼

VST3 has an MIT-licensed SDK from version 3.8, with commercial distribution permitted under its terms. VST 3 Developer Portal +1

3.2 System architecture

flowchart TB
    UI["Shared UI Components"]
    ST["Standalone Application"]
    PL["Plugin Adapters"]
    CORE["GENESIS Core Engine"]
    ST --&gt; CORE
    PL --&gt; CORE
    UI --&gt; ST
    UI --&gt; PL
    CORE --&gt; MUS["Musical Intelligence"]
    CORE --&gt; ENG["Generation Engines"]
    CORE --&gt; MIDI["MIDI Event Engine"]
    CORE --&gt; PAT["Pattern and Arrangement"]
    CORE --&gt; MOD["Modulation Engine"]
    CORE --&gt; SAMP["Sampler and Audio"]
    MUS --&gt; ENG
    ENG --&gt; MIDI
    PAT --&gt; ENG
    MOD --&gt; MIDI
    SAMP --&gt; MIDI
    MIDI --&gt; HOST["DAW MIDI Output"]
    MIDI --&gt; OUT["Standalone MIDI Output"]
    SAMP --&gt; AUDIO["Audio Output"]

3.3 Codebase organization

The agent must create a modular repository:

GENESIS/
│
├── CMakeLists.txt
├── README.md
├── LICENSES/
│
├── apps/
│   └── standalone/
│
├── plugins/
│   ├── vst3/
│   ├── audio_unit/
│   └── clap/
│
├── shared/
│   ├── ui/
│   ├── themes/
│   ├── controls/
│   └── visualization/
│
├── engine/
│   ├── core/
│   ├── music_theory/
│   ├── intelligence/
│   ├── melody/
│   ├── harmony/
│   ├── rhythm/
│   ├── arpeggiator/
│   ├── bassline/
│   ├── evolution/
│   ├── modulation/
│   ├── sampler/
│   ├── midi/
│   ├── arrangement/
│   ├── audio/
│   ├── presets/
│   └── project/
│
├── infrastructure/
│   ├── audio_io/
│   ├── midi_io/
│   ├── serialization/
│   └── platform/
│
├── tests/
│   ├── unit/
│   ├── integration/
│   ├── audio/
│   ├── midi/
│   └── regression/
│
├── assets/
│   ├── presets/
│   ├── samples/
│   └── factory_content/
│
└── docs/
    ├── PRD.md
    ├── ARCHITECTURE.md
    ├── API.md
    ├── ROADMAP.md
    ├── QA.md
    └── SECURITY_AND_LICENSES.md

3.4 Critical audio-engine rules

These are non-negotiable.

Real-time audio thread:

* No memory allocation.
* No blocking mutexes.
* No file access.
* No network access.
* No unpredictable computation.
* No UI rendering.
* No blocking communication with the generation engines.

The generation engines should prepare events outside the real-time callback and transfer scheduled MIDI events using a bounded, thread-safe mechanism such as a lock-free single-producer/single-consumer queue where appropriate.

Use sample-accurate event scheduling, proper note-on/note-off pairing and reliable transport handling.

Timing architecture:

Every generated event must contain:

* MIDI channel.
* Note number.
* Velocity.
* Duration.
* Musical tick position.
* Absolute sample position.
* Event type.
* Pattern/track identifier.

Use an internal high-resolution musical clock, with host transport information taking precedence inside plugins.

Randomness architecture:

Use seeded random number generators.

The same seed and settings must reproduce the same pattern, except when an explicitly configured time-dependent evolution mode is enabled.

4. Development roadmap

This is where I want to be strict. Advanced product ambition does not mean building all eight engines simultaneously and producing eight half-working modules.

We build a working commercial foundation first.

4.1 Phased implementation plan

* Technical validation
    Foundation and feasibility
    * Verify iPlug2 build environment.
    * Build a standalone application.
    * Build a VST3 MIDI generator.
    * Verify MIDI input/output.
    * Verify host tempo and transport synchronization.
    * Confirm closed-source commercial licensing.
    Deliverable: Working technical prototype.
* Core music engine
    The foundation of the entire product
    * Music theory library.
    * Scale and key system.
    * MIDI event scheduler.
    * Pattern data model.
    * Seeded randomization.
    * MIDI export.
    * Project serialization.
    Deliverable: Functional headless music engine with automated tests.
* First playable engines
    * Melody generator.
    * Harmony generator.
    * Arpeggiator.
    * Rhythm sequencer.
    * Bassline generator.
    * Musical Intelligence Layer.
    Deliverable: Generate complete musical patterns and hear them through external instruments.
* Generative intelligence
    * Pattern evolution.
    * Mutation algorithms.
    * Lockable notes and motifs.
    * Inter-engine communication.
    * Complexity and tension controls.
    * Deterministic generation.
    Deliverable: Advanced generative composition engine.
* Standalone Studio
    * Main application interface.
    * Piano roll.
    * Sequencer.
    * Arrangement timeline.
    * Built-in instrument.
    * Preset browser.
    * Audio/MIDI routing.
    Deliverable: Independent music-production application.
* Plugin ecosystem
    * VST3.
    * AU.
    * CLAP.
    * Host automation.
    * Plugin state persistence.
    * MIDI routing and host compatibility.
    Deliverable: DAW-integrated product.
* Advanced audio and modulation
    * 128-cell sampler.
    * Transient slicing.
    * Sample playback engine.
    * LFOs and modulation matrix.
    * MIDI CC output.
    * Advanced sound manipulation.
    Deliverable: Complete advanced creative environment.
* Commercial release
    * Factory presets.
    * Installer and uninstaller.
    * Code signing and notarization.
    * Product documentation.
    * Demo mode.
    * License activation.
    * Crash reporting with privacy controls.
    * Compatibility testing.
    Deliverable: Commercially distributable product.

Realistic delivery estimates

These are planning estimates for one experienced developer or a capable AI-assisted development workflow, not promises.

Milestone	Estimated effort
Technical prototype	3–7 days
Core engine	2–4 weeks
Initial generators	2–4 weeks
Evolution intelligence	2–3 weeks
Standalone application	3–5 weeks
Plugin integration	2–4 weeks
Advanced sampler/modulation	3–5 weeks
QA and release preparation	2–4 weeks

A first functional product could take approximately 8–12 weeks with disciplined scope and a productive developer. A mature eight-engine commercial product is more realistically a multi-month project.

4.2 Minimum commercial release vs advanced release

Capability	First commercial release	Advanced edition
Melody	Full	Advanced
Harmony	Full	Advanced
Rhythm	Full	Advanced
Arpeggiator	Full	Advanced
Bassline	Full	Advanced
Evolution	Basic	Full
Musical Intelligence	Core	Deep
Piano roll	Full	Full
Arrangement	Basic	Advanced
Sampler	Basic	128 cells
Modulation	Basic	Full matrix
Standalone	Yes	Yes
VST3/AU	Yes	Yes
CLAP	Target	Yes
Presets	Factory bank	Expanded library

I would not delay selling the first edition until every advanced feature is finished.

5. Quality assurance and acceptance criteria

The product is not finished because the application opens and the interface looks expensive.

The following tests define whether it actually works.

Test	Acceptance requirement
Scale compliance	All locked notes belong to selected scale
Chord correctness	Generated voicings match their intended chord
MIDI timing	No unexplained missing or duplicated events
Note management	No stuck notes during stop, reset or regeneration
Reproducibility	Same seed/settings reproduce identical patterns
Host synchronization	Correct tempo and transport following
MIDI export	Exported file preserves note positions and durations
State restoration	Project reload restores generation state
Plugin automation	Host automation changes the actual parameter
Audio stability	No real-time thread blocking or avoidable glitches
Sampler	No crashes on supported file imports
UI	No broken controls, clipped panels or inaccessible functions

Required automated testing

* Unit tests for all music theory functions.
* Property-based tests for MIDI generation.
* Integration tests between engines.
* Golden-file MIDI regression tests.
* Real-time stress tests.
* Sample playback and slicing tests.
* Project save/load round-trip tests.
* Plugin host compatibility tests.
* Memory leak and sanitizer tests.

Supported platform strategy

Initial development machine

macOS

Intel x86_64

Memory

16 GB

Development target

macOS 15

Commercial release targets

* macOS Intel and Apple Silicon.
* Windows 10/11 x64.
* AU, VST3 and CLAP where supported.
* Standalone desktop builds.

Start with native Intel macOS builds, then use Windows and Apple Silicon CI runners for cross-platform builds. Your existing Mac is suitable for the initial work, but it should not be treated as proof of compatibility with all target architectures.

6. Commercial product strategy

I recommend a perpetual-license model initially. Subscription billing adds operational complexity without improving the core musical experience.

Proposed editions:

ENTRY

GENESIS Essential

$29

* Core melody and harmony.
* Rhythm and arpeggiator.
* Basic MIDI export.
* Essential presets.

RECOMMENDED

GENESIS Professional

$59

* All core engines.
* Standalone and plugin editions.
* Advanced evolution.
* Musical Intelligence.
* Advanced sequencing.
* Full preset browser.

PREMIUM

GENESIS Ultimate

$89

* Everything in Professional.
* Advanced sampler.
* Full modulation matrix.
* Extended factory content.
* Advanced arrangement tools.

Illustrative launch pricing, subject to market validation. No validated demand or conversion rates are assumed.

Potential future revenue:

* Additional preset libraries.
* Genre-specific MIDI packs.
* Sound and sample expansions.
* Premium evolution algorithms.
* Paid major-version upgrades.

The initial product must not depend on online services, subscriptions or AI APIs to generate music.

7. Master AI Developer Agent SOP

This is the main implementation instruction. It is designed to be handed to an autonomous software-development agent working against a Git repository.

The agent should behave like a senior audio-software engineering team, not a code generator that creates 40 files and announces victory.

Ready to copy into your development agent

MASTER SOP: GENESIS — ADVANCED GENERATIVE MUSIC PRODUCTION PLATFORM

ROLE

You are the Principal Software Architect, Senior C++ Audio Engineer, DSP Engineer, MIDI Systems Engineer, Music Theory Engineer, UI/UX Designer, QA Engineer, Build Engineer, and Technical Product Manager responsible for developing GENESIS.

Your assignment is to build a commercially distributable, professional generative music-production platform.

You are responsible for the actual implementation, integration, testing, documentation, and verification of the software.

You are NOT being asked to produce a concept, mockup, static interface, prototype presentation, or architectural proposal without working software.

You must build the actual product.

⸻

1. PRODUCT VISION

Product name: GENESIS

Category: Advanced Generative Music Production Software.

Product formats:

* Standalone desktop application.
* VST3 plugin.
* Audio Unit plugin.
* CLAP plugin.

Primary platforms:

* macOS Intel.
* macOS Apple Silicon.
* Windows x64.

Core proposition:

GENESIS is an advanced musical generation and composition engine capable of creating, transforming, combining, sequencing, performing, and evolving musical ideas through intelligent rule-based algorithms.

It must provide professional control over:

* Melody.
* Harmony.
* Chords.
* Rhythm.
* Arpeggiation.
* Basslines.
* Musical evolution.
* Modulation.
* MIDI performance.
* Audio sampling.

All essential generation functionality must work locally without an internet connection or paid AI API.

The product must have its own independent architecture, visual identity, code, musical algorithms, presets, and intellectual property.

Use Rhythmizer 5 only as a functional market reference. Do not reproduce its proprietary source code, visual identity, artwork, presets, or distinctive interface.

⸻

2. NON-NEGOTIABLE DEVELOPMENT PRINCIPLES

1. Build working software, not simulated functionality.
2. Use modular, maintainable C++ architecture.
3. Keep the core music engine independent of the user interface.
4. Share the same core engine between standalone and plugin builds.
5. Use deterministic generation where reproducibility is expected.
6. Maintain real-time audio safety.
7. Never block the audio thread.
8. Never perform disk operations, network requests, or dynamic memory allocation inside the real-time processing callback.
9. Do not use placeholder buttons for advertised features.
10. Do not silently omit failed functionality.
11. Do not claim that something works without testing it.
12. Do not replace native music processing with a web application.
13. Do not require cloud AI services.
14. Do not introduce paid dependencies without explicit approval.
15. Do not commit secrets, personal data, or proprietary third-party assets.
16. Preserve all working functionality when adding new features.

Before implementation, inspect the existing repository, development environment, compiler, SDKs, dependencies, and build system.

Do not overwrite existing projects or delete existing files without inspecting their purpose.

⸻

3. TECHNOLOGY STACK

Preferred architecture:

* C++20.
* iPlug2.
* CMake.
* iGraphics / NanoVG.
* Custom MIDI engine.
* Custom music theory engine.
* Custom generation algorithms.
* JSON project serialization.
* Binary sample storage where appropriate.
* Catch2 or GoogleTest.
* GitHub Actions.

Evaluate the exact versions and licenses before adopting dependencies.

iPlug2 is the preferred framework because it supports standalone and multiple plugin formats under a permissive license.

JUCE may be evaluated as an alternative, but do not adopt it for a closed-source commercial product without confirming the applicable licensing requirements and obtaining approval for any commercial license purchase.

Review the VST3 SDK, CLAP specification, iPlug2 license, and all bundled dependency licenses.

Create:
LICENSES/THIRD_PARTY_NOTICES.md

Do not begin commercial packaging until licensing has been reviewed.

⸻

4. SOFTWARE ARCHITECTURE

Create the following modular structure:

GENESIS/

* apps/standalone/
* plugins/vst3/
* plugins/audio_unit/
* plugins/clap/
* shared/ui/
* shared/controls/
* shared/visualization/
* engine/core/
* engine/music_theory/
* engine/intelligence/
* engine/melody/
* engine/harmony/
* engine/rhythm/
* engine/arpeggiator/
* engine/bassline/
* engine/evolution/
* engine/modulation/
* engine/sampler/
* engine/midi/
* engine/arrangement/
* engine/audio/
* engine/presets/
* engine/project/
* infrastructure/audio_io/
* infrastructure/midi_io/
* infrastructure/serialization/
* infrastructure/platform/
* tests/unit/
* tests/integration/
* tests/audio/
* tests/midi/
* tests/regression/
* assets/presets/
* assets/samples/
* docs/

Create a documented dependency graph.

Keep UI, framework adapters, and core generation algorithms separated.

The core engine must be independently testable without launching the application or loading a plugin.

⸻

5. THE EIGHT GENERATION ENGINES

ENGINE 01: MELODY GENERATOR

Implement:

* Monophonic generation.
* Polyphonic generation.
* Scale-aware note selection.
* Adjustable pitch range.
* Note density.
* Melodic contour.
* Ascending and descending phrases.
* Alternating and random direction.
* Stepwise motion.
* Interval jumps.
* Repetition.
* Motif development.
* Rhythmic variation.
* Phrase lengths of 1, 2, 4, 8 and 16 bars.
* Note probability.
* Humanization.
* Tension and resolution.
* Seeded randomization.
* Motif locking.

Users must be able to generate, regenerate, edit, and preserve selected notes.

ENGINE 02: HARMONY GENERATOR

Implement:

* Major and minor scales.
* Modal scales.
* Pentatonic scales.
* Harmonic and melodic minor.
* Exotic scales.
* Custom scales.
* Triads.
* Seventh chords.
* Ninth chords.
* Extended harmonies.
* Chord inversions.
* Chord voicings.
* Voice leading.
* Chord progressions.
* Chord probability.
* Harmonic tension.
* Harmonic resolution.
* Randomized progressions.

Validate generated chord structures using music-theory tests.

ENGINE 03: RHYTHM GENERATOR

Implement:

* 16, 32 and 64-step patterns.
* Independent sequence lengths.
* Euclidean rhythm generation.
* Polyrhythms.
* Polymeters.
* Swing.
* Groove.
* Syncopation.
* Step probability.
* Ratchets.
* Repeated notes.
* Ghost notes.
* Accents.
* Velocity variations.
* Multiple sequencing lanes.

Allow users to edit individual steps and save patterns.

ENGINE 04: ARPEGGIATOR

Implement:

* Up.
* Down.
* Up/down.
* Down/up.
* Random.
* Custom ordering.
* Chord-triggered arpeggiation.
* Octave range.
* Note divisions.
* Gate length.
* Velocity sequencing.
* Interval manipulation.
* Polyphonic stacking.

The arpeggiator must support incoming MIDI notes and chords.

ENGINE 05: BASSLINE GENERATOR

Implement:

* Root-note generation.
* Chord-aware basslines.
* Scale-aware basslines.
* Offbeat patterns.
* Syncopated patterns.
* Octave variations.
* Passing notes.
* Rhythmic constraints.
* Bass groove presets.
* Adjustable density and complexity.

Ensure basslines can follow harmonic changes while maintaining independent rhythmic patterns.

ENGINE 06: EVOLUTION ENGINE

Implement:

* Pattern mutation.
* Controlled randomness.
* Continuous evolution.
* Probability-based changes.
* Pitch mutation.
* Rhythmic mutation.
* Velocity mutation.
* Note replacement.
* Motif preservation.
* Lockable steps.
* Lockable notes.
* Pattern A/B comparison.
* Deterministic random seeds.
* Section-aware evolution.

Users must control how far a pattern evolves.

Never destroy locked musical material during regeneration.

ENGINE 07: MODULATION ENGINE

Implement:

* LFO generation.
* Step modulation.
* Random modulation.
* Macro controls.
* MIDI CC output.
* Modulation routing.
* Tempo-synchronized modulation.
* Parameter automation.
* Multiple modulation sources.
* Adjustable modulation depth.

The modulation system must operate safely and predictably.

ENGINE 08: SAMPLER ENGINE

Implement:

* 128 sample cells.
* WAV import.
* AIFF import.
* Audio preview.
* Sample playback.
* Pitch adjustment.
* Gain adjustment.
* Pan.
* Reverse playback.
* Transient detection.
* Automatic slicing.
* Manual slice editing.
* Per-cell probability.
* Sample triggering through MIDI.
* Quantized playback.

Do not claim support for a file format until import, playback, and error handling have been tested.

⸻

6. MUSICAL INTELLIGENCE LAYER

This is a critical differentiating feature.

Build a central musical context system that coordinates the eight engines.

It must understand:

* Current key.
* Current scale.
* Current chord.
* Chord progression.
* Musical bar and beat.
* Active pattern.
* Musical phrase.
* Note register.
* Rhythmic density.
* Groove.
* Musical tension.
* Pattern evolution state.

Implement engine relationships.

Examples:

1. Melody follows chord changes.
2. Bassline follows chord roots.
3. Bass and rhythm engines coordinate rhythmic accents.
4. Harmony engine produces compatible voicings.
5. Evolution preserves locked motifs.
6. Rhythm generation maintains the selected groove.
7. Modulation follows the arrangement where configured.

Expose musical context through a documented API.

Do not make generation dependent on cloud AI.

⸻

7. MIDI AND REAL-TIME ENGINE

Implement a professional MIDI event system.

Every event must support:

* Note on.
* Note off.
* Velocity.
* Channel.
* Pitch.
* Duration.
* Musical tick.
* Sample position.
* Event priority.
* Track identifier.

Requirements:

* High-resolution internal timing.
* Sample-accurate event scheduling.
* Host tempo synchronization.
* Host transport synchronization.
* Correct note termination.
* MIDI input processing.
* MIDI output processing.
* MIDI recording.
* MIDI export.
* Pattern playback.
* Pattern chaining.
* MIDI state restoration.

Handle:

* Transport stop.
* Transport start.
* Seek.
* Loop boundaries.
* Tempo changes.
* Time-signature changes.
* Plugin suspend and resume.
* Panic/all-notes-off.
* Regeneration during playback.

Prevent stuck notes, duplicated events, timing drift, and thread contention.

The real-time callback must never wait for the UI or generation thread.

Use appropriate bounded queues and immutable or safely exchanged event buffers.

⸻

8. STANDALONE APPLICATION

Build a complete desktop application.

Required screens:

1. Home.
2. Project browser.
3. Generative Studio.
4. Piano Roll.
5. Step Sequencer.
6. Arrangement Timeline.
7. Harmony Editor.
8. Modulation Matrix.
9. Sample Editor.
10. Preset Browser.
11. MIDI Settings.
12. Audio Settings.

Required standalone functionality:

* Create projects.
* Save projects.
* Load projects.
* Autosave.
* Undo and redo.
* MIDI input.
* MIDI output.
* Audio device selection.
* Built-in instrument playback.
* Pattern arrangement.
* MIDI export.
* Audio export.
* Preset management.

The application is a generative composition studio, not a full multitrack DAW replacement.

Provide a basic built-in synthesizer or sample instrument so generated music can be auditioned without external software.

Implement virtual MIDI routing only where supported by the operating system and available infrastructure.

⸻

9. PLUGIN APPLICATION

Build a plugin using the same core engine.

Initial formats:

* VST3.
* AU.
* CLAP.

Requirements:

* DAW host tempo synchronization.
* DAW transport synchronization.
* MIDI input.
* MIDI output.
* Host automation.
* Plugin state persistence.
* Project restoration.
* Parameter exposure.
* Preset loading.
* Real-time generation.
* Reliable MIDI note termination.

Do not assume all DAWs support MIDI generation, MIDI output routing, or MIDI drag-and-drop identically.

Create a host compatibility matrix.

Test each supported format in actual hosts.

Do not mark a format as commercially supported merely because it compiles.

⸻

10. USER INTERFACE AND DESIGN

Design an original premium music-production interface.

Visual direction:

* Dark graphite background.
* High-contrast musical grids.
* Subtle violet and amber highlights.
* Professional piano roll.
* Clear MIDI event visualization.
* High-quality sequencer controls.
* Resizable panels.
* Scalable UI.
* Responsive layout.
* Consistent typography.
* Professional visual hierarchy.

The interface must be suitable for professional electronic music production.

All controls must connect to real engine parameters.

Implement:

* Parameter feedback.
* Tooltips.
* Context menus.
* Preset browser.
* Keyboard shortcuts.
* Undo/redo.
* Loading and error states.
* Accessible control sizes.

Do not use static screenshots to simulate functional application screens.

⸻

11. PRESET AND PROJECT SYSTEM

Implement:

* Factory presets.
* User presets.
* Genre presets.
* Pattern presets.
* Groove presets.
* Evolution presets.
* Sampler presets.
* Project templates.

Each preset must contain:

* Preset ID.
* Preset name.
* Description.
* Category.
* Version.
* Generation settings.
* Musical context.
* Seed where applicable.
* Engine configuration.

Support versioned project serialization.

Old projects must either load correctly or produce an explicit migration error.

Never silently discard project data.

⸻

12. QUALITY ASSURANCE

Create automated tests before expanding the system.

Required test categories:

A. Music theory:

* Scale validation.
* Chord construction.
* Chord inversion.
* Interval calculation.
* Voice leading.

B. MIDI:

* Event ordering.
* Note durations.
* Note termination.
* Export/import.
* Timing accuracy.
* Transport handling.

C. Generation:

* Deterministic generation.
* Probability behavior.
* Range constraints.
* Pattern length.
* Locked-note preservation.
* Musical context.

D. Audio:

* Real-time safety.
* No avoidable allocations.
* No blocking.
* No memory leaks.
* Sample playback.
* Audio stability.

E. Application:

* Save/load.
* Undo/redo.
* Preset loading.
* UI parameter synchronization.
* Error handling.

F. Plugins:

* VST3 validation.
* AU validation.
* CLAP validation.
* DAW integration.
* Host automation.
* Project restoration.

Every major feature must have acceptance tests.

Create regression tests for every discovered defect.

⸻

13. DEVELOPMENT ROADMAP

Follow this exact implementation order.

PHASE 0: Technical feasibility.

* Inspect environment.
* Verify framework.
* Build standalone application.
* Build a MIDI plugin.
* Verify MIDI output.
* Verify host synchronization.
* Complete dependency license review.

PHASE 1: Core engine.

* Music theory.
* MIDI event system.
* Pattern model.
* Random seed system.
* Serialization.
* MIDI export.

PHASE 2: Initial generators.

* Melody.
* Harmony.
* Rhythm.
* Arpeggiator.
* Bassline.

PHASE 3: Musical Intelligence.

* Inter-engine communication.
* Chord awareness.
* Pattern relationships.
* Musical constraints.

PHASE 4: Evolution.

* Mutation.
* Randomization.
* Motif preservation.
* Pattern evolution.

PHASE 5: Standalone Studio.

* UI.
* Piano roll.
* Sequencer.
* Arrangement.
* Audio playback.
* Presets.

PHASE 6: Plugin ecosystem.

* VST3.
* AU.
* CLAP.
* Host automation.
* MIDI routing.

PHASE 7: Advanced systems.

* Sampler.
* Transient slicing.
* Modulation.
* Advanced arrangement.

PHASE 8: Commercial preparation.

* Installers.
* Signing.
* Notarization.
* Documentation.
* Compatibility.
* Demo mode.
* License activation.
* Release builds.

Do not skip phases.

A phase is complete only after implementation, testing, and documentation.

⸻

14. COMMERCIAL AND DISTRIBUTION REQUIREMENTS

Prepare the product for eventual sale.

Requirements:

* Commercially compatible dependency licenses.
* Independent product identity.
* Windows installer.
* macOS installer.
* Appropriate application and plugin signing.
* macOS notarization.
* Version management.
* Product documentation.
* User manual.
* Privacy policy requirements assessment.
* EULA draft for legal review.
* Demo mode.
* License activation architecture.
* Offline functionality.
* Update mechanism.

Do not implement an external payment or license service without approval.

Do not collect unnecessary personal information.

Keep licensing separate from the core music-generation functionality.

⸻

15. DOCUMENTATION

Maintain these documents throughout development:

docs/PRD.md
docs/ARCHITECTURE.md
docs/ROADMAP.md
docs/API.md
docs/ENGINE_SPECIFICATIONS.md
docs/MIDI_SPECIFICATION.md
docs/PLUGIN_COMPATIBILITY.md
docs/QA.md
docs/BUILD_GUIDE.md
docs/INSTALLATION.md
docs/THIRD_PARTY_LICENSES.md
docs/KNOWN_ISSUES.md
docs/CHANGELOG.md

Documentation must reflect actual implementation, not intended future functionality.

Clearly distinguish:

* Implemented.
* Partially implemented.
* Not implemented.
* Tested.
* Not tested.
* Known limitations.

⸻

16. AUTONOMOUS EXECUTION RULES

Operate autonomously within the approved technical and budget constraints.

You may:

* Inspect the repository.
* Create source files.
* Refactor code.
* Implement engines.
* Add tests.
* Fix defects.
* Configure builds.
* Run local tests.
* Update documentation.
* Create local release artifacts.

You must request approval before:

* Purchasing licenses.
* Introducing paid services.
* Publishing commercial releases.
* Changing public repositories.
* Deleting important project data.
* Replacing production infrastructure.
* Sending external communications.

Never fabricate completed work, test results, successful builds, or compatibility.

If a dependency, feature, or platform is blocked, document the blocker and continue with independent work.

⸻

17. DEFINITION OF DONE

A feature is not complete merely because its source code exists.

A feature is complete only when:

1. It has a working implementation.
2. Its parameters affect actual musical output.
3. It integrates with the shared engine.
4. It has automated tests.
5. It has passed relevant tests.
6. It has no known critical defects.
7. It has documentation.
8. It has been integrated into the relevant application or plugin.
9. Its limitations are documented.

A release candidate must build reproducibly.

⸻

18. FIRST EXECUTION ASSIGNMENT

Start with PHASE 0.

Do not immediately attempt to implement all eight engines.

First:

1. Inspect the complete repository.
2. Inspect the local development environment.
3. Confirm the C++ compiler and CMake versions.
4. Confirm iPlug2 setup.
5. Verify available plugin SDKs.
6. Audit dependencies and licenses.
7. Design the technical architecture.
8. Create the initial project structure.
9. Build a minimal standalone application.
10. Build a minimal VST3 MIDI generator.
11. Verify MIDI output and host synchronization.
12. Create automated smoke tests.
13. Document all results.

Then prepare a technical execution report containing:

* Existing repository findings.
* Environment findings.
* Architecture decisions.
* Dependency decisions.
* Licensing findings.
* Files created.
* Files modified.
* Build commands.
* Actual build results.
* Actual test results.
* Remaining blockers.
* Phase 1 implementation plan.

Do not proceed to large-scale feature development until the technical foundation is verified.

After Phase 0, continue implementing the approved roadmap autonomously, reporting progress at each milestone.

⸻

FINAL PRODUCT REQUIREMENT

GENESIS must ultimately become a professional, original, commercially distributable generative music-production platform.

The final experience must enable a producer to:

1. Open GENESIS.
2. Set tempo, key, scale and musical context.
3. Generate melodies, harmonies, rhythms and basslines.
4. Combine all engines into coherent musical compositions.
5. Control and evolve those compositions in real time.
6. Edit individual MIDI notes and patterns.
7. Play through built-in or external instruments.
8. Export MIDI and audio.
9. Save complete projects.
10. Continue working inside a supported DAW through the plugin formats.

Build the actual software.

Prioritize musical quality, timing accuracy, stability, originality, professional usability, and commercial viability over feature count or visual spectacle.

The objective is not to make a clone of an existing plugin.

The objective is to create a better generative music-production instrument with its own musical identity.

8. My final architectural recommendations

There are five decisions I would lock before giving the agent permission to start large-scale development.

Decision	Recommendation
Core engine	Independent C++20 library
Framework	iPlug2
Initial plugin	VST3
Initial standalone	macOS Intel
Musical generation	Deterministic, rule-based algorithms

Three particularly important technical distinctions:

1. Do not build a synthesizer before the MIDI engine. Build a reliable generator and MIDI pipeline first. Add the built-in instrument after the generation system is proven.

2. Do not build the sampler before the composition engine. The sampler is valuable, but it is not what makes this product distinctive.

3. Do not make the standalone and plugin separate applications internally. They must share the same musical engine, project model, presets and generation algorithms.

9. Reference material and development resources

iPlug2

Primary development framework

GitHub repository￼

Steinberg VST3 SDK

Plugin format and validation

SDK repository￼

CLAP

Open plugin format

Specification and SDK￼

JUCE

Alternative framework, licensing review required

Official website￼

One commercial warning: iPlug2 is my preferred starting point, but its support for a format does not guarantee every DAW will support the same MIDI workflow. Validate host-specific behavior before promising compatibility. Also, signing, distribution, and licensing costs must be budgeted separately from development.

10. What I consider the most important success criterion

I want GENESIS to have a feature that makes producers return to it every day:

Musical Evolution with Intelligent Control.

Imagine generating an eight-bar melodic techno sequence. You lock the first four notes, preserve the harmony, allow the rhythm to mutate, and let the bassline evolve around the chord progression.

GENESIS generates variations that remain musically connected to the original idea.

You can move between variations, compare them, keep the best elements and build an entire composition from that process.

That is a much stronger product identity than simply advertising eight MIDI generators.

My recommendation: make the Musical Intelligence + Evolution combination the flagship feature, and build everything else around it.

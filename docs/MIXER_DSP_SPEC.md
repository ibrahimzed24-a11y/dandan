GENESIS — PROFESSIONAL MIXER, AUDIO ROUTING & DSP PROCESSING ENGINE

Implement a complete professional digital mixing system inside GENESIS Studio.

This is a core product subsystem, not a cosmetic mixer interface.

It must mix all internal instruments, external hosted plugins, drum channels, basslines, arpeggiators, samplers, audio tracks and recorded material.

A. MIXER CHANNEL STRIPS

Every audio-producing track must have an independent mixer channel.

Implement:

* Track gain and volume fader.
* Pan and stereo balance.
* Mute and solo.
* Phase/polarity inversion.
* Mono and stereo channel modes.
* Input and output routing.
* Insert effects.
* Auxiliary sends and returns.
* Pre-fader and post-fader sends.
* Peak meters and RMS metering.
* Clip indicators and overload protection.
* Track naming, grouping and colors.
* Parameter automation.
* Channel reset and copy/paste settings.

Support mono and stereo signals and correctly handle channel configurations throughout the signal chain.

B. PROFESSIONAL EFFECTS PROCESSING

Implement native effects with adjustable parameters, presets, automation and proper real-time audio processing.

Equalization

* Parametric EQ.
* High-pass and low-pass filters.
* Low shelf and high shelf.
* Bell filters.
* Multiple filter slopes.
* Frequency, gain and Q controls.
* Spectrum visualization where feasible.

Dynamics

* Compressor.
* Multiband compressor.
* Gate.
* Expander.
* Limiter.
* True-peak limiter.
* Clipper.
* Transient shaper.

Reverb

* Room.
* Hall.
* Plate.
* Spring where feasible.
* Shimmer.
* Pre-delay, decay, damping, diffusion, size and wet/dry controls.

Delay

* Stereo delay.
* Ping-pong delay.
* Tempo-synchronized delay.
* Tape-style delay.
* Feedback, filtering, stereo offset and wet/dry controls.

Modulation

* Chorus.
* Flanger.
* Phaser.
* Tremolo.
* Stereo modulation.

Distortion and Saturation

* Saturation.
* Overdrive.
* Distortion.
* Soft and hard clipping.
* Bitcrusher.
* Drive, tone, mix and output controls.

Stereo and Utility

* Stereo imager.
* Stereo width.
* Mid/Side processing.
* Mono summing.
* Polarity inversion.
* Gain and trim.
* Channel balance.
* Stereo correlation monitoring.

All effects must support bypass, parameter smoothing, preset storage, state recall, automation and appropriate metering.

C. FLEXIBLE AUDIO ROUTING

Implement a flexible routing graph with:

* Individual track outputs.
* Group buses and subgroups.
* Auxiliary buses.
* Send and return channels.
* Pre-fader and post-fader sends.
* Sidechain input and routing.
* Parallel processing.
* Shared effects buses.
* Master bus.
* Configurable audio outputs.

Users must be able to route any compatible instrument or audio track to any available bus.

Prevent accidental feedback loops and detect invalid routing configurations.

D. MASTER MIXER

Implement a dedicated Master Channel with:

* Master gain.
* Stereo output controls.
* Insert effects.
* EQ.
* Bus compression.
* Limiting.
* Peak and RMS meters.
* True-peak metering where supported.
* Loudness measurement where feasible.
* Stereo correlation.
* Mono compatibility checking.
* Output clipping detection.

Do not silently normalize or destructively alter audio.

Provide a bypassable monitoring chain so users can compare processed and unprocessed output.

E. AUTOMATION SYSTEM

Support automation for:

* Track volume.
* Pan and balance.
* Send levels.
* Effect parameters.
* Instrument parameters.
* Filter cutoff and resonance.
* Stereo width.
* Master controls.
* External plugin parameters.

Implement editable automation lanes and Read, Write, Touch and Latch modes where supported.

Automation must be synchronized with the project transport and processed safely in real time.

F. AUDIO ENGINE REQUIREMENTS

The audio engine must:

* Support configurable sample rates and audio buffer sizes.
* Support mono, stereo and appropriate multichannel configurations.
* Handle multiple simultaneous instrument and effect instances.
* Use parameter smoothing to prevent clicks and zipper noise.
* Implement delay compensation for plugins and internal processing paths.
* Support oversampling for nonlinear processing where appropriate.
* Handle latency reporting and plugin latency changes.
* Avoid allocations, blocking locks, file access and blocking operations inside real-time callbacks.
* Handle plugin crashes and invalid configurations safely where feasible.
* Avoid clipping and numerical instability.
* Provide stable audio behavior during playback, recording, automation and live MIDI performance.

Implement accurate signal-flow management and thread-safe communication between the UI, audio engine and plugin host.

G. MIXER USER EXPERIENCE

Create:

* Full Mixer View.
* Compact Mixer View.
* Individual Channel Strip View.
* Effects Rack View.
* Routing Matrix.
* Send/Return Management.
* Automation View.
* Mastering and Metering View.

Support resizing, track grouping, channel selection, reorderable effects and saved mixer layouts.

Users must be able to open an effect’s interface, edit its parameters and save its settings.

H. PROJECT PERSISTENCE

Save and restore:

* Mixer channels.
* Fader and pan positions.
* Routing graph.
* Bus configurations.
* Send levels.
* Effect chains and effect states.
* Plugin states.
* Automation data.
* Master processing.
* Channel configurations.
* Metering preferences.

Project reopening must restore the same signal flow and processing state.

I. ACCEPTANCE TESTS

The implementation is not complete until users can:

1. Mix internal and external instruments independently.
2. Control volume, pan, mute, solo and gain.
3. Switch between supported mono and stereo configurations.
4. Add, remove and reorder native effects.
5. Load external effect plugins.
6. Create buses and route tracks to them.
7. Create send/return effects.
8. Configure sidechain processing.
9. Automate mixer and effect parameters.
10. Process the master output.
11. Monitor clipping and stereo compatibility.
12. Save and reopen a project without losing routing or processing.
13. Run multiple simultaneous instruments and effects without audio glitches under supported system configurations.

Build a functional audio mixing engine. Do not substitute a static mixer UI, simulated meters or nonfunctional effect controls for actual DSP processing.

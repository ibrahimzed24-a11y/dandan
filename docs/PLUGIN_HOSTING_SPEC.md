GENESIS — External Plugin Hosting & Live MIDI Performance Requirements

Implement a professional plugin-hosting and live-performance system inside GENESIS Studio.

1. External Plugin Hosting

* Support scanning, discovering, loading, unloading and managing third-party instrument and effect plugins.
* Prioritize VST3 and Audio Units (AU) on macOS.
* Design the architecture to support CLAP and additional formats where technically and legally feasible.
* Detect plugin architecture, compatibility, version, input/output configuration and failures.
* Display plugins in searchable Instrument and Effects browsers.
* Open the original plugin GUI and support parameter control, automation and preset/state recall.
* Support multiple plugin instances and independent instrument tracks.
* Handle plugin crashes safely so one faulty plugin does not corrupt the entire project where isolation is feasible.

2. Live MIDI Keyboard Support

* Detect connected MIDI devices through the operating system MIDI subsystem.
* Allow users to select MIDI input devices and MIDI channels.
* Support Note On/Off, velocity, sustain, pitch bend, modulation, aftertouch and supported MIDI CC messages.
* Provide MIDI input monitoring and visual keyboard feedback.
* Route live MIDI to any selected internal or external instrument.
* Support MIDI input recording, overdubbing, quantization and piano-roll editing.
* Prevent stuck notes when devices disconnect or transport stops.

3. Professional Audio Engine

* Receive audio from every loaded instrument plugin.
* Route instruments and effects through individual mixer channels.
* Support insert effects, sends, buses, master output, volume, pan and mute/solo.
* Provide configurable sample rate, buffer size and audio device selection.
* Include low-latency live monitoring.
* Implement parameter smoothing, safe thread communication and real-time audio processing.
* Never allocate memory, perform blocking operations, access files or acquire blocking locks inside the real-time audio callback.

4. Performance & Recording

* Allow users to play multiple instruments simultaneously.
* Support MIDI recording and audio recording.
* Support live monitoring without requiring recording.
* Provide metronome, tempo, transport and count-in.
* Synchronize internal generators, instruments and plugin effects to the project tempo and transport.
* Preserve MIDI timing and velocity accuracy.

5. Project Persistence

Save and restore:

* Plugin instances and their identifiers.
* Plugin parameter state and presets.
* Track configuration and routing.
* MIDI input assignments.
* Mixer settings and effect chains.
* Project tempo, time signature and transport settings.

6. Acceptance Tests

The feature is not complete until the user can:

1. Connect a physical USB MIDI keyboard.
2. Detect and select the keyboard inside GENESIS.
3. Load an external VST3 instrument.
4. Play it live from the physical keyboard.
5. Hear audio through GENESIS with acceptable latency.
6. Load multiple instruments on separate tracks.
7. Add external effects and route audio through the mixer.
8. Record MIDI performance and edit it in the Piano Roll.
9. Record the resulting audio.
10. Save, close and reopen the project with plugin states and routing restored.

7. Development Rules

* Build a real plugin host, not a visual mockup.
* Investigate available hosting frameworks before implementing a custom plugin-loading system.
* Verify all framework and SDK licenses for commercial distribution.
* Keep the plugin-hosting layer separate from the internal synthesis engine.
* Test with real third-party plugins and physical MIDI hardware.
* Document unsupported formats and host-specific limitations.
* Do not claim compatibility until tested.

Deliver a working vertical slice first: one physical MIDI keyboard → one external VST3 instrument → GENESIS audio output. Then expand to multiple tracks, effects, recording and full project persistence.

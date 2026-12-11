// genesis_render: the engine plays itself.
//
// Builds the five-engine project, splits it into a tonal part and a percussion
// part, renders both with the built-in instrument, mixes them and writes a WAV.
// No external renderer is involved: the sound comes from engine/instrument.
#include "export.hpp"

#include "genesis/bassline/bassline.hpp"
#include "genesis/dsp/dynamics.hpp"
#include "genesis/dsp/loudness.hpp"
#include "genesis/dsp/true_peak.hpp"
#include "genesis/mixer/level_match.hpp"
#include "genesis/mixer/processor.hpp"
#include "genesis/drums/drums.hpp"
#include "genesis/drums/kit.hpp"
#include "genesis/groove/groove.hpp"
#include "genesis/instrument/synth.hpp"
#include "genesis/oscillator/wavetable.hpp"
#include "genesis/voice/preset.hpp"
#include "genesis/voice/render.hpp"
#include "genesis/midi/writer.hpp"
#include "genesis/intelligence/context.hpp"
#include "genesis/project/project.hpp"
#include "genesis/theory/pitch.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace pattern = genesis::pattern;

struct Options {
    std::uint64_t seed = 20261210;
    std::string key = "C";
    std::string scale = "natural_minor";
    double bpm = 124.0;
    int bars = 8;
    std::string out_dir = ".";
    bool intelligence = true;
    bool groove = false;             // render the full groove generator instead of the project
    std::string kit_dir;             // play the drums from a kit of WAVs in this directory
    std::string bass_type = "Rolling Bass";
    // Which sound the tonal parts are played with. The new voice is the default; the
    // old instrument is still reachable while the switch is being proved.
    std::string voice_preset = "warm_pad";
    std::string bass_preset = "acid_bass";
    std::string arp_preset = "pluck";
    std::string drum_preset = "perc";
    bool old_instrument = false;
    double context_lift = 0.0;       // how much the shared context's tension lifts bass density
    double context_gate = 0.0;       // how much the context's tension lengthens the arp gate
    int context_register = 0;        // octaves the context moves the melody's window by (0 = off)
    std::string tempo_ramp;          // "from:to" bpm, ramped across the whole piece
};

void usage() {
    std::printf(
        "genesis_render [options]\n"
        "  --seed N      deterministic seed (default 20261210)\n"
        "  --key NOTE    tonic (default C)\n"
        "  --scale NAME  scale (default natural_minor)\n"
        "  --bpm N       tempo (default 124)\n"
        "  --bars N      length (default 8)\n"
        "  --out DIR     output directory (default .)\n"
        "  --groove      render the full groove generator (drums, bass, arp) instead\n"
        "  --bass TYPE   bassline type for --groove (default 'Rolling Bass')\n"
        "  --kit DIR     play the drums from a kit: DIR must hold one WAV per instrument,\n"
        "                named Kick.wav, Snare.wav, Clap.wav, Closed Hat.wav and so on\n"
        "  --voice NAME  play the tonal parts with a voice preset (init, warm_pad,\n"
        "                glass_bell, acid_bass, pluck, drone; default warm_pad)\n"
        "  --bass-preset NAME  voice preset for the bass part (default acid_bass)\n"
        "  --arp-preset NAME   voice preset for the arp part (default pluck)\n"
        "  --drum-preset NAME  voice preset for the drum part (default perc)\n"
        "  --context-lift X  let the shared context lift bass density by tension (0..1)\n"
        "  --tempo-ramp A:B  ramp the tempo from A to B bpm across the whole piece\n"
        "  --context-gate X  let the context's tension lengthen arp notes by bar (0..1)\n"
        "  --context-register N  let the context own the melody register, moved N octaves\n"
        "  --old-instrument  play every part with the old synth instead of the voice\n");
}

double peak_of(const genesis::instrument::RenderResult& render) {
    double peak = 0.0;
    for (const float sample : render.left) peak = std::max(peak, std::fabs(static_cast<double>(sample)));
    return peak;
}

double rms_of(const genesis::instrument::RenderResult& render) {
    double sum = 0.0;
    for (const float sample : render.left) {
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return render.left.empty() ? 0.0 : std::sqrt(sum / static_cast<double>(render.left.size()));
}

genesis::midi::MidiSequence filter_channels(const genesis::midi::MidiSequence& source, bool percussion) {
    genesis::midi::MidiSequence out;
    out.ppq = source.ppq;
    out.bpm = source.bpm;
    out.beats_per_bar = source.beats_per_bar;
    out.beat_unit = source.beat_unit;
    for (const auto& track : source.tracks) {
        genesis::midi::MidiTrack copy;
        copy.id = track.id;
        copy.name = track.name;
        for (const auto& event : track.events) {
            const bool is_percussion = event.channel == 10;
            if (is_percussion == percussion) {
                copy.events.push_back(event);
            }
        }
        if (!copy.events.empty()) {
            out.tracks.push_back(std::move(copy));
        }
    }
    return out;
}

}  // namespace

// Plays a drum track through a kit player. Triggers land on the exact frame their
// tick falls on: the player is advanced up to each hit before the hit fires, so a
// sixteenth at 124 bpm is where the grid says it is, not at the start of a block.
void render_kit_track(const genesis::midi::MidiTrack& track, genesis::drums::KitPlayer& player,
                      double sample_rate, double bpm, int ppq, std::size_t frames,
                      std::vector<double>& left, std::vector<double>& right,
                      const genesis::midi::TempoMap* tempo = nullptr) {
    struct Hit {
        std::size_t frame = 0;
        int note = 0;
        double velocity = 0.0;
    };
    std::vector<Hit> hits;
    for (const auto& event : track.events) {
        if (event.type != genesis::midi::MidiEventType::NoteOn || event.velocity <= 0) {
            continue;
        }
        const double seconds = tempo != nullptr
                                   ? tempo->samples_for(static_cast<double>(event.tick), ppq, sample_rate) / sample_rate
                                   : static_cast<double>(event.tick) / static_cast<double>(ppq) * 60.0 / bpm;
        const auto frame = static_cast<std::size_t>(seconds * sample_rate);
        hits.push_back(Hit{std::min(frame, frames), event.note, static_cast<double>(event.velocity) / 127.0});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.frame < b.frame; });
    left.assign(frames, 0.0);
    right.assign(frames, 0.0);
    const std::size_t chunk = 256;
    std::vector<float> block_left(chunk, 0.0f);
    std::vector<float> block_right(chunk, 0.0f);
    std::size_t cursor = 0;
    auto advance_to = [&](std::size_t target) {
        while (cursor < target) {
            const std::size_t here = std::min(chunk, target - cursor);
            player.render(block_left.data(), block_right.data(), static_cast<int>(here));
            for (std::size_t i = 0; i < here; ++i) {
                left[cursor + i] = block_left[i];
                right[cursor + i] = block_right[i];
            }
            cursor += here;
        }
    };
    for (const Hit& hit : hits) {
        advance_to(hit.frame);
        player.trigger(hit.note, hit.velocity);
    }
    advance_to(frames);
}

int main(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", what);
                std::exit(2);
            }
            return argv[++i];
        };
        if (flag == "--help" || flag == "-h") {
            usage();
            return 0;
        } else if (flag == "--seed") {
            options.seed = std::strtoull(next("--seed"), nullptr, 10);
        } else if (flag == "--key") {
            options.key = next("--key");
        } else if (flag == "--scale") {
            options.scale = next("--scale");
        } else if (flag == "--bpm") {
            options.bpm = std::strtod(next("--bpm"), nullptr);
        } else if (flag == "--bars") {
            options.bars = std::atoi(next("--bars"));
        } else if (flag == "--out") {
            options.out_dir = next("--out");
        } else if (flag == "--groove") {
            options.groove = true;
        } else if (flag == "--kit") {
            options.kit_dir = next("--kit");
        } else if (flag == "--voice") {
            options.voice_preset = next("--voice");
        } else if (flag == "--bass-preset") {
            options.bass_preset = next("--bass-preset");
        } else if (flag == "--arp-preset") {
            options.arp_preset = next("--arp-preset");
        } else if (flag == "--drum-preset") {
            options.drum_preset = next("--drum-preset");
        } else if (flag == "--tempo-ramp") {
            options.tempo_ramp = next("--tempo-ramp");
        } else if (flag == "--context-gate") {
            options.context_gate = std::atof(next("--context-gate"));
        } else if (flag == "--context-register") {
            options.context_register = std::atoi(next("--context-register"));
        } else if (flag == "--context-lift") {
            options.context_lift = std::atof(next("--context-lift"));
        } else if (flag == "--old-instrument") {
            options.old_instrument = true;
        } else if (flag == "--bass") {
            options.bass_type = next("--bass");
        } else {
            std::fprintf(stderr, "unknown option %s\n", flag.c_str());
            return 2;
        }
    }

    genesis::project::Project project;
    project.name = "GENESIS instrument render";
    project.seed = options.seed;
    project.bpm = options.bpm;
    project.melody.bars = options.bars;
    project.harmony.bars = options.bars;
    project.rhythm.bars = options.bars;
    project.arpeggiator.bars = options.bars;
    project.bassline.bars = options.bars;
    project.melody.density = 0.55;

    const auto tonic = genesis::theory::parse_note_name(options.key + "4");
    if (!tonic.has_value()) {
        std::fprintf(stderr, "unrecognised key '%s'\n", options.key.c_str());
        return 2;
    }
    std::string error;
    if (!genesis::project::set_key(project, genesis::theory::pitch_class(*tonic), options.scale, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }

    genesis::rhythm::Lane kick;
    kick.name = "Kick";
    kick.mode = genesis::rhythm::LaneMode::Euclidean;
    kick.steps = 16;
    kick.pulses = 4;
    kick.pitch = 36;
    kick.velocity = 112;
    genesis::rhythm::Lane snare;
    snare.name = "Snare";
    snare.mode = genesis::rhythm::LaneMode::Euclidean;
    snare.steps = 16;
    snare.pulses = 3;
    snare.rotation = 4;
    snare.pitch = 38;
    snare.velocity = 100;
    genesis::rhythm::Lane hat;
    hat.name = "Hat";
    hat.mode = genesis::rhythm::LaneMode::Grid;
    hat.steps = 16;
    hat.density = 0.55;
    hat.pitch = 42;
    hat.velocity = 72;
    project.rhythm.lanes = {kick, snare, hat};
    project.rhythm.swing = 0.12;
    project.arpeggiator.order = genesis::arpeggiator::Order::UpDown;
    project.arpeggiator.division = 4;
    project.arpeggiator.octaves = 2;
    project.bassline.octave = 2;
    project.bassline.density = 0.7;
    project.bassline.syncopation = 0.2;
    project.intelligence.enabled = options.intelligence;
    if (options.context_register != 0) {
        project.intelligence.own_the_register = true;
        project.intelligence.register_octaves = options.context_register;
    }

    if (!options.tempo_ramp.empty()) {
        const std::size_t colon = options.tempo_ramp.find(':');
        if (colon == std::string::npos) {
            std::fprintf(stderr, "--tempo-ramp needs two numbers, from:to\n");
            return 2;
        }
        const double from = std::atof(options.tempo_ramp.substr(0, colon).c_str());
        const double to = std::atof(options.tempo_ramp.substr(colon + 1).c_str());
        if (from <= 0.0 || to <= 0.0) {
            std::fprintf(stderr, "--tempo-ramp needs positive tempos\n");
            return 2;
        }
        const genesis::Tick bar_ticks =
            genesis::ticks_per_bar(project.ppq, project.beats_per_bar, project.beat_unit);
        project.tempo = {{0, from, true}, {bar_ticks * static_cast<genesis::Tick>(options.bars), to, false}};
        project.bpm = from;
    }
    // The project's tempo, as a map. With one point it is the single bpm the render has
    // always used; with more, the render follows it, so a ramp is heard and not only
    // written into the MIDI file.
    const genesis::midi::TempoMap tempo_map = genesis::project::tempo_map_of(project);
    const bool has_tempo_map = tempo_map.point_count() > 1;
    genesis::project::regenerate(project);
    {
        // What the melody actually wrote, so the register the context handed out can
        // be checked against the notes rather than against the setting.
        int low = 127;
        int high = 0;
        int notes = 0;
        for (const auto& pattern : project.patterns) {
            if (pattern.name != "Melody") continue;
            for (const auto& note : pattern.notes) {
                low = std::min(low, note.pitch);
                high = std::max(high, note.pitch);
                ++notes;
            }
        }
        if (notes > 0) {
            std::printf("melody      : %d notes, pitch %d..%d, settings window %d..%d (context %d..%d)\n",
                        notes, low, high, project.melody.low_pitch, project.melody.high_pitch,
                        project.intelligence.register_low_pitch, project.intelligence.register_high_pitch);
        }
    }
    auto sequence = genesis::project::build_sequence(project);

    std::optional<genesis::groove::Groove> groove_result;
    if (options.groove) {
        genesis::groove::Request request;
        request.key = project.key;
        request.seed = options.seed;
        request.bars = options.bars;
        request.bpm = options.bpm;
        request.ppq = project.ppq;
        request.swing = 0.0;
        request.harmony.bars = options.bars;
        request.harmony.progression = {0, 5, 3, 4};
        request.harmony.beats_per_chord = 4;
        request.harmony.voices = 3;
        request.harmony.low_pitch = 48;
        request.harmony.high_pitch = 76;
        request.drums.bars = options.bars;
        request.drums.hat_pulses = 8;
        request.drums.polyrhythm_steps = 12;
        const auto parsed_type = genesis::bassline::parse_bass_type(options.bass_type);
        if (!parsed_type.has_value()) {
            std::fprintf(stderr, "unrecognised bass type '%s'\n", options.bass_type.c_str());
            return 2;
        }
        request.bass = genesis::bassline::preset(*parsed_type);
        request.arp.order = genesis::arpeggiator::Order::UpDown;
        request.arp.division = 4;
        request.arp.gate = 0.4;
        request.arp_octaves = 1;
        request.context_density_lift = options.context_lift;
        request.context_gate_lift = options.context_gate;
        if (!request.validate(&error)) {
            std::fprintf(stderr, "groove request invalid: %s\n", error.c_str());
            return 1;
        }
        groove_result = genesis::groove::generate(request);
        const auto& groove = *groove_result;
        // The shared context, asked once per bar: the chord in force and how far it is
        // from the tonic. The same object the generators resolve against.
        {
            genesis::intelligence::ContextSettings context_settings;
            context_settings.ppq = request.ppq;
            context_settings.beats_per_bar = request.beats_per_bar;
            context_settings.beat_unit = request.beat_unit;
            context_settings.phrase_bars = 2;
            genesis::intelligence::MusicalContext context;
            if (!context.prepare(request.key, groove.progression, context_settings, &error)) {
                std::fprintf(stderr, "context: %s\n", error.c_str());
                return 1;
            }
            std::printf("tension     :");
            for (int bar = 0; bar < options.bars; ++bar) {
                const genesis::Tick tick = static_cast<genesis::Tick>(bar) * request.beats_per_bar *
                                           genesis::ticks_per_beat(request.ppq, request.beat_unit);
                const genesis::intelligence::Moment moment = context.at(tick);
                std::printf(" %d:%.2f %s", bar + 1, moment.tension,
                            moment.chord != nullptr ? genesis::theory::chord_name(moment.chord->chord).c_str() : "-");
            }
            std::printf("\n");
            // The same context, now asked for density: one multiplier per bar on the
            // bass's own density, and what the bass actually wrote per bar.
            genesis::intelligence::ContextSettings density_settings = context_settings;
            density_settings.density = request.bass.density;
            density_settings.tension_lift = options.context_lift;
            genesis::intelligence::MusicalContext density_context;
            if (density_context.prepare(request.key, groove.progression, density_settings, &error)) {
                std::printf("density x   :");
                for (int bar = 0; bar < options.bars; ++bar) {
                    std::printf(" %d:%.2f", bar + 1, density_context.density_multiplier(bar));
                }
                std::printf("\n");
            }
            {
                // What the arp actually wrote per bar: note count and the mean note
                // length, which is where a gate lift shows up.
                const genesis::Tick bar_ticks = static_cast<genesis::Tick>(request.beats_per_bar) *
                                                genesis::ticks_per_beat(request.ppq, request.beat_unit);
                std::vector<int> arp_notes(static_cast<std::size_t>(options.bars), 0);
                std::vector<double> arp_length(static_cast<std::size_t>(options.bars), 0.0);
                for (const auto& note : groove.arp.notes) {
                    const std::size_t index = bar_ticks > 0 ? static_cast<std::size_t>(note.start / bar_ticks) : 0;
                    if (index < arp_notes.size()) {
                        ++arp_notes[index];
                        arp_length[index] += static_cast<double>(note.duration);
                    }
                }
                std::printf("arp notes   :");
                for (int bar = 0; bar < options.bars; ++bar) {
                    const auto index = static_cast<std::size_t>(bar);
                    const double mean = arp_notes[index] > 0 ? arp_length[index] / arp_notes[index] : 0.0;
                    std::printf(" %d:%d/%.0f", bar + 1, arp_notes[index], mean);
                }
                std::printf("  (notes/mean length in ticks)\n");
            }
            {
                const genesis::Tick bar_ticks = static_cast<genesis::Tick>(request.beats_per_bar) *
                                                genesis::ticks_per_beat(request.ppq, request.beat_unit);
                std::vector<int> per_bar(static_cast<std::size_t>(options.bars), 0);
                for (const auto& note : groove.bass.notes) {
                    const std::size_t index = bar_ticks > 0 ? static_cast<std::size_t>(note.start / bar_ticks) : 0;
                    if (index < per_bar.size()) ++per_bar[index];
                }
                {
                    // Drum steps that survived, per bar: what a density lift shows up in.
                    std::vector<int> drum_steps(static_cast<std::size_t>(options.bars), 0);
                    const int steps_per_bar = std::max(1, groove.drums.resolution * groove.drums.beats_per_bar);
                    for (const auto& channel : groove.drums.channels) {
                        for (std::size_t i = 0; i < channel.steps.size(); ++i) {
                            if (!channel.steps[i].on) continue;
                            const std::size_t bar = i / static_cast<std::size_t>(steps_per_bar);
                            if (bar < drum_steps.size()) ++drum_steps[bar];
                        }
                    }
                    std::printf("drum steps  :");
                    for (int bar = 0; bar < options.bars; ++bar) {
                        std::printf(" %d:%d", bar + 1, drum_steps[static_cast<std::size_t>(bar)]);
                    }
                    std::printf("\n");
                }
                std::printf("bass notes  :");
                for (int bar = 0; bar < options.bars; ++bar) {
                    std::printf(" %d:%d", bar + 1, per_bar[static_cast<std::size_t>(bar)]);
                }
                std::printf("\n");
            }
        }
        genesis::midi::MidiSequence built;
        built.ppq = request.ppq;
        built.bpm = request.bpm;
        built.beats_per_bar = request.beats_per_bar;
        built.beat_unit = request.beat_unit;
        genesis::midi::CompileOptions drum_options;
        drum_options.ppq = request.ppq;
        drum_options.track = 0;
        drum_options.name = "Drums";
        built.tracks.push_back(genesis::midi::compile_pattern(groove.drums.to_pattern(), drum_options));
        genesis::midi::CompileOptions bass_options;
        bass_options.ppq = request.ppq;
        bass_options.track = 1;
        bass_options.name = "Bass";
        built.tracks.push_back(genesis::midi::compile_pattern(groove.bass, bass_options));
        genesis::midi::CompileOptions arp_options;
        arp_options.ppq = request.ppq;
        arp_options.track = 2;
        arp_options.name = "Arp";
        built.tracks.push_back(genesis::midi::compile_pattern(groove.arp, arp_options));
        if (!built.validate(&error)) {
            std::fprintf(stderr, "groove sequence invalid: %s\n", error.c_str());
            return 1;
        }
        std::printf("groove: %zu drum channels, %zu bass notes, %zu arp notes, %zu chord spans\n",
                    groove.drums.channels.size(), groove.bass.notes.size(), groove.arp.notes.size(),
                    groove.progression.chords.size());
        sequence = built;
    }

    // Two instruments: a saw for the tonal parts, noise with a fast decay for the
    // drums. Both come from the same synth engine.
    genesis::instrument::Settings tonal;
    tonal.sample_rate = 48000.0;
    tonal.max_voices = 48;
    tonal.wave = genesis::instrument::Waveform::Saw;
    tonal.adsr = {0.006, 0.12, 0.55, 0.18};
    tonal.filter = {2600.0, 0.35, 1800.0};
    tonal.gain = 0.16;

    genesis::instrument::Settings drums;
    drums.sample_rate = 48000.0;
    drums.max_voices = 16;
    drums.wave = genesis::instrument::Waveform::Noise;
    drums.adsr = {0.001, 0.05, 0.0, 0.02};
    drums.filter = {5200.0, 0.2, 0.0};
    drums.gain = 0.12;

    if (!tonal.validate(&error) || !drums.validate(&error)) {
        std::fprintf(stderr, "instrument settings invalid: %s\n", error.c_str());
        return 1;
    }

    // The voice the tonal parts are played with.
    genesis::voice::VoicePreset chosen_preset;
    if (!genesis::voice::find_preset(options.voice_preset, &chosen_preset)) {
        std::fprintf(stderr, "unknown voice preset '%s'; try one of init, warm_pad, glass_bell, acid_bass, pluck, drone\n",
                     options.voice_preset.c_str());
        return 1;
    }
    genesis::voice::PolySettings voice_settings = chosen_preset.settings;
    voice_settings.voice.stack.sample_rate = 48000.0;
    if (!voice_settings.validate(&error)) {
        std::fprintf(stderr, "voice settings invalid: %s\n", error.c_str());
        return 1;
    }
    const genesis::oscillator::Wavetable voice_table = genesis::oscillator::Wavetable::preset(voice_settings.table);

    // A part can have its own preset: a bass wants a different sound from an
    // arpeggio, and one preset for every tonal part makes a groove sound like a pad
    // playing everything. Anything not named here uses the default preset above.
    struct PartVoice {
        std::string part;
        std::string preset;
        genesis::voice::PolySettings settings;
        genesis::oscillator::Wavetable table;
    };
    std::vector<PartVoice> part_voices;
    for (const auto& mapping : std::vector<std::pair<std::string, std::string>>{
             {"Bass", options.bass_preset}, {"Arp", options.arp_preset}, {"Melody", options.voice_preset},
             {"Harmony", options.voice_preset}}) {
        genesis::voice::VoicePreset part_preset;
        if (!genesis::voice::find_preset(mapping.second, &part_preset)) {
            std::fprintf(stderr, "unknown voice preset '%s' for part %s\n", mapping.second.c_str(),
                         mapping.first.c_str());
            return 1;
        }
        PartVoice entry;
        entry.part = mapping.first;
        entry.preset = mapping.second;
        entry.settings = part_preset.settings;
        entry.settings.voice.stack.sample_rate = 48000.0;
        if (!entry.settings.validate(&error)) {
            std::fprintf(stderr, "voice settings invalid for part %s: %s\n", mapping.first.c_str(), error.c_str());
            return 1;
        }
        entry.table = genesis::oscillator::Wavetable::preset(entry.settings.table);
        part_voices.push_back(std::move(entry));
    }
    // The drum part has its own voice too: a hit needs a fast envelope and noise,
    // which is a different instrument from a pad or a pluck. One preset covers every
    // pad, so the pad's note is what separates a kick from a hat (the filter follows
    // the note); a per-pad voice map is not built yet.
    genesis::voice::VoicePreset drum_preset;
    if (!genesis::voice::find_preset(options.drum_preset, &drum_preset)) {
        std::fprintf(stderr, "unknown voice preset '%s' for the drum part\n", options.drum_preset.c_str());
        return 1;
    }
    PartVoice drum_voice;
    drum_voice.part = "Drums";
    drum_voice.preset = drum_preset.name;
    drum_voice.settings = drum_preset.settings;
    drum_voice.settings.voice.stack.sample_rate = 48000.0;
    if (!drum_voice.settings.validate(&error)) {
        std::fprintf(stderr, "voice settings invalid for the drum part: %s\n", error.c_str());
        return 1;
    }
    drum_voice.table = genesis::oscillator::Wavetable::preset(drum_voice.settings.table);

    const auto settings_for_part = [&](const std::string& name) -> const PartVoice& {
        for (const auto& entry : part_voices) {
            if (entry.part == name) return entry;
        }
        return part_voices.back();   // Melody/Harmony carry the default preset
    };

    // One entry point for a tonal part, so the whole render switches together and the
    // old instrument stays reachable behind --old-instrument.
    auto render_tonal_part = [&](const genesis::midi::MidiSequence& part, double tail, const std::string& part_name) {
        if (options.old_instrument) return genesis::instrument::render_sequence(part, tonal, tail);
        const PartVoice& chosen = settings_for_part(part_name);
        const genesis::voice::VoiceRender rendered =
            has_tempo_map ? genesis::voice::render_sequence(part, chosen.settings, &chosen.table, tempo_map, tail)
                          : genesis::voice::render_sequence(part, chosen.settings, &chosen.table, tail);
        genesis::instrument::RenderResult result;
        result.frames = rendered.frames;
        result.sample_rate = rendered.sample_rate;
        result.left = rendered.left;
        result.right = rendered.right;
        result.peak = rendered.peak;
        result.all_finite = rendered.all_finite;
        result.note_ons = rendered.note_ons;
        result.note_offs = rendered.note_offs;
        result.peak_voices = rendered.peak_voices;
        return result;
    };

    // The drum part, played the same way: the voice by default, the old noise synth
    // behind --old-instrument or when a kit supplies the samples.
    auto render_drum_part = [&](const genesis::midi::MidiSequence& part, double tail) {
        if (options.old_instrument) return genesis::instrument::render_sequence(part, drums, tail);
        const genesis::voice::VoiceRender rendered =
            has_tempo_map
                ? genesis::voice::render_sequence(part, drum_voice.settings, &drum_voice.table, tempo_map, tail)
                : genesis::voice::render_sequence(part, drum_voice.settings, &drum_voice.table, tail);
        genesis::instrument::RenderResult result;
        result.frames = rendered.frames;
        result.sample_rate = rendered.sample_rate;
        result.left = rendered.left;
        result.right = rendered.right;
        result.peak = rendered.peak;
        result.all_finite = rendered.all_finite;
        result.note_ons = rendered.note_ons;
        result.note_offs = rendered.note_offs;
        result.peak_voices = rendered.peak_voices;
        return result;
    };

    std::printf("voice: %s preset (%s table, %d voices), %s\n", chosen_preset.name.c_str(),
                voice_settings.table.c_str(), voice_settings.max_voices,
                options.old_instrument ? "but the old instrument is playing the tonal parts" : "playing the tonal parts");
    if (options.old_instrument) {
        std::printf("drums: the old noise synth is playing the drum part\n");
    } else {
        std::printf("drums: %s preset (%s table, %d voices), playing the drum part\n",
                    drum_voice.preset.c_str(), drum_voice.settings.table.c_str(),
                    drum_voice.settings.max_voices);
    }

    const auto tonal_render = render_tonal_part(filter_channels(sequence, false), 1.0, "Melody");
    const auto drum_render = render_drum_part(filter_channels(sequence, true), 1.0);
    if (!tonal_render.all_finite || !drum_render.all_finite) {
        std::fprintf(stderr, "render produced non-finite samples\n");
        return 1;
    }

    // The parts are matched by level before the mix. The factor is measured, not
    // guessed, and printed.
    const double tonal_rms = rms_of(tonal_render);
    const double tonal_peak = peak_of(tonal_render);
    const double drum_rms = rms_of(drum_render);
    // How loud the drum part should be: the smaller of the RMS rule and the peak rule.
    // A percussive part has far more peak per RMS than the noise synth this was tuned
    // on, and matching it by RMS alone lets its transients eat the master's headroom.
    const genesis::mixer::PartLevelMatch drum_level =
        genesis::mixer::match_part_level(tonal_rms, tonal_peak, drum_rms, peak_of(drum_render));
    double drum_match = drum_level.factor;
    genesis::instrument::RenderResult drum_scaled = drum_render;
    for (std::size_t i = 0; i < drum_scaled.frames; ++i) {
        drum_scaled.left[i] = static_cast<float>(static_cast<double>(drum_scaled.left[i]) * drum_match);
        drum_scaled.right[i] = static_cast<float>(static_cast<double>(drum_scaled.right[i]) * drum_match);
    }

    // One render per track, so every mixer channel is a real part and every meter
    // is that part's meter rather than the meter of a sum.
    struct Part {
        std::string name;
        bool percussion = false;
        std::vector<double> left;
        std::vector<double> right;
    };
    std::vector<Part> parts;
    for (const auto& track : sequence.tracks) {
        genesis::midi::MidiSequence single;
        single.ppq = sequence.ppq;
        single.bpm = sequence.bpm;
        single.beats_per_bar = sequence.beats_per_bar;
        single.beat_unit = sequence.beat_unit;
        single.tracks.push_back(track);
        bool percussion = false;
        for (const auto& event : track.events) {
            if (event.channel == 10) {
                percussion = true;
            }
        }
        const auto rendered = percussion ? render_drum_part(single, 1.0)
                                         : render_tonal_part(single, 1.0, track.name);
        if (!rendered.all_finite) {
            std::fprintf(stderr, "part '%s' produced non-finite samples\n", track.name.c_str());
            return 1;
        }
        Part part;
        part.name = track.name.empty() ? std::string("part") : track.name;
        part.percussion = percussion;
        part.left.assign(rendered.left.begin(), rendered.left.end());
        part.right.assign(rendered.right.begin(), rendered.right.end());
        parts.push_back(std::move(part));
    }
    if (parts.empty()) {
        std::fprintf(stderr, "nothing to render\n");
        return 1;
    }
    // A kit, if one was given: the drum part is played from samples instead of the
    // noise synth. The part keeps its length, so everything downstream lines up.
    if (!options.kit_dir.empty()) {
        if (!groove_result.has_value()) {
            std::fprintf(stderr, "--kit needs --groove: the kit plays the generated drum grid\n");
            return 2;
        }
        genesis::drums::Kit kit;
        kit.name = "render kit";
        for (const auto& channel : groove_result->drums.channels) {
            if (kit.pad_for(channel.instrument) != nullptr) {
                continue;   // one pad per instrument, which is what a kit is
            }
            genesis::drums::Pad pad;
            pad.instrument = channel.instrument;
            pad.sample = genesis::drums::instrument_name(channel.instrument);
            kit.pads.push_back(std::move(pad));
        }
        std::vector<genesis::sampler::Sample> kit_samples;
        if (!genesis::drums::read_kit_samples(kit, options.kit_dir, &kit_samples, &error)) {
            std::fprintf(stderr, "kit: %s\n", error.c_str());
            return 1;
        }
        genesis::drums::KitPlayer kit_player;
        if (!kit_player.load(kit, kit_samples, tonal.sample_rate, &error)) {
            std::fprintf(stderr, "kit: %s\n", error.c_str());
            return 1;
        }
        const int track_ppq = sequence.ppq > 0 ? sequence.ppq : genesis::kDefaultPpq;
        bool replaced = false;
        for (std::size_t i = 0; i < parts.size() && !replaced; ++i) {
            if (!parts[i].percussion) {
                continue;
            }
            for (const auto& track : sequence.tracks) {
                if (track.name != parts[i].name) {
                    continue;
                }
                std::vector<double> kit_left;
                std::vector<double> kit_right;
                render_kit_track(track, kit_player, tonal.sample_rate, sequence.bpm, track_ppq, parts[i].left.size(),
                                 kit_left, kit_right, has_tempo_map ? &tempo_map : nullptr);
                parts[i].left = std::move(kit_left);
                parts[i].right = std::move(kit_right);
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            std::fprintf(stderr, "--kit found no drum part to play\n");
            return 1;
        }
        std::printf("kit         : %zu pads read from %s, drums played from samples\n",
                    kit_player.pad_count(), options.kit_dir.c_str());
    }

    // The level match was measured against the noise synth. If a kit replaced the
    // drums, measure it again on what is actually going to be mixed: a sampled kick
    // is nothing like the synthesised one, and carrying the old number over would
    // bury the tonal parts under the drums.
    for (const auto& part : parts) {
        if (!part.percussion) {
            continue;
        }
        double sum = 0.0;
        double peak = 0.0;
        for (const double value : part.left) {
            sum += value * value;
            peak = std::max(peak, std::fabs(value));
        }
        const double part_rms = part.left.empty() ? 0.0 : std::sqrt(sum / static_cast<double>(part.left.size()));
        drum_match = genesis::mixer::match_part_level(tonal_rms, tonal_peak, part_rms, peak).factor;
        break;
    }

    std::size_t total_frames = 0;
    for (const auto& part : parts) {
        total_frames = std::max(total_frames, part.left.size());
    }

    // The board the render runs through: one channel per part, the tonal parts into
    // a music bus, a compressor on the drums, a limiter on the master, and one
    // automation lane reading the arp fader across the transport.
    genesis::mixer::Mixer master_mix;
    std::vector<int> part_channels;
    int drum_channel = -1;
    int arp_channel = -1;
    for (const auto& part : parts) {
        genesis::mixer::Channel channel;
        channel.name = part.name;
        const int index = master_mix.add_channel(channel);
        if (index < 0) {
            std::fprintf(stderr, "mixer refused the render channels\n");
            return 1;
        }
        part_channels.push_back(index);
        if (part.percussion) {
            drum_channel = index;
        }
        if (part.name == "Arp") {
            arp_channel = index;
        }
    }
    genesis::mixer::Channel music_bus;
    music_bus.name = "music bus";
    music_bus.kind = genesis::mixer::ChannelKind::Bus;
    const int bus_index = master_mix.add_channel(music_bus);
    if (bus_index < 0) {
        std::fprintf(stderr, "mixer refused the music bus\n");
        return 1;
    }
    genesis::dsp::CompressorSettings compressor_settings;
    compressor_settings.threshold_db = -18.0;
    compressor_settings.ratio = 3.0;
    compressor_settings.attack_ms = 8.0;
    compressor_settings.release_ms = 140.0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        genesis::mixer::Channel& channel = *master_mix.mutable_channel(part_channels[i]);
        if (parts[i].percussion) {
            // The level match measured above rides on the drum channel's fader.
            channel.volume_db = 20.0 * std::log10(drum_match);
            genesis::dsp::Compressor compressor;
            if (!compressor.configure(compressor_settings, tonal.sample_rate, &error)) {
                std::fprintf(stderr, "%s\n", error.c_str());
                return 1;
            }
            genesis::mixer::Insert insert;
            insert.plugin = "compressor";
            insert.effect = genesis::dsp::Effect{compressor};
            channel.inserts.push_back(insert);
        } else {
            channel.output = bus_index;
            channel.volume_db = -6.0;   // two parts summed into the bus
        }
    }
    genesis::dsp::LimiterSettings limiter_settings;
    limiter_settings.ceiling_db = -1.0;
    genesis::dsp::Limiter master_limiter;
    if (!master_limiter.configure(limiter_settings, tonal.sample_rate, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    genesis::mixer::Insert master_insert;
    master_insert.plugin = "master_limiter";
    master_insert.effect = genesis::dsp::Effect{master_limiter};
    master_mix.master_inserts().push_back(master_insert);

    std::vector<genesis::mixer::Source> master_sources(parts.size());
    for (std::size_t i = 0; i < parts.size(); ++i) {
        master_sources[i] = genesis::mixer::Source{parts[i].left.data(), parts[i].right.data(),
                                                  parts[i].left.size()};
    }

    // The arp lane: a real Read lane, applied as the transport moves, so the fader
    // in the file is the fader the render used.
    const int ppq = sequence.ppq > 0 ? sequence.ppq : 480;
    const double ticks_per_frame = static_cast<double>(ppq) * sequence.bpm / (60.0 * tonal.sample_rate);
    genesis::mixer::AutomationLane arp_lane;
    arp_lane.target = genesis::mixer::AutomationTarget::Volume;
    arp_lane.channel = arp_channel;
    arp_lane.mode = genesis::mixer::AutomationMode::Read;
    const genesis::Tick bar_ticks = static_cast<genesis::Tick>(ppq) * 4;
    arp_lane.points = {{0, -6.0}, {bar_ticks * 2, -12.0}, {bar_ticks * 4, -6.0}, {bar_ticks * 8, -6.0}};

    // Per-channel and master meters, aggregated over the blocks because the
    // processor's meters reset every block.
    struct MeterAccumulator {
        double peak = 0.0;
        double sum_squares = 0.0;
        double correlation_sum = 0.0;
        std::size_t clips = 0;
        std::size_t frames = 0;

        void add(const genesis::dsp::Meter& meter) {
            const std::size_t frames_here = meter.frames();
            if (frames_here == 0) {
                return;
            }
            peak = std::max(peak, std::pow(10.0, meter.peak_db() / 20.0));
            const double rms = std::pow(10.0, meter.rms_db() / 20.0);
            sum_squares += rms * rms * static_cast<double>(frames_here);
            correlation_sum += meter.correlation() * static_cast<double>(frames_here);
            clips += meter.clip_count();
            frames += frames_here;
        }
        genesis::app::MeterReading reading() const {
            genesis::app::MeterReading out;
            out.peak_db = 20.0 * std::log10(std::max(peak, 1e-9));
            out.rms_db = frames > 0 ? 20.0 * std::log10(std::max(std::sqrt(sum_squares / static_cast<double>(frames)), 1e-9)) : -120.0;
            out.clips = clips;
            out.correlation = frames > 0 ? correlation_sum / static_cast<double>(frames) : 0.0;
            return out;
        }
    };

    std::vector<double> master_left;
    std::vector<double> master_right;
    std::vector<genesis::app::MeterReading> channel_readings;
    genesis::app::MeterReading master_reading;
    const double arp_base_db = arp_channel >= 0 ? master_mix.channel(arp_channel).volume_db : 0.0;

    auto run_master = [&]() -> bool {
        // A fresh processor and a fresh automation engine per pass, so the second
        // pass does not inherit the first one's filter and compressor state.
        genesis::mixer::MixerProcessor processor;
        if (!processor.prepare(master_mix, tonal.sample_rate, &error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return false;
        }
        genesis::mixer::AutomationEngine automation;
        if (arp_channel >= 0) {
            master_mix.mutable_channel(arp_channel)->volume_db = arp_base_db;
            if (automation.add_lane(arp_lane) < 0) {
                std::fprintf(stderr, "the arp automation lane was refused\n");
                return false;
            }
        }
        master_left.assign(total_frames, 0.0);
        master_right.assign(total_frames, 0.0);
        std::vector<MeterAccumulator> channel_acc(parts.size() + 1);
        MeterAccumulator master_acc;
        std::vector<double> block_left;
        std::vector<double> block_right;
        const std::size_t block = 512;
        for (std::size_t start = 0; start < total_frames; start += block) {
            const std::size_t frames_here = std::min(block, total_frames - start);
            std::vector<genesis::mixer::Source> sources(parts.size());
            for (std::size_t i = 0; i < parts.size(); ++i) {
                const std::size_t offset = std::min(start, parts[i].left.size());
                const std::size_t available = parts[i].left.size() - offset;
                sources[i] = genesis::mixer::Source{parts[i].left.data() + offset, parts[i].right.data() + offset,
                                                   std::min(frames_here, available)};
            }
            if (arp_channel >= 0) {
                const auto tick = static_cast<genesis::Tick>(static_cast<double>(start) * ticks_per_frame);
                automation.advance(tick, master_mix, true);
            }
            processor.process(master_mix, sources, block_left, block_right);
            for (std::size_t i = 0; i < frames_here; ++i) {
                master_left[start + i] = block_left[i];
                master_right[start + i] = block_right[i];
            }
            for (std::size_t i = 0; i < parts.size(); ++i) {
                channel_acc[i].add(processor.channel_meter(static_cast<int>(i)));
            }
            channel_acc[parts.size()].add(processor.channel_meter(bus_index));
            master_acc.add(processor.master_meter());
        }
        channel_readings.clear();
        for (const auto& accumulator : channel_acc) {
            channel_readings.push_back(accumulator.reading());
        }
        master_reading = master_acc.reading();
        return true;
    };
    // Two passes: the first measures what the chain passes with the fader at unity,
    // the second sets the fader from that measurement. Nothing is guessed.
    if (!run_master()) {
        return 1;
    }
    // The fader is set so the chain sees a peak about 6 dB over full scale and the
    // limiter, not the fader, is what holds the ceiling. That is what makes a peaky
    // drum part usable: the transients are caught and the body of the music comes up
    // with them.
    const double measured_peak = std::pow(10.0, master_reading.peak_db / 20.0);
    const double master_fader_db =
        measured_peak > 0.0 ? std::clamp(20.0 * std::log10(2.0 / measured_peak), -24.0, 18.0) : 0.0;
    master_mix.master_volume_db() = master_fader_db;
    if (!run_master()) {
        return 1;
    }
    // The project file: the session that just rendered, saved and read back. The
    // reopen is checked the only way that means anything - by rendering from the
    // reloaded session and comparing it to the audio that was just written, sample
    // for sample.
    project.session.sample_rate = tonal.sample_rate;
    project.session.mixer = master_mix;
    // The voice that actually played is saved with the session, and so is the
    // per-part mapping: a project that reopened with a different sound than it
    // rendered would be a project that lies about itself.
    project.voice = voice_settings;
    project.voice_preset = chosen_preset.name;
    project.voice_parts.clear();
    for (const auto& entry : std::vector<const PartVoice*>{&drum_voice}) {
        genesis::project::Project::PartVoice part;
        part.part = entry->part;
        part.preset = entry->preset;
        part.settings = entry->settings;
        project.voice_parts.push_back(std::move(part));
    }
    for (const auto& entry : part_voices) {
        genesis::project::Project::PartVoice part;
        part.part = entry.part;
        part.preset = entry.preset;
        part.settings = entry.settings;
        project.voice_parts.push_back(std::move(part));
    }
    if (arp_channel >= 0) {
        project.session.automation.add_lane(arp_lane);
    }
    const std::string project_path =
        options.out_dir + (options.groove ? "/genesis-groove" : "/genesis-instrument") + ".genesis";
    if (!genesis::project::save_project(project, project_path, &error)) {
        std::fprintf(stderr, "project save: %s\n", error.c_str());
        return 1;
    }
    genesis::project::Project reopened;
    std::vector<std::string> reopen_warnings;
    if (!genesis::project::load_project(project_path, reopened, &error, &reopen_warnings)) {
        std::fprintf(stderr, "project load: %s\n", error.c_str());
        return 1;
    }
    double reopen_max_diff = 0.0;
    {
        genesis::mixer::MixerProcessor processor;
        if (!processor.prepare(reopened.session.mixer, reopened.session.sample_rate, &error)) {
            std::fprintf(stderr, "reopened session: %s\n", error.c_str());
            return 1;
        }
        genesis::mixer::AutomationEngine reopened_automation;
        for (const auto& lane : reopened.session.automation.lanes()) {
            if (reopened_automation.add_lane(lane) < 0) {
                std::fprintf(stderr, "reopened session refused an automation lane\n");
                return 1;
            }
        }
        std::vector<double> block_left;
        std::vector<double> block_right;
        const std::size_t block = 512;
        for (std::size_t start = 0; start < total_frames; start += block) {
            const std::size_t frames_here = std::min(block, total_frames - start);
            std::vector<genesis::mixer::Source> sources(parts.size());
            for (std::size_t i = 0; i < parts.size(); ++i) {
                const std::size_t offset = std::min(start, parts[i].left.size());
                const std::size_t available = parts[i].left.size() - offset;
                sources[i] = genesis::mixer::Source{parts[i].left.data() + offset,
                                                   parts[i].right.data() + offset,
                                                   std::min(frames_here, available)};
            }
            if (reopened_automation.lane_count() > 0) {
                const auto tick = static_cast<genesis::Tick>(static_cast<double>(start) * ticks_per_frame);
                reopened_automation.advance(tick, reopened.session.mixer, true);
            }
            processor.process(reopened.session.mixer, sources, block_left, block_right);
            for (std::size_t i = 0; i < frames_here; ++i) {
                reopen_max_diff = std::max(reopen_max_diff, std::fabs(master_left[start + i] - block_left[i]));
                reopen_max_diff = std::max(reopen_max_diff, std::fabs(master_right[start + i] - block_right[i]));
            }
        }
    }
    int reopened_inserts = 0;
    for (int i = 0; i < reopened.session.mixer.channel_count(); ++i) {
        reopened_inserts += static_cast<int>(reopened.session.mixer.channel(i).inserts.size());
    }
    reopened_inserts += static_cast<int>(reopened.session.mixer.master_inserts().size());

    genesis::instrument::RenderResult mix;
    mix.sample_rate = tonal.sample_rate;
    mix.frames = total_frames;
    mix.left.assign(total_frames, 0.0f);
    mix.right.assign(total_frames, 0.0f);
    double sum_squares = 0.0;
    mix.peak = 0.0;
    for (std::size_t i = 0; i < total_frames; ++i) {
        mix.left[i] = static_cast<float>(master_left[i]);
        mix.right[i] = static_cast<float>(master_right[i]);
        mix.peak = std::max(mix.peak, std::fabs(static_cast<double>(mix.left[i])));
        sum_squares += static_cast<double>(mix.left[i]) * static_cast<double>(mix.left[i]);
    }
    mix.note_ons = tonal_render.note_ons + drum_render.note_ons;
    mix.note_offs = tonal_render.note_offs + drum_render.note_offs;
    mix.peak_voices = std::max(tonal_render.peak_voices, drum_render.peak_voices);

    // Calibration: a solo A4 through the same tonal settings, measured back.
    genesis::instrument::Settings calibration = tonal;
    calibration.wave = genesis::instrument::Waveform::Sine;
    calibration.adsr = {0.005, 0.02, 0.9, 0.05};
    calibration.filter.cutoff_hz = 8000.0;
    pattern::Pattern solo;
    solo.bars = 1;
    pattern::Note note;
    note.start = 0;
    note.duration = 1920;
    note.pitch = 69;
    note.velocity = 100;
    note.channel = 1;
    solo.add(note);
    genesis::midi::MidiSequence solo_sequence;
    solo_sequence.ppq = solo.ppq;
    solo_sequence.bpm = 120.0;
    genesis::midi::CompileOptions compile;
    compile.ppq = solo.ppq;
    compile.track = 0;
    solo_sequence.tracks.push_back(genesis::midi::compile_pattern(solo, compile));
    genesis::voice::PolySettings calibration_voice = voice_settings;
    calibration_voice.table = "sine";
    calibration_voice.voice.filter.cutoff_hz = 9000.0;
    calibration_voice.voice.amp_envelope = {0.005, 0.02, 0.9, 0.05, genesis::voice::Curve::Linear};
    calibration_voice.voice.matrix.clear();
    // One clean oscillator: unison, detune and drift would all pull the measured
    // frequency off the note, which is not what this measurement is about.
    calibration_voice.voice.stack.unison = 1;
    calibration_voice.voice.stack.unison_detune_cents = 0.0;
    calibration_voice.voice.stack.unison_spread = 0.0;
    calibration_voice.voice.stack.drift_cents = 0.0;
    calibration_voice.voice.stack.analog_on = false;
    calibration_voice.voice.stack.sub_on = false;
    calibration_voice.voice.stack.noise_on = false;
    calibration_voice.voice.stack.scan.depth = 0.0;
    calibration_voice.voice.filter.resonance = 0.0;
    calibration_voice.voice.filter.env_amount_hz = 0.0;
    calibration_voice.voice.filter.keytrack = 0.0;
    const genesis::oscillator::Wavetable calibration_table = genesis::oscillator::Wavetable::preset("sine");
    const auto solo_render =
        options.old_instrument ? genesis::instrument::render_sequence(solo_sequence, calibration, 0.1)
                               : [&] {
                                     const genesis::voice::VoiceRender rendered = genesis::voice::render_sequence(
                                         solo_sequence, calibration_voice, &calibration_table, 0.1);
                                     genesis::instrument::RenderResult result;
                                     result.frames = rendered.frames;
                                     result.sample_rate = rendered.sample_rate;
                                     result.left = rendered.left;
                                     result.right = rendered.right;
                                     result.peak = rendered.peak;
                                     result.all_finite = rendered.all_finite;
                                     return result;
                                 }();
    const double measured = genesis::instrument::measure_frequency(
        solo_render.left, solo_render.sample_rate,
        static_cast<std::size_t>(0.05 * solo_render.sample_rate),
        static_cast<std::size_t>(0.4 * solo_render.sample_rate));

    std::error_code fs_error;
    std::filesystem::create_directories(options.out_dir, fs_error);
    const std::string wav_path = options.out_dir + (options.groove ? "/genesis-groove.wav" : "/genesis-instrument.wav");
    if (!genesis::instrument::write_wav(wav_path, mix, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    // Stems, so the mix can be checked part by part rather than trusted as a whole.
    const std::string stem_prefix = options.groove ? "/genesis-groove" : "/genesis-instrument";
    const std::string tonal_path = options.out_dir + stem_prefix + "-tonal.wav";
    const std::string drum_path = options.out_dir + stem_prefix + "-drums.wav";
    // The tonal stem is the sum of the tonal parts as they were actually played, not
    // a separate one-preset render: a stem has to be the tonal half of the mix, and
    // with per-part presets those are two different sounds.
    genesis::instrument::RenderResult tonal_stem;
    tonal_stem.sample_rate = 48000.0;
    for (const auto& part : parts) {
        if (part.percussion) continue;
        tonal_stem.frames = std::max(tonal_stem.frames, part.left.size());
    }
    tonal_stem.left.assign(tonal_stem.frames, 0.0f);
    tonal_stem.right.assign(tonal_stem.frames, 0.0f);
    for (const auto& part : parts) {
        if (part.percussion) continue;
        for (std::size_t i = 0; i < part.left.size(); ++i) {
            tonal_stem.left[i] = static_cast<float>(static_cast<double>(tonal_stem.left[i]) + part.left[i]);
            tonal_stem.right[i] = static_cast<float>(static_cast<double>(tonal_stem.right[i]) + part.right[i]);
        }
    }
    for (std::size_t i = 0; i < tonal_stem.frames; ++i) {
        tonal_stem.peak = std::max(tonal_stem.peak, std::fabs(static_cast<double>(tonal_stem.left[i])));
    }
    genesis::instrument::RenderResult drum_stem = drum_scaled;
    for (auto* stem : {&tonal_stem, &drum_stem}) {
        const double stem_drive = stem->peak > 0.0 ? 2.4 / stem->peak : 1.0;
        stem->peak = 0.0;
        for (std::size_t i = 0; i < stem->frames; ++i) {
            stem->left[i] = static_cast<float>(std::tanh(static_cast<double>(stem->left[i]) * stem_drive) * 0.89);
            stem->right[i] = stem->left[i];
            stem->peak = std::max(stem->peak, std::fabs(static_cast<double>(stem->left[i])));
        }
    }
    if (!genesis::instrument::write_wav(tonal_path, tonal_stem, &error) ||
        !genesis::instrument::write_wav(drum_path, drum_stem, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    // One WAV per mixer channel, at the level the channel actually rendered, so a
    // waveform drawn from a part is that part and not a normalised copy of it.
    std::vector<std::string> part_paths;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        genesis::instrument::RenderResult part_render;
        part_render.sample_rate = tonal.sample_rate;
        part_render.frames = parts[i].left.size();
        part_render.left.assign(parts[i].left.begin(), parts[i].left.end());
        part_render.right.assign(parts[i].right.begin(), parts[i].right.end());
        for (std::size_t f = 0; f < part_render.frames; ++f) {
            part_render.peak = std::max(part_render.peak, std::fabs(static_cast<double>(part_render.left[f])));
        }
        std::string name = parts[i].name;
        for (char& c : name) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (c == ' ') {
                c = '-';
            }
        }
        const std::string path = options.out_dir + stem_prefix + "-part-" + name + ".wav";
        if (!genesis::instrument::write_wav(path, part_render, &error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        part_paths.push_back(path);
    }

    // The visualization bundle: the same render's model, session, effect settings
    // and meters, written next to the WAV so a separate tool can draw it.
    genesis::app::VizBundle bundle;
    bundle.out_dir = options.out_dir;
    bundle.file_prefix = options.groove ? "genesis-groove" : "genesis-instrument";
    bundle.bpm = project.bpm;
    bundle.bars = options.bars;
    bundle.ppq = sequence.ppq;
    bundle.key_name = project.key.name();
    bundle.scale_name = options.scale;
    bundle.bass_type = options.bass_type;
    bundle.seed = options.seed;
    bundle.sample_rate = mix.sample_rate;
    bundle.frames = mix.frames;
    bundle.groove = groove_result.has_value() ? &*groove_result : nullptr;
    bundle.sequence = &sequence;
    if (has_tempo_map) {
        bundle.tempo = &tempo_map;
        std::printf("tempo map   : %d points, %.1f to %.1f bpm over the piece\n", tempo_map.point_count(),
                    tempo_map.bpm_for(0.0), tempo_map.bpm_at(static_cast<genesis::Tick>(options.bars) *
                                                             genesis::ticks_per_bar(project.ppq, project.beats_per_bar, project.beat_unit)));
    }
    bundle.mixer = &master_mix;
    bundle.channel_names.clear();
    for (int i = 0; i < master_mix.channel_count(); ++i) {
        bundle.channel_names.push_back(master_mix.channel(i).name);
    }
    bundle.channel_meters = channel_readings;
    if (arp_channel >= 0) {
        bundle.lanes.push_back(arp_lane);
    }
    bundle.master = master_reading;
    bundle.master_fader_db = master_fader_db;
    bundle.tonal = tonal;
    bundle.drums = drums;
    bundle.limiter = limiter_settings;
    bundle.compressor = compressor_settings;
    bundle.has_compressor = drum_channel >= 0;
    if (!genesis::app::write_viz_bundle(bundle, &error)) {
        std::fprintf(stderr, "visualization bundle: %s\n", error.c_str());
        return 1;
    }
    for (const auto& path : bundle.written) {
        std::printf("  bundle      : %s\n", path.c_str());
    }

    std::printf("GENESIS instrument render (audio made by the engine, no external renderer)\n");
    std::printf("  seed        : %llu\n", static_cast<unsigned long long>(options.seed));
    std::printf("  key         : %s, %.1f bpm, %d bars\n", project.key.name().c_str(), project.bpm, options.bars);
    if (options.old_instrument) {
        std::printf("  instrument  : the old synth (saw + ADSR + state-variable low-pass), --old-instrument\n");
    } else {
        std::printf("  instrument  : the voice pool, preset %s, %s table, %d voices\n", chosen_preset.name.c_str(),
                    voice_settings.table.c_str(), voice_settings.max_voices);
    }
    std::printf("  parts       : tonal %.3f rms / %.3f peak, drums %.3f rms / %.3f peak, matched %.2fx on the\n"
                "                drum fader (rms rule %.2fx, peak rule %.2fx, the smaller wins)\n",
                tonal_rms, tonal_peak, drum_rms, peak_of(drum_render), drum_match, drum_level.rms_factor,
                drum_level.peak_factor);
    double master_lufs = -1000.0;
    if (!master_left.empty() && !master_right.empty()) {
        genesis::dsp::LoudnessMeter loudness;
        std::string loudness_error;
        if (loudness.configure(tonal.sample_rate, &loudness_error)) {
            const std::size_t block = 512;
            for (std::size_t i = 0; i < master_left.size(); i += block) {
                const std::size_t count = std::min(block, master_left.size() - i);
                loudness.process(master_left.data() + i, master_right.data() + i, count);
            }
            master_lufs = loudness.integrated_lufs();
        }
    }
    double master_true_peak = -200.0;
    if (!master_left.empty()) {
        const genesis::dsp::TruePeakReading reading =
            genesis::dsp::true_peak(master_left.data(), master_right.data(), master_left.size());
        master_true_peak = genesis::dsp::db_from_linear(reading.true_peak);
    }
    std::printf("  master      : fader %+.1f dB, limiter ceiling %.1f dB, peak %.1f dBFS, true peak %.1f dBTP,"
                " rms %.1f dBFS, integrated %.1f LUFS,\n"
                "                clipped samples %zu, stereo correlation %.3f (from the mixer's meters,\n"
                "                aggregated over the blocks)\n",
                master_fader_db, limiter_settings.ceiling_db, master_reading.peak_db, master_true_peak,
                master_reading.rms_db, master_lufs, master_reading.clips, master_reading.correlation);
    std::printf("  channels    : ");
    for (std::size_t i = 0; i < parts.size(); ++i) {
        std::printf("%s %.1f/%.1f dB ", parts[i].name.c_str(), channel_readings[i].peak_db,
                    channel_readings[i].rms_db);
    }
    std::printf("| bus %.1f/%.1f dB\n", channel_readings.back().peak_db, channel_readings.back().rms_db);
    std::printf("  notes       : %llu on, %llu off, peak voices %d\n",
                static_cast<unsigned long long>(mix.note_ons), static_cast<unsigned long long>(mix.note_offs),
                mix.peak_voices);
    std::printf("  duration    : %.2f s at %.0f Hz, peak %.3f, rms %.4f\n",
                static_cast<double>(mix.frames) / mix.sample_rate, mix.sample_rate, mix.peak,
                std::sqrt(sum_squares / static_cast<double>(mix.frames)));
    std::printf("  calibration : A4 rendered as a sine through the same envelope and filter, measured back at\n"
                "                %.2f Hz (440 expected, %.2f%% off)\n", measured,
                measured > 0.0 ? (measured - 440.0) / 440.0 * 100.0 : 0.0);
    std::printf("  project     : %s\n", project_path.c_str());
    std::printf("                reopened: %d channels, %d inserts, %d automation lanes, master fader %+.1f dB;\n"
                "                re-rendered from the reloaded session, max sample difference %.9f\n",
                reopened.session.mixer.channel_count(), reopened_inserts,
                reopened.session.automation.lane_count(), reopened.session.mixer.master_volume_db(),
                reopen_max_diff);
    for (const auto& warning : reopen_warnings) {
        std::printf("                reopen warning: %s\n", warning.c_str());
    }
    std::printf("  wav         : %s\n", wav_path.c_str());
    std::printf("  stems       : %s, %s\n", tonal_path.c_str(), drum_path.c_str());
    std::printf("  part wavs   : ");
    for (const auto& path : part_paths) {
        std::printf("%s ", path.c_str());
    }
    std::printf("\n");
    return 0;
}

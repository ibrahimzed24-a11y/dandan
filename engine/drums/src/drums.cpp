#include "genesis/drums/drums.hpp"

#include <algorithm>
#include <cmath>

namespace genesis::drums {
namespace {

// Bjorklund's method for the Euclidean distribution: `pulses` hits spread as
// evenly as possible over `steps` positions.
std::vector<bool> euclidean(int pulses, int steps) {
    std::vector<bool> grid(static_cast<std::size_t>(std::max(0, steps)), false);
    if (pulses <= 0 || steps <= 0) {
        return grid;
    }
    const int hits = std::min(pulses, steps);
    for (int i = 0; i < hits; ++i) {
        const int position = static_cast<int>(std::floor(static_cast<double>(i) * steps / hits));
        grid[static_cast<std::size_t>(position)] = true;
    }
    return grid;
}

Channel make_channel(Instrument instrument, int steps, int midi_note, int velocity) {
    Channel channel;
    channel.instrument = instrument;
    channel.name = instrument_name(instrument);
    channel.midi_note = midi_note;
    channel.steps.assign(static_cast<std::size_t>(steps), Step{});
    for (auto& step : channel.steps) {
        step.velocity = velocity;
    }
    return channel;
}

void place(Channel& channel, const std::vector<bool>& grid, int velocity) {
    for (std::size_t i = 0; i < grid.size() && i < channel.steps.size(); ++i) {
        if (grid[i]) {
            channel.steps[i].on = true;
            channel.steps[i].velocity = velocity;
        }
    }
}

}  // namespace

std::string kick_feel_name(KickFeel feel) {
    switch (feel) {
        case KickFeel::FourOnFloor: return "four_on_floor";
        case KickFeel::Offbeat: return "offbeat";
        case KickFeel::Broken: return "broken";
        case KickFeel::HalfTime: return "half_time";
        case KickFeel::DoubleTime: return "double_time";
    }
    return "four_on_floor";
}

std::optional<KickFeel> parse_kick_feel(std::string_view name) {
    for (const KickFeel feel : {KickFeel::FourOnFloor, KickFeel::Offbeat, KickFeel::Broken, KickFeel::HalfTime,
                                KickFeel::DoubleTime}) {
        if (kick_feel_name(feel) == name) {
            return feel;
        }
    }
    return std::nullopt;
}

std::string instrument_name(Instrument instrument) {
    switch (instrument) {
        case Instrument::Kick: return "Kick";
        case Instrument::Snare: return "Snare";
        case Instrument::Clap: return "Clap";
        case Instrument::ClosedHat: return "Closed Hat";
        case Instrument::OpenHat: return "Open Hat";
        case Instrument::Ride: return "Ride";
        case Instrument::Crash: return "Crash";
        case Instrument::Shaker: return "Shaker";
        case Instrument::Tom: return "Tom";
        case Instrument::Conga: return "Conga";
        case Instrument::Percussion: return "Percussion";
        case Instrument::User: return "User";
    }
    return "Percussion";
}

int default_midi_note(Instrument instrument) {
    switch (instrument) {
        case Instrument::Kick: return 36;
        case Instrument::Snare: return 38;
        case Instrument::Clap: return 39;
        case Instrument::ClosedHat: return 42;
        case Instrument::OpenHat: return 46;
        case Instrument::Ride: return 51;
        case Instrument::Crash: return 49;
        case Instrument::Shaker: return 70;
        case Instrument::Tom: return 45;
        case Instrument::Conga: return 63;
        case Instrument::Percussion: return 67;
        case Instrument::User: return 60;
    }
    return 60;
}

Tick Pattern::length_ticks() const noexcept {
    return genesis::ticks_per_bar(ppq, beats_per_bar, beat_unit) * static_cast<Tick>(std::max(1, bars));
}

Tick Pattern::step_duration() const noexcept {
    const Tick beat = genesis::ticks_per_beat(ppq, beat_unit);
    return std::max<Tick>(1, beat / std::max(1, resolution));
}

int Pattern::step_count() const noexcept {
    std::size_t longest = 0;
    for (const auto& strip : channels) {
        longest = std::max(longest, strip.steps.size());
    }
    return static_cast<int>(longest);
}

bool Pattern::valid(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (channels.empty()) return fail("drum pattern has no channels");
    if (resolution < 1 || resolution > 16) return fail("drum resolution must be 1..16");
    if (bars < 1 || bars > 64) return fail("drum pattern bars must be 1..64");
    if (swing < 0.0 || swing > 0.75) return fail("drum swing must be in [0, 0.75]");
    for (const auto& strip : channels) {
        if (strip.steps.empty()) return fail("a drum channel has no steps");
        if (strip.steps.size() > 64) return fail("a drum channel cannot exceed 64 steps");
        for (const auto& step : strip.steps) {
            if (step.velocity < 1 || step.velocity > 127) return fail("drum step velocity out of range");
            if (step.probability < 0.0 || step.probability > 1.0) return fail("drum step probability must be in [0,1]");
            if (step.ratchet < 1 || step.ratchet > 4) return fail("drum step ratchet must be 1..4");
            if (step.offset_ticks < -480 || step.offset_ticks > 480) return fail("drum step offset is out of range");
        }
    }
    return true;
}

pattern::Pattern Pattern::to_pattern() const {
    pattern::Pattern out;
    out.name = "Drums";
    out.ppq = ppq;
    out.bars = bars;
    out.beats_per_bar = beats_per_bar;
    out.beat_unit = beat_unit;
    out.track = 2;

    const bool any_solo =
        std::any_of(channels.begin(), channels.end(), [](const Channel& strip) { return strip.solo; });
    const Tick step_ticks = step_duration();
    const Tick total = length_ticks();
    for (const auto& strip : channels) {
        if (strip.mute || (any_solo && !strip.solo) || strip.steps.empty()) {
            continue;
        }
        const Tick channel_length = static_cast<Tick>(strip.steps.size()) * step_ticks;
        for (Tick loop_start = 0; loop_start < total; loop_start += std::max<Tick>(1, channel_length)) {
            for (std::size_t i = 0; i < strip.steps.size(); ++i) {
                const Step& step = strip.steps[i];
                if (!step.on) {
                    continue;
                }
                Tick start = loop_start + static_cast<Tick>(i) * step_ticks + static_cast<Tick>(step.offset_ticks);
                if ((i % 2) == 1) {
                    // Swing delays every second step of the grid.
                    start += static_cast<Tick>(std::llround(swing * static_cast<double>(step_ticks)));
                }
                if (start < 0 || start >= total) {
                    continue;
                }
                const int ratchet = std::clamp(step.ratchet, 1, 4);
                const Tick slice = std::max<Tick>(1, step_ticks / ratchet);
                for (int repeat = 0; repeat < ratchet; ++repeat) {
                    pattern::Note note;
                    note.start = start + static_cast<Tick>(repeat) * slice;
                    if (note.start >= total) {
                        continue;
                    }
                    note.duration = std::max<Tick>(1, slice / 2);
                    note.pitch = strip.midi_note;
                    note.velocity = std::clamp(step.velocity, kMinVelocity, kMaxVelocity);
                    note.channel = midi_channel;
                    out.add(note);
                }
            }
            if (loop_start + channel_length >= total) {
                break;
            }
        }
    }
    out.sort_notes();
    return out;
}

bool validate(const Settings& settings, std::string* error) {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (settings.bars < 1 || settings.bars > 64) return fail("drum bars must be 1..64");
    if (settings.resolution < 1 || settings.resolution > 16) return fail("drum resolution must be 1..16");
    if (settings.swing < 0.0 || settings.swing > 0.75) return fail("drum swing must be in [0, 0.75]");
    if (settings.kick_pulses < 0 || settings.kick_pulses > 64) return fail("drum kick pulses out of range");
    if (settings.hat_pulses < 0 || settings.hat_pulses > 64) return fail("drum hat pulses out of range");
    if (settings.step_probability < 0.0 || settings.step_probability > 1.0) {
        return fail("drum step probability must be in [0,1]");
    }
    if (settings.ghost_probability < 0.0 || settings.ghost_probability > 1.0) {
        return fail("drum ghost probability must be in [0,1]");
    }
    if (settings.accent < 0.0 || settings.accent > 1.0) return fail("drum accent must be in [0,1]");
    if (settings.velocity < 1 || settings.velocity > 127) return fail("drum velocity out of range");
    if (settings.ratchet < 1 || settings.ratchet > 4) return fail("drum ratchet must be 1..4");
    if (settings.polyrhythm_steps < 0 || settings.polyrhythm_steps > 64) {
        return fail("drum polyrhythm length must be 0..64");
    }
    return true;
}

Pattern generate(const Settings& settings, Rng& rng, const std::vector<double>* density_per_bar) {
    Pattern pattern;
    pattern.ppq = settings.ppq;
    pattern.bars = settings.bars;
    pattern.beats_per_bar = settings.beats_per_bar;
    pattern.beat_unit = settings.beat_unit;
    pattern.resolution = settings.resolution;
    pattern.swing = settings.swing;

    const int steps = settings.resolution * settings.beats_per_bar * std::max(1, settings.bars);
    const int velocity = settings.velocity;
    const int accent_lift = static_cast<int>(std::llround(settings.accent * static_cast<double>(127 - velocity)));

    // The per-bar multiplier in force at a step, 1.0 when the caller passed none.
    const int steps_per_bar = std::max(1, settings.resolution * settings.beats_per_bar);
    auto density_at = [&](int step_index) {
        if (density_per_bar == nullptr || density_per_bar->empty()) {
            return 1.0;
        }
        const std::size_t bar = static_cast<std::size_t>(step_index / steps_per_bar);
        return (*density_per_bar)[std::min(bar, density_per_bar->size() - 1)];
    };

    auto add_accent = [&](Channel& channel) {
        for (std::size_t i = 0; i < channel.steps.size(); ++i) {
            if (!channel.steps[i].on) {
                continue;
            }
            if ((static_cast<int>(i) % settings.resolution) == 0) {
                channel.steps[i].accent = true;
                channel.steps[i].velocity = std::min(kMaxVelocity, channel.steps[i].velocity + accent_lift);
            }
            const double keep = std::clamp(settings.step_probability * density_at(static_cast<int>(i)), 0.0, 1.0);
            if (!rng.chance(keep)) {
                channel.steps[i].on = false;
            }
        }
    };

    // Kick.
    Channel kick = make_channel(Instrument::Kick, steps, default_midi_note(Instrument::Kick), velocity);
    switch (settings.kick_feel) {
        case KickFeel::FourOnFloor:
            for (int i = 0; i < steps; i += std::max(1, settings.resolution)) {
                kick.steps[static_cast<std::size_t>(i)].on = true;
            }
            break;
        case KickFeel::Offbeat:
            for (int i = settings.resolution / 2; i < steps; i += std::max(1, settings.resolution)) {
                kick.steps[static_cast<std::size_t>(i)].on = true;
            }
            break;
        case KickFeel::Broken: {
            const std::vector<bool> grid = euclidean(settings.kick_pulses, steps);
            place(kick, grid, velocity);
            for (int i = 0; i < steps; i += std::max(1, settings.resolution)) {
                if (rng.chance(0.5)) {
                    kick.steps[static_cast<std::size_t>(i)].on = true;
                }
            }
            break;
        }
        case KickFeel::HalfTime:
            for (int i = 0; i < steps; i += std::max(1, settings.resolution * 2)) {
                kick.steps[static_cast<std::size_t>(i)].on = true;
            }
            break;
        case KickFeel::DoubleTime:
            for (int i = 0; i < steps; i += std::max(1, settings.resolution / 2)) {
                kick.steps[static_cast<std::size_t>(i)].on = true;
            }
            break;
    }
    add_accent(kick);
    pattern.channels.push_back(kick);

    // Snare and clap on the backbeat, clap offset from the snare by a step so the
    // two do not always land together.
    Channel snare = make_channel(Instrument::Snare, steps, default_midi_note(Instrument::Snare),
                                 static_cast<int>(std::llround(velocity * 0.9)));
    for (int i = settings.resolution; i < steps; i += std::max(1, settings.resolution * 2)) {
        snare.steps[static_cast<std::size_t>(i)].on = true;
    }
    add_accent(snare);
    pattern.channels.push_back(snare);

    Channel clap = make_channel(Instrument::Clap, steps, default_midi_note(Instrument::Clap),
                                static_cast<int>(std::llround(velocity * 0.85)));
    place(clap, euclidean(settings.clap_pulses, steps), clap.steps.empty() ? velocity : clap.steps[0].velocity);
    add_accent(clap);
    pattern.channels.push_back(clap);

    // Hats: Euclidean base plus ghost notes between the main hits.
    Channel hat = make_channel(Instrument::ClosedHat, steps, default_midi_note(Instrument::ClosedHat),
                               static_cast<int>(std::llround(velocity * 0.7)));
    place(hat, euclidean(settings.hat_pulses, steps), hat.steps.empty() ? velocity : hat.steps[0].velocity);
    for (std::size_t i = 0; i < hat.steps.size(); ++i) {
        auto& step = hat.steps[i];
        const double ghost = std::clamp(settings.ghost_probability * density_at(static_cast<int>(i)), 0.0, 1.0);
        if (!step.on && rng.chance(ghost)) {
            step.on = true;
            step.ghost = true;
            step.velocity = std::max(kMinVelocity, static_cast<int>(std::llround(velocity * 0.35)));
        }
    }
    add_accent(hat);
    pattern.channels.push_back(hat);

    if (settings.open_hat_every > 0) {
        Channel open = make_channel(Instrument::OpenHat, steps, default_midi_note(Instrument::OpenHat),
                                    static_cast<int>(std::llround(velocity * 0.6)));
        for (int i = settings.open_hat_every - 1; i < steps; i += settings.open_hat_every) {
            open.steps[static_cast<std::size_t>(i)].on = true;
        }
        add_accent(open);
        pattern.channels.push_back(open);
    }

    // Shaker can run on its own step count, which is where polyrhythm comes from.
    const int shaker_steps = settings.polyrhythm_steps > 0 ? settings.polyrhythm_steps : steps;
    Channel shaker = make_channel(Instrument::Shaker, shaker_steps, default_midi_note(Instrument::Shaker),
                                  static_cast<int>(std::llround(velocity * 0.55)));
    place(shaker, euclidean(settings.shaker_pulses, shaker_steps), shaker.steps.empty() ? velocity : shaker.steps[0].velocity);
    add_accent(shaker);
    pattern.channels.push_back(shaker);

    if (settings.tom_pulses > 0) {
        Channel toms = make_channel(Instrument::Tom, steps, default_midi_note(Instrument::Tom),
                                    static_cast<int>(std::llround(velocity * 0.75)));
        place(toms, euclidean(settings.tom_pulses, steps), toms.steps.empty() ? velocity : toms.steps[0].velocity);
        add_accent(toms);
        pattern.channels.push_back(toms);
    }

    if (settings.conga_pulses > 0) {
        Channel conga = make_channel(Instrument::Conga, steps, default_midi_note(Instrument::Conga),
                                     static_cast<int>(std::llround(velocity * 0.65)));
        place(conga, euclidean(settings.conga_pulses, steps), conga.steps.empty() ? velocity : conga.steps[0].velocity);
        add_accent(conga);
        pattern.channels.push_back(conga);
    }

    // Ratchets on the hats, and a fill in the last bar.
    if (settings.ratchet > 1) {
        for (auto& channel : pattern.channels) {
            if (channel.instrument != Instrument::ClosedHat) {
                continue;
            }
            for (auto& step : channel.steps) {
                if (step.on && !step.ghost && rng.chance(0.25)) {
                    step.ratchet = settings.ratchet;
                }
            }
        }
    }
    if (settings.fill_last_bar && settings.bars > 1) {
        const int bar_steps = settings.resolution * settings.beats_per_bar;
        for (auto& channel : pattern.channels) {
            if (channel.instrument != Instrument::Snare && channel.instrument != Instrument::Tom &&
                channel.instrument != Instrument::Percussion) {
                continue;
            }
            for (int i = steps - bar_steps / 2; i < steps; ++i) {
                if (i < 0 || i >= static_cast<int>(channel.steps.size())) {
                    continue;
                }
                if (rng.chance(0.6)) {
                    channel.steps[static_cast<std::size_t>(i)].on = true;
                    channel.steps[static_cast<std::size_t>(i)].velocity =
                        std::max(kMinVelocity, static_cast<int>(std::llround(velocity * 0.7)));
                }
            }
        }
    }

    for (auto& channel : pattern.channels) {
        for (auto& step : channel.steps) {
            step.probability = 1.0;   // probability is applied at generation time here
            if (step.on && rng.chance(0.15)) {
                step.offset_ticks = static_cast<int>(std::llround(rng.next_double() * 12.0)) - 6;
            }
        }
    }
    return pattern;
}

}  // namespace genesis::drums

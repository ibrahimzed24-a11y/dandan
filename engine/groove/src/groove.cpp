#include "genesis/groove/groove.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "genesis/intelligence/context.hpp"

namespace genesis::groove {

std::string layer_name(Layer layer) {
    switch (layer) {
        case Layer::Drums: return "drums";
        case Layer::Bass: return "bass";
        case Layer::Arp: return "arp";
    }
    return "drums";
}

std::vector<Layer> all_layers() { return {Layer::Drums, Layer::Bass, Layer::Arp}; }

bool Locks::locked(Layer layer) const {
    switch (layer) {
        case Layer::Drums: return drums;
        case Layer::Bass: return bass;
        case Layer::Arp: return arp;
    }
    return false;
}

void Locks::set(Layer layer, bool value) {
    switch (layer) {
        case Layer::Drums: drums = value; break;
        case Layer::Bass: bass = value; break;
        case Layer::Arp: arp = value; break;
    }
}

bool Groove::valid(std::string* error) const {
    if (ppq < kMinPpq || ppq > kMaxPpq) {
        if (error != nullptr) {
            *error = "groove ppq out of range";
        }
        return false;
    }
    if (bars <= 0 || bars > 32) {
        if (error != nullptr) {
            *error = "groove bars must be 1..32";
        }
        return false;
    }
    if (!drums.valid(error) || !bass.validate(error)) {
        return false;
    }
    std::string arp_error;
    // The arpeggio pattern itself is validated as a pattern, since its settings
    // are not stored in the groove.
    if (!arp.validate(&arp_error)) {
        if (error != nullptr) {
            *error = arp_error;
        }
        return false;
    }
    return true;
}

bool Request::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) return fail("groove ppq out of range");
    if (bars <= 0 || bars > 32) return fail("groove bars must be 1..32");
    if (beats_per_bar <= 0 || beat_unit <= 0) return fail("groove meter must be positive");
    if (bpm < 20.0 || bpm > 300.0) return fail("groove bpm out of range");
    if (swing < 0.0 || swing > 0.75) return fail("groove swing must be in [0, 0.75]");
    if (arp_octaves < 1 || arp_octaves > 4) return fail("groove arp octaves must be 1..4");
    if (context_density_lift < 0.0 || context_density_lift > 1.0) {
        return fail("groove context_density_lift must be in [0,1]");
    }
    if (context_gate_lift < 0.0 || context_gate_lift > 1.0) {
        return fail("groove context_gate_lift must be in [0,1]");
    }
    if (!drums::validate(drums, error)) return false;
    if (!bass.validate(error)) return false;
    if (!arp.validate(error)) return false;
    return true;
}

std::uint64_t layer_seed(std::uint64_t seed, Layer layer) {
    // The layer name is part of the seed text, so the streams are unrelated but
    // each one is fixed for a given groove seed.
    const std::string text = "genesis/groove/" + layer_name(layer) + "/" + std::to_string(seed);
    return hash_seed(text);
}

namespace {

void apply_shared_state(const Request& request, drums::Settings& drums, bassline::Settings& bass,
                        arpeggiator::Settings& arp) {
    drums.ppq = request.ppq;
    drums.bars = request.bars;
    drums.beats_per_bar = request.beats_per_bar;
    drums.beat_unit = request.beat_unit;
    drums.swing = request.swing;

    bass.ppq = request.ppq;
    bass.bars = request.bars;
    bass.beats_per_bar = request.beats_per_bar;
    bass.beat_unit = request.beat_unit;
    bass.swing = request.swing;

    arp.ppq = request.ppq;
    arp.bars = request.bars;
    arp.beats_per_bar = request.beats_per_bar;
    arp.beat_unit = request.beat_unit;
    arp.octaves = request.arp_octaves;
}

}  // namespace

namespace {

// The per-bar curve the shared context asks for, or empty when the caller did not ask
// for one. Empty means the generator is called exactly as it was before the context
// existed, so an old project regenerates byte for byte. The curve only depends on the
// bar's tension and the lift, so bass density and arp gate share it.
std::vector<double> context_curve(const Request& request, const harmony::Progression& progression,
                                  double lift) {
    if (lift <= 0.0) {
        return {};
    }
    intelligence::ContextSettings settings;
    settings.ppq = request.ppq;
    settings.beats_per_bar = request.beats_per_bar;
    settings.beat_unit = request.beat_unit;
    settings.phrase_bars = 4;
    settings.tension_lift = lift;
    intelligence::MusicalContext context;
    if (!context.prepare(request.key, progression, settings, nullptr)) {
        return {};
    }
    return context.density_curve(request.bars);
}

}  // namespace

Groove generate(const Request& request, const Groove* previous, const Locks& locks) {
    Groove out;
    out.key = request.key;
    out.ppq = request.ppq;
    out.bars = request.bars;
    out.beats_per_bar = request.beats_per_bar;
    out.beat_unit = request.beat_unit;
    out.bpm = request.bpm;
    out.swing = request.swing;
    out.seed = request.seed;

    // Harmony first: bass and arpeggio are both written against it, so it cannot
    // be generated after them without disagreeing with them.
    harmony::Settings harmony = request.harmony;
    harmony.ppq = request.ppq;
    harmony.bars = request.bars;
    harmony.beats_per_bar = request.beats_per_bar;
    harmony.beat_unit = request.beat_unit;
    Rng harmony_rng(layer_seed(request.seed, Layer::Arp));
    out.progression = harmony::generate(request.key, harmony, harmony_rng);

    drums::Settings drum_settings = request.drums;
    bassline::Settings bass_settings = request.bass;
    arpeggiator::Settings arp_settings = request.arp;
    apply_shared_state(request, drum_settings, bass_settings, arp_settings);

    // The context's density curve, built once and handed to every generator that
    // takes one: empty when the caller did not ask, which keeps old output identical.
    const std::vector<double> density =
        context_curve(request, out.progression, request.context_density_lift);
    const std::vector<double> gate = context_curve(request, out.progression, request.context_gate_lift);

    const bool keep_drums = previous != nullptr && locks.drums;
    const bool keep_bass = previous != nullptr && locks.bass;
    const bool keep_arp = previous != nullptr && locks.arp;

    if (keep_drums) {
        out.drums = previous->drums;
    } else {
        Rng rng(layer_seed(request.seed, Layer::Drums));
        out.drums = drums::generate(drum_settings, rng, density.empty() ? nullptr : &density);
    }

    if (keep_bass) {
        out.bass = previous->bass;
    } else {
        Rng rng(layer_seed(request.seed, Layer::Bass));
        out.bass = bassline::generate(request.key, out.progression, bass_settings, rng,
                                      density.empty() ? nullptr : &density);
    }

    if (keep_arp) {
        out.arp = previous->arp;
    } else {
        Rng rng(layer_seed(request.seed, Layer::Arp));
        out.arp = arpeggiator::generate_progression(out.progression, arp_settings, rng,
                                                    gate.empty() ? nullptr : &gate);
    }
    return out;
}

Groove mutate_layer(const Groove& current, const Request& request, Layer layer, std::uint64_t seed_offset) {
    Groove out = current;
    out.seed = current.seed;

    // Keep the progression the groove was written over: mutating one track must
    // not silently reharmonise the others.
    const harmony::Progression progression = current.progression;

    drums::Settings drum_settings = request.drums;
    bassline::Settings bass_settings = request.bass;
    arpeggiator::Settings arp_settings = request.arp;
    apply_shared_state(request, drum_settings, bass_settings, arp_settings);

    const std::uint64_t seed = layer_seed(current.seed, layer) + seed_offset;
    Rng rng(seed);
    switch (layer) {
        case Layer::Drums:
            out.drums = drums::generate(drum_settings, rng);
            break;
        case Layer::Bass: {
            const std::vector<double> density =
                context_curve(request, progression, request.context_density_lift);
            out.bass = bassline::generate(current.key, progression, bass_settings, rng,
                                          density.empty() ? nullptr : &density);
            break;
        }
        case Layer::Arp: {
            const std::vector<double> gate = context_curve(request, progression, request.context_gate_lift);
            out.arp = arpeggiator::generate_progression(progression, arp_settings, rng,
                                                        gate.empty() ? nullptr : &gate);
            break;
        }
    }
    return out;
}

}  // namespace genesis::groove

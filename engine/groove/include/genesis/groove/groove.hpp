// The full groove generator: drums, bass and arpeggio generated together from
// one seed and one musical state.
//
// The three engines stay independent. What this layer owns is the shared state
// they must agree on (key, meter, grid, swing, chord progression), the seed
// split that makes each layer reproducible on its own, and the lock rules that
// let one track be regenerated while the others stay exactly as they were.
#pragma once

#include "genesis/arpeggiator/arpeggiator.hpp"
#include "genesis/bassline/bassline.hpp"
#include "genesis/drums/drums.hpp"
#include "genesis/harmony/harmony.hpp"
#include "genesis/pattern/pattern.hpp"
#include "genesis/theory/key.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace genesis::groove {

enum class Layer : std::uint8_t { Drums = 0, Bass, Arp };

std::string layer_name(Layer layer);
std::vector<Layer> all_layers();

// One groove: the three patterns plus the musical state they were built over.
struct Groove {
    theory::Key key;
    int ppq = kDefaultPpq;
    int bars = 4;
    int beats_per_bar = 4;
    int beat_unit = 4;
    double bpm = 124.0;
    double swing = 0.0;
    std::uint64_t seed = 0;
    harmony::Progression progression;
    drums::Pattern drums;
    pattern::Pattern bass;
    pattern::Pattern arp;

    bool valid(std::string* error) const;
};

// Which layers to generate. A locked layer is taken from `previous` unchanged.
struct Locks {
    bool drums = false;
    bool bass = false;
    bool arp = false;
    bool locked(Layer layer) const;
    void set(Layer layer, bool value);
};

struct Request {
    theory::Key key;
    std::uint64_t seed = 0;
    int bars = 4;
    int beats_per_bar = 4;
    int beat_unit = 4;
    int ppq = kDefaultPpq;
    double bpm = 124.0;
    double swing = 0.0;

    harmony::Settings harmony;
    drums::Settings drums;
    bassline::Settings bass;
    arpeggiator::Settings arp;

    // Melody side of the arpeggio: the voicing is taken from the progression, so
    // only the octave spread has to be decided here.
    int arp_octaves = 1;

    // How much the shared context's tension lifts the bass density, bar by bar.
    // 0 leaves the bass exactly as it was: the curve is all 1.0 and is not passed.
    double context_density_lift = 0.0;

    // The same curve, applied to the arpeggiator's gate instead of a probability:
    // a bar further from the tonic holds its arp notes longer. 0 leaves the arp alone.
    double context_gate_lift = 0.0;

    bool validate(std::string* error) const;
};

// The seed one layer uses. Each layer gets its own stream, so regenerating the
// bass cannot change the drums.
std::uint64_t layer_seed(std::uint64_t seed, Layer layer);

// Generates every layer from the request. With `previous` and a lock set, the
// locked layers are copied from the previous groove and only the others are
// generated again.
Groove generate(const Request& request, const Groove* previous = nullptr, const Locks& locks = {});

// Regenerates one layer of an existing groove with a new seed, leaving the other
// layers untouched. The layer's seed is offset by `seed_offset`, so mutation is
// still reproducible: the same groove, the same offset, the same result.
Groove mutate_layer(const Groove& current, const Request& request, Layer layer, std::uint64_t seed_offset);

}  // namespace genesis::groove

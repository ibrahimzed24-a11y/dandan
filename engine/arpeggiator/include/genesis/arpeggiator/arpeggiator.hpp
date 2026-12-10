// Arpeggiator (ENGINE 04), first working slice.
//
// Turns a chord voicing into a sequence of single notes. The note order is
// derived from the voicing the harmony engine produced, so the arpeggio always
// spells the chord that is actually sounding rather than a re-derived one.
//
// Implemented here: up, down, up-down, down-up, random and custom orders,
// octave expansion, note division and gate, probability, accent, per-chord
// generation across a progression.
// Not implemented yet: ratchets, per-step octave modes, latch/hold across chord
// changes, arpeggiator-driven modulation.
#pragma once

#include "genesis/core/rng.hpp"
#include "genesis/harmony/harmony.hpp"
#include "genesis/pattern/pattern.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace genesis::arpeggiator {

enum class Order { Up = 0, Down, UpDown, DownUp, Random, Custom };

std::string order_name(Order order);
std::optional<Order> parse_order(std::string_view name);

struct Settings {
    int ppq = kDefaultPpq;
    int bars = 4;
    int beats_per_bar = 4;
    int beat_unit = 4;

    Order order = Order::UpDown;
    int octaves = 1;      // 1..4
    int division = 4;     // notes per beat: 4 = sixteenths
    double gate = 0.5;    // note length as a share of the step
    double note_probability = 1.0;
    double accent = 0.15;  // extra velocity on the first step of each beat

    int velocity = 90;
    int channel = 3;

    // 1-based chord-tone positions, used when order == Custom. Empty means the
    // voicing order as given.
    std::vector<int> custom_order;

    bool validate(std::string* error) const;
};

// The pitch sequence one cycle of the arpeggiator walks through.
std::vector<int> expand_order(const std::vector<int>& voicing, Order order, int octaves,
                              const std::vector<int>& custom_order);

// Arpeggiates one voicing over the whole pattern length.
pattern::Pattern generate(const std::vector<int>& voicing, const Settings& settings, Rng& rng);

// Arpeggiates every chord of a progression inside its own span, so the arpeggio
// changes chord with the harmony.
pattern::Pattern generate_progression(const harmony::Progression& progression,
                                      const Settings& settings, Rng& rng,
                                      const std::vector<double>* gate_per_bar = nullptr);

}  // namespace genesis::arpeggiator

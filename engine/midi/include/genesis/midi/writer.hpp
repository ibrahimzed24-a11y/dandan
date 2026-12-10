// Standard MIDI File export (format 1).
//
// One conductor track carries tempo, meter and the track name; each compiled
// track becomes its own SMF track. Output is deterministic: the same sequence
// always produces the same bytes, which is what makes golden-file regression
// tests meaningful. No timestamps, no product strings that could change.
#pragma once

#include "genesis/midi/sequence.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace genesis::midi {

struct SmfWriteOptions {
    bool include_track_names = true;
};

std::vector<std::uint8_t> write_smf(const MidiSequence& sequence, const SmfWriteOptions& options = {});

// Writes to disk. Returns false and fills `error` on failure. Off the audio
// thread only.
bool write_smf_file(const MidiSequence& sequence, const std::string& path, std::string* error,
                    const SmfWriteOptions& options = {});

}  // namespace genesis::midi

#include "genesis/midi/writer.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace genesis::midi {
namespace {

using Bytes = std::vector<std::uint8_t>;

void push_u8(Bytes& out, std::uint8_t value) { out.push_back(value); }

void push_u16(Bytes& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
}

void push_u32(Bytes& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
}

void push_tag(Bytes& out, const char* tag) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>(tag[i]));
    }
}

// Variable-length quantity, at most 4 bytes: the SMF limit for delta times.
void push_vlq(Bytes& out, std::uint32_t value) {
    std::uint8_t buffer[4];
    int count = 0;
    buffer[count++] = static_cast<std::uint8_t>(value & 0x7F);
    value >>= 7;
    while (value > 0 && count < 4) {
        buffer[count++] = static_cast<std::uint8_t>((value & 0x7F) | 0x80);
        value >>= 7;
    }
    for (int i = count - 1; i >= 0; --i) {
        out.push_back(buffer[i]);
    }
}

void push_meta(Bytes& out, std::uint8_t type, const Bytes& payload) {
    push_u8(out, 0xFF);
    push_u8(out, type);
    push_vlq(out, static_cast<std::uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
}

std::uint8_t beat_unit_power(int beat_unit) {
    std::uint8_t power = 0;
    int unit = beat_unit;
    while (unit > 1 && power < 8) {
        unit /= 2;
        ++power;
    }
    return power;
}

void encode_event(Bytes& out, const MidiEvent& event) {
    const int channel = std::clamp(event.channel, kMinMidiChannel, kMaxMidiChannel) - 1;
    switch (event.type) {
        case MidiEventType::NoteOn:
            push_u8(out, static_cast<std::uint8_t>(0x90 | channel));
            push_u8(out, static_cast<std::uint8_t>(std::clamp(event.note, 0, 127)));
            push_u8(out, static_cast<std::uint8_t>(std::clamp(event.velocity, 0, 127)));
            break;
        case MidiEventType::NoteOff:
            push_u8(out, static_cast<std::uint8_t>(0x80 | channel));
            push_u8(out, static_cast<std::uint8_t>(std::clamp(event.note, 0, 127)));
            push_u8(out, static_cast<std::uint8_t>(std::clamp(event.velocity, 0, 127)));
            break;
        case MidiEventType::ControlChange:
            push_u8(out, static_cast<std::uint8_t>(0xB0 | channel));
            push_u8(out, static_cast<std::uint8_t>(std::clamp(event.controller, 0, 127)));
            push_u8(out, static_cast<std::uint8_t>(std::clamp(event.value, 0, 127)));
            break;
        case MidiEventType::ProgramChange:
            push_u8(out, static_cast<std::uint8_t>(0xC0 | channel));
            push_u8(out, static_cast<std::uint8_t>(std::clamp(event.value, 0, 127)));
            break;
        case MidiEventType::PitchBend: {
            push_u8(out, static_cast<std::uint8_t>(0xE0 | channel));
            const int bend = std::clamp(event.value, 0, 16383);
            push_u8(out, static_cast<std::uint8_t>(bend & 0x7F));
            push_u8(out, static_cast<std::uint8_t>((bend >> 7) & 0x7F));
            break;
        }
    }
}

void write_track_chunk(Bytes& out, const std::vector<MidiEvent>& events, const std::string& name,
                       bool include_name) {
    Bytes body;
    if (include_name && !name.empty()) {
        Bytes name_bytes(name.begin(), name.end());
        push_vlq(body, 0);
        push_meta(body, 0x03, name_bytes);
    }
    Tick previous = 0;
    for (const auto& event : events) {
        const Tick delta = std::max<Tick>(0, event.tick - previous);
        previous = std::max(previous, event.tick);
        push_vlq(body, static_cast<std::uint32_t>(delta));
        encode_event(body, event);
    }
    push_vlq(body, 0);
    push_meta(body, 0x2F, {});  // end of track

    push_tag(out, "MTrk");
    push_u32(out, static_cast<std::uint32_t>(body.size()));
    out.insert(out.end(), body.begin(), body.end());
}

}  // namespace

std::vector<std::uint8_t> write_smf(const MidiSequence& sequence, const SmfWriteOptions& options) {
    Bytes out;
    const std::uint16_t ppq = static_cast<std::uint16_t>(std::clamp(sequence.ppq, kMinPpq, kMaxPpq));

    push_tag(out, "MThd");
    push_u32(out, 6);
    push_u16(out, 1);  // format 1: one conductor track plus one track per pattern
    push_u16(out, static_cast<std::uint16_t>(sequence.tracks.size() + 1));
    push_u16(out, ppq);

    // Conductor track: name, meter, tempo.
    {
        Bytes body;
        if (options.include_track_names) {
            const std::string name = "GENESIS conductor";
            push_vlq(body, 0);
            push_meta(body, 0x03, Bytes(name.begin(), name.end()));
        }
        push_vlq(body, 0);
        push_meta(body, 0x58,
                  Bytes{static_cast<std::uint8_t>(std::clamp(sequence.beats_per_bar, 1, 255)),
                        beat_unit_power(sequence.beat_unit), 24, 8});
        const double bpm = sequence.bpm > 0.0 ? sequence.bpm : 120.0;
        const auto microseconds = static_cast<std::uint32_t>(std::llround(60000000.0 / bpm));
        push_vlq(body, 0);
        push_meta(body, 0x51,
                  Bytes{static_cast<std::uint8_t>((microseconds >> 16) & 0xFF),
                        static_cast<std::uint8_t>((microseconds >> 8) & 0xFF),
                        static_cast<std::uint8_t>(microseconds & 0xFF)});
        push_vlq(body, 0);
        push_meta(body, 0x2F, {});

        push_tag(out, "MTrk");
        push_u32(out, static_cast<std::uint32_t>(body.size()));
        out.insert(out.end(), body.begin(), body.end());
    }

    for (const auto& track : sequence.tracks) {
        write_track_chunk(out, track.events, track.name, options.include_track_names);
    }
    return out;
}

bool write_smf_file(const MidiSequence& sequence, const std::string& path, std::string* error,
                    const SmfWriteOptions& options) {
    const Bytes bytes = write_smf(sequence, options);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        if (error != nullptr) {
            *error = "cannot open '" + path + "' for writing";
        }
        return false;
    }
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) {
        if (error != nullptr) {
            *error = "failed while writing '" + path + "'";
        }
        return false;
    }
    return true;
}

}  // namespace genesis::midi

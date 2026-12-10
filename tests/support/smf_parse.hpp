// An independent Standard MIDI File reader used only by the tests.
//
// The point of a second implementation is that the writer cannot be "tested" by
// its own assumptions: these tests parse the actual bytes on disk the way a DAW
// would, and check positions, durations, pairing and tempo from the file, not
// from the objects that produced it.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace genesis_test {

struct SmfNote {
    int track = 0;
    int channel = 1;
    int note = 0;
    int velocity = 0;
    std::int64_t start = 0;
    std::int64_t duration = 0;
};

struct SmfFile {
    int format = -1;
    int track_count = 0;
    int division = 0;
    std::uint32_t tempo_microseconds = 0;
    // Every tempo event in order, with the tick it lands on. A piece with a ramping
    // tempo carries many of them; tempo_microseconds above is the last one seen.
    std::vector<std::pair<std::int64_t, std::uint32_t>> tempo_events;
    int time_signature_num = 0;
    int time_signature_den = 1;
    std::vector<SmfNote> notes;
    std::vector<std::string> track_names;
    std::string error;

    bool ok() const { return error.empty(); }
};

namespace detail {

inline bool read_u32(const std::vector<std::uint8_t>& bytes, std::size_t& pos, std::uint32_t& out) {
    if (pos + 4 > bytes.size()) return false;
    out = (static_cast<std::uint32_t>(bytes[pos]) << 24) | (static_cast<std::uint32_t>(bytes[pos + 1]) << 16) |
          (static_cast<std::uint32_t>(bytes[pos + 2]) << 8) | static_cast<std::uint32_t>(bytes[pos + 3]);
    pos += 4;
    return true;
}

inline bool read_vlq(const std::vector<std::uint8_t>& bytes, std::size_t& pos, std::uint32_t& out) {
    out = 0;
    for (int i = 0; i < 4; ++i) {
        if (pos >= bytes.size()) return false;
        const std::uint8_t byte = bytes[pos++];
        out = (out << 7) | (byte & 0x7F);
        if ((byte & 0x80) == 0) {
            return true;
        }
    }
    return false;
}

}  // namespace detail

inline SmfFile parse_smf(const std::vector<std::uint8_t>& bytes) {
    using namespace detail;
    SmfFile file;
    std::size_t pos = 0;
    if (bytes.size() < 14) {
        file.error = "file too small to be MIDI";
        return file;
    }
    if (!(bytes[0] == 'M' && bytes[1] == 'T' && bytes[2] == 'h' && bytes[3] == 'd')) {
        file.error = "missing MThd header";
        return file;
    }
    pos = 4;
    std::uint32_t header_length = 0;
    if (!read_u32(bytes, pos, header_length) || header_length < 6) {
        file.error = "bad header length";
        return file;
    }
    const std::size_t header_end = pos + header_length;
    if (header_end > bytes.size()) {
        file.error = "header extends past end of file";
        return file;
    }
    file.format = (bytes[pos] << 8) | bytes[pos + 1];
    file.track_count = (bytes[pos + 2] << 8) | bytes[pos + 3];
    file.division = (bytes[pos + 4] << 8) | bytes[pos + 5];
    pos = header_end;

    int track_index = 0;
    while (pos + 8 <= bytes.size()) {
        const bool is_track = bytes[pos] == 'M' && bytes[pos + 1] == 'T' && bytes[pos + 2] == 'r' && bytes[pos + 3] == 'k';
        if (!is_track) {
            file.error = "expected MTrk chunk at offset " + std::to_string(pos);
            return file;
        }
        pos += 4;
        std::uint32_t length = 0;
        if (!read_u32(bytes, pos, length)) {
            file.error = "truncated track length";
            return file;
        }
        if (pos + length > bytes.size()) {
            file.error = "track chunk extends past end of file";
            return file;
        }
        const std::size_t track_end = pos + length;

        std::int64_t tick = 0;
        std::uint8_t running_status = 0;
        struct Open {
            int channel;
            int note;
            int velocity;
            std::int64_t start;
        };
        std::vector<Open> open;
        std::string track_name;

        while (pos < track_end) {
            std::uint32_t delta = 0;
            if (!read_vlq(bytes, pos, delta)) {
                file.error = "bad delta time";
                return file;
            }
            tick += static_cast<std::int64_t>(delta);
            if (pos >= track_end) {
                file.error = "event runs past track end";
                return file;
            }
            std::uint8_t status = bytes[pos];
            if (status < 0x80) {
                if (running_status == 0) {
                    file.error = "data byte with no running status";
                    return file;
                }
                status = running_status;
            } else {
                ++pos;
                if (status < 0xF0) {
                    running_status = status;
                }
            }

            if (status == 0xFF) {
                if (pos >= track_end) {
                    file.error = "truncated meta event";
                    return file;
                }
                const std::uint8_t type = bytes[pos++];
                std::uint32_t meta_length = 0;
                if (!read_vlq(bytes, pos, meta_length) || pos + meta_length > track_end) {
                    file.error = "bad meta event length";
                    return file;
                }
                if (type == 0x51 && meta_length == 3) {
                    file.tempo_microseconds = (static_cast<std::uint32_t>(bytes[pos]) << 16) |
                                              (static_cast<std::uint32_t>(bytes[pos + 1]) << 8) |
                                              static_cast<std::uint32_t>(bytes[pos + 2]);
                    file.tempo_events.emplace_back(tick, file.tempo_microseconds);
                } else if (type == 0x58 && meta_length >= 2) {
                    file.time_signature_num = bytes[pos];
                    file.time_signature_den = 1 << bytes[pos + 1];
                } else if (type == 0x03) {
                    track_name.assign(reinterpret_cast<const char*>(&bytes[pos]), meta_length);
                }
                pos += meta_length;
                continue;
            }
            if (status == 0xF0 || status == 0xF7) {
                std::uint32_t sysex_length = 0;
                if (!read_vlq(bytes, pos, sysex_length) || pos + sysex_length > track_end) {
                    file.error = "bad sysex length";
                    return file;
                }
                pos += sysex_length;
                continue;
            }

            const int command = status & 0xF0;
            const int channel = (status & 0x0F) + 1;
            const int data_bytes = (command == 0xC0 || command == 0xD0) ? 1 : 2;
            if (pos + static_cast<std::size_t>(data_bytes) > track_end) {
                file.error = "truncated channel event";
                return file;
            }
            const int data1 = bytes[pos];
            const int data2 = data_bytes == 2 ? bytes[pos + 1] : 0;
            pos += static_cast<std::size_t>(data_bytes);

            if (command == 0x90 && data2 > 0) {
                open.push_back(Open{channel, data1, data2, tick});
            } else if (command == 0x80 || (command == 0x90 && data2 == 0)) {
                for (std::size_t i = open.size(); i > 0; --i) {
                    const Open& candidate = open[i - 1];
                    if (candidate.channel == channel && candidate.note == data1) {
                        SmfNote note;
                        note.track = track_index;
                        note.channel = channel;
                        note.note = data1;
                        note.velocity = candidate.velocity;
                        note.start = candidate.start;
                        note.duration = tick - candidate.start;
                        file.notes.push_back(note);
                        open.erase(open.begin() + static_cast<std::ptrdiff_t>(i - 1));
                        break;
                    }
                }
            }
        }
        file.track_names.push_back(track_name);
        pos = track_end;
        ++track_index;
    }
    if (track_index != file.track_count) {
        file.error = "header declares " + std::to_string(file.track_count) + " tracks but found " +
                     std::to_string(track_index);
    }
    return file;
}

}  // namespace genesis_test

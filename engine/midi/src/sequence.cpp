#include "genesis/midi/sequence.hpp"

#include <algorithm>
#include <unordered_map>

namespace genesis::midi {
namespace {

void sort_events(std::vector<MidiEvent>& events) {
    std::sort(events.begin(), events.end(), event_less);
}

}  // namespace

Tick MidiSequence::length_ticks() const {
    Tick length = 0;
    for (const auto& track : tracks) {
        for (const auto& event : track.events) {
            const Tick end = is_note_on(event) ? event.tick + event.duration : event.tick;
            length = std::max(length, end);
        }
    }
    return length;
}

std::size_t MidiSequence::note_count() const {
    std::size_t count = 0;
    for (const auto& track : tracks) {
        for (const auto& event : track.events) {
            if (is_note_on(event)) {
                ++count;
            }
        }
    }
    return count;
}

std::vector<MidiEvent> MidiSequence::flatten() const {
    std::vector<MidiEvent> out;
    std::size_t total = 0;
    for (const auto& track : tracks) {
        total += track.events.size();
    }
    out.reserve(total);
    for (const auto& track : tracks) {
        out.insert(out.end(), track.events.begin(), track.events.end());
    }
    sort_events(out);
    return out;
}

bool MidiSequence::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) {
        return fail("sequence ppq out of range");
    }
    for (const auto& track : tracks) {
        std::unordered_map<std::uint32_t, const MidiEvent*> ons;
        std::unordered_map<std::uint32_t, const MidiEvent*> offs;
        for (const auto& event : track.events) {
            if (is_note_on(event)) {
                if (event.duration <= 0) {
                    return fail("note-on with non-positive duration in track " + std::to_string(track.id));
                }
                if (!ons.emplace(event.pair_id, &event).second) {
                    return fail("duplicate pair id " + std::to_string(event.pair_id) + " in track " +
                                std::to_string(track.id));
                }
            } else if (is_note_off(event)) {
                if (!offs.emplace(event.pair_id, &event).second) {
                    return fail("duplicate note-off pair id " + std::to_string(event.pair_id));
                }
            }
        }
        if (ons.size() != offs.size()) {
            return fail("track " + std::to_string(track.id) + " has " + std::to_string(ons.size()) +
                        " note-ons and " + std::to_string(offs.size()) + " note-offs");
        }
        for (const auto& [pair, on] : ons) {
            const auto it = offs.find(pair);
            if (it == offs.end()) {
                return fail("note-on pair " + std::to_string(pair) + " has no note-off");
            }
            const MidiEvent* off = it->second;
            if (off->note != on->note || off->channel != on->channel) {
                return fail("note-on/note-off mismatch for pair " + std::to_string(pair));
            }
            if (off->tick < on->tick) {
                return fail("note-off precedes its note-on for pair " + std::to_string(pair));
            }
            if (off->tick - on->tick != on->duration) {
                return fail("duration disagrees with note-off position for pair " + std::to_string(pair));
            }
        }
        for (const auto& [pair, off] : offs) {
            (void)off;
            if (ons.find(pair) == ons.end()) {
                return fail("orphan note-off pair " + std::to_string(pair));
            }
        }
    }
    return true;
}

MidiTrack compile_pattern(const pattern::Pattern& pattern, const CompileOptions& options) {
    MidiTrack track;
    track.id = options.track;
    track.name = options.name.empty() ? pattern.name : options.name;
    append_pattern(track, pattern, options);
    return track;
}

void append_pattern(MidiTrack& track, const pattern::Pattern& pattern, const CompileOptions& options) {
    const Tick pattern_length = pattern.length_ticks();
    std::uint32_t next_pair = 0;
    for (const auto& event : track.events) {
        next_pair = std::max(next_pair, event.pair_id);
    }
    next_pair += 1;

    track.events.reserve(track.events.size() + pattern.notes.size() * 2);
    for (const auto& note : pattern.notes) {
        Tick start = note.start;
        Tick end = note.end();
        if (options.clip_to_pattern) {
            start = std::clamp(start, Tick{0}, pattern_length);
            end = std::clamp(end, Tick{0}, pattern_length);
        }
        if (end <= start) {
            continue;  // nothing left to sound after clipping
        }
        const int channel = options.channel > 0 ? options.channel : note.channel;

        MidiEvent on;
        on.type = MidiEventType::NoteOn;
        on.tick = start;
        on.channel = channel;
        on.note = note.pitch;
        on.velocity = note.velocity;
        on.duration = end - start;
        on.track = track.id;
        on.priority = kPriorityNoteOn;
        on.pair_id = next_pair;

        MidiEvent off;
        off.type = MidiEventType::NoteOff;
        off.tick = end;
        off.channel = channel;
        off.note = note.pitch;
        off.velocity = 0;
        off.duration = 0;
        off.track = track.id;
        off.priority = kPriorityNoteOff;
        off.pair_id = next_pair;

        track.events.push_back(on);
        track.events.push_back(off);
        ++next_pair;
    }
    sort_events(track.events);
}

}  // namespace genesis::midi

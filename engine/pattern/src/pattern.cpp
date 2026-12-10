#include "genesis/pattern/pattern.hpp"

#include <algorithm>
#include <limits>
#include <sstream>

namespace genesis::pattern {
namespace {

bool channel_matches(const Note& note, int channel) { return channel == 0 || note.channel == channel; }

}  // namespace

std::int32_t Pattern::add(Note note) {
    if (note.id == 0) {
        note.id = next_id();
    }
    notes.push_back(note);
    return note.id;
}

std::int32_t Pattern::next_id() const {
    std::int32_t highest = 0;
    for (const auto& note : notes) {
        highest = std::max(highest, note.id);
    }
    return highest + 1;
}

void Pattern::sort_notes() {
    std::stable_sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) {
        if (a.start != b.start) return a.start < b.start;
        if (a.pitch != b.pitch) return a.pitch < b.pitch;
        return a.id < b.id;
    });
}

std::vector<Note> Pattern::notes_in_range(Tick from, Tick to) const {
    std::vector<Note> out;
    for (const auto& note : notes) {
        if (note.start < to && note.end() > from) {
            out.push_back(note);
        }
    }
    return out;
}

const Note* Pattern::find(std::int32_t id) const {
    for (const auto& note : notes) {
        if (note.id == id) {
            return &note;
        }
    }
    return nullptr;
}

Note* Pattern::find(std::int32_t id) {
    for (auto& note : notes) {
        if (note.id == id) {
            return &note;
        }
    }
    return nullptr;
}

bool Pattern::remove(std::int32_t id) {
    const auto it = std::remove_if(notes.begin(), notes.end(), [id](const Note& n) { return n.id == id; });
    const bool removed = it != notes.end();
    notes.erase(it, notes.end());
    return removed;
}

bool Pattern::set_locked(std::int32_t id, bool locked) {
    Note* note = find(id);
    if (note == nullptr) {
        return false;
    }
    note->locked = locked;
    return true;
}

std::size_t Pattern::locked_count() const {
    return static_cast<std::size_t>(std::count_if(notes.begin(), notes.end(), [](const Note& n) { return n.locked; }));
}

int Pattern::lowest_pitch() const {
    if (notes.empty()) {
        return 0;
    }
    int lowest = kMaxMidiNote;
    for (const auto& note : notes) {
        lowest = std::min(lowest, note.pitch);
    }
    return lowest;
}

int Pattern::highest_pitch() const {
    if (notes.empty()) {
        return -1;
    }
    int highest = kMinMidiNote;
    for (const auto& note : notes) {
        highest = std::max(highest, note.pitch);
    }
    return highest;
}

bool Pattern::validate(std::string* error) const {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (ppq < kMinPpq || ppq > kMaxPpq) {
        return fail("ppq out of range: " + std::to_string(ppq));
    }
    if (bars <= 0) {
        return fail("bars must be positive");
    }
    if (beats_per_bar <= 0 || beat_unit <= 0) {
        return fail("meter must be positive");
    }
    const Tick length = length_ticks();
    std::vector<std::int32_t> seen;
    seen.reserve(notes.size());
    for (const auto& note : notes) {
        if (note.id <= 0) {
            return fail("note has no id");
        }
        if (std::find(seen.begin(), seen.end(), note.id) != seen.end()) {
            return fail("duplicate note id " + std::to_string(note.id));
        }
        seen.push_back(note.id);
        if (note.duration <= 0) {
            return fail("note " + std::to_string(note.id) + " has non-positive duration");
        }
        if (note.pitch < kMinMidiNote || note.pitch > kMaxMidiNote) {
            return fail("note " + std::to_string(note.id) + " pitch out of MIDI range");
        }
        if (note.velocity < kMinVelocity || note.velocity > kMaxVelocity) {
            return fail("note " + std::to_string(note.id) + " velocity out of range");
        }
        if (note.channel < kMinMidiChannel || note.channel > kMaxMidiChannel) {
            return fail("note " + std::to_string(note.id) + " channel out of range");
        }
        if (note.start < 0) {
            return fail("note " + std::to_string(note.id) + " starts before zero");
        }
        if (note.end() > length) {
            return fail("note " + std::to_string(note.id) + " extends past the pattern end");
        }
    }
    return true;
}

bool Pattern::is_monophonic(int channel) const {
    std::vector<const Note*> selected;
    for (const auto& note : notes) {
        if (channel_matches(note, channel)) {
            selected.push_back(&note);
        }
    }
    std::sort(selected.begin(), selected.end(), [](const Note* a, const Note* b) {
        if (a->start != b->start) return a->start < b->start;
        return a->end() < b->end();
    });
    for (std::size_t i = 1; i < selected.size(); ++i) {
        if (selected[i]->start < selected[i - 1]->end()) {
            return false;
        }
    }
    return true;
}

}  // namespace genesis::pattern

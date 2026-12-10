#include "genesis/midi/tempo_map.hpp"

#include <cmath>

namespace genesis::midi {

namespace {

double seconds_per_tick(double bpm, int ppq) {
    if (bpm <= 0.0 || ppq <= 0) {
        return 0.0;
    }
    return 60.0 / (bpm * static_cast<double>(ppq));
}

}  // namespace

bool TempoMap::set(const std::vector<TempoPoint>& points, std::string* error) {
    auto fail = [error](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    };
    if (points.empty()) {
        return fail("tempo map needs at least one point");
    }
    if (static_cast<int>(points.size()) > kMaxPoints) {
        return fail("tempo map has more than " + std::to_string(kMaxPoints) + " points");
    }
    if (points.front().tick != 0) {
        return fail("tempo map must start at tick 0");
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (points[i].bpm <= 0.0) {
            return fail("tempo map bpm must be positive");
        }
        if (i > 0 && points[i].tick <= points[i - 1].tick) {
            return fail("tempo map points must be strictly increasing in tick");
        }
    }
    count_ = static_cast<int>(points.size());
    for (int i = 0; i < count_; ++i) {
        points_[i] = points[static_cast<std::size_t>(i)];
    }
    return true;
}

void TempoMap::set_constant(double bpm) {
    count_ = 1;
    points_[0] = TempoPoint{0, bpm};
}

void TempoMap::clear() {
    count_ = 0;
}

double TempoMap::bpm_at(Tick tick) const noexcept {
    if (count_ == 0) {
        return 0.0;
    }
    double bpm = points_[0].bpm;
    for (int i = 0; i < count_; ++i) {
        if (points_[i].tick <= tick) {
            bpm = points_[i].bpm;
        } else {
            break;
        }
    }
    return bpm;
}

double TempoMap::samples_at(Tick tick, int ppq, double sample_rate) const noexcept {
    return samples_for(static_cast<double>(tick), ppq, sample_rate);
}

double TempoMap::samples_for(double tick, int ppq, double sample_rate) const noexcept {
    if (count_ == 0 || ppq <= 0 || sample_rate <= 0.0 || tick <= 0.0) {
        return 0.0;
    }
    double samples = 0.0;
    for (int i = 0; i < count_; ++i) {
        const double start = static_cast<double>(points_[i].tick);
        if (start >= tick) {
            break;
        }
        const double end = (i + 1 < count_) ? static_cast<double>(points_[i + 1].tick) : tick;
        const double stop = (end < tick) ? end : tick;
        if (stop > start) {
            samples += (stop - start) * seconds_per_tick(points_[i].bpm, ppq) * sample_rate;
        }
    }
    return samples;
}

double TempoMap::tick_at(double samples, int ppq, double sample_rate) const noexcept {
    if (count_ == 0 || ppq <= 0 || sample_rate <= 0.0 || samples <= 0.0) {
        return 0.0;
    }
    double consumed = 0.0;
    for (int i = 0; i < count_; ++i) {
        const Tick start = points_[i].tick;
        const Tick end = (i + 1 < count_) ? points_[i + 1].tick : 0;
        const double samples_per_tick = seconds_per_tick(points_[i].bpm, ppq) * sample_rate;
        if (samples_per_tick <= 0.0) {
            continue;
        }
        if (end == 0) {
            // Last segment: it never ends.
            return static_cast<double>(start) + (samples - consumed) / samples_per_tick;
        }
        const double segment_samples = static_cast<double>(end - start) * samples_per_tick;
        if (consumed + segment_samples > samples) {
            return static_cast<double>(start) + (samples - consumed) / samples_per_tick;
        }
        consumed += segment_samples;
    }
    return static_cast<double>(points_[count_ - 1].tick);
}

bool TempoMap::next_change_after(Tick tick, Tick* out) const noexcept {
    for (int i = 0; i < count_; ++i) {
        if (points_[i].tick > tick) {
            if (out != nullptr) {
                *out = points_[i].tick;
            }
            return true;
        }
    }
    return false;
}

}  // namespace genesis::midi

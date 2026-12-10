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

// Seconds from `a` to `b` inside one segment. With a ramp the tempo is linear in ticks,
// so the time is the integral of 60/(bpm*ppq) over that span, which is a logarithm:
// a straight-line tempo change is a straight line in ticks, not in seconds.
double segment_seconds(double a, double b, double span, double bpm_a, double bpm_b, bool ramp, int ppq) {
    if (b <= a || ppq <= 0 || bpm_a <= 0.0) {
        return 0.0;
    }
    if (!ramp || bpm_b <= 0.0 || bpm_b == bpm_a || span <= 0.0) {
        return (b - a) * seconds_per_tick(bpm_a, ppq);
    }
    const double slope = (bpm_b - bpm_a) / span;   // bpm per tick
    const double bpm_at_b = bpm_a + slope * (b - a);
    if (bpm_at_b <= 0.0) {
        return (b - a) * seconds_per_tick(bpm_a, ppq);
    }
    return (60.0 / (static_cast<double>(ppq) * slope)) * std::log(bpm_at_b / bpm_a);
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
        if (points[i].ramp && i + 1 == points.size()) {
            return fail("tempo map ramp on the last point has nothing to ramp to");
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
    points_[0] = TempoPoint{0, bpm, false};
}

void TempoMap::clear() {
    count_ = 0;
}

double TempoMap::bpm_for(double tick) const noexcept {
    if (count_ == 0) {
        return 0.0;
    }
    for (int i = 0; i < count_; ++i) {
        const double start = static_cast<double>(points_[i].tick);
        const bool last = i + 1 == count_;
        if (last || tick < static_cast<double>(points_[i + 1].tick)) {
            if (!points_[i].ramp || last) {
                return points_[i].bpm;
            }
            const double span = static_cast<double>(points_[i + 1].tick) - start;
            const double slope = (points_[i + 1].bpm - points_[i].bpm) / span;
            return points_[i].bpm + slope * (tick - start);
        }
    }
    return points_[count_ - 1].bpm;
}

double TempoMap::bpm_at(Tick tick) const noexcept {
    return bpm_for(static_cast<double>(tick));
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
        const bool last = i + 1 == count_;
        const double end = last ? tick : static_cast<double>(points_[i + 1].tick);
        const double stop = (end < tick) ? end : tick;
        if (stop > start) {
            const double span = last ? (stop - start) : (end - start);
            const double bpm_end = last ? points_[i].bpm : points_[i + 1].bpm;
            samples += segment_seconds(start, stop, span, points_[i].bpm, bpm_end, points_[i].ramp && !last, ppq) *
                       sample_rate;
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
        const bool last = i + 1 == count_;
        const Tick end = last ? 0 : points_[i + 1].tick;
        const double samples_per_tick = seconds_per_tick(points_[i].bpm, ppq) * sample_rate;
        if (samples_per_tick <= 0.0) {
            continue;
        }
        if (last || end == 0) {
            // Last segment: it never ends.
            return static_cast<double>(start) + (samples - consumed) / samples_per_tick;
        }
        const double span = static_cast<double>(end - start);
        const double segment_samples =
            segment_seconds(static_cast<double>(start), static_cast<double>(end), span, points_[i].bpm,
                            points_[i + 1].bpm, points_[i].ramp, ppq) *
            sample_rate;
        if (consumed + segment_samples > samples) {
            const double within = (samples - consumed) / sample_rate;   // seconds into the segment
            if (!points_[i].ramp || points_[i + 1].bpm == points_[i].bpm) {
                return static_cast<double>(start) + within / seconds_per_tick(points_[i].bpm, ppq);
            }
            // Invert the logarithmic integral: bpm(t) = bpm_a * exp(slope * seconds / (60/ppq)).
            const double slope = (points_[i + 1].bpm - points_[i].bpm) / span;
            const double bpm_here = points_[i].bpm * std::exp(slope * within * static_cast<double>(ppq) / 60.0);
            return static_cast<double>(start) + (bpm_here - points_[i].bpm) / slope;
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

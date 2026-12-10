#include "genesis/voice/voice.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace genesis::voice {
namespace {

double clamp(double value, double low, double high) { return value < low ? low : (value > high ? high : value); }

}  // namespace

bool VoiceSettings::validate(std::string* error) const {
    if (!stack.validate(error)) return false;
    if (!amp_envelope.validate(error)) return false;
    if (!filter_envelope.validate(error)) return false;
    if (!filter.validate(stack.sample_rate, error)) return false;
    if (!lfo1.validate(error)) return false;
    if (!lfo2.validate(error)) return false;
    return matrix.validate(error);
}

void Voice::prepare(const VoiceSettings& settings, const oscillator::Wavetable* table) {
    settings_ = settings;
    table_ = table;
    sample_rate_ = settings_.stack.sample_rate > 0.0 ? settings_.stack.sample_rate : 48000.0;

    stack_.prepare(settings_.stack, table_);
    amp_.prepare(sample_rate_);
    amp_.set_settings(settings_.amp_envelope);
    filter_env_.prepare(sample_rate_);
    filter_env_.set_settings(settings_.filter_envelope);
    filter_left_.prepare(sample_rate_);
    filter_left_.set_settings(settings_.filter);
    filter_right_.prepare(sample_rate_);
    filter_right_.set_settings(settings_.filter);
    lfo1_.prepare(sample_rate_);
    lfo1_.set_settings(settings_.lfo1);
    lfo2_.prepare(sample_rate_);
    lfo2_.set_settings(settings_.lfo2);

    scratch_left_.assign(kMaxBlockFrames, 0.0);
    scratch_right_.assign(kMaxBlockFrames, 0.0);
    note_ = -1;
    velocity_ = 1.0;
    mod_ = ModOutputs{};
}

void Voice::set_settings(const VoiceSettings& settings) {
    settings_ = settings;
    stack_.prepare(settings_.stack, table_);
    amp_.set_settings(settings_.amp_envelope);
    filter_env_.set_settings(settings_.filter_envelope);
    filter_left_.set_settings(settings_.filter);
    filter_right_.set_settings(settings_.filter);
    lfo1_.set_settings(settings_.lfo1);
    lfo2_.set_settings(settings_.lfo2);
}

void Voice::set_table(const oscillator::Wavetable* table) noexcept {
    table_ = table;
    stack_.set_table(table);
}

void Voice::note_on(int midi_note, double velocity01) noexcept {
    note_ = midi_note;
    velocity_ = clamp(velocity01, 0.0, 1.0);
    frequency_hz_ = oscillator::midi_note_frequency(midi_note);
    // One random value per note, deterministic from the stack's seed and the note.
    const double seed = static_cast<double>(settings_.stack.seed % 1000u) * 0.001;
    note_random_ = std::sin(static_cast<double>(midi_note) * 12.9898 + seed * 78.233) * 43758.5453;
    note_random_ = note_random_ - std::floor(note_random_);
    note_random_ = note_random_ * 2.0 - 1.0;

    stack_.set_frequency(frequency_hz_);
    stack_.note_on(frequency_hz_, velocity_, true);
    // A voice that was already sounding (a retrigger, or a stolen slot) keeps its
    // filter state and its envelope level: the note attacks from where the voice is
    // instead of jumping to silence and back, which would click.
    if (!amp_.active()) {
        filter_left_.reset();
        filter_right_.reset();
        filter_env_.reset();
    }
    amp_.note_on();
    filter_env_.note_on();
    lfo1_.note_on(settings_.lfo1.phase);
    lfo2_.note_on(settings_.lfo2.phase);
}

void Voice::note_off() noexcept {
    amp_.note_off();
    filter_env_.note_off();
}

void Voice::reset() noexcept {
    stack_.reset();
    filter_left_.reset();
    filter_right_.reset();
    amp_.reset();
    filter_env_.reset();
    lfo1_.reset();
    lfo2_.reset();
    note_ = -1;
    mod_ = ModOutputs{};
}

void Voice::set_mod_wheel(double value01) noexcept { mod_wheel_ = clamp(value01, 0.0, 1.0); }

void Voice::set_pitch_bend(double semitones) noexcept { bend_semitones_ = semitones; }

void Voice::render(double* left, double* right, int frames) noexcept {
    int done = 0;
    while (done < frames) {
        const int block = std::min(frames - done, kMaxBlockFrames);
        render_block(left + done, right + done, block);
        done += block;
    }
}

void Voice::render_block(double* left, double* right, int frames) noexcept {
    if (left == nullptr || right == nullptr || frames <= 0) return;

    // Pitch is set once per block: the matrix's pitch route plus any bend.
    const double pitch_cents = mod_.pitch_cents;
    const double bend = bend_semitones_ * 100.0;
    const double target = frequency_hz_ * std::pow(2.0, (pitch_cents + bend) / 1200.0);
    if (std::fabs(target - stack_.frequency_hz()) > 1e-9) stack_.set_frequency(target);

    for (int i = 0; i < frames; ++i) {
        scratch_left_[static_cast<std::size_t>(i)] = 0.0;
        scratch_right_[static_cast<std::size_t>(i)] = 0.0;
    }
    stack_.render(scratch_left_.data(), scratch_right_.data(), frames);

    const double key = clamp((static_cast<double>(note_ < 0 ? 60 : note_) - 36.0) / 60.0, 0.0, 1.0);
    double last_cutoff = -1.0;
    double last_resonance = -1.0;

    for (int i = 0; i < frames; ++i) {
        const double amp_level = amp_.process();
        const double filter_level = filter_env_.process();
        const double lfo1_value = lfo1_.process();
        const double lfo2_value = lfo2_.process();

        ModInputs inputs;
        inputs.envelope1 = amp_level;
        inputs.envelope2 = filter_level;
        inputs.lfo1 = lfo1_value;
        inputs.lfo2 = lfo2_value;
        inputs.velocity = velocity_;
        inputs.key = key;
        inputs.mod_wheel = mod_wheel_;
        inputs.random = note_random_;
        inputs.constant = 1.0;
        mod_ = settings_.matrix.evaluate(inputs);

        FilterSettings filter_settings = settings_.filter;
        filter_settings.cutoff_hz = clamp(settings_.filter.cutoff_hz + mod_.cutoff_hz, 20.0,
                                          sample_rate_ * 0.45);
        filter_settings.resonance = clamp(settings_.filter.resonance + mod_.resonance, 0.0, 1.0);
        filter_settings.drive = clamp(settings_.filter.drive + mod_.drive, 0.0, 1.0);
        if (filter_settings.resonance != last_resonance || filter_settings.drive != last_drive_) {
            filter_left_.set_settings(filter_settings);
            filter_right_.set_settings(filter_settings);
            last_resonance = filter_settings.resonance;
            last_drive_ = filter_settings.drive;
        }
        const double cutoff = modulated_cutoff(filter_settings, filter_level, note_, sample_rate_);
        if (cutoff != last_cutoff) {
            filter_left_.set_cutoff_hz(cutoff);
            filter_right_.set_cutoff_hz(cutoff);
            last_cutoff = cutoff;
        }

        const double gain = amp_level * mod_.level * velocity_;
        const double pan = clamp(mod_.pan, -1.0, 1.0);
        const double pan_left = std::cos((pan + 1.0) * 0.25 * 3.141592653589793);
        const double pan_right = std::sin((pan + 1.0) * 0.25 * 3.141592653589793);

        const double filtered_left = filter_left_.process(scratch_left_[static_cast<std::size_t>(i)]);
        const double filtered_right = filter_right_.process(scratch_right_[static_cast<std::size_t>(i)]);
        left[i] += filtered_left * gain * pan_left;
        right[i] += filtered_right * gain * pan_right;
    }
}

}  // namespace genesis::voice

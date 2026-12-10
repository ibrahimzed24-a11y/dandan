# API

Every module is a plain C++ library. Nothing here opens a window, a device or a
socket. Signatures below are the public surface; see the headers for comments.

## core (`genesis/core/`)

```cpp
using Tick = std::int64_t;          // musical time
using SampleTime = std::int64_t;    // absolute audio time
using TrackId = std::int32_t;
constexpr int kDefaultPpq = 960;
constexpr Tick ticks_per_beat(int ppq, int beat_unit);
constexpr Tick ticks_per_bar(int ppq, int beats_per_bar, int beat_unit);

std::uint64_t hash_seed(std::string_view text);

class Rng {                          // xoshiro256**, deterministic
  explicit Rng(std::uint64_t seed);
  std::uint64_t next_u64();
  double next_double();              // [0,1)
  int next_int(int lo, int hi);      // inclusive
  std::size_t pick_index(std::size_t n);
  bool chance(double p);
  double jitter(double amount);
  std::uint64_t state_hash() const;
};

template <typename T, std::size_t CapacityPow2> class SpscQueue {
  bool push(const T&);               // false when full
  bool pop(T&);                      // false when empty
  std::size_t size() const;
};
```

## theory (`genesis/theory/`)

```cpp
// pitch
int pitch_class(int midi);  int octave_of(int midi);  int midi_note(int pc, int octave);
std::string note_name(int midi);  std::string pitch_class_name(int pc);
std::optional<int> parse_note_name(std::string_view);   // "C4", "F#3", "Bb2"

// scale
bool valid_degrees(const std::vector<int>&);
Scale make_scale(std::string name, std::vector<int> degrees);   // throws if invalid
const std::vector<Scale>& all_scales();
const Scale& builtin_scale(ScaleId);
const Scale* find_scale(std::string_view name);                 // nullptr if unknown
bool is_in_scale(const Scale&, int tonic_pc, int midi);
int scale_degree(const Scale&, int tonic_midi, int midi);       // -1 if not in scale
int pitch_at_degree(const Scale&, int root_midi, int degree);
std::vector<int> scale_pitches(const Scale&, int tonic_pc, int low, int high);
int snap_to_scale(const Scale&, int tonic_pc, int midi);

// chord
Chord make_chord(int root_pc, ChordQuality);
Chord classify_chord(int root_pc, const std::vector<int>& pitch_classes);
std::string chord_name(const Chord&);
std::vector<int> voicing_from_root(const Chord&, int root_midi);
std::vector<int> invert_voicing(const std::vector<int>&, int inversion);
std::vector<int> voicing_in_range(const Chord&, int low, int high, int inversion);
bool is_voicing_of(const std::vector<int>&, const Chord&);

// key
Key Key::from(int tonic_pc, ScaleId);
bool Key::contains(int midi);  int Key::snap(int midi);
std::vector<int> Key::pitches(int low, int high);
int Key::degree_pitch(int degree, int root_octave = 4);
Chord Key::diatonic_chord(int degree, int voices = 3);   // 3 triad, 4 seventh, 5 ninth
std::string roman_numeral(int degree, const Chord&);

// voice leading
int voicing_distance(const std::vector<int>& a, const std::vector<int>& b);
VoicingChoice voice_lead(const std::vector<int>& previous, const Chord&, int low, int high);
```

## pattern (`genesis/pattern/`)

```cpp
struct Note { Tick start, duration; int pitch, velocity, channel; bool locked; std::int32_t id; };
struct Pattern {
  std::string name; int ppq, bars, beats_per_bar, beat_unit; TrackId track;
  std::vector<Note> notes;
  Tick ticks_per_beat() const; Tick ticks_per_bar() const; Tick length_ticks() const;
  std::int32_t add(Note);            // assigns an id when note.id == 0
  void sort_notes();
  std::vector<Note> notes_in_range(Tick from, Tick to) const;
  const Note* find(std::int32_t id) const;
  bool remove(std::int32_t id);  bool set_locked(std::int32_t id, bool);
  bool validate(std::string* error) const;
  bool is_monophonic(int channel = 0) const;
};
```

## midi (`genesis/midi/`)

```cpp
struct MidiEvent {                    // trivially copyable
  MidiEventType type; Tick tick; SampleTime sample;
  int channel, note, velocity; Tick duration; TrackId track;
  std::uint8_t priority; std::uint32_t pair_id; int controller, value;
};
struct MidiTrack { TrackId id; std::string name; std::vector<MidiEvent> events; };
struct MidiSequence {
  int ppq; double bpm; int beats_per_bar, beat_unit; std::vector<MidiTrack> tracks;
  Tick length_ticks() const;  std::size_t note_count() const;
  std::vector<MidiEvent> flatten() const;         // sorted, deterministic
  bool validate(std::string* error) const;        // pairing, orphans, durations
};
MidiTrack compile_pattern(const pattern::Pattern&, const CompileOptions&);
void append_pattern(MidiTrack&, const pattern::Pattern&, const CompileOptions&);

class MidiScheduler {
  void prepare(double sample_rate, int max_block_frames = 512);
  void set_sequence(const MidiSequence&);  void set_events(std::vector<MidiEvent>);
  bool publish_ready() const;
  void set_tempo(double); void set_sample_rate(double); void set_ppq(int);
  void set_loop(bool, Tick start, Tick end);
  void play(Tick from = 0); void stop(); void seek(Tick); void panic();
  int process(int frames, ScheduledEvent* out, int capacity) noexcept;
  Tick position_ticks() const; int active_note_count() const; const Stats& stats() const;
};

std::vector<std::uint8_t> write_smf(const MidiSequence&, const SmfWriteOptions& = {});
bool write_smf_file(const MidiSequence&, const std::string& path, std::string* error, ...);
```

## melody / harmony

```cpp
namespace melody {
  enum class Contour { Ascending, Descending, Alternating, Random, Arch };
  struct Settings { int ppq, bars, beats_per_bar, beat_unit, subdivisions_per_beat;
                    int low_pitch, high_pitch; double density, note_probability, rest_probability;
                    Contour contour; double step_bias; int max_leap_steps;
                    int phrase_bars; double motif_repeat;
                    double humanize_timing, humanize_velocity;
                    int base_velocity, velocity_range, channel;
                    bool validate(std::string*) const; };
  pattern::Pattern generate(const theory::Key&, const Settings&, Rng&);
}
namespace harmony {
  struct Settings { ... std::vector<int> progression; int beats_per_chord, voices;
                    double seventh_probability; int low_pitch, high_pitch;
                    bool voice_leading; double inversion_probability;
                    int channel, velocity; bool validate(std::string*) const; };
  struct ChordSpan { theory::Chord chord; int degree; Tick start, duration; std::vector<int> voicing; };
  struct Progression { std::vector<ChordSpan> chords; pattern::Pattern pattern; };
  Progression generate(const theory::Key&, const Settings&, Rng&);
}
```

## project (`genesis/project/`)

```cpp
struct Project {
  static constexpr int kCurrentVersion = 1;
  std::string name; int version; double bpm; int ppq, beats_per_bar, beat_unit;
  theory::Key key; std::uint64_t seed;
  melody::Settings melody; harmony::Settings harmony;
  std::vector<pattern::Pattern> patterns;
};
struct GenerationResult { pattern::Pattern melody, harmony; harmony::Progression progression; };
GenerationResult generate(const Project&);
void regenerate(Project&);                       // preserves locked notes
midi::MidiSequence build_sequence(const Project&);
bool set_key(Project&, int tonic_pc, std::string_view scale_name, std::string* error);
std::string to_json(const Project&);
bool from_json(std::string_view, Project&, std::string* error,
               std::vector<std::string>* warnings = nullptr);
bool save_project(const Project&, const std::string& path, std::string* error);
bool load_project(const std::string& path, Project&, std::string* error,
                  std::vector<std::string>* warnings = nullptr);
```

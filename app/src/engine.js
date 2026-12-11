// The Dandan generator, in the renderer so the app makes sound without a build step.
// It is a compact port of the engine's musical decisions: a key and a scale, a seeded
// random stream, a four-chord loop, a melody that follows it, a bass that holds the
// root and drums on a grid. Every number the UI reports comes from the buffer this
// module produced, not from what it meant to produce.

export const SCALES = {
  major: [0, 2, 4, 5, 7, 9, 11],
  natural_minor: [0, 2, 3, 5, 7, 8, 10],
  dorian: [0, 2, 3, 5, 7, 9, 10],
  phrygian: [0, 1, 3, 5, 7, 8, 10],
  lydian: [0, 2, 4, 6, 7, 9, 11],
  mixolydian: [0, 2, 4, 5, 7, 9, 10],
  harmonic_minor: [0, 2, 3, 5, 7, 8, 11]
};

export const KEYS = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];

const NOTE_INDEX = { C: 0, 'C#': 1, D: 2, 'D#': 3, E: 4, F: 5, 'F#': 6, G: 7, 'G#': 8, A: 9, 'A#': 10, B: 11 };

// A seeded stream: the same seed and settings always produce the same piece.
function mulberry32(seed) {
  let a = seed >>> 0;
  return function next() {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function pitchAtDegree(scale, root, degree) {
  const octave = Math.floor(degree / scale.length);
  const step = ((degree % scale.length) + scale.length) % scale.length;
  return root + octave * 12 + scale[step];
}

// I - VI - IV - V in scale degrees, which is the loop the engine's groove uses.
const PROGRESSION = [0, 5, 3, 4];

export function compose({
  key = 'A', scale = 'natural_minor', bpm = 124, seed = 20261210, bars = 8,
  density = 'punch', drive = 'warm', order = 'direct', lift = 'smooth', muted = []
}) {
  const rng = mulberry32(seed);
  const scaleSteps = SCALES[scale] || SCALES.natural_minor;
  const root = NOTE_INDEX[key] ?? 9;
  const beatsPerBar = 4;
  const stepsPerBar = 8;                 // eighth-note grid
  const melody = [];
  const bass = [];
  const drums = [];

  for (let bar = 0; bar < bars; ++bar) {
    const chordDegree = PROGRESSION[bar % PROGRESSION.length];
    const chordRoot = pitchAtDegree(scaleSteps, root + 48, chordDegree);   // C3-ish register
    for (let step = 0; step < stepsPerBar; ++step) {
      const at = bar * beatsPerBar + (step * beatsPerBar) / stepsPerBar;
      // Melody: strong steps are chord tones, the rest wander through the scale.
      const melodyChance = drive === 'warm' ? 0.62 : 0.5;
      if (rng() < melodyChance) {
        const strong = step % 2 === 0;
        const span = order === 'direct' ? 1 : -1;   // flipped melodies move down instead of up
        const degree = strong ? chordDegree + 7 + span * Math.floor(rng() * 3) * 2
                              : Math.floor(rng() * 8) + 7;
        melody.push({
          beat: at,
          pitch: pitchAtDegree(scaleSteps, root + 48, degree),
          length: strong ? 0.5 : 0.25,
          velocity: strong ? 0.85 : 0.6
        });
      }
      // Bass: root on the beat. "thick" fills the offbeats, "punch" leaves them out.
      if (step % 2 === 0) {
        bass.push({ beat: at, pitch: chordRoot - 12, length: density === 'punch' ? 0.45 : 0.22, velocity: 0.9 });
      } else if (density === 'thick' || rng() < 0.35) {
        bass.push({ beat: at, pitch: chordRoot - 12, length: 0.2, velocity: density === 'thick' ? 0.7 : 0.55 });
      }
      // Drums: four on the floor, backbeat snare, eighth hats with a lift on the last.
      if (step % 2 === 0) drums.push({ beat: at, kind: 'kick', velocity: 1.0 });
      if (step === 2 || step === 6) drums.push({ beat: at, kind: 'snare', velocity: 0.8 });
      const hatChance = lift === 'excite' ? 1.0 : 0.72;
      if (rng() < hatChance) {
        drums.push({ beat: at, kind: 'hat', velocity: step % 2 === 0 ? 0.45 : 0.3 });
      }
    }
  }
  const keep = (layer) => !muted.includes(layer);
  return {
    melody: keep('melody') ? melody : [],
    bass: keep('bass') ? bass : [],
    drums: keep('drums') ? drums.filter((hit) => hit.kind !== 'hat' || keep('hats')) : [],
    bpm, bars, beatsPerBar, key, scale, seed
  };
}

// ---- the instrument -------------------------------------------------------------

const SAMPLE_RATE = 48000;

function saw(phase) { return 2 * (phase - Math.floor(phase + 0.5)); }

function addTone(out, startSample, lengthSamples, pitch, velocity, isBass) {
  const frequency = 440 * Math.pow(2, (pitch - 69) / 12);
  const attack = Math.floor(0.006 * SAMPLE_RATE);
  const release = Math.floor((isBass ? 0.09 : 0.16) * SAMPLE_RATE);
  const total = lengthSamples + release;
  let phase = 0;
  let lp = 0;
  const cutoff = isBass ? 0.16 : 0.34;   // one-pole coefficient, a tone control not a filter model
  for (let i = 0; i < total; ++i) {
    const index = (startSample + i) * 2;
    if (index >= out.length) break;
    const env = i < attack ? i / attack : i > lengthSamples ? Math.max(0, 1 - (i - lengthSamples) / release) : 1;
    phase += frequency / SAMPLE_RATE;
    const raw = saw(phase) * 0.6 + Math.sin(2 * Math.PI * phase) * 0.4;
    lp += (raw - lp) * cutoff;
    const value = lp * env * velocity * (isBass ? 0.32 : 0.18);
    out[index] += value;
    out[index + 1] += value;   // mono source, equal in both channels
  }
}

function addKick(out, start, velocity) {
  let phase = 0;
  const length = Math.floor(0.22 * SAMPLE_RATE);
  for (let i = 0; i < length; ++i) {
    const index = (start + i) * 2;
    if (index >= out.length) break;
    const t = i / SAMPLE_RATE;
    const frequency = 120 * Math.exp(-t * 28) + 42;
    phase += frequency / SAMPLE_RATE;
    const env = Math.exp(-t * 14);
    const value = Math.sin(2 * Math.PI * phase) * env * velocity * 0.75;
    out[index] += value;
    out[index + 1] += value;
  }
}

function addNoise(out, start, velocity, length, tone) {
  let lp = 0;
  for (let i = 0; i < length; ++i) {
    const index = (start + i) * 2;
    if (index >= out.length) break;
    const env = Math.exp(-(i / SAMPLE_RATE) * (tone === 'hat' ? 60 : 26));
    lp += ((Math.random() * 2 - 1) - lp) * (tone === 'hat' ? 0.75 : 0.35);
    const value = lp * env * velocity * (tone === 'hat' ? 0.16 : 0.3);
    out[index] += value;
    out[index + 1] += value;
  }
}

// One-pole shelves for the two tone controls, and the three saturation characters.
function lowpassCoefficient(hz, sampleRate) { return 1 - Math.exp(-2 * Math.PI * hz / sampleRate); }

function saturate(sample, amount, character) {
  if (amount <= 0) return sample;
  const drive = 1 + amount * 7;
  const driven = sample * drive;
  let shaped;
  if (character === 'tube') shaped = Math.tanh(driven) / Math.tanh(drive);            // soft, asymmetric
  else if (character === 'transfo') shaped = Math.atan(driven * 1.6) / Math.atan(drive * 1.6);  // rounder knee
  else shaped = Math.max(-1, Math.min(1, driven)) / Math.min(1, drive);              // tape: hard knee, gentle drive
  return sample + (shaped - sample) * amount;
}

export function render(piece, {
  sampleRate = SAMPLE_RATE, tailSeconds = 0.6,
  lowpassHz = 12000, highpassHz = 20, saturation = 0, character = 'tape', power = true, gainDb = 0
} = {}) {
  const beatsPerSecond = piece.bpm / 60;
  const seconds = piece.bars * piece.beatsPerBar / beatsPerSecond + tailSeconds;
  const frames = Math.ceil(seconds * sampleRate);
  const out = new Float32Array(frames * 2);
  const at = (beat) => Math.floor((beat / beatsPerSecond) * sampleRate);
  const beats = (length) => Math.floor((length / beatsPerSecond) * sampleRate);

  for (const note of piece.melody) addTone(out, at(note.beat), beats(note.length), note.pitch, note.velocity, false);
  for (const note of piece.bass) addTone(out, at(note.beat), beats(note.length), note.pitch, note.velocity, true);
  for (const hit of piece.drums) {
    if (hit.kind === 'kick') addKick(out, at(hit.beat), hit.velocity);
    else addNoise(out, at(hit.beat), hit.velocity, Math.floor((hit.kind === 'hat' ? 0.05 : 0.18) * sampleRate), hit.kind);
  }

  // The processing chain, in order: high-pass, low-pass, saturation, master gain.
  const hpCoefficient = lowpassCoefficient(highpassHz, sampleRate);
  const lpCoefficient = lowpassCoefficient(lowpassHz, sampleRate);
  let hpL = 0, hpR = 0, lpL = 0, lpR = 0;
  const masterGain = Math.pow(10, gainDb / 20);
  for (let i = 0; i < out.length; i += 2) {
    hpL += (out[i] - hpL) * hpCoefficient;
    hpR += (out[i + 1] - hpR) * hpCoefficient;
    let l = out[i] - hpL;
    let r = out[i + 1] - hpR;
    lpL += (l - lpL) * lpCoefficient;
    lpR += (r - lpR) * lpCoefficient;
    l = lpL;
    r = lpR;
    if (power && saturation > 0) {
      l = saturate(l, saturation, character);
      r = saturate(r, saturation, character);
    }
    out[i] = l * masterGain;
    out[i + 1] = r * masterGain;
  }

  // Peak-normalise to -1 dBFS so the export is usable without a limiter stage yet.
  let peak = 0;
  for (let i = 0; i < out.length; ++i) peak = Math.max(peak, Math.abs(out[i]));
  const target = Math.pow(10, -1 / 20);
  if (peak > 0) {
    const gain = target / peak;
    for (let i = 0; i < out.length; ++i) out[i] *= gain;
  }

  let sumSquares = 0;
  let peakAfter = 0;
  for (let i = 0; i < out.length; ++i) {
    const value = Math.abs(out[i]);
    peakAfter = Math.max(peakAfter, value);
    sumSquares += out[i] * out[i];
  }
  const rms = Math.sqrt(sumSquares / out.length);
  return {
    samples: out,
    sampleRate,
    frames,
    seconds,
    peak: peakAfter,
    rms,
    peakDb: 20 * Math.log10(Math.max(peakAfter, 1e-9)),
    rmsDb: 20 * Math.log10(Math.max(rms, 1e-9)),
    notes: piece.melody.length + piece.bass.length + piece.drums.length
  };
}

export function encodeWav({ samples, sampleRate }) {
  const channels = 2;
  const frames = samples.length / channels;
  const bytes = 44 + frames * channels * 2;
  const buffer = new ArrayBuffer(bytes);
  const view = new DataView(buffer);
  const ascii = (offset, text) => { for (let i = 0; i < text.length; ++i) view.setUint8(offset + i, text.charCodeAt(i)); };
  ascii(0, 'RIFF'); view.setUint32(4, bytes - 8, true); ascii(8, 'WAVE');
  ascii(12, 'fmt '); view.setUint32(16, 16, true); view.setUint16(20, 1, true); view.setUint16(22, channels, true);
  view.setUint32(24, sampleRate, true); view.setUint32(28, sampleRate * channels * 2, true);
  view.setUint16(32, channels * 2, true); view.setUint16(34, 16, true);
  ascii(36, 'data'); view.setUint32(40, frames * channels * 2, true);
  let offset = 44;
  for (let i = 0; i < samples.length; ++i) {
    const clamped = Math.max(-1, Math.min(1, samples[i]));
    view.setInt16(offset, clamped < 0 ? clamped * 0x8000 : clamped * 0x7fff, true);
    offset += 2;
  }
  return new Uint8Array(buffer);
}

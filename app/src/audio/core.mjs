// Dandan audio core. One implementation of the sound, used by two callers:
// the AudioWorklet that plays the timeline in real time, and the offline
// renderer that writes the mixdown WAV. If those two ever disagree, the export
// stops being what the musician heard, so there is exactly one renderer here and
// both call it with the same schedule and the same starting frame.
//
// Everything is expressed in absolute sample frames. There is no wall clock and
// no timer anywhere in this file, which is why a stalled UI cannot make it drift.

export const SCHEDULE_VERSION = 1;

// --- project -> schedule -----------------------------------------------------

// A project is plain JSON: tempo map, tracks, clips, notes, mixer. compileProject
// turns it into what the renderer wants: absolute sample positions, sorted, with
// the mixer folded in. Editing code never touches a compiled schedule directly.
export function compileProject(project, sampleRate) {
  const tempoMap = normaliseTempoMap(project.tempoMap, project.bpm || 120);
  const beats = beatPositions(tempoMap, project.bars || 64);
  const tracks = (project.tracks || []).map((t) => ({
    id: t.id,
    gain: t.gain ?? 0.8,
    pan: t.pan ?? 0,
    mute: !!t.mute,
    solo: !!t.solo,
    events: []
  }));
  const anySolo = tracks.some((t) => t.solo);

  (project.tracks || []).forEach((track, trackIndex) => {
    const out = tracks[trackIndex];
    for (const clip of track.clips || []) {
      const clipStartBeat = clip.startBeat || 0;
      for (const note of clip.notes || []) {
        const startBeat = clipStartBeat + (note.startBeat || 0);
        const endBeat = startBeat + Math.max(note.lengthBeats ?? 0.25, 0.01);
        const startSample = beatToSample(beats, startBeat, sampleRate);
        const endSample = beatToSample(beats, endBeat, sampleRate);
        // A note with no usable pitch is dropped rather than rendered: one NaN
        // in the mix would silence the whole buffer, which is a bug that hides.
        if (!Number.isFinite(note.pitch)) continue;
        out.events.push({
          track: trackIndex,
          startSample,
          endSample,
          pitch: note.pitch,
          velocity: clamp01(note.velocity ?? 0.8)
        });
      }
    }
    out.events.sort((a, b) => a.startSample - b.startSample || a.pitch - b.pitch);
  });

  const clickTrack = project.click ? compileClick(beats, project.click, sampleRate) : [];

  // Audio clips ride the same timeline as the notes. The buffer itself is kept
  // out of the schedule and looked up by id, so a project can hold several clips
  // of the same file without copying the samples.
  const audioEvents = [];
  (project.tracks || []).forEach((track, trackIndex) => {
    for (const clip of track.clips || []) {
      if (!clip.audio) continue;
      const startBeat = clip.startBeat || 0;
      const startSample = beatToSample(beats, startBeat, sampleRate);
      const endSample = beatToSample(beats, startBeat + (clip.lengthBeats || 0), sampleRate);
      audioEvents.push({
        track: trackIndex,
        startSample,
        endSample,
        offsetSamples: Math.round((clip.audio.offsetSeconds || 0) * sampleRate),
        id: clip.audio.id,
        gain: clip.audio.gain ?? 1
      });
    }
  });

  return {
    version: SCHEDULE_VERSION,
    sampleRate,
    bpm: tempoMap[0].bpm,
    tempoMap,
    lengthSamples: beatToSample(beats, (project.bars || 64) * (project.timeSig?.[0] || 4), sampleRate),
    timeSig: project.timeSig || [4, 4],
    tracks,
    anySolo,
    masterGain: project.master?.gain ?? 1,
    click: clickTrack,
    audio: audioEvents,
    buffers: project.__buffers || {}
  };
}

function normaliseTempoMap(tempoMap, fallbackBpm) {
  const map = (tempoMap && tempoMap.length ? tempoMap : [{ bar: 0, bpm: fallbackBpm }])
    .map((p) => ({ bar: Math.max(0, Math.floor(p.bar || 0)), bpm: Math.max(20, Math.min(400, p.bpm)) }))
    .sort((a, b) => a.bar - b.bar);
  if (map[0].bar !== 0) map.unshift({ bar: 0, bpm: fallbackBpm });
  return map;
}

// Beat index for the start of every bar, in samples, honouring the tempo map.
// A tempo change takes effect at the bar it names, which is what makes a change
// mid-playback land on the bar line instead of wherever a block boundary fell.
function beatPositions(tempoMap, bars) {
  const out = [];
  let sample = 0;
  let current = tempoMap[0].bpm;
  let nextTempo = 1;
  for (let bar = 0; bar < bars + 2; bar++) {
    if (nextTempo < tempoMap.length && tempoMap[nextTempo].bar === bar) {
      current = tempoMap[nextTempo].bpm;
      nextTempo++;
    }
    out.push({ bar, startSample: sample, bpm: current });
    sample += (60 / current) * 4; // four beats per bar; beats are resolved below
  }
  return out;
}

function beatToSample(beats, beatIndex, sampleRate) {
  if (beatIndex <= 0) {
    const first = beats[0];
    return Math.round((beatIndex * 60 / first.bpm) * sampleRate);
  }
  const bar = Math.floor(beatIndex / 4);
  const inBar = beatIndex - bar * 4;
  const entry = beats[Math.min(bar, beats.length - 1)];
  return Math.round((entry.startSample + inBar * 60 / entry.bpm) * sampleRate);
}

function compileClick(beats, click, sampleRate) {
  const out = [];
  const beatsPerBar = 4;
  for (const entry of beats) {
    for (let b = 0; b < beatsPerBar; b++) {
      const startSample = Math.round((entry.startSample + b * 60 / entry.bpm) * sampleRate);
      out.push({ startSample, accent: b === 0, gain: click.gain ?? 0.25 });
    }
  }
  return out;
}

const clamp01 = (v) => Math.max(0, Math.min(1, v));

// --- the renderer ------------------------------------------------------------

const TWO_PI = Math.PI * 2;

class Voice {
  constructor(event, sampleRate, track) {
    this.event = event;
    this.sampleRate = sampleRate;
    this.track = track;
    this.freq = 440 * Math.pow(2, (event.pitch - 69) / 12);
    this.phase = 0;
    this.phase2 = 0;
    this.env = 0;
    this.stage = 0; // 0 attack, 1 decay/sustain, 2 release, 3 done
    this.gain = event.velocity * 0.22;
    this.t = 0; // samples since this note started
    this.length = Math.max(1, event.endSample - event.startSample);
    this.attackInc = 1 / (0.008 * sampleRate);
    this.decayCoef = Math.exp(-1 / (0.12 * sampleRate));
    this.sustain = 0.65;
    this.releaseCoef = Math.exp(-1 / (0.18 * sampleRate));
    this.lp = 0;
    this.lpCoef = 1 - Math.exp(-TWO_PI * 2400 / sampleRate);
  }

  // Run the voice silently up to targetFrame, so its envelope and filter carry
  // the same state they would have if the timeline had played from the start.
  // Without this, a seek would rebuild a held note with a cold filter and the
  // export would not match what was heard after seeking.
  fastForward(targetFrame) {
    if (targetFrame <= this.event.startSample) return;
    const scratch = new Float32Array(256);
    let frame = this.event.startSample;
    while (frame < targetFrame && this.stage !== 3) {
      const n = Math.min(256, targetFrame - frame);
      scratch.fill(0);
      this.render(scratch, 0, n);
      frame += n;
    }
  }

  render(out, offset, frames) {
    if (this.stage === 3) return true;
    for (let i = 0; i < frames; i++) {
      if (this.t >= this.length && this.stage < 2) {
        this.stage = 2;
      }
      if (this.stage === 0) {
        this.env += this.attackInc;
        if (this.env >= 1) { this.env = 1; this.stage = 1; }
      } else if (this.stage === 1) {
        this.env = this.sustain + (this.env - this.sustain) * this.decayCoef;
      } else if (this.stage === 2) {
        this.env *= this.releaseCoef;
        if (this.env < 1e-4) { this.stage = 3; break; }
      }
      const s = Math.sin(this.phase * TWO_PI) * 0.7 + Math.sin(this.phase2 * TWO_PI) * 0.3;
      this.phase += this.freq / this.sampleRate;
      this.phase2 += (this.freq * 1.005) / this.sampleRate;
      if (this.phase >= 1) this.phase -= 1;
      if (this.phase2 >= 1) this.phase2 -= 1;
      this.lp += this.lpCoef * (s - this.lp);
      out[offset + i] += this.lp * this.env * this.gain;
      this.t++;
    }
    return this.stage === 3;
  }
}

export class DandanEngine {
  constructor({ sampleRate = 48000 } = {}) {
    this.sampleRate = sampleRate;
    this.schedule = null;
    this.voices = [];
    this.cursor = 0;
    this.clickCursor = 0;
    this.clickPhase = 0;
    this.clickEnv = 0;
    this.trackBuffers = [];
    this.trackPeaks = [];
    this.masterPeak = 0;
    this.limiterGain = 1;
  }

  setSchedule(schedule) {
    this.schedule = schedule;
    this.sampleRate = schedule.sampleRate || this.sampleRate;
    this.trackBuffers = schedule.tracks.map(() => new Float32Array(0));
  }

  // Every note whose start falls in [fromFrame, toFrame) becomes a voice.
  // Voices that began earlier are re-created on seek by primeAt().
  primeAt(frame) {
    this.voices = [];
    this.cursor = 0;
    if (!this.schedule) return;
    // A note that ended just before the seek point is still releasing, and the
    // release is part of what was heard. Anything inside the release window is
    // rebuilt and fast-forwarded; anything that has already decayed to nothing
    // drops out by itself.
    const releaseWindow = Math.round(2 * this.sampleRate);
    this.cursor = [];
    for (const track of this.schedule.tracks) {
      let i = 0;
      while (i < track.events.length && track.events[i].startSample < frame) {
        const event = track.events[i];
        if (event.endSample > frame - releaseWindow) {
          const v = new Voice(event, this.sampleRate, track);
          v.fastForward(frame);
          if (v.stage !== 3) this.voices.push(v);
        }
        i++;
      }
      this.cursor.push(i);
    }
    this.clickCursor = 0;
    while (
      this.clickCursor < this.schedule.click.length &&
      this.schedule.click[this.clickCursor].startSample < frame
    ) this.clickCursor++;
  }

  // Audio clips are read straight from their buffers, resampled linearly when the
  // file's rate is not the session's, and mixed into the track that holds them.
  renderAudioClip(event, buffer, target, startFrame, frames) {
    if (!buffer || !buffer.left) return;
    const from = Math.max(event.startSample, startFrame);
    const to = Math.min(event.endSample ?? Infinity, startFrame + frames);
    if (to <= from) return;
    const rate = (buffer.sampleRate || this.sampleRate) / this.sampleRate;
    for (let frame = from; frame < to; frame++) {
      const local = Math.floor((frame - event.startSample) * rate) + event.offsetSamples;
      if (local < 0 || local >= buffer.left.length) continue;
      const value = buffer.left[local];
      target[frame - startFrame] += value * event.gain;
    }
  }

  renderBlock(outL, outR, frames, startFrame) {
    outL.fill(0);
    outR.fill(0);
    const schedule = this.schedule;
    if (!schedule) return;

    // Track buffers, sized once per block.
    while (this.trackBuffers.length < schedule.tracks.length) this.trackBuffers.push(new Float32Array(0));
    for (let t = 0; t < schedule.tracks.length; t++) {
      if (this.trackBuffers[t].length !== frames) this.trackBuffers[t] = new Float32Array(frames);
      else this.trackBuffers[t].fill(0);
    }

    // New notes that start inside this block, placed at their exact sample.
    for (let t = 0; t < schedule.tracks.length; t++) {
      const events = schedule.tracks[t].events;
      let i = this.cursor[t] ?? 0;
      while (i < events.length && events[i].startSample < startFrame + frames) {
        const event = events[i];
        if (event.startSample >= startFrame) {
          this.voices.push(new Voice(event, this.sampleRate, schedule.tracks[t]));
        }
        i++;
      }
      this.cursor[t] = i;
    }

    if (schedule.audio && schedule.audio.length) {
      for (const event of schedule.audio) {
        const buffer = schedule.buffers ? schedule.buffers[event.id] : null;
        const target = this.trackBuffers[event.track];
        if (target) this.renderAudioClip(event, buffer, target, startFrame, frames);
      }
    }

    this.voices = this.voices.filter((voice) => {
      const target = this.trackBuffers[voice.event.track];
      // A voice whose note starts inside this block renders from its own sample
      // to the end of the block, not past it: rendering past the block would put
      // its first samples into the next block and count them twice.
      const offset = Math.max(0, voice.event.startSample - startFrame);
      return !voice.render(target, offset, frames - offset);
    });

    // Mixer: gain and equal-power pan per track, mute and solo respected.
    for (let t = 0; t < schedule.tracks.length; t++) {
      const track = schedule.tracks[t];
      if (track.mute || (schedule.anySolo && !track.solo)) continue;
      const buf = this.trackBuffers[t];
      const pan = Math.max(-1, Math.min(1, track.pan));
      const angle = ((pan + 1) * Math.PI) / 4;
      const gl = Math.cos(angle) * track.gain;
      const gr = Math.sin(angle) * track.gain;
      for (let i = 0; i < frames; i++) {
        outL[i] += buf[i] * gl;
        outR[i] += buf[i] * gr;
      }
    }

    if (schedule.click.length) this.renderClick(outL, outR, frames, startFrame);

    // Per-track peak, measured from the track's own buffer after its fader, so a
    // meter on screen is the signal and not an impression of it.
    for (let t = 0; t < schedule.tracks.length; t++) {
      const buf = this.trackBuffers[t];
      let peak = 0;
      for (let i = 0; i < frames; i++) {
        const a = buf[i] < 0 ? -buf[i] : buf[i];
        if (a > peak) peak = a;
      }
      this.trackPeaks[t] = peak;
    }

    // Master: gain, then a soft ceiling so a loud mix does not clip the device.
    const master = schedule.masterGain;
    let masterPeak = 0;
    for (let i = 0; i < frames; i++) {
      outL[i] = softClip(outL[i] * master);
      outR[i] = softClip(outR[i] * master);
      const a = Math.max(Math.abs(outL[i]), Math.abs(outR[i]));
      if (a > masterPeak) masterPeak = a;
    }
    this.masterPeak = masterPeak;
  }

  renderClick(outL, outR, frames, startFrame) {
    const click = this.schedule.click;
    for (let i = 0; i < frames; i++) {
      const frame = startFrame + i;
      while (this.clickCursor < click.length && click[this.clickCursor].startSample <= frame) {
        const c = click[this.clickCursor];
        this.clickEnv = c.gain;
        this.clickPhase = 0;
        this.clickFreq = c.accent ? 1600 : 1000;
        this.clickCursor++;
      }
      if (this.clickEnv > 0) {
        const s = Math.sin(this.clickPhase * TWO_PI) * this.clickEnv;
        this.clickPhase += this.clickFreq / this.sampleRate;
        if (this.clickPhase >= 1) this.clickPhase -= 1;
        this.clickEnv *= Math.exp(-1 / (0.012 * this.sampleRate));
        if (this.clickEnv < 1e-4) this.clickEnv = 0;
        outL[i] += s;
        outR[i] += s;
      }
    }
  }
}

function softClip(x) {
  // tanh-shaped knee above 0.7, linear below, so quiet material is untouched.
  const a = Math.abs(x);
  if (a <= 0.7) return x;
  const over = (a - 0.7) / 0.3;
  const shaped = 0.7 + 0.3 * Math.tanh(over);
  return x < 0 ? -shaped : shaped;
}

// --- offline render ----------------------------------------------------------

// The mixdown. Same engine, same schedule, no clock: block by block from zero to
// the end of the timeline. This is the function the export uses and the function
// the tests compare against real-time playback.
export function renderOffline(schedule, { blockSize = 128, fromFrame = 0, toFrame = null } = {}) {
  const total = toFrame ?? schedule.lengthSamples;
  const frames = Math.max(0, total - fromFrame);
  const left = new Float32Array(frames);
  const right = new Float32Array(frames);
  const engine = new DandanEngine({ sampleRate: schedule.sampleRate });
  engine.setSchedule(schedule);
  engine.primeAt(fromFrame);
  const blockL = new Float32Array(blockSize);
  const blockR = new Float32Array(blockSize);
  for (let pos = 0; pos < frames; pos += blockSize) {
    const n = Math.min(blockSize, frames - pos);
    engine.renderBlock(blockL, blockR, n, fromFrame + pos);
    left.set(blockL.subarray(0, n), pos);
    right.set(blockR.subarray(0, n), pos);
  }
  return { left, right, sampleRate: schedule.sampleRate };
}

// --- 16-bit PCM WAV, the same encoder the app already ships ------------------
export function encodeWav16(left, right, sampleRate) {
  const frames = left.length;
  const dataBytes = frames * 4;
  const buffer = new ArrayBuffer(44 + dataBytes);
  const view = new DataView(buffer);
  const writeStr = (offset, s) => {
    for (let i = 0; i < s.length; i++) view.setUint8(offset + i, s.charCodeAt(i));
  };
  writeStr(0, 'RIFF');
  view.setUint32(4, 36 + dataBytes, true);
  writeStr(8, 'WAVE');
  writeStr(12, 'fmt ');
  view.setUint32(16, 16, true);
  view.setUint16(20, 1, true);
  view.setUint16(22, 2, true);
  view.setUint32(24, sampleRate, true);
  view.setUint32(28, sampleRate * 4, true);
  view.setUint16(32, 4, true);
  view.setUint16(34, 16, true);
  writeStr(36, 'data');
  view.setUint32(40, dataBytes, true);
  let o = 44;
  for (let i = 0; i < frames; i++) {
    view.setInt16(o, toPcm(left[i]), true);
    view.setInt16(o + 2, toPcm(right[i]), true);
    o += 4;
  }
  return new Uint8Array(buffer);
}

function toPcm(x) {
  const clamped = Math.max(-1, Math.min(1, x));
  return Math.round(clamped < 0 ? clamped * 0x8000 : clamped * 0x7fff);
}

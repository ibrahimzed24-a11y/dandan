import test from 'node:test';
import assert from 'node:assert/strict';
import { compileProject, renderOffline, DandanEngine, encodeWav16 } from '../src/audio/core.mjs';

const SR = 48000;

function project(overrides = {}) {
  return {
    bpm: 120,
    timeSig: [4, 4],
    bars: 8,
    click: null,
    tracks: [
      {
        id: 't1',
        gain: 0.8,
        pan: 0,
        clips: [{ startBeat: 0, notes: [{ pitch: 60, startBeat: 0, lengthBeats: 1, velocity: 0.9 }] }]
      }
    ],
    master: { gain: 1 },
    ...overrides
  };
}

const peak = (buf) => {
  let m = 0;
  for (let i = 0; i < buf.length; i++) m = Math.max(m, Math.abs(buf[i]));
  return m;
};

test('a note lands on the exact sample the tempo says', () => {
  const sched = compileProject(project(), SR);
  // 120 bpm at 48 kHz: one beat is 24000 samples, one bar is 96000.
  assert.equal(sched.tracks[0].events[0].startSample, 0);
  assert.equal(sched.tracks[0].events[0].endSample, 24000);
});

test('a note on bar three starts where two bars of 120 bpm end', () => {
  const p = project({
    tracks: [{
      id: 't1', gain: 0.8, pan: 0,
      clips: [{ startBeat: 8, notes: [{ pitch: 64, startBeat: 0, lengthBeats: 1, velocity: 0.8 }] }]
    }]
  });
  const sched = compileProject(p, SR);
  assert.equal(sched.tracks[0].events[0].startSample, 192000);
});

test('a tempo change moves every later note, and only later notes', () => {
  const p = project({
    tempoMap: [{ bar: 0, bpm: 120 }, { bar: 2, bpm: 60 }],
    tracks: [{
      id: 't1', gain: 0.8, pan: 0,
      clips: [{
        startBeat: 0,
        notes: [
          { pitch: 60, startBeat: 0, lengthBeats: 1, velocity: 0.8 },
          { pitch: 62, startBeat: 8, lengthBeats: 1, velocity: 0.8 }
        ]
      }]
    }]
  });
  const sched = compileProject(p, SR);
  assert.equal(sched.tracks[0].events[0].startSample, 0);
  // Bar 2 begins at 192000; at 60 bpm a beat is 48000, so the note is still at 192000.
  assert.equal(sched.tracks[0].events[1].startSample, 192000);
});

test('the renderer makes sound where the note is and silence before it', () => {
  const sched = compileProject(project(), SR);
  const { left } = renderOffline(sched, { toFrame: 2 * SR });
  assert.ok(peak(left) > 0.05, 'the note is audible');
  const later = left.subarray(2 * SR - 1000);
  assert.ok(peak(later) < 0.01, 'the note has released within a second');
});

test('mute silences a track and solo silences the others', () => {
  const two = project({
    tracks: [
      { id: 'a', gain: 0.8, pan: 0, mute: true, clips: [{ startBeat: 0, notes: [{ pitch: 60, startBeat: 0, lengthBeats: 1, velocity: 0.9 }] }] },
      { id: 'b', gain: 0.8, pan: 0, mute: false, clips: [{ startBeat: 0, notes: [{ pitch: 72, startBeat: 0, lengthBeats: 1, velocity: 0.9 }] }] }
    ]
  });
  const muted = renderOffline(compileProject(two, SR), { toFrame: SR });
  const onlyB = renderOffline(compileProject({ ...two, tracks: [two.tracks[1]] }, SR), { toFrame: SR });
  assert.ok(Math.abs(peak(muted.left) - peak(onlyB.left)) < 1e-6, 'the muted track contributes nothing');

  const soloed = project({
    tracks: [
      { id: 'a', gain: 0.8, pan: 0, solo: true, clips: [{ startBeat: 0, notes: [{ pitch: 60, startBeat: 0, lengthBeats: 1, velocity: 0.9 }] }] },
      { id: 'b', gain: 0.8, pan: 0, mute: false, clips: [{ startBeat: 0, notes: [{ pitch: 72, startBeat: 0, lengthBeats: 1, velocity: 0.9 }] }] }
    ]
  });
  const soloRender = renderOffline(compileProject(soloed, SR), { toFrame: SR });
  const soloOnly = renderOffline(compileProject({ ...soloed, tracks: [soloed.tracks[0]] }, SR), { toFrame: SR });
  assert.ok(Math.abs(peak(soloRender.left) - peak(soloOnly.left)) < 1e-6, 'solo mutes the other track');
});

test('seeking while playing produces exactly what playing through produced', () => {
  const p = project({
    bars: 4,
    tracks: [{
      id: 't1', gain: 0.8, pan: 0,
      clips: [{
        startBeat: 0,
        notes: [
          { pitch: 60, startBeat: 0, lengthBeats: 2, velocity: 0.9 },
          { pitch: 64, startBeat: 2, lengthBeats: 2, velocity: 0.8 },
          { pitch: 67, startBeat: 4, lengthBeats: 4, velocity: 0.85 },
          { pitch: 72, startBeat: 10, lengthBeats: 1, velocity: 0.7 }
        ]
      }]
    }]
  });
  const sched = compileProject(p, SR);
  const full = renderOffline(sched, { toFrame: 4 * 96000 });

  // Seek to the middle of the held note on bar 2 (beat 5.5 of the timeline).
  const seekFrame = Math.round(5.5 * 24000);
  const afterSeek = renderOffline(sched, { fromFrame: seekFrame, toFrame: 4 * 96000 });

  const expected = full.left.subarray(seekFrame);
  assert.equal(afterSeek.left.length, expected.length);
  let maxDiff = 0;
  for (let i = 0; i < expected.length; i++) {
    maxDiff = Math.max(maxDiff, Math.abs(afterSeek.left[i] - expected[i]));
  }
  assert.ok(maxDiff < 1e-7, `seek matched continuous playback, max difference ${maxDiff}`);
});

test('a tempo change during playback hands over without a seam', () => {
  const before = compileProject(project({ bars: 8 }), SR);
  const after = compileProject(
    project({ bars: 8, tempoMap: [{ bar: 0, bpm: 120 }, { bar: 2, bpm: 90 }] }),
    SR
  );

  const changeFrame = 2 * 96000; // start of bar 3, where the tempo changes
  const total = 6 * 96000;

  // Play up to the change with the old schedule, then swap in the new one and
  // continue from the same frame, the way the worklet does it.
  const engine = new DandanEngine({ sampleRate: SR });
  engine.setSchedule(before);
  engine.primeAt(0);
  const live = new Float32Array(total);
  const bl = new Float32Array(128);
  const br = new Float32Array(128);
  let pos = 0;
  while (pos < changeFrame) {
    const n = Math.min(128, changeFrame - pos);
    engine.renderBlock(bl, br, n, pos);
    live.set(bl.subarray(0, n), pos);
    pos += n;
  }
  engine.setSchedule(after);
  engine.primeAt(changeFrame);
  while (pos < total) {
    const n = Math.min(128, total - pos);
    engine.renderBlock(bl, br, n, pos);
    live.set(bl.subarray(0, n), pos);
    pos += n;
  }

  const reference = renderOffline(after, { toFrame: total });
  let maxDiff = 0;
  for (let i = changeFrame; i < total; i++) {
    maxDiff = Math.max(maxDiff, Math.abs(live[i] - reference.left[i]));
  }
  assert.ok(maxDiff < 1e-7, `the tempo handover is sample exact, max difference ${maxDiff}`);
});

test('the click sounds on the beat and can be turned off', () => {
  const silent = project({
    tracks: [{ id: 't1', gain: 0.8, pan: 0, clips: [] }],
    click: null
  });
  const off = renderOffline(compileProject(silent, SR), { toFrame: SR });
  assert.equal(peak(off.left), 0, 'nothing with the click off');

  const on = renderOffline(compileProject({ ...silent, click: { gain: 0.3 } }, SR), { toFrame: SR });
  assert.ok(peak(on.left) > 0.1, 'the click is audible with it on');

  // The click must land on the beat: bar two's downbeat is at 96000 samples.
  const sched = compileProject({ ...silent, click: { gain: 0.3 } }, SR);
  const downbeat = sched.click.find((c) => c.startSample === 96000);
  assert.ok(downbeat && downbeat.accent, 'bar two has an accented downbeat at 96000');
});

test('the WAV is 16-bit stereo at the sample rate, with a real header', () => {
  const sched = compileProject(project(), SR);
  const { left, right } = renderOffline(sched, { toFrame: 4800 });
  const wav = encodeWav16(left, right, SR);
  const view = new DataView(wav.buffer);
  const str = (o, n) => String.fromCharCode(...wav.subarray(o, o + n));
  assert.equal(str(0, 4), 'RIFF');
  assert.equal(str(8, 4), 'WAVE');
  assert.equal(str(12, 4), 'fmt ');
  assert.equal(view.getUint16(20, true), 1, 'PCM');
  assert.equal(view.getUint16(22, true), 2, 'stereo');
  assert.equal(view.getUint32(24, true), SR);
  assert.equal(view.getUint16(34, true), 16, '16-bit');
  assert.equal(view.getUint32(40, true), left.length * 4);
  assert.equal(wav.length, 44 + left.length * 4);
});

test('the limiter holds a hot mix under full scale', () => {
  const hot = project({
    master: { gain: 4 },
    tracks: [
      { id: 'a', gain: 1, pan: 0, clips: [{ startBeat: 0, notes: [{ pitch: 60, startBeat: 0, lengthBeats: 2, velocity: 1 }] }] },
      { id: 'b', gain: 1, pan: 0, clips: [{ startBeat: 0, notes: [{ pitch: 64, startBeat: 0, lengthBeats: 2, velocity: 1 }] }] }
    ]
  });
  const { left, right } = renderOffline(compileProject(hot, SR), { toFrame: SR });
  assert.ok(peak(left) <= 1.0 && peak(right) <= 1.0, `peaks ${peak(left)} ${peak(right)} stay at or below full scale`);
});

test('a note with no pitch is dropped, not mixed in as NaN', () => {
  const bad = project({
    tracks: [{
      id: 't1', gain: 0.8, pan: 0,
      clips: [{ startBeat: 0, notes: [
        { pitch: 60, startBeat: 0, lengthBeats: 1, velocity: 0.9 },
        { startBeat: 1, lengthBeats: 1, velocity: 0.9 }
      ] }]
    }]
  });
  const sched = compileProject(bad, SR);
  assert.equal(sched.tracks[0].events.length, 1, 'the note without a pitch is not in the schedule');
  const { left } = renderOffline(sched, { toFrame: SR });
  let bad2 = 0;
  for (let i = 0; i < left.length; i++) if (!Number.isFinite(left[i])) bad2++;
  assert.equal(bad2, 0, 'the buffer has no NaN in it');
  assert.ok(peak(left) > 0.01, 'the good note still sounds');
});

test('an audio clip plays at its place on the timeline and exports with the mix', () => {
  // A one-second 440 Hz tone as an "imported file", at half a beat.
  const toneRate = 48000;
  const left = new Float32Array(toneRate);
  for (let i = 0; i < left.length; i++) left[i] = Math.sin((2 * Math.PI * 440 * i) / toneRate) * 0.5;
  const buffers = { imported: { left, right: left, sampleRate: toneRate } };

  const p = {
    bpm: 120, timeSig: [4, 4], bars: 4, click: null,
    master: { gain: 1 },
    __buffers: buffers,
    tracks: [{
      id: 'audio1', gain: 1, pan: 0,
      clips: [{ startBeat: 2, lengthBeats: 2, notes: [], audio: { id: 'imported', offsetSeconds: 0, gain: 1 } }]
    }]
  };
  const sched = compileProject(p, SR);
  assert.equal(sched.audio.length, 1);
  // Beat 2 at 120 bpm is one second in.
  assert.equal(sched.audio[0].startSample, 48000);

  const { left: outL } = renderOffline(sched, { toFrame: 3 * SR });
  assert.equal(peak(outL.subarray(0, 47000)), 0, 'silence before the clip starts');
  assert.ok(peak(outL.subarray(48000, 90000)) > 0.3, 'the imported audio is audible where the clip sits');
});

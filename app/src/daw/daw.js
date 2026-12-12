// The arrangement window. It owns the project document, draws it, and sends the
// audio thread a compiled schedule. It keeps no clock of its own: the position
// on screen comes from the worklet's frame count plus the audio context's own
// elapsed time, so the playhead cannot drift away from the sound.
import { compose, KEYS, SCALES } from '../engine.js';
import { compileProject, renderOffline, encodeWav16 } from '../audio/core.mjs';

const $ = (id) => document.getElementById(id);

const SAMPLE_RATE = 48000;
const PX_PER_BEAT_BASE = 26;
const TRACK_HEIGHT = 96;
const BARS = 32;

const state = {
  key: 'A',
  scale: 'natural_minor',
  seed: 20261210,
  bpm: 120,
  timeSig: [4, 4],
  click: true,
  tracks: [],
  pxPerBeat: PX_PER_BEAT_BASE,
  playing: false,
  position: 0,          // frames, as last reported by the worklet
  reportContextTime: 0, // audio context time at that report
  context: null,
  node: null,
  analyserL: null,
  analyserR: null
};

// --- the project document ----------------------------------------------------

function buildTracks() {
  const piece = compose({ key: state.key, scale: state.scale, bpm: state.bpm, seed: state.seed, bars: BARS });
  const toNotes = (list, lengthBeats) => list.map((n) => ({
    pitch: n.pitch,
    startBeat: n.beat,
    lengthBeats: n.length ?? lengthBeats,
    velocity: n.velocity ?? 0.8
  }));

  const drums = piece.drums.filter((h) => h.kind === 'kick' || h.kind === 'snare');
  const hats = piece.drums.filter((h) => h.kind === 'hat');

  const tracks = [
    { id: 'melody', name: 'MELODY', color: 'var(--track-a)', gain: 0.75, pan: -0.15, mute: false, solo: false,
      clips: [{ startBeat: 0, lengthBeats: BARS * 4, name: 'melody', notes: toNotes(piece.melody, 0.5) }] },
    { id: 'bass', name: 'BASS', color: 'var(--track-b)', gain: 0.85, pan: 0, mute: false, solo: false,
      clips: [{ startBeat: 0, lengthBeats: BARS * 4, name: 'bass', notes: toNotes(piece.bass, 0.45) }] },
    { id: 'drums', name: 'DRUMS', color: 'var(--track-c)', gain: 0.8, pan: 0.05, mute: false, solo: false,
      clips: [{ startBeat: 0, lengthBeats: BARS * 4, name: 'drums', notes: toNotes(drums, 0.25) }] },
    { id: 'hats', name: 'HATS', color: 'var(--track-d)', gain: 0.55, pan: 0.2, mute: false, solo: false,
      clips: [{ startBeat: 0, lengthBeats: BARS * 4, name: 'hats', notes: toNotes(hats, 0.1) }] }
  ];
  return tracks;
}

function project() {
  return {
    bpm: state.bpm,
    timeSig: state.timeSig,
    bars: BARS,
    click: state.click ? { gain: 0.22 } : null,
    master: { gain: 0.9 },
    tracks: state.tracks.map((t) => ({
      id: t.id,
      gain: t.gain,
      pan: t.pan,
      mute: t.mute,
      solo: t.solo,
      clips: t.clips
    }))
  };
}

function post(type) {
  if (!state.node) return;
  state.node.port.postMessage({ type, project: project() });
}

// --- audio -------------------------------------------------------------------

async function startAudio() {
  const context = new AudioContext({ sampleRate: SAMPLE_RATE, latencyHint: 'interactive' });
  await context.audioWorklet.addModule('../audio/worklet.mjs');
  const node = new AudioWorkletNode(context, 'dandan', {
    numberOfInputs: 0,
    numberOfOutputs: 1,
    outputChannelCount: [2]
  });
  const splitter = context.createChannelSplitter(2);
  const analyserL = context.createAnalyser();
  const analyserR = context.createAnalyser();
  analyserL.fftSize = 512;
  analyserR.fftSize = 512;
  node.connect(splitter);
  splitter.connect(analyserL, 0);
  splitter.connect(analyserR, 1);
  node.connect(context.destination);

  node.port.onmessage = (e) => {
    const msg = e.data;
    if (msg.type === 'position') {
      state.position = msg.frame;
      state.reportContextTime = msg.contextTime;
      state.playing = msg.playing;
      setPlayButton(state.playing);
    } else if (msg.type === 'ended') {
      state.playing = false;
      state.position = 0;
      setPlayButton(false);
      status('end of timeline');
    } else if (msg.type === 'started' || msg.type === 'seeked') {
      state.position = msg.position;
    }
  };

  state.context = context;
  state.node = node;
  state.analyserL = analyserL;
  state.analyserR = analyserR;
  post('project');
}

// The frame the listener is hearing right now: the last reported frame plus the
// audio clock's own advance since that report. Never a counter of our own.
function currentFrame() {
  if (!state.context) return 0;
  if (!state.playing) return state.position;
  const elapsed = state.context.currentTime - state.reportContextTime;
  return state.position + Math.max(0, elapsed) * SAMPLE_RATE;
}

// --- transport ---------------------------------------------------------------

function setPlayButton(on) {
  $('btn-play').classList.toggle('on', on);
}

function play() {
  if (!state.node) return;
  state.context.resume();
  state.node.port.postMessage({ type: 'play' });
  state.playing = true;
  setPlayButton(true);
}

function stop() {
  if (!state.node) return;
  state.node.port.postMessage({ type: 'stop' });
  state.playing = false;
  setPlayButton(false);
}

function seekTo(frame) {
  if (!state.node) return;
  const clamped = Math.max(0, Math.min(frame, totalFrames()));
  state.node.port.postMessage({ type: 'seek', position: clamped });
  state.position = clamped;
  state.reportContextTime = state.context ? state.context.currentTime : 0;
  drawPlayhead(clamped);
}

const totalFrames = () => BARS * state.timeSig[0] * (60 / state.bpm) * SAMPLE_RATE;
const samplesPerBeat = () => (60 / state.bpm) * SAMPLE_RATE;

// --- drawing -----------------------------------------------------------------

function drawRuler() {
  const ruler = $('ruler');
  ruler.innerHTML = '';
  const pxPerBar = state.pxPerBeat * state.timeSig[0];
  for (let bar = 0; bar < BARS; bar++) {
    const el = document.createElement('div');
    el.className = 'bar';
    el.style.left = `${bar * pxPerBar}px`;
    el.textContent = String(bar + 1).padStart(3, '0');
    ruler.appendChild(el);
  }
}

function drawLanes() {
  const timeline = $('timeline');
  [...timeline.querySelectorAll('.lane, .clip')].forEach((el) => el.remove());
  const pxPerBar = state.pxPerBeat * state.timeSig[0];
  state.tracks.forEach((track, i) => {
    const lane = document.createElement('div');
    lane.className = 'lane';
    lane.style.top = `${i * TRACK_HEIGHT}px`;
    lane.style.height = `${TRACK_HEIGHT}px`;
    timeline.appendChild(lane);

    for (const clip of track.clips) {
      const el = document.createElement('div');
      el.className = 'clip';
      el.style.top = `${i * TRACK_HEIGHT + 9}px`;
      el.style.height = `${TRACK_HEIGHT - 18}px`;
      el.style.left = `${clip.startBeat * state.pxPerBeat}px`;
      el.style.width = `${clip.lengthBeats * state.pxPerBeat}px`;
      el.style.background = `linear-gradient(180deg, rgba(255,255,255,0.35), rgba(255,255,255,0) 45%), linear-gradient(180deg, ${track.color}, ${track.color} 55%, rgba(0,0,0,0.45))`;
      el.style.borderColor = 'rgba(0,0,0,0.75)';
      el.innerHTML = `<div class="clip-name">${clip.name}</div>`;
      const notesEl = document.createElement('div');
      notesEl.className = 'notes';
      const pitches = clip.notes.map((n) => n.pitch);
      const lo = Math.min(...pitches, 60);
      const hi = Math.max(...pitches, 72);
      for (const note of clip.notes) {
        const bar = document.createElement('i');
        bar.style.left = `${(note.startBeat - clip.startBeat) * state.pxPerBeat}px`;
        bar.style.width = `${Math.max(3, note.lengthBeats * state.pxPerBeat - 1)}px`;
        const rel = (note.pitch - lo) / Math.max(1, hi - lo);
        bar.style.bottom = `${rel * 100}%`;
        notesEl.appendChild(bar);
      }
      el.appendChild(notesEl);
      timeline.appendChild(el);
    }
  });
  timeline.style.setProperty('--beat-w', `${state.pxPerBeat}px`);
}

function drawHeaders() {
  const host = $('track-headers');
  host.innerHTML = '<div class="spacer"></div>';
  state.tracks.forEach((track, i) => {
    const el = document.createElement('div');
    el.className = 'th';
    el.style.height = `${TRACK_HEIGHT}px`;
    el.innerHTML = `
      <div class="th-top">
        <div class="num">${i + 1}</div>
        <div class="name">${track.name}</div>
        <div class="toggles">
          <button class="mini mute ${track.mute ? 'on' : ''}" data-track="${i}" data-kind="mute">M</button>
          <button class="mini solo ${track.solo ? 'on' : ''}" data-track="${i}" data-kind="solo">S</button>
        </div>
      </div>
      <div class="fader">
        <span class="fader-label">LVL</span>
        <input type="range" min="0" max="100" value="${Math.round(track.gain * 100)}" data-track="${i}" data-kind="gain" />
        <span class="fader-value">${Math.round(track.gain * 100)}</span>
      </div>`;
    host.appendChild(el);
  });

  host.querySelectorAll('.mini').forEach((btn) => {
    btn.addEventListener('click', () => {
      const track = state.tracks[Number(btn.dataset.track)];
      if (btn.dataset.kind === 'mute') track.mute = !track.mute;
      else track.solo = !track.solo;
      drawHeaders();
      drawMixer();
      post('project');
    });
  });
  host.querySelectorAll('input[data-kind="gain"]').forEach((input) => {
    input.addEventListener('input', () => {
      state.tracks[Number(input.dataset.track)].gain = Number(input.value) / 100;
      drawMixer();
      post('project');
    });
  });
}

function drawMixer() {
  const host = $('mixer');
  host.innerHTML = '';
  state.tracks.forEach((track, i) => {
    const strip = document.createElement('div');
    strip.className = 'strip';
    strip.innerHTML = `
      <div class="strip-name">${track.name}</div>
      <div class="strip-body">
        <div class="fader-col">
          <input class="vertical" type="range" min="0" max="100" value="${Math.round(track.gain * 100)}" data-track="${i}" data-kind="gain" />
          <span class="label">LEVEL</span>
        </div>
        <div class="pan">
          <input type="range" min="-100" max="100" value="${Math.round(track.pan * 100)}" data-track="${i}" data-kind="pan" />
          <span class="label">PAN</span>
          <div class="btns">
            <button class="mini mute ${track.mute ? 'on' : ''}" data-track="${i}" data-kind="mute">M</button>
            <button class="mini solo ${track.solo ? 'on' : ''}" data-track="${i}" data-kind="solo">S</button>
          </div>
        </div>
      </div>`;
    host.appendChild(strip);
  });

  const master = document.createElement('div');
  master.className = 'strip master';
  master.innerHTML = `
    <div class="strip-name">MASTER</div>
    <div class="strip-body">
      <div class="fader-col">
        <input class="vertical" type="range" min="0" max="100" value="90" disabled />
        <span class="label">LEVEL</span>
      </div>
      <div class="pan">
        <span class="value" id="master-peak">-inf</span>
        <span class="label">PEAK</span>
      </div>
    </div>`;
  host.appendChild(master);

  host.querySelectorAll('input[data-kind]').forEach((input) => {
    input.addEventListener('input', () => {
      const track = state.tracks[Number(input.dataset.track)];
      if (input.dataset.kind === 'gain') track.gain = Number(input.value) / 100;
      else track.pan = Number(input.value) / 100;
      post('project');
    });
  });
  host.querySelectorAll('.mini').forEach((btn) => {
    btn.addEventListener('click', () => {
      const track = state.tracks[Number(btn.dataset.track)];
      if (btn.dataset.kind === 'mute') track.mute = !track.mute;
      else track.solo = !track.solo;
      drawHeaders();
      drawMixer();
      post('project');
    });
  });
}

function drawPlayhead(frame = currentFrame()) {
  const px = (frame / samplesPerBeat()) * state.pxPerBeat;
  $('playhead').style.left = `${px}px`;
  const beats = frame / samplesPerBeat();
  const bar = Math.floor(beats / state.timeSig[0]) + 1;
  const beat = Math.floor(beats % state.timeSig[0]) + 1;
  const tick = Math.floor(((beats % 1) * 960));
  $('pos-bar').textContent = String(bar).padStart(3, '0');
  $('pos-beat').textContent = String(beat);
  $('pos-tick').textContent = String(tick).padStart(3, '0');
}

function drawMeters() {
  if (!state.analyserL) return;
  const bufL = new Float32Array(state.analyserL.fftSize);
  const bufR = new Float32Array(state.analyserR.fftSize);
  state.analyserL.getFloatTimeDomainData(bufL);
  state.analyserR.getFloatTimeDomainData(bufR);
  const peakOf = (b) => {
    let m = 0;
    for (let i = 0; i < b.length; i++) m = Math.max(m, Math.abs(b[i]));
    return m;
  };
  const toPct = (v) => Math.max(0, Math.min(1, (20 * Math.log10(v || 1e-6) + 60) / 60)) * 100;
  const pl = peakOf(bufL);
  const pr = peakOf(bufR);
  $('meter-l').style.height = `${toPct(pl)}%`;
  $('meter-r').style.height = `${toPct(pr)}%`;
  const masterPeak = $('master-peak');
  if (masterPeak) masterPeak.textContent = Math.max(pl, pr) > 0 ? `${(20 * Math.log10(Math.max(pl, pr))).toFixed(1)} dB` : '-inf';
}

function frame() {
  drawPlayhead();
  drawMeters();
  requestAnimationFrame(frame);
}

function status(text) {
  $('status').textContent = text;
}

// --- export ------------------------------------------------------------------

async function exportWav() {
  status('rendering the timeline...');
  const schedule = compileProject(project(), SAMPLE_RATE);
  const { left, right } = renderOffline(schedule);
  const bytes = encodeWav16(left, right, SAMPLE_RATE);
  const result = await window.dandan.saveWav('dandan-mix.wav', Array.from(bytes));
  if (result && result.saved) {
    status(`wrote ${result.path} (${result.size} bytes)`);
  } else {
    status('export cancelled');
  }
  return bytes;
}

// --- wiring ------------------------------------------------------------------

function wire() {
  $('btn-play').addEventListener('click', () => (state.playing ? stop() : play()));
  $('btn-stop').addEventListener('click', stop);
  $('btn-start').addEventListener('click', () => seekTo(0));
  $('btn-back').addEventListener('click', () => seekTo(currentFrame() - 4 * samplesPerBeat()));
  $('btn-fwd').addEventListener('click', () => seekTo(currentFrame() + 4 * samplesPerBeat()));

  $('tempo').addEventListener('change', (e) => {
    const bpm = Math.max(40, Math.min(300, Number(e.target.value) || 120));
    state.bpm = bpm;
    // A tempo change while playing recompiles in the worklet and re-primes at the
    // current frame, so the change lands on the bar line and nothing jumps.
    post('tempo');
    drawRuler();
    drawLanes();
    status(`tempo ${bpm} bpm`);
  });

  $('btn-click').addEventListener('click', () => {
    state.click = !state.click;
    $('btn-click').setAttribute('aria-pressed', String(state.click));
    post('project');
    status(state.click ? 'click on' : 'click off');
  });

  $('btn-export').addEventListener('click', () => exportWav());

  const seekFromEvent = (e) => {
    const rect = $('timeline').getBoundingClientRect();
    const x = e.clientX - rect.left;
    const beats = x / state.pxPerBeat;
    seekTo(beats * samplesPerBeat());
  };
  $('timeline').addEventListener('mousedown', seekFromEvent);
  $('ruler').addEventListener('mousedown', seekFromEvent);

  window.addEventListener('wheel', (e) => {
    if (!e.ctrlKey && !e.metaKey) return;
    e.preventDefault();
    state.pxPerBeat = Math.max(8, Math.min(120, state.pxPerBeat * (e.deltaY < 0 ? 1.1 : 0.9)));
    drawRuler();
    drawLanes();
    drawPlayhead();
  }, { passive: false });

  window.addEventListener('keydown', (e) => {
    if (e.code === 'Space') {
      e.preventDefault();
      state.playing ? stop() : play();
    }
    if (e.code === 'Home') seekTo(0);
  });
}

// --- boot --------------------------------------------------------------------

export async function boot() {
  state.tracks = buildTracks();
  drawRuler();
  drawHeaders();
  drawLanes();
  drawMixer();
  wire();
  await startAudio();
  requestAnimationFrame(frame);
  status(`${BARS} bars, ${state.tracks.length} tracks, ready`);
}

// A headless path for the build: open, play, export, report what happened.
window.dandanDawSelfTest = async () => {
  if (!state.node) await startAudio();
  seekTo(0);
  play();
  await new Promise((r) => setTimeout(r, 1200));
  const playedTo = currentFrame();
  stop();
  const bytes = await exportWav();
  return {
    info: {
      bars: BARS,
      tracks: state.tracks.length,
      bpm: state.bpm,
      playedToFrame: Math.round(playedTo),
      sampleRate: SAMPLE_RATE,
      wavBytes: bytes.length
    },
    bytes: Array.from(bytes)
  };
};

boot();

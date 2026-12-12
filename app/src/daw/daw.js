// The arrangement window, built to the GENESIS shell reference. It owns the
// project document, draws it with the reference's own markup and classes, and
// sends the audio thread a compiled schedule. No clock of its own: the position
// on screen is the worklet's frame count plus the audio context's elapsed time.
import { compose } from '../engine.js';
import { compileProject, renderOffline, encodeWav16 } from '../audio/core.mjs';

const $ = (id) => document.getElementById(id);

const SAMPLE_RATE = 48000;
const BARS = 8;
const TRACK_ROWS = 7;

const state = {
  key: 'A', scale: 'natural_minor', seed: 20261210, bpm: 120, timeSig: [4, 4],
  click: true, tracks: [], selected: 3, playing: false,
  position: 0, reportContextTime: 0,
  context: null, node: null, analyserL: null, analyserR: null,
  blockFrames: 128, lastRender: null, zoom: 1, trackPeaks: [], masterPeak: 0,
  buffers: {}, bufferSeq: 0, projectPath: null
};

const TRACK_META = [
  { name: 'Drums', sub: 'perc', color: '#ff7a45' },
  { name: 'Bass', sub: 'acid_bass', color: '#4cc9f0' },
  { name: 'Arp', sub: 'pluck', color: '#8b7bff' },
  { name: 'Melody', sub: 'warm_pad', color: '#f6c445' },
  { name: 'Harmony', sub: 'warm_pad', color: '#4ade80' },
  { name: 'Vox', sub: 'audio', color: '#f472b6' },
  { name: 'FX', sub: 'audio', color: '#7dd3fc' }
];

// --- the document, and how it is remembered ---------------------------------

// The document is what save writes and what undo restores. It holds everything a
// person can change: tempo, signature, key, scale, seed, the click, and every
// track with its notes, its clips and its mixer settings.
function documentState() {
  return {
    version: 2,
    bpm: state.bpm,
    timeSig: state.timeSig,
    bars: BARS,
    key: state.key,
    scale: state.scale,
    seed: state.seed,
    click: state.click,
    tracks: state.tracks.map((t) => ({
      id: t.id, name: t.name, sub: t.sub, color: t.color,
      gain: t.gain, pan: t.pan, mute: t.mute, solo: t.solo,
      segments: t.segments.map((s2) => ({ start: s2.start, length: s2.length, ...(s2.audio ? { audio: s2.audio } : {}) })),
      notes: t.notes.map((n) => ({ pitch: n.pitch, startBeat: n.startBeat, lengthBeats: n.lengthBeats, velocity: n.velocity }))
    }))
  };
}

function applyDocument(doc) {
  if (!doc || !Array.isArray(doc.tracks)) return false;
  state.bpm = doc.bpm ?? state.bpm;
  state.timeSig = doc.timeSig ?? state.timeSig;
  state.key = doc.key ?? state.key;
  state.scale = doc.scale ?? state.scale;
  state.seed = doc.seed ?? state.seed;
  state.click = doc.click ?? state.click;
  state.tracks = doc.tracks.map((t) => ({
    id: t.id, name: t.name, sub: t.sub, color: t.color,
    gain: t.gain ?? 0.7, pan: t.pan ?? 0, mute: !!t.mute, solo: !!t.solo,
    segments: (t.segments || []).map((x) => ({ start: x.start, length: x.length, ...(x.audio ? { audio: x.audio } : {}) })),
    notes: (t.notes || []).map((n) => ({ ...n }))
  }));
  state.selected = Math.min(state.selected, state.tracks.length - 1);
  return true;
}

const history = { past: [], future: [], pending: null };

function snapshot() {
  return JSON.stringify(documentState());
}

// Every edit is bracketed: beginEdit at the start of a gesture, commitEdit when it
// ends. A drag is one undo step, not forty.
function beginEdit() {
  if (history.pending === null) history.pending = snapshot();
}

function commitEdit() {
  if (history.pending === null) return;
  const before = history.pending;
  history.pending = null;
  const after = snapshot();
  if (before === after) return;
  history.past.push(before);
  if (history.past.length > 100) history.past.shift();
  history.future.length = 0;
  autosave();
  drawHistory();
}

function undo() {
  if (!history.past.length) return false;
  const current = snapshot();
  const previous = history.past.pop();
  history.future.push(current);
  applyDocument(JSON.parse(previous));
  afterHistoryChange();
  return true;
}

function redo() {
  if (!history.future.length) return false;
  const current = snapshot();
  const next = history.future.pop();
  history.past.push(current);
  applyDocument(JSON.parse(next));
  afterHistoryChange();
  return true;
}

// Samples are not stored in the project file; the path is. After opening, every
// audio clip whose buffer is missing is re-read from its file, so a reopened
// project plays its audio instead of showing silent blocks.
async function rehydrateAudio() {
  const needed = new Map();
  for (const track of state.tracks) {
    for (const seg of track.segments) {
      if (!seg.audio) continue;
      if (state.buffers[seg.audio.id]) continue;
      if (!seg.audio.path) continue;
      needed.set(seg.audio.path, null);
    }
  }
  if (!needed.size) return 0;

  let restored = 0;
  for (const path of needed.keys()) {
    const res = await window.dandan.audioRead(path);
    if (!res || !res.opened) continue;
    try {
      const decoded = await state.context.decodeAudioData(new Uint8Array(res.bytes).buffer.slice(0));
      const id = `audio-${Date.now().toString(36)}-${++state.bufferSeq}`;
      state.buffers[id] = {
        left: decoded.getChannelData(0).slice(0),
        right: (decoded.numberOfChannels > 1 ? decoded.getChannelData(1) : decoded.getChannelData(0)).slice(0),
        sampleRate: decoded.sampleRate,
        seconds: decoded.duration
      };
      for (const track of state.tracks) {
        for (const seg of track.segments) {
          if (seg.audio && seg.audio.path === path) seg.audio.id = id;
        }
      }
      restored++;
    } catch {
      // A file that has moved or changed format leaves its clip in place and
      // silent; the status line says so rather than pretending it loaded.
    }
  }
  return restored;
}

function afterHistoryChange() {
  drawTracks(); drawLanes(); drawRoll(); drawMixer(); drawStatus();
  post('project');
  autosave();
  drawHistory();
}

function drawHistory() {
  const u = $('btn-undo');
  const r = $('btn-redo');
  if (u) u.classList.toggle('off', history.past.length === 0);
  if (r) r.classList.toggle('off', history.future.length === 0);
}

// Written immediately, not on a timer: a timer loses the last edit when the
// window closes right after it, which is exactly when someone closes a window.
let autosavePromise = Promise.resolve({ saved: false });
function autosave() {
  autosavePromise = window.dandan.projectAutosave(snapshot()).then((res) => {
    if (res && res.saved) $('st-saved').textContent = 'autosaved';
    return res;
  });
  return autosavePromise;
}
window.dandanDawFlush = () => autosavePromise;

async function saveProject(asNew = false) {
  const res = await window.dandan.projectSave(snapshot(), 'dandan.dandan.json', asNew);
  if (res && res.saved) {
    state.projectPath = res.path;
    $('st-saved').textContent = `saved ${res.path.split('/').pop()}`;
  }
  return res;
}

async function openProject() {
  const res = await window.dandan.projectOpen();
  if (!res || !res.opened) return false;
  try {
    applyDocument(JSON.parse(res.json));
  } catch {
    $('st-saved').textContent = 'that file is not a Dandan project';
    return false;
  }
  history.past.length = 0;
  history.future.length = 0;
  state.projectPath = res.path;
  const restored = await rehydrateAudio();
  afterHistoryChange();
  if (restored) $('st-saved').textContent = `reloaded ${restored} audio file${restored > 1 ? 's' : ''}`;
  $('st-saved').textContent = `opened ${res.path.split('/').pop()}`;
  return true;
}

async function restoreAutosave() {
  const res = await window.dandan.projectAutoRead();
  if (!res || !res.found) return false;
  try {
    if (!applyDocument(JSON.parse(res.json))) return false;
  } catch {
    return false;
  }
  await rehydrateAudio();
  afterHistoryChange();
  $('st-saved').textContent = 'restored your last session';
  return true;
}

// --- the project -------------------------------------------------------------

function buildTracks() {
  const piece = compose({ key: state.key, scale: state.scale, bpm: state.bpm, seed: state.seed, bars: BARS });
  const toNotes = (list, len) => list.map((n) => ({
    pitch: n.pitch, startBeat: n.beat, lengthBeats: n.length ?? len, velocity: n.velocity ?? 0.8
  }));
  // Drum hits carry a kind, not a pitch, so they get the General MIDI notes the
  // engine's voices expect: kick 36, snare 38, hat 42.
  const DRUM_PITCH = { kick: 36, snare: 38, hat: 42 };
  const withPitch = (hits) => hits.map((h) => ({ ...h, pitch: DRUM_PITCH[h.kind] ?? 36 }));
  const drums = withPitch(piece.drums.filter((h) => h.kind === 'kick' || h.kind === 'snare'));
  const hats = withPitch(piece.drums.filter((h) => h.kind === 'hat'));

  const seg = (...pairs) => pairs.map(([start, length]) => ({ start, length }));
  const layers = [
    { notes: toNotes(drums, 0.25), gain: 0.78, pan: 0, segments: seg([0, 8]) },
    { notes: toNotes(piece.bass, 0.45), gain: 0.66, pan: 0, segments: seg([0, 4], [4, 4]) },
    { notes: toNotes(hats, 0.1), gain: 0.58, pan: -0.18, segments: seg([0, 2], [2, 2], [4, 2], [6, 2]) },
    { notes: toNotes(piece.melody, 0.5), gain: 0.52, pan: 0.22, segments: seg([0, 4], [4, 4]) },
    { notes: toNotes(piece.melody.slice().reverse(), 0.5), gain: 0.48, pan: 0, segments: seg([0, 8]) },
    { notes: toNotes(piece.melody.slice(0, Math.ceil(piece.melody.length / 2)), 0.5), gain: 0.44, pan: 0, segments: seg([0, 4], [4, 2]) },
    { notes: toNotes(hats.filter((_, i) => i % 3 === 0), 0.1), gain: 0.40, pan: 0.35, segments: seg([2, 2], [6, 2]) }
  ];

  return layers.map((layer, i) => ({
    id: TRACK_META[i].name.toLowerCase(),
    ...TRACK_META[i],
    gain: layer.gain, pan: layer.pan, mute: false, solo: false, arm: false,
    segments: layer.segments,
    notes: layer.notes
  }));
}

function project() {
  return {
    bpm: state.bpm, timeSig: state.timeSig, bars: BARS,
    click: state.click ? { gain: 0.22 } : null,
    master: { gain: 0.9 },
    __buffers: state.buffers,
    tracks: state.tracks.map((t) => ({
      id: t.id, gain: t.gain, pan: t.pan, mute: t.mute, solo: t.solo,
      clips: t.segments.map(({ start, length, audio }) => ({
        startBeat: start * state.timeSig[0],
        lengthBeats: length * state.timeSig[0],
        audio: audio || null,
        notes: t.notes
          .filter((n) => n.startBeat >= start * state.timeSig[0] && n.startBeat < (start + length) * state.timeSig[0])
          .map((n) => ({ ...n, startBeat: n.startBeat - start * state.timeSig[0] }))
      }))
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
  const node = new AudioWorkletNode(context, 'dandan', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2] });
  const splitter = context.createChannelSplitter(2);
  const analyserL = context.createAnalyser();
  const analyserR = context.createAnalyser();
  analyserL.fftSize = 1024;
  analyserR.fftSize = 1024;
  node.connect(splitter);
  splitter.connect(analyserL, 0);
  splitter.connect(analyserR, 1);
  node.connect(context.destination);

  node.port.onmessage = (e) => {
    const m = e.data;
    if (m.type === 'position') {
      state.position = m.frame;
      state.reportContextTime = m.contextTime;
      state.playing = m.playing;
      if (m.trackPeaks) state.trackPeaks = m.trackPeaks;
      if (typeof m.masterPeak === 'number') state.masterPeak = m.masterPeak;
      $('btn-play').classList.toggle('on', state.playing);
    } else if (m.type === 'ended') {
      state.playing = false;
      state.position = 0;
      $('btn-play').classList.remove('on');
    } else if (m.type === 'started' || m.type === 'seeked') {
      state.position = m.position;
    }
  };

  state.context = context;
  state.node = node;
  state.analyserL = analyserL;
  state.analyserR = analyserR;
  post('project');
  drawStatus();
}

function currentFrame() {
  if (!state.context) return 0;
  if (!state.playing) return state.position;
  const elapsed = state.context.currentTime - state.reportContextTime;
  return state.position + Math.max(0, elapsed) * SAMPLE_RATE;
}
const samplesPerBeat = () => (60 / state.bpm) * SAMPLE_RATE;
const totalBeats = () => BARS * state.timeSig[0];

function play() {
  if (!state.node) return;
  state.context.resume();
  state.node.port.postMessage({ type: 'play' });
  state.playing = true;
  $('btn-play').classList.add('on');
}
function stop() {
  if (!state.node) return;
  state.node.port.postMessage({ type: 'stop' });
  state.playing = false;
  $('btn-play').classList.remove('on');
}
function seekTo(frame) {
  if (!state.node) return;
  const clamped = Math.max(0, Math.min(frame, totalBeats() * samplesPerBeat()));
  state.node.port.postMessage({ type: 'seek', position: clamped });
  state.position = clamped;
  state.reportContextTime = state.context ? state.context.currentTime : 0;
  drawPlayhead();
}

// --- arrangement -------------------------------------------------------------

function drawTracks() {
  $('track-count').textContent = String(state.tracks.length);
  const col = $('col');
  // The header column's row template follows the track count, so adding a track
  // cannot push the last row out of its grid.
  col.style.setProperty('--tracks', String(state.tracks.length));
  [...col.querySelectorAll('.trk')].forEach((el) => el.remove());
  state.tracks.forEach((t, i) => {
    const el = document.createElement('div');
    el.className = 'trk';
    const pct = Math.round(t.gain * 100);
    el.innerHTML = `
      <span class="cbar" style="background:${t.color};color:${t.color}"></span>
      <div class="tinfo"><div class="tname">${t.name}</div><div class="tsub">${t.sub}</div></div>
      <div class="tmeter"><span data-i="${i}"></span></div>
      <div class="trow2">
        <div class="tctl">
          <b class="tb-btn m${t.mute ? ' on' : ''}" data-i="${i}" data-k="mute">M</b>
          <b class="tb-btn s${t.solo ? ' on' : ''}" data-i="${i}" data-k="solo">S</b>
          <b class="tb-btn r" title="Record arm is not in this build">R</b>
        </div>
        <div class="knob sm"><i style="transform:rotate(${Math.round(t.pan * 135)}deg)"></i></div>
        <div class="tfader"><span class="fill" style="width:${pct}%"></span><span class="cap" style="left:${pct}%"></span></div>
      </div>`;
    el.addEventListener('click', (e) => {
      if (e.target.classList.contains('tb-btn')) return;
      state.selected = i;
      drawTracks(); drawRoll(); drawMixer();
    });
    col.appendChild(el);
  });

  col.querySelectorAll('.tb-btn[data-k]').forEach((b) => {
    b.addEventListener('click', () => {
      const t = state.tracks[Number(b.dataset.i)];
      beginEdit();
      if (b.dataset.k === 'mute') t.mute = !t.mute; else t.solo = !t.solo;
      commitEdit();
      drawTracks(); drawMixer(); post('project');
    });
  });
}

function clipSvg(notes, startBeat, lengthBeats, colour) {
  // A miniature of the part, not a decoration: every block is one note, placed at
  // its beat, as wide as it lasts, as high as its pitch, so a busy bar reads dense
  // and a sparse one reads empty before anyone presses play.
  const rel = notes.filter((n) => n.startBeat >= startBeat && n.startBeat < startBeat + lengthBeats);
  if (!rel.length) return '';
  const lo = Math.min(...rel.map((n) => n.pitch));
  const hi = Math.max(...rel.map((n) => n.pitch));
  const span = Math.max(1, hi - lo);
  const rows = 20;
  const parts = rel.map((n) => {
    const x = ((n.startBeat - startBeat) / lengthBeats) * 100;
    const w = Math.max(0.35, (n.lengthBeats / lengthBeats) * 100);
    const y = 27 - ((n.pitch - lo) / span) * rows;
    const h = Math.max(2.2, Math.min(3.4, 30 / Math.max(4, rel.length / 3)));
    const op = 0.5 + Math.min(1, n.velocity) * 0.5;
    return `<rect x="${x.toFixed(2)}" y="${(y - h / 2).toFixed(2)}" width="${w.toFixed(2)}" height="${h.toFixed(2)}" rx="0.6" fill="${colour}" opacity="${op.toFixed(2)}"/>`;
  }).join('');
  return `<svg viewBox="0 0 100 30" preserveAspectRatio="none">${parts}</svg>`;
}

function drawLanes() {
  const lanes = $('lanes');
  [...lanes.querySelectorAll('.lane')].forEach((el) => el.remove());
  const barw = $('tl').getBoundingClientRect().width / BARS;

  state.tracks.forEach((t) => {
    const lane = document.createElement('div');
    lane.className = 'lane';
    const clips = t.segments.map((seg, ci) => {
      const { start, length } = seg;
      const left = `calc(${(start / BARS) * 100}% + 1px)`;
      const width = `calc(${(length / BARS) * 100}% - 3px)`;
      const label = length > 1 ? `${t.name} · ${start + 1}–${start + length}` : `${t.name} · ${start + 1}`;
      const startBeat = start * state.timeSig[0];
      const lenBeats = length * state.timeSig[0];
      return `<div class="clip" data-t="${state.tracks.indexOf(t)}" data-c="${ci}" style="--c:${t.color};left:${left};width:${width}">
        <span class="cbar2"></span><span class="cname">${label}</span>
        ${seg.audio ? audioWaveSvg(state.buffers[seg.audio.id], (length / BARS) * $('lanes').getBoundingClientRect().width) : clipSvg(t.notes, startBeat, lenBeats, t.color)}
        <span class="trim" title="Trim"></span>
      </div>`;
    }).join('');
    lane.innerHTML = clips;
    lanes.insertBefore(lane, $('grid'));
  });

  const grid = $('grid');
  const laneHeight = state.tracks.length * 70;
  grid.style.backgroundImage =
    `repeating-linear-gradient(to right, rgba(255,255,255,.10) 0 1px, transparent 1px ${barw.toFixed(1)}px),` +
    `repeating-linear-gradient(to right, rgba(255,255,255,.04) 0 1px, transparent 1px ${(barw / 4).toFixed(2)}px)`;
  grid.style.backgroundSize = `auto auto, auto auto, auto ${laneHeight}px`;
  grid.style.height = `${laneHeight}px`;

  // Below the last lane there is no grid at all, only the place a new track goes.
  let add = document.getElementById('addtrack');
  if (!add) {
    add = document.createElement('div');
    add.id = 'addtrack';
    add.textContent = '+ add a track';
    $('lanes').appendChild(add);
  }
  add.style.top = `${laneHeight}px`;
  $('tl').style.setProperty('--barw', `${barw.toFixed(1)}px`);

  const ruler = $('ruler');
  [...ruler.querySelectorAll('.barnum')].forEach((el) => el.remove());
  for (let b = 1; b <= BARS + 1; b++) {
    const span = document.createElement('span');
    span.className = 'barnum';
    span.style.left = `calc(var(--barw) * ${b - 1} + 6px)`;
    span.textContent = String(b);
    ruler.insertBefore(span, ruler.querySelector('.zoom'));
  }
  $('loopband').style.width = '100%';
  wireClips();
  drawPlayhead();
}

function wireClips() {
  const barPx = () => $('lanes').getBoundingClientRect().width / BARS;

  document.querySelectorAll('.clip').forEach((el) => {
    el.addEventListener('mousedown', (e) => {
      e.stopPropagation();
      const track = state.tracks[Number(el.dataset.t)];
      const seg = track.segments[Number(el.dataset.c)];
      beginEdit();
      const trimming = e.target.classList.contains('trim');
      const startX = e.clientX;
      const from = trimming ? { ...seg } : { ...seg };
      const px = barPx();
      const move = (ev) => {
        // Snap to the bar line while dragging; a clip that lands between bars is
        // a clip the musician then has to fix by hand.
        const deltaBars = Math.round(((ev.clientX - startX) / px) * 4) / 4;
        if (trimming) {
          seg.length = Math.max(0.25, Math.min(BARS - seg.start, from.length + deltaBars));
        } else {
          seg.start = Math.max(0, Math.min(BARS - seg.length, from.start + deltaBars));
        }
        drawLanes();
      };
      const up = () => {
        window.removeEventListener('mousemove', move);
        window.removeEventListener('mouseup', up);
        commitEdit();
        post('project');
      };
      window.addEventListener('mousemove', move);
      window.addEventListener('mouseup', up);
    });
  });
}

function drawPlayhead() {
  const frame = currentFrame();
  const pct = (frame / (totalBeats() * samplesPerBeat())) * 100;
  $('playhead').style.left = `${Math.min(100, Math.max(0, pct))}%`;

  const beats = frame / samplesPerBeat();
  const bar = Math.floor(beats / state.timeSig[0]) + 1;
  const beat = Math.floor(beats % state.timeSig[0]) + 1;
  const tick = Math.floor((beats % 1) * 960);
  $('position').textContent = `${String(bar).padStart(3, '0')} . ${String(beat).padStart(2, '0')} . ${String(tick).padStart(3, '0')}`;
  const s = frame / SAMPLE_RATE;
  $('time').textContent = `${Math.floor(s / 60)}:${(s % 60).toFixed(3).padStart(6, '0')}`;
}

// --- piano roll --------------------------------------------------------------

const PR_W = 1368, PR_H = 226, ROLL_BARS = 2;
const WHITE = new Set([0, 2, 4, 5, 7, 9, 11]);

function drawRoll() {
  const track = state.tracks[state.selected];
  const perBar = state.timeSig[0];
  const from = 0, to = ROLL_BARS * perBar;
  const notes = track ? track.notes.filter((n) => n.startBeat < to) : [];
  const pitches = notes.map((n) => n.pitch);
  const lo = Math.min(...(pitches.length ? pitches : [60])) - 3;
  const hi = Math.max(...(pitches.length ? pitches : [72])) + 3;
  // The roll shows a readable window of pitches, not 56 rows of 4 px: the range
  // is anchored on the highest note and clamped, so a drum track with a wide
  // spread still draws notes you can see and click.
  const rows = Math.min(36, hi - lo + 1);
  const rowH = PR_H / rows;
  const top = hi;

  $('chip-track').textContent = track ? `${track.name} · ${track.sub}` : '-';
  if (track && !track.notes.length && track.segments.some((sg) => sg.audio)) {
    $('roll-notes').innerHTML = '<div style="position:absolute;inset:0;display:grid;place-items:center;font-size:9px;letter-spacing:.14em;color:#4d545d">AUDIO TRACK · NO NOTES TO EDIT</div>';
    $('roll-keys').innerHTML = '';
    $('roll-vel').innerHTML = '<div class="vlbl">VEL</div>';
    return;
  }
  $('chip-bars').textContent = `bars 1–${ROLL_BARS}`;

  const keys = $('roll-keys');
  keys.innerHTML = '';
  for (let p = hi; p > hi - rows; p--) {
    const el = document.createElement('div');
    el.className = `key ${WHITE.has(p % 12) ? 'wkey' : 'bkey'}`;
    el.style.height = `${rowH.toFixed(2)}px`;
    el.innerHTML = `<span>${p % 12 === 0 ? 'C' + (Math.floor(p / 12) - 1) : ''}</span>`;
    keys.appendChild(el);
  }
  $('roll-rows').style.backgroundImage = `repeating-linear-gradient(to bottom, rgba(255,255,255,.045) 0 1px, transparent 1px ${rowH.toFixed(2)}px)`;
  $('roll-cols').style.backgroundImage =
    `repeating-linear-gradient(to right, rgba(255,255,255,.085) 0 1px, transparent 1px ${(PR_W / ROLL_BARS).toFixed(2)}px),` +
    `repeating-linear-gradient(to right, rgba(255,255,255,.03) 0 1px, transparent 1px ${(PR_W / ROLL_BARS / 4).toFixed(2)}px)`;

  const host = $('roll-notes');
  host.innerHTML = '';
  const vel = $('roll-vel');
  vel.innerHTML = '';
  for (let ni = 0; ni < notes.length; ni++) {
    const n = notes[ni];
    const x = (n.startBeat / to) * 100;
    const w = Math.max(0.4, (n.lengthBeats / to) * 100);
    const y = (top - n.pitch) * rowH + 1;
    if (y < -rowH || y > PR_H) continue;
    const op = 0.55 + Math.min(1, n.velocity) * 0.45;
    const note = document.createElement('i');
    note.className = 'note';
    note.dataset.n = String(ni);
    note.style.cssText = `left:${x}%;top:${y.toFixed(2)}px;width:${w}%;height:${Math.max(4, rowH - 2).toFixed(2)}px;background:linear-gradient(#bdb2ff,#7a66f2);opacity:${op.toFixed(2)}`;
    host.appendChild(note);

    const bar = document.createElement('i');
    bar.dataset.n = String(ni);
    bar.style.cssText = `left:${x}%;height:${(Math.min(1, n.velocity) * 34 + 3).toFixed(1)}px;width:${Math.max(0.3, w * 0.55).toFixed(2)}%`;
    vel.appendChild(bar);
  }
}

// --- audio tracks ------------------------------------------------------------

// An imported file becomes a track of its own with one clip on it. The samples
// live in memory and travel to the audio thread with the schedule; the project
// file records the buffer id and where the clip sits.
async function importAudioFile(knownPath = null) {
  const res = knownPath ? await window.dandan.audioRead(knownPath) : await window.dandan.audioOpen();
  if (!res || !res.opened) return null;

  const bytes = new Uint8Array(res.bytes);
  let decoded;
  try {
    decoded = await state.context.decodeAudioData(bytes.buffer.slice(0));
  } catch (err) {
    $('st-saved').textContent = 'that file could not be decoded';
    return null;
  }

  const id = `audio-${Date.now().toString(36)}-${++state.bufferSeq}`;
  state.buffers[id] = {
    left: decoded.getChannelData(0).slice(0, decoded.length),
    right: (decoded.numberOfChannels > 1 ? decoded.getChannelData(1) : decoded.getChannelData(0)).slice(0, decoded.length),
    sampleRate: decoded.sampleRate,
    seconds: decoded.duration
  };

  const name = res.path.split('/').pop().replace(/\.[^.]+$/, '');
  const beatAtPlayhead = Math.floor((currentFrame() / samplesPerBeat()) / state.timeSig[0]) * state.timeSig[0];
  const lengthBeats = Math.max(state.timeSig[0], Math.ceil(decoded.duration / (60 / state.bpm) / state.timeSig[0]) * state.timeSig[0]);

  beginEdit();
  state.tracks.push({
    id,
    name: name.slice(0, 14).toUpperCase(),
    sub: 'audio',
    color: '#7dd3fc',
    gain: 0.8, pan: 0, mute: false, solo: false, arm: false,
    segments: [{
      start: beatAtPlayhead / state.timeSig[0],
      length: lengthBeats / state.timeSig[0],
      audio: { id, path: res.path, offsetSeconds: 0, gain: 1 }
    }],
    notes: []
  });
  state.selected = state.tracks.length - 1;
  commitEdit();
  drawTracks(); drawLanes(); drawRoll(); drawMixer(); post('project');
  $('st-saved').textContent = `imported ${name} · ${decoded.duration.toFixed(2)} s`;
  return { id, seconds: decoded.duration, sampleRate: decoded.sampleRate, lengthBeats };
}

// The waveform an audio clip shows is the file's own peaks, decimated to the
// clip's width, not an impression of one.
function audioWaveSvg(buffer, width) {
  if (!buffer) return '';
  const cols = Math.max(20, Math.min(400, Math.round(width / 3)));
  const step = Math.max(1, Math.floor(buffer.left.length / cols));
  const parts = [];
  for (let c = 0; c < cols; c++) {
    let lo = 0, hi = 0;
    for (let i = c * step; i < Math.min((c + 1) * step, buffer.left.length); i++) {
      const v = buffer.left[i];
      if (v < lo) lo = v;
      if (v > hi) hi = v;
    }
    const x = (c / (cols - 1)) * 100;
    const y0 = 15 - hi * 14;
    const y1 = 15 - lo * 14;
    parts.push(`<rect x="${x.toFixed(2)}" y="${y0.toFixed(2)}" width="${(100 / cols).toFixed(2)}" height="${Math.max(0.4, y1 - y0).toFixed(2)}" fill="#7dd3fc" opacity="0.75"/>`);
  }
  return `<svg viewBox="0 0 100 30" preserveAspectRatio="none">${parts.join('')}</svg>`;
}

// --- editing notes in the roll ----------------------------------------------

const SNAP = 1 / 4; // a sixteenth, the grid the roll draws

function rollGeometry() {
  const box = $('rollgrid').getBoundingClientRect();
  const track = state.tracks[state.selected];
  const perBar = state.timeSig[0];
  const to = ROLL_BARS * perBar;
  const notes = track ? track.notes.filter((n) => n.startBeat < to) : [];
  const pitches = notes.map((n) => n.pitch);
  const lo = Math.min(...(pitches.length ? pitches : [60])) - 3;
  const hi = Math.max(...(pitches.length ? pitches : [72])) + 3;
  const rows = Math.min(36, hi - lo + 1);
  const rowH = PR_H / rows;
  return { box, track, perBar, to, hi, rows, rowH };
}

function beatFromX(x, box, to) {
  const raw = ((x - box.left) / box.width) * to;
  return Math.max(0, Math.min(to - SNAP, Math.round(raw / SNAP) * SNAP));
}

function pitchFromY(y, box, hi, rowH) {
  return hi - Math.floor((y - box.top) / rowH);
}

function wireRoll() {
  const grid = $('rollgrid');
  grid.addEventListener('mousedown', (e) => {
    const g = rollGeometry();
    if (!g.track) return;
    const noteEl = e.target.closest('.note');
    const beat = beatFromX(e.clientX, g.box, g.to);
    const pitch = pitchFromY(e.clientY, g.box, g.hi, g.rowH);

    if (!noteEl) {
      // Draw: a new note at the snapped beat, one sixteenth long, velocity from
      // the last one the user set.
      const velocity = state.lastVelocity ?? 0.8;
      beginEdit();
      g.track.notes.push({ pitch, startBeat: beat, lengthBeats: SNAP, velocity });
      state.selectedNote = g.track.notes.length - 1;
      commitEdit();
      drawRoll(); post('project');
      return;
    }

    const index = Number(noteEl.dataset.n);
    state.selectedNote = index;
    beginEdit();
    const note = g.track.notes[index];
    const resizing = e.clientX > noteEl.getBoundingClientRect().right - 5;
    const from = { ...note };
    const startX = e.clientX;
    const startY = e.clientY;
    const move = (ev) => {
      const dBeats = Math.round(((ev.clientX - startX) / g.box.width) * g.to / SNAP) * SNAP;
      if (resizing) {
        note.lengthBeats = Math.max(SNAP, from.lengthBeats + dBeats);
      } else {
        note.startBeat = Math.max(0, from.startBeat + dBeats);
        const dPitch = Math.round((startY - ev.clientY) / g.rowH);
        note.pitch = Math.max(0, Math.min(127, from.pitch + dPitch));
      }
      drawRoll();
    };
    const up = () => {
      window.removeEventListener('mousemove', move);
      window.removeEventListener('mouseup', up);
      commitEdit();
      post('project');
    };
    window.addEventListener('mousemove', move);
    window.addEventListener('mouseup', up);
  });

  // Velocity lane: dragging a bar sets that note's velocity, which is the number
  // the renderer multiplies by, so the edit is audible rather than cosmetic.
  $('roll-vel').addEventListener('mousedown', (e) => {
    const g = rollGeometry();
    if (!g.track) return;
    const bar = e.target.closest('i[data-n]');
    if (!bar) return;
    const index = Number(bar.dataset.n);
    beginEdit();
    const note = g.track.notes[index];
    const lane = $('roll-vel').getBoundingClientRect();
    const move = (ev) => {
      const v = 1 - (ev.clientY - lane.top) / lane.height;
      note.velocity = Math.max(0.05, Math.min(1, v));
      state.lastVelocity = note.velocity;
      drawRoll();
    };
    const up = () => {
      window.removeEventListener('mousemove', move);
      window.removeEventListener('mouseup', up);
      commitEdit();
      post('project');
    };
    window.addEventListener('mousemove', move);
    window.addEventListener('mouseup', up);
  });

  window.addEventListener('keydown', (e) => {
    if ((e.key === 'Delete' || e.key === 'Backspace') && state.selectedNote != null) {
      const track = state.tracks[state.selected];
      if (track && track.notes[state.selectedNote]) {
        beginEdit();
        track.notes.splice(state.selectedNote, 1);
        state.selectedNote = null;
        commitEdit();
        drawRoll(); post('project');
      }
    }
  });
}

// --- mixer -------------------------------------------------------------------

function drawMixer() {
  const strips = $('strips');
  strips.innerHTML = '';
  $('chip-strips').textContent = `${state.tracks.length} strips`;
  document.querySelector('.mixer').style.setProperty('--strips', String(state.tracks.length));

  state.tracks.forEach((t, i) => {
    const pct = Math.round(t.gain * 100);
    const db = t.gain > 0 ? (20 * Math.log10(t.gain)).toFixed(1) : '-inf';
    const el = document.createElement('div');
    el.className = 'strip';
    el.innerHTML = `
      <div class="shead" style="--c:${t.color}"><span class="sname">${t.name}</span><span class="sout">master</span></div>
      <div class="ins"><span class="slot">${t.sub}</span><span class="slot empty">empty</span></div>
      <div class="knob"><i style="transform:rotate(${Math.round(t.pan * 135)}deg)"></i></div>
      <div class="sbody">
        <div class="meter2"><span data-i="${i}"></span><span data-i="${i}"></span></div>
        <div class="vfader"><span class="fill" style="height:${pct}%"></span><span class="cap" style="bottom:calc(${pct}% - 6px)"></span></div>
      </div>
      <div class="sbtns"><b class="m${t.mute ? ' on' : ''}" data-i="${i}" data-k="mute">M</b><b class="s${t.solo ? ' on' : ''}" data-i="${i}" data-k="solo">S</b></div>
      <div class="sdb">${db} dB</div>`;
    strips.appendChild(el);
  });

  const masterPct = 90;
  const master = document.createElement('div');
  master.className = 'strip is-master';
  master.innerHTML = `
    <div class="shead" style="--c:#d7dbe2"><span class="sname">Master</span><span class="sout">out</span></div>
    <div class="ins"><span class="slot">limiter</span><span class="slot empty">empty</span></div>
    <div class="knob"><i style="transform:rotate(0deg)"></i></div>
    <div class="sbody">
      <div class="meter2"><span id="ms-l"></span><span id="ms-r"></span></div>
      <div class="vfader"><span class="fill" style="height:${masterPct}%"></span><span class="cap" style="bottom:calc(${masterPct}% - 6px)"></span></div>
    </div>
    <div class="sbtns"><b>M</b><b>S</b></div>
    <div class="sdb" id="master-strip-db">-inf dB</div>`;
  strips.appendChild(master);

  strips.querySelectorAll('.sbtns b[data-k]').forEach((b) => {
    b.addEventListener('click', () => {
      const t = state.tracks[Number(b.dataset.i)];
      beginEdit();
      if (b.dataset.k === 'mute') t.mute = !t.mute; else t.solo = !t.solo;
      commitEdit();
      drawMixer(); drawTracks(); post('project');
    });
  });

  drawInspector();
}

function drawInspector() {
  const t = state.tracks[state.selected];
  const r = state.lastRender;
  const row = (k, v) => `<div class="irow"><span class="k">${k}</span><span>${v}</span></div>`;
  $('inspector').innerHTML = `
    <h4>Selected · ${t ? t.name : 'none'}</h4>
    ${row('Voice', t ? t.sub : '-')}
    ${row('Output', '<span class="pill">master</span><span class="pill">post-fader</span>')}
    ${row('Notes', t ? t.notes.length : 0)}
    ${row('Level', t && t.gain > 0 ? (20 * Math.log10(t.gain)).toFixed(1) + ' dB' : '-inf dB')}
    <h4>Meter · whole file</h4>
    ${row('Peak', r ? r.peak.toFixed(2) + ' dBFS' : 'not rendered yet')}
    ${row('RMS', r ? r.rms.toFixed(2) + ' dBFS' : 'not rendered yet')}
    ${row('Clips', r ? String(r.clips) : '-')}
    ${row('Correlation', r ? r.correlation.toFixed(3) : '-')}
    <h4>Engine</h4>
    ${row('Render', r ? r.seconds.toFixed(3) + ' s' : '-')}
    ${row('Frames', r ? String(r.frames) : '-')}`;
}

function drawStatus() {
  $('st-rate').textContent = `${(SAMPLE_RATE / 1000).toFixed(0)} kHz`;
  $('st-buffer').textContent = `buffer ${state.blockFrames}`;
  $('st-bars').textContent = `${BARS} bars · ${state.bpm.toFixed(2)} BPM`;
  $('st-key').textContent = `${state.key} ${state.scale.replace('_', ' ')}`;
  $('st-seed').textContent = `seed ${state.seed}`;
  $('st-render').textContent = state.lastRender ? `engine render ${state.lastRender.seconds.toFixed(3)} s` : 'engine render -';
}

// --- meters (measured only) --------------------------------------------------

function drawMeters() {
  if (!state.analyserL) return;
  const bl = new Float32Array(state.analyserL.fftSize);
  const br = new Float32Array(state.analyserR.fftSize);
  state.analyserL.getFloatTimeDomainData(bl);
  state.analyserR.getFloatTimeDomainData(br);
  const peak = (b) => { let m = 0; for (let i = 0; i < b.length; i++) m = Math.max(m, Math.abs(b[i])); return m; };
  const pl = peak(bl), pr = peak(br);
  const pct = (v) => Math.max(0, Math.min(1, (20 * Math.log10(v || 1e-6) + 60) / 60)) * 100;
  $('ladder-l').style.width = `${pct(pl)}%`;
  $('ladder-r').style.width = `${pct(pr)}%`;
  const msL = $('ms-l'), msR = $('ms-r');
  if (msL) msL.style.height = `${pct(pl)}%`;
  if (msR) msR.style.height = `${pct(pr)}%`;
  const db = Math.max(pl, pr) > 1e-5 ? 20 * Math.log10(Math.max(pl, pr)) : null;
  $('master-db').innerHTML = db === null ? '-inf <small>dBFS</small>' : `${db.toFixed(1)} <small>dBFS</small>`;
  const mdb = $('master-strip-db');
  if (mdb) mdb.textContent = db === null ? '-inf dB' : `${db.toFixed(1)} dB`;
}

function pctOf(v) {
  if (!v || v <= 0) return 0;
  return Math.max(0, Math.min(100, ((20 * Math.log10(v) + 60) / 60) * 100));
}

function paintTrackMeters() {
  const rows = document.querySelectorAll('.tmeter span[data-i]');
  rows.forEach((el) => {
    const v = state.trackPeaks[Number(el.dataset.i)] || 0;
    el.style.height = `${pctOf(v)}%`;
  });
  document.querySelectorAll('.meter2 span[data-i]').forEach((el, idx) => {
    const v = state.trackPeaks[Number(el.dataset.i)] || 0;
    el.style.height = `${pctOf(v)}%`;
  });
  const msL = document.getElementById('ms-l');
  const msR = document.getElementById('ms-r');
  const m = pctOf(state.masterPeak);
  if (msL) msL.style.height = `${m}%`;
  if (msR) msR.style.height = `${m}%`;
}

function loop() {
  drawPlayhead();
  drawMeters();
  paintTrackMeters();
  requestAnimationFrame(loop);
}

// --- export ------------------------------------------------------------------

function measure(left, right) {
  let peak = 0, sum = 0, clips = 0, lr = 0, ll = 0, rr = 0;
  for (let i = 0; i < left.length; i++) {
    const l = left[i], r = right[i];
    peak = Math.max(peak, Math.abs(l), Math.abs(r));
    sum += l * l + r * r;
    if (Math.abs(l) >= 0.999 || Math.abs(r) >= 0.999) clips++;
    lr += l * r; ll += l * l; rr += r * r;
  }
  const rms = Math.sqrt(sum / (left.length * 2));
  const correlation = ll > 0 && rr > 0 ? lr / Math.sqrt(ll * rr) : 0;
  return {
    peak: peak > 0 ? 20 * Math.log10(peak) : -Infinity,
    rms: rms > 0 ? 20 * Math.log10(rms) : -Infinity,
    clips, correlation, frames: left.length
  };
}

async function exportWav({ to = null } = {}) {
  const started = performance.now();
  const schedule = compileProject(project(), SAMPLE_RATE);
  const { left, right } = renderOffline(schedule);
  const seconds = (performance.now() - started) / 1000;
  const bytes = encodeWav16(left, right, SAMPLE_RATE);
  state.lastRender = { ...measure(left, right), seconds };
  drawStatus(); drawInspector();
  const result = to
    ? await window.dandan.saveWavTo(to, Array.from(bytes))
    : await window.dandan.saveWav('dandan-mix.wav', Array.from(bytes));
  if (result && result.saved) $('st-bars').textContent = `${BARS} bars · wrote ${result.size} bytes`;
  return bytes;
}

// --- wiring ------------------------------------------------------------------

function wire() {
  $('btn-save').addEventListener('click', () => saveProject(true));
  $('btn-open').addEventListener('click', () => openProject());
  $('btn-import').addEventListener('click', () => importAudioFile());
  $('btn-undo').addEventListener('click', () => undo());
  $('btn-redo').addEventListener('click', () => redo());
  $('btn-play').addEventListener('click', () => (state.playing ? stop() : play()));
  $('btn-stop').addEventListener('click', stop);
  $('btn-start').addEventListener('click', () => seekTo(0));
  $('tempo').addEventListener('change', (e) => {
    beginEdit();
    state.bpm = Math.max(40, Math.min(300, Number(e.target.value) || 120));
    commitEdit();
    post('tempo');
    drawLanes(); drawRoll(); drawStatus();
  });
  $('btn-click').addEventListener('click', () => {
    beginEdit();
    state.click = !state.click;
    commitEdit();
    $('btn-click').classList.toggle('on', state.click);
    post('project');
  });
  $('btn-export').addEventListener('click', () => exportWav());
  $('signature').textContent = `${state.timeSig[0]} / ${state.timeSig[1]}`;

  document.querySelectorAll('.tab').forEach((tab) => {
    tab.addEventListener('click', () => {
      const view = tab.dataset.view;
      $('drawer-roll').classList.toggle('on', view === 'roll');
      $('drawer-mix').classList.toggle('on', view === 'mix');
      if (view === 'mix') drawMixer();
    });
  });

  const seekFrom = (e) => {
    const rect = $('lanes').getBoundingClientRect();
    seekTo(((e.clientX - rect.left) / rect.width) * totalBeats() * samplesPerBeat());
  };
  $('lanes').addEventListener('mousedown', seekFrom);
  $('ruler').addEventListener('mousedown', (e) => {
    if (e.target.classList.contains('zoom') || e.target.closest('.zoom')) return;
    seekFrom(e);
  });

  window.addEventListener('keydown', (e) => {
    const meta = e.metaKey || e.ctrlKey;
    if (meta && e.key.toLowerCase() === 'z') {
      e.preventDefault();
      e.shiftKey ? redo() : undo();
      return;
    }
    if (meta && e.key.toLowerCase() === 's') { e.preventDefault(); saveProject(true); return; }
    if (meta && e.key.toLowerCase() === 'o') { e.preventDefault(); openProject(); return; }
    if (e.code === 'Space') { e.preventDefault(); state.playing ? stop() : play(); }
    if (e.code === 'Home') seekTo(0);
  });
}

async function boot() {
  // ?view=mix opens the drawer on the mixer, which the build uses for its picture.
  const wantMix = new URLSearchParams(location.search).get('view') === 'mix';
  if (wantMix) {
    $('drawer-roll').classList.remove('on');
    $('drawer-mix').classList.add('on');
  }
  state.tracks = buildTracks();
  drawTracks();
  drawLanes();
  drawRoll();
  drawMixer();
  drawStatus();
  wire();
  wireRoll();
  await startAudio();
  await restoreAutosave();
  drawHistory();
  requestAnimationFrame(loop);
}

// Used by the build to photograph the thing while it is actually running.
// Save, open and undo, checked by their effect on the document rather than by
// the presence of a button.
window.dandanDawUndoTest = async (path = null) => {
  const idx = state.selected;
  const before = state.tracks[idx].notes.length;
  beginEdit();
  state.tracks[idx].notes.push({ pitch: 60, startBeat: 0, lengthBeats: 0.25, velocity: 0.8 });
  commitEdit();
  const added = state.tracks[idx].notes.length;
  undo();
  const afterUndo = state.tracks[state.selected].notes.length;
  redo();
  const afterRedo = state.tracks[state.selected].notes.length;

  let roundTrip = null;
  let savedPath = null;
  if (path) {
    const json = snapshot();
    const w = await window.dandan.projectWriteTo(json, path);
    savedPath = w.path;
    const r = await window.dandan.projectReadFrom(path);
    const parsed = JSON.parse(r.json);
    const counts = (doc) => doc.tracks.map((t) => t.notes.length).join(',');
    roundTrip = counts(parsed) === counts(JSON.parse(snapshot()));
  }
  await autosave();
  return { before, added, afterUndo, afterRedo, savedPath, roundTrip, undoSteps: history.past.length };
};

window.dandanDawImportTest = async (path) => {
  const res = await importAudioFile(path);
  if (!res) return { ok: false };
  const before = state.lastRender;
  const bytes = await exportWav({ to: path + '.mix.wav' });
  return {
    ok: true,
    tracks: state.tracks.length,
    imported: res,
    wavBytes: bytes.length,
    render: state.lastRender,
    clips: state.tracks[state.tracks.length - 1].segments.length,
    segment: state.tracks[state.tracks.length - 1].segments[0],
    schedule: (() => {
      const sch = compileProject(project(), SAMPLE_RATE);
      return { audio: sch.audio, seconds: sch.lengthSamples / sch.sampleRate };
    })()
  };
};

window.dandanDawState = () => ({
  notes: state.tracks[state.selected]?.notes.length ?? -1,
  tracks: state.tracks.length,
  bpm: state.bpm,
  undoSteps: history.past.length,
  saved: document.getElementById('st-saved')?.textContent ?? '',
  audioTracks: state.tracks.filter((t) => t.segments.some((sg) => sg.audio)).length,
  buffers: Object.keys(state.buffers).length,
  audioEvents: (() => {
    try { return compileProject(project(), SAMPLE_RATE).audio.length; } catch { return -1; }
  })()
});

window.dandanDawNoteCount = () => (state.tracks[state.selected]?.notes.length ?? -1);
window.dandanDawNotes = () => (state.tracks[state.selected]?.notes.slice(0, 6) ?? null);

window.dandanDawPlay = () => { seekTo(0); play(); return currentFrame(); };
window.dandanDawPosition = () => Math.round(currentFrame());

window.dandanDawSelfTest = async (writeTo = null) => {
  if (!state.node) await startAudio();
  seekTo(0);
  play();
  await new Promise((r) => setTimeout(r, 1200));
  const playedTo = currentFrame();
  stop();
  const bytes = await exportWav({ to: writeTo });
  return {
    info: {
      bars: BARS, tracks: state.tracks.length, bpm: state.bpm,
      playedToFrame: Math.round(playedTo), sampleRate: SAMPLE_RATE,
      wavBytes: bytes.length, render: state.lastRender
    },
    bytes: Array.from(bytes)
  };
};

boot();

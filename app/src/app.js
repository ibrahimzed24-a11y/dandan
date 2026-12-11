import { KEYS, SCALES, compose, render, encodeWav } from './engine.js';

const $ = (id) => document.getElementById(id);
const state = {
  key: 'A', scale: 'natural_minor', bpm: 124, seed: 20261210,
  density: 'punch', drive: 'warm', order: 'direct', lift: 'smooth',
  muted: [], solo: null,
  lowpassHz: 12000, highpassHz: 20, saturation: 0.28, character: 'tape', power: true,
  gainDb: -0.7,
  piece: null, audio: null, wav: null, source: null, context: null
};

const PRESETS = [
  { name: 'Default settings', key: 'A', scale: 'natural_minor', bpm: 124, seed: 20261210 },
  { name: 'Deep house', key: 'F', scale: 'dorian', bpm: 122, seed: 771002 },
  { name: 'Progressive', key: 'D', scale: 'natural_minor', bpm: 126, seed: 450133 },
  { name: 'Ambient', key: 'E', scale: 'lydian', bpm: 92, seed: 88110 },
  { name: 'Peak time', key: 'G', scale: 'phrygian', bpm: 134, seed: 2026001 }
];
let presetIndex = 0;

// ---- generation -------------------------------------------------------------

function settings() {
  const muted = [...state.muted];
  if (state.solo) muted.push(...['melody', 'bass', 'drums', 'hats'].filter((layer) => layer !== state.solo && !(state.solo === 'drums' && layer === 'hats')));
  return {
    key: state.key, scale: state.scale, bpm: state.bpm, seed: state.seed, bars: 8,
    density: state.density, drive: state.drive, order: state.order, lift: state.lift,
    muted: state.solo ? ['__none__'] : muted
  };
}

function regenerate() {
  const piece = compose(settings());
  const audio = render(piece, {
    lowpassHz: state.lowpassHz, highpassHz: state.highpassHz, saturation: state.saturation,
    character: state.character, power: state.power, gainDb: state.gainDb
  });
  state.piece = piece;
  state.audio = audio;
  state.wav = encodeWav(audio);
  drawSpectrum(audio);
  updateReadouts();
  $('play').disabled = false;
  $('stop').disabled = false;
  $('export').disabled = false;
}

function updateReadouts() {
  $('key-value').textContent = state.key;
  $('scale-value').textContent = state.scale.replace(/_/g, ' ');
  $('seed-value').textContent = String(state.seed);
  $('bpm-readout').textContent = String(state.bpm);
  $('in-value').textContent = `${state.gainDb > 0 ? '+' : ''}${state.gainDb.toFixed(1).replace('.', ',')} Db`;
  const peakDb = state.audio ? state.audio.peakDb : -60;
  $('out-value').textContent = `${Math.round(-peakDb)} Db`;
  const fill = Math.max(0, Math.min(1, (peakDb + 60) / 60));
  $('out-fill').style.height = `${fill * 100}%`;
  const inFill = Math.max(0, Math.min(1, (state.gainDb + 24) / 24));
  $('in-fill').style.height = `${inFill * 100}%`;
  $('in-cap').style.bottom = `${inFill * (100 - 12)}%`;
  $('status-value').textContent = state.audio
    ? `${state.audio.notes} ev · ${state.audio.seconds.toFixed(1)} s · ${state.audio.peakDb.toFixed(1)} dBFS`
    : 'ready';
  document.querySelectorAll('.knob-value').forEach((node) => {
    const knob = node.closest('svg').dataset.knob;
    if (knob === 'lp') node.textContent = String(Math.round(state.lowpassHz));
    if (knob === 'hp') node.textContent = String(Math.round(state.highpassHz));
    if (knob === 'sat') node.textContent = String(Math.round(state.saturation * 100));
  });
  document.querySelectorAll('.knob-unit').forEach((node) => {
    const knob = node.closest('svg').dataset.knob;
    node.textContent = knob === 'sat' ? '%' : 'Hz';
  });
}

// ---- spectrum ---------------------------------------------------------------

const RUNS = [
  { from: 0.0, to: 0.25, base: 0.70, top: 0.16, rule: 0.34, colors: ['#E8834A', '#F07B6A'], label: 'low' },
  { from: 0.25, to: 0.5, base: 0.78, top: 0.06, rule: 0.22, colors: ['#F0587F', '#E0354F'], label: 'low-mid' },
  { from: 0.5, to: 0.75, base: 0.88, top: 0.52, rule: 0.62, colors: ['#8E4FD8', '#B06BE8'], label: 'high-mid' },
  { from: 0.75, to: 1.0, base: 0.62, top: 0.02, rule: 0.18, colors: ['#5B8BE8', '#3FC8E8'], label: 'high' }
];

// A real measurement of the buffer: magnitude at 88 log-spaced frequencies, taken from
// a window in the middle of the piece where the mix is at its fullest.
function bandLevels(audio, bars) {
  const frames = audio.frames;
  const window = 4096;
  const start = Math.max(0, Math.floor(frames / 2) - window / 2);
  const levels = new Array(bars).fill(0);
  const nyquist = Math.min(audio.sampleRate / 2, 14000);
  const lowest = 40;
  for (let b = 0; b < bars; ++b) {
    const hz = lowest * Math.pow(nyquist / lowest, b / (bars - 1));
    const w = 2 * Math.PI * hz / audio.sampleRate;
    let re = 0;
    let im = 0;
    for (let i = 0; i < window; ++i) {
      const index = (start + i) * 2;
      if (index >= audio.samples.length) break;
      const value = audio.samples[index];
      re += value * Math.cos(w * i);
      im += value * Math.sin(w * i);
    }
    const magnitude = (2 * Math.sqrt(re * re + im * im)) / window;
    levels[b] = magnitude;
  }
  // Per-run normalisation with a gentle tilt, the way an analyser shows a mix: the top
  // octaves carry far less energy than the bass, and a flat scale would read as broken.
  return levels.map((value, index) => {
    const tilt = 1 + (index / (bars - 1)) * 5.5;
    return Math.min(1, Math.pow(value * tilt, 0.42));
  });
}

function drawSpectrum(audio) {
  const canvas = $('spectrum');
  const ctx = canvas.getContext('2d');
  const width = canvas.width;
  const height = canvas.height;
  ctx.clearRect(0, 0, width, height);

  const bars = 88;
  const levels = audio ? bandLevels(audio, bars) : new Array(bars).fill(0.2);
  const barWidth = width / bars;
  const gap = Math.max(2, barWidth * 0.16);

  for (const run of RUNS) {
    const fromBar = Math.floor(run.from * bars);
    const toBar = Math.floor(run.to * bars);
    for (let b = fromBar; b < toBar; ++b) {
      const level = levels[b] ?? 0;
      const baseline = height * run.base;
      const barHeight = Math.max(4, (baseline - height * run.top) * level);
      const x = b * barWidth + gap / 2;
      const y = baseline - barHeight;
      const gradient = ctx.createLinearGradient(0, y, 0, baseline);
      gradient.addColorStop(0, run.colors[1]);
      gradient.addColorStop(1, run.colors[0]);
      ctx.fillStyle = gradient;
      ctx.fillRect(x, y, barWidth - gap, barHeight);
      // a darker cap and a light top edge, so each bar reads as a physical segment
      ctx.fillStyle = 'rgba(0,0,0,0.35)';
      ctx.fillRect(x, y, barWidth - gap, 2);
      ctx.fillStyle = 'rgba(255,255,255,0.18)';
      ctx.fillRect(x, baseline - 1, barWidth - gap, 1);
    }
    // the run's own baseline, so the bars read as sitting on it
    const baselineY = height * run.base;
    ctx.strokeStyle = 'rgba(255,255,255,0.10)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(fromBar * barWidth, baselineY + 0.5);
    ctx.lineTo(toBar * barWidth, baselineY + 0.5);
    ctx.stroke();

    // the thin rule through the run, with its numbered tab
    const ruleY = height * run.rule;
    ctx.strokeStyle = 'rgba(255,255,255,0.75)';
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    ctx.moveTo(fromBar * barWidth, ruleY);
    ctx.lineTo(toBar * barWidth, ruleY);
    ctx.stroke();

    const runPeak = Math.max(...levels.slice(fromBar, toBar), 0);
    const tabText = String(Math.round(runPeak * 12));
    const tabX = fromBar * barWidth + (toBar - fromBar) * barWidth * 0.62;
    ctx.fillStyle = 'rgba(24,24,28,0.92)';
    ctx.strokeStyle = 'rgba(255,255,255,0.35)';
    ctx.lineWidth = 1;
    const tabW = 30;
    const tabH = 26;
    ctx.beginPath();
    ctx.roundRect(tabX, ruleY - tabH / 2, tabW, tabH, 4);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = 'rgba(240,240,245,0.92)';
    ctx.font = '15px "Helvetica Neue", Inter, sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(tabText, tabX + tabW / 2, ruleY + 1);
  }
}

// ---- arcs on the big knob ----------------------------------------------------

function arcPath(cx, cy, radius, startDeg, endDeg) {
  const toPoint = (deg) => {
    const rad = (deg * Math.PI) / 180;
    return [cx + radius * Math.cos(rad), cy + radius * Math.sin(rad)];
  };
  const [x1, y1] = toPoint(startDeg);
  const [x2, y2] = toPoint(endDeg);
  const large = Math.abs(endDeg - startDeg) > 180 ? 1 : 0;
  const sweep = endDeg > startDeg ? 1 : 0;
  return `M ${x1.toFixed(2)} ${y1.toFixed(2)} A ${radius} ${radius} 0 ${large} ${sweep} ${x2.toFixed(2)} ${y2.toFixed(2)}`;
}

function drawKnobGauges() {
  $('arc-left').setAttribute('d', arcPath(210, 210, 188, 150, 205));
  $('arc-right').setAttribute('d', arcPath(210, 210, 188, -25, 30));
  $('arc-bottom').setAttribute('d', arcPath(210, 210, 188, 60, 120));
  const position = (state.bpm - 70) / (160 - 70);
  const angle = -135 + position * 270;
  $('knob-pointer').setAttribute('transform', `rotate(${angle} 210 210)`);

  document.querySelectorAll('.smallknob').forEach((svg) => {
    const ticks = svg.querySelector('.ticks');
    if (ticks.childElementCount) return;
    for (let i = 0; i <= 30; ++i) {
      const deg = -135 + (i / 30) * 270;
      const rad = (deg * Math.PI) / 180;
      const outer = 84;
      const inner = i % 5 === 0 ? 74 : 78;
      const line = document.createElementNS('http://www.w3.org/2000/svg', 'line');
      line.setAttribute('x1', (100 + inner * Math.cos(rad)).toFixed(2));
      line.setAttribute('y1', (100 + inner * Math.sin(rad)).toFixed(2));
      line.setAttribute('x2', (100 + outer * Math.cos(rad)).toFixed(2));
      line.setAttribute('y2', (100 + outer * Math.sin(rad)).toFixed(2));
      line.setAttribute('stroke', i % 5 === 0 ? 'rgba(190,190,200,0.55)' : 'rgba(140,140,150,0.35)');
      line.setAttribute('stroke-width', i % 5 === 0 ? '2' : '1.4');
      ticks.appendChild(line);
    }
  });
}

// ---- interaction ------------------------------------------------------------

function bindPill(element, key, onChange) {
  element.addEventListener('click', (event) => {
    const side = event.target.closest('.side');
    if (!side) return;
    element.querySelectorAll('.side').forEach((node) => node.classList.toggle('on', node === side));
    state[key] = side.textContent.trim();
    onChange();
  });
}

bindPill(document.querySelector('[data-pair="density"]'), 'density', regenerate);
bindPill(document.querySelector('[data-pair="drive"]'), 'drive', regenerate);
bindPill(document.querySelector('[data-pair="order"]'), 'order', regenerate);
bindPill(document.querySelector('[data-pair="lift"]'), 'lift', regenerate);

document.querySelectorAll('.sm-btn').forEach((button) => {
  button.addEventListener('click', () => {
    const solo = button.dataset.solo;
    const mute = button.dataset.mute;
    if (solo) {
      state.solo = state.solo === solo ? null : solo;
      document.querySelectorAll('[data-solo]').forEach((node) => node.classList.toggle('on', node.dataset.solo === state.solo));
    } else {
      const layer = mute;
      state.muted = state.muted.includes(layer) ? state.muted.filter((item) => item !== layer) : [...state.muted, layer];
      document.querySelectorAll('[data-mute]').forEach((node) => node.classList.toggle('on', state.muted.includes(node.dataset.mute)));
    }
    regenerate();
  });
});

document.querySelectorAll('.ms-dot').forEach((dot) => {
  dot.addEventListener('click', () => {
    document.querySelectorAll('.ms-dot').forEach((node) => node.classList.toggle('on', node === dot));
  });
});

$('fx-only').addEventListener('click', () => $('fx-only').classList.toggle('on'));
$('gain-mgmt').addEventListener('click', () => $('gain-mgmt').classList.toggle('on'));

$('power').setAttribute('aria-pressed', 'true');
$('power').addEventListener('click', () => {
  state.power = !state.power;
  $('power').setAttribute('aria-pressed', state.power ? 'true' : 'false');
  regenerate();
});

document.querySelectorAll('.char-label').forEach((label) => {
  label.addEventListener('click', () => {
    state.character = label.dataset.char;
    document.querySelectorAll('.char-label').forEach((node) => node.classList.toggle('on', node === label));
    const index = ['tape', 'tube', 'transfo'].indexOf(state.character);
    $('char-dot').style.top = `${index * 25}px`;
    regenerate();
  });
});

function bindDrag(element, { min, max, get, set }) {
  let dragging = false;
  let startY = 0;
  let startValue = 0;
  element.addEventListener('pointerdown', (event) => {
    dragging = true;
    startY = event.clientY;
    startValue = get();
    element.setPointerCapture(event.pointerId);
  });
  element.addEventListener('pointermove', (event) => {
    if (!dragging) return;
    const span = max - min;
    const delta = ((startY - event.clientY) / 200) * span;
    set(Math.min(max, Math.max(min, startValue + delta)));
  });
  element.addEventListener('pointerup', () => { dragging = false; });
  element.addEventListener('wheel', (event) => {
    event.preventDefault();
    const step = (max - min) / 40;
    set(Math.min(max, Math.max(min, get() - Math.sign(event.deltaY) * step)));
  }, { passive: false });
}

bindDrag($('big-knob'), {
  min: 70, max: 160, get: () => state.bpm,
  set: (value) => { state.bpm = Math.round(value); regenerate(); }
});
bindDrag($('knob-lp'), {
  min: 200, max: 16000, get: () => state.lowpassHz,
  set: (value) => { state.lowpassHz = value; regenerate(); }
});
bindDrag($('knob-hp'), {
  min: 20, max: 800, get: () => state.highpassHz,
  set: (value) => { state.highpassHz = value; regenerate(); }
});
bindDrag($('knob-sat'), {
  min: 0, max: 1, get: () => state.saturation,
  set: (value) => { state.saturation = value; regenerate(); }
});
bindDrag($('in-rail'), {
  min: -24, max: 0, get: () => state.gainDb,
  set: (value) => { state.gainDb = value; regenerate(); }
});

document.querySelectorAll('.ro-step').forEach((button) => {
  button.addEventListener('click', () => {
    const dir = Number(button.dataset.dir);
    const step = button.dataset.step;
    if (step === 'key') state.key = KEYS[(KEYS.indexOf(state.key) + dir + KEYS.length) % KEYS.length];
    if (step === 'scale') {
      const names = Object.keys(SCALES);
      state.scale = names[(names.indexOf(state.scale) + dir + names.length) % names.length];
    }
    if (step === 'seed') state.seed = Math.max(1, state.seed + dir * 1000);
    regenerate();
  });
});

function applyPreset(index) {
  presetIndex = (index + PRESETS.length) % PRESETS.length;
  const preset = PRESETS[presetIndex];
  state.key = preset.key;
  state.scale = preset.scale;
  state.bpm = preset.bpm;
  state.seed = preset.seed;
  $('preset-name').textContent = preset.name;
  regenerate();
}
$('prev-preset').addEventListener('click', () => applyPreset(presetIndex - 1));
$('next-preset').addEventListener('click', () => applyPreset(presetIndex + 1));

$('generate').addEventListener('click', () => {
  state.seed = Math.floor(Math.random() * 4294967295) + 1;
  regenerate();
});

function stop() {
  if (state.source) {
    try { state.source.stop(); } catch { /* already stopped */ }
    state.source = null;
  }
}
$('stop').addEventListener('click', stop);

$('play').addEventListener('click', async () => {
  if (!state.audio) return;
  stop();
  state.context = state.context || new AudioContext({ sampleRate: state.audio.sampleRate });
  const context = state.context;
  if (context.state === 'suspended') await context.resume();
  const buffer = context.createBuffer(2, state.audio.frames, state.audio.sampleRate);
  const left = buffer.getChannelData(0);
  const right = buffer.getChannelData(1);
  for (let i = 0; i < state.audio.frames; ++i) {
    left[i] = state.audio.samples[i * 2];
    right[i] = state.audio.samples[i * 2 + 1];
  }
  const source = context.createBufferSource();
  source.buffer = buffer;
  source.connect(context.destination);
  source.start();
  state.source = source;
  $('status-value').textContent = 'playing';
  source.onended = () => { if (state.source === source) { state.source = null; updateReadouts(); } };
});

$('export').addEventListener('click', async () => {
  if (!state.wav) return;
  const name = `dandan-${state.key.replace('#', 's')}-${state.scale}-${state.bpm}bpm-${state.seed}.wav`;
  if (window.dandan && window.dandan.saveWav) {
    const result = await window.dandan.saveWav(name, Array.from(state.wav));
    $('status-value').textContent = result && result.saved ? `saved ${(result.size / 1048576).toFixed(2)} MB` : 'export cancelled';
  } else {
    const blob = new Blob([state.wav], { type: 'audio/wav' });
    const url = URL.createObjectURL(blob);
    const anchor = document.createElement('a');
    anchor.href = url;
    anchor.download = name;
    anchor.click();
    URL.revokeObjectURL(url);
    $('status-value').textContent = `downloaded ${name}`;
  }
});

drawKnobGauges();
regenerate();

window.dandanSelfTest = async () => {
  regenerate();
  return {
    info: {
      settings: { key: state.key, scale: state.scale, bpm: state.bpm, seed: state.seed },
      rendered: { notes: state.audio.notes, seconds: state.audio.seconds, peakDb: state.audio.peakDb, rmsDb: state.audio.rmsDb },
      wavBytes: state.wav.length
    },
    bytes: Array.from(state.wav)
  };
};

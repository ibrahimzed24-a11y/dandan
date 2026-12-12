// The audio thread. It owns the clock: a frame counter that only ever moves by
// the number of frames the device asked for. The UI asks where we are; it never
// tells the audio where to be.
import { DandanEngine, compileProject } from './core.mjs';

const REPORT_EVERY_FRAMES = 2048; // about every 43 ms at 48 kHz

class DandanProcessor extends AudioWorkletProcessor {
  constructor() {
    super();
    this.sampleRate = sampleRate;
    this.engine = new DandanEngine({ sampleRate });
    this.schedule = null;
    this.playing = false;
    this.position = 0; // frames from the start of the timeline
    this.sinceReport = 0;
    this.port.onmessage = (e) => this.onMessage(e.data);
  }

  onMessage(msg) {
    switch (msg.type) {
      case 'schedule': {
        this.schedule = msg.schedule;
        this.engine.setSchedule(msg.schedule);
        if (this.playing) this.engine.primeAt(this.position);
        break;
      }
      case 'project': {
        this.schedule = compileProject(msg.project, this.sampleRate);
        this.engine.setSchedule(this.schedule);
        if (this.playing) this.engine.primeAt(this.position);
        this.port.postMessage({ type: 'schedule-compiled', lengthSamples: this.schedule.lengthSamples });
        break;
      }
      case 'play': {
        if (this.playing) break;
        this.playing = true;
        this.engine.primeAt(this.position);
        this.port.postMessage({ type: 'started', position: this.position, sampleRate: this.sampleRate });
        break;
      }
      case 'stop': {
        this.playing = false;
        this.port.postMessage({ type: 'stopped', position: this.position });
        break;
      }
      case 'seek': {
        // A seek while playing re-primes the voices at the new frame, so it does
        // not wait for the next block and does not restart the note that is held.
        this.position = Math.max(0, Math.floor(msg.position));
        if (this.playing) this.engine.primeAt(this.position);
        this.port.postMessage({ type: 'seeked', position: this.position });
        break;
      }
      case 'tempo': {
        // A tempo change while playing recompiles the schedule and re-primes at
        // the current frame, so the change lands on the bar line it names and the
        // notes already sounding keep their phase.
        this.schedule = compileProject(msg.project, this.sampleRate);
        this.engine.setSchedule(this.schedule);
        if (this.playing) this.engine.primeAt(this.position);
        break;
      }
      default:
        break;
    }
  }

  process(_inputs, outputs) {
    const out = outputs[0];
    const left = out[0];
    const right = out[1];
    const frames = left.length;

    if (!this.playing) {
      left.fill(0);
      right.fill(0);
      return true;
    }

    this.engine.renderBlock(left, right, frames, this.position);
    this.position += frames;

    if (this.schedule && this.position >= this.schedule.lengthSamples) {
      this.playing = false;
      this.port.postMessage({ type: 'ended', position: this.position });
    }

    this.sinceReport += frames;
    if (this.sinceReport >= REPORT_EVERY_FRAMES) {
      this.sinceReport = 0;
      // The frame count and the audio clock are reported together; the UI uses
      // both so its playhead never invents time of its own.
      this.port.postMessage({
        type: 'position',
        frame: this.position,
        contextTime: currentTime,
        playing: this.playing,
        // Measured by the renderer, not estimated by the UI.
        trackPeaks: this.engine.trackPeaks.slice(),
        masterPeak: this.engine.masterPeak
      });
    }
    return true;
  }
}

registerProcessor('dandan', DandanProcessor);

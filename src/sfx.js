// Sound effects: chip.js renders of src/sfx-bank.js, with simple WebAudio tones
// as a stand-in until the renders arrive. Also buzzes phones that can vibrate.
import { SFX } from './sfx-bank.js';

const BUZZ = { flip: 8, bumper: 14, sling: 10, drop: 12, scoop: 25, launch: 20, drain: 90, jackpot: [30, 40, 30], multiball: [40, 50, 40, 50, 80], crossing: [60, 40, 60], nephite: [20, 30, 20] };

// Before iOS 16.4 (no navigator.audioSession), a playing <audio> element is what
// moves the page into the playback session that ignores the ringer switch.
function silentLoop() {
  const n = 4410, b = new DataView(new ArrayBuffer(44 + n * 2));
  const str = (o, s) => [...s].forEach((c, i) => b.setUint8(o + i, c.charCodeAt(0)));
  str(0, 'RIFF'); b.setUint32(4, 36 + n * 2, true); str(8, 'WAVEfmt ');
  b.setUint32(16, 16, true); b.setUint16(20, 1, true); b.setUint16(22, 1, true);
  b.setUint32(24, 44100, true); b.setUint32(28, 88200, true); b.setUint16(32, 2, true); b.setUint16(34, 16, true);
  str(36, 'data'); b.setUint32(40, n * 2, true);
  const a = new Audio(URL.createObjectURL(new Blob([b], { type: 'audio/wav' })));
  a.loop = true;
  a.setAttribute('playsinline', '');
  return a;
}

export class Sfx {
  constructor() {
    this.ctx = null;
    this.rendered = new Map();
    this.bufs = new Map();
    try {
      const w = new Worker(new URL('./music-worker.js', import.meta.url), { type: 'module' });
      w.onmessage = ({ data }) => data.samples && this.rendered.set(data.name, data);
      for (const [name, { mml }] of Object.entries(SFX)) w.postMessage({ name, text: mml });
    } catch { /* tones only */ }
  }

  buffer(name) {
    if (this.bufs.has(name)) return this.bufs.get(name);
    const d = this.rendered.get(name);
    if (!d) return null;
    const b = this.ctx.createBuffer(1, d.samples.length, d.rate);
    b.copyToChannel(d.samples, 0);
    this.bufs.set(name, b);
    return b;
  }

  // Call from every user gesture. iOS Safari only starts audio inside a gesture,
  // goes 'interrupted' after a call or app switch, and mutes Web Audio with the
  // ringer switch unless the session is 'playback'.
  unlock() {
    if (!this.ctx) {
      if (navigator.audioSession) navigator.audioSession.type = 'playback';
      else this.silent = silentLoop();
      const AC = window.AudioContext || window.webkitAudioContext;
      this.ctx = new AC();
      this.master = this.ctx.createGain();
      this.master.gain.value = 0.35;
      this.master.connect(this.ctx.destination);
    }
    if (this.silent?.paused) this.silent.play().catch(() => {});
    if (this.ctx.state !== 'running') {
      this.ctx.resume().catch(() => {});
      // Older iOS also needs a sound started inside the gesture.
      const s = this.ctx.createBufferSource();
      s.buffer = this.ctx.createBuffer(1, 1, this.ctx.sampleRate);
      s.connect(this.ctx.destination);
      s.start();
    }
  }

  tone(f0, f1, dur, type = 'square', vol = 0.3, delay = 0) {
    const c = this.ctx, t = c.currentTime + delay;
    const o = c.createOscillator(), g = c.createGain();
    o.type = type;
    o.frequency.setValueAtTime(f0, t);
    o.frequency.exponentialRampToValueAtTime(Math.max(20, f1), t + dur);
    g.gain.setValueAtTime(vol, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + dur);
    o.connect(g).connect(this.master);
    o.start(t);
    o.stop(t + dur + 0.02);
  }

  noise(dur, vol = 0.3, hp = 800, delay = 0) {
    const c = this.ctx, t = c.currentTime + delay;
    const len = Math.ceil(c.sampleRate * dur);
    const buf = c.createBuffer(1, len, c.sampleRate);
    const d = buf.getChannelData(0);
    for (let i = 0; i < len; i++) d[i] = (Math.random() * 2 - 1) * (1 - i / len);
    const s = c.createBufferSource(), f = c.createBiquadFilter(), g = c.createGain();
    s.buffer = buf;
    f.type = 'highpass';
    f.frequency.value = hp;
    g.gain.value = vol;
    s.connect(f).connect(g).connect(this.master);
    s.start(t);
  }

  arp(notes, step, type = 'square', vol = 0.18) {
    notes.forEach((n, i) => this.tone(n, n, step * 1.6, type, vol, i * step));
  }

  play(name) {
    if (!this.ctx || this.ctx.state !== 'running') return;
    if (this.haptics && BUZZ[name]) navigator.vibrate?.(BUZZ[name]);
    const buf = this.buffer(name);
    if (buf) {
      const src = this.ctx.createBufferSource(), g = this.ctx.createGain();
      src.buffer = buf;
      g.gain.value = SFX[name].gain * 1.6;
      src.connect(g).connect(this.master);
      src.start();
      return;
    }
    switch (name) {
      case 'flip': this.noise(0.04, 0.25, 2000); break;
      case 'bumper': this.tone(880, 220, 0.12, 'square', 0.25); break;
      case 'sling': this.noise(0.06, 0.3, 400); this.tone(300, 120, 0.06, 'triangle', 0.3); break;
      case 'drop': this.tone(1200, 600, 0.05, 'square', 0.15); break;
      case 'reset': this.noise(0.08, 0.2, 300); break;
      case 'lane': this.tone(660, 990, 0.08, 'triangle', 0.2); break;
      case 'rampUp': this.tone(200, 600, 0.35, 'triangle', 0.15); break;
      case 'ramp': this.arp([523, 659, 784, 1047], 0.06); break;
      case 'stone': this.arp([1047, 1568], 0.07, 'triangle', 0.2); break;
      case 'scoop': this.tone(160, 60, 0.3, 'sine', 0.5); break;
      case 'eject': this.noise(0.1, 0.3, 200); break;
      case 'launch': this.noise(0.15, 0.3, 300); break;
      case 'nephite': this.arp([392, 494, 587, 784, 988], 0.08, 'triangle', 0.2); break;
      case 'multiball': this.arp([262, 330, 392, 523, 392, 523, 659, 784, 1047], 0.09); break;
      case 'jackpot': this.arp([784, 988, 1175, 1568, 1175, 1568], 0.07); break;
      case 'crossing': this.arp([196, 262, 330, 392, 523, 659, 784, 1047], 0.1, 'sawtooth', 0.14); break;
      case 'save': this.arp([659, 523, 659], 0.08, 'triangle'); break;
      case 'drain': this.tone(440, 55, 0.8, 'sawtooth', 0.15); break;
      case 'start': this.arp([392, 523, 659, 784], 0.1, 'triangle', 0.22); break;
      case 'over': this.arp([392, 330, 262, 196], 0.18, 'triangle', 0.22); break;
    }
  }
}

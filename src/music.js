// Looping chiptune soundtrack, rendered from assets/music/*.mml in a worker.
// play(name) each frame crossfades to that tune; duck() lowers it under the narrator.
const LEVEL = 0.36, DUCKED = 0.16;

export class Music {
  constructor(sfx) {
    this.sfx = sfx;
    this.rendered = new Map();
    this.pending = new Set();
    this.track = null;
    this.wanted = '';
    this.bus = null;
    this.worker = new Worker(new URL('./music-worker.js', import.meta.url), { type: 'module' });
    this.worker.onmessage = ({ data }) => {
      this.pending.delete(data.name);
      if (!data.samples) { console.warn('music:', data.name, data.error); return; }
      this.rendered.set(data.name, data);
      if (this.wanted === data.name && this.track?.name !== data.name) this.change();
    };
    for (const n of ['attract', 'table', 'multiball']) this.preload(n);
  }

  preload(name) {
    if (this.rendered.has(name) || this.pending.has(name)) return;
    this.pending.add(name);
    this.worker.postMessage({ name });
  }

  ensureBus() {
    const ctx = this.sfx.ctx;
    if (!ctx) return false;
    if (!this.bus) {
      this.bus = ctx.createGain();
      this.bus.gain.value = LEVEL;
      this.bus.connect(this.sfx.master);
    }
    return true;
  }

  play(name) {
    if (name === this.wanted) return;
    this.wanted = name;
    if (this.rendered.has(name)) this.change();
    else this.preload(name);
  }

  change() {
    if (!this.ensureBus()) { this.wanted = ''; return; }
    const ctx = this.sfx.ctx, now = ctx.currentTime;
    if (this.track) {
      const { node, gain } = this.track;
      gain.gain.cancelScheduledValues(now);
      gain.gain.setValueAtTime(gain.gain.value, now);
      gain.gain.linearRampToValueAtTime(0, now + 0.8);
      node.stop(now + 0.85);
      this.track = null;
    }
    const data = this.rendered.get(this.wanted);
    if (!data) return;
    data.buffer ??= (() => { const b = ctx.createBuffer(1, data.samples.length, data.rate); b.copyToChannel(data.samples, 0); return b; })();
    const node = ctx.createBufferSource(), gain = ctx.createGain();
    node.buffer = data.buffer;
    node.loop = true;
    gain.gain.setValueAtTime(0, now);
    gain.gain.linearRampToValueAtTime(1, now + 0.6);
    node.connect(gain).connect(this.bus);
    node.start(now);
    this.track = { name: this.wanted, node, gain };
  }

  // Dip under a voice line for `secs`, then come back up.
  duck(secs) {
    if (!this.bus) return;
    const g = this.bus.gain, now = this.sfx.ctx.currentTime;
    g.cancelScheduledValues(now);
    g.setValueAtTime(g.value, now);
    g.linearRampToValueAtTime(DUCKED, now + 0.12);
    g.setValueAtTime(DUCKED, now + secs);
    g.linearRampToValueAtTime(LEVEL, now + secs + 0.5);
  }
}

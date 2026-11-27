// Narrator voice lines from assets/voice (made by tools/voices.mjs). Missing
// files are fine: the line is skipped and the display still shows the scene.
// Narration plays during fast gameplay: trim the ends, shorten long dramatic
// pauses to MAX_GAP, and level every line to the same loudness.
const MAX_GAP = 0.32, SILENT = 0.012, TARGET_RMS = 0.11;
function tighten(ctx, buf) {
  const sr = buf.sampleRate, src = buf.getChannelData(0), win = Math.round(sr * 0.01);
  const loud = [];
  for (let i = 0; i < src.length; i += win) {
    let e = 0;
    for (let j = i; j < Math.min(src.length, i + win); j++) e += src[j] * src[j];
    loud.push(Math.sqrt(e / win) > SILENT);
  }
  const first = loud.indexOf(true), last = loud.lastIndexOf(true);
  if (first < 0) return buf;
  const keep = [];
  let gap = 0;
  for (let w = first; w <= last; w++) {
    gap = loud[w] ? 0 : gap + 1;
    if (gap * 0.01 <= MAX_GAP) keep.push(w);
  }
  const out = new Float32Array(keep.length * win + win * 2);
  let o = 0, e = 0;
  for (const w of keep) for (let j = w * win; j < Math.min(src.length, (w + 1) * win); j++) { out[o++] = src[j]; e += src[j] * src[j]; }
  const gain = Math.min(4, TARGET_RMS / Math.sqrt(e / Math.max(1, o) || 1e-9));
  for (let i = 0; i < o; i++) out[i] = Math.max(-1, Math.min(1, out[i] * gain));
  const res = ctx.createBuffer(1, o + win * 2, sr);
  res.copyToChannel(out, 0);
  return res;
}

export class Voice {
  constructor(sfx) {
    this.sfx = sfx;
    this.bufs = new Map();
    this.cur = null;
    this.loading = null;
  }

  // Needs the AudioContext, so it runs after the first tap or key.
  load() {
    if (this.loading || !this.sfx.ctx) return this.loading;
    this.loading = (async () => {
      let ids = [];
      try { ids = Object.keys(await (await fetch('assets/voice/manifest.json')).json()); } catch { return; }
      await Promise.all(ids.map(async (id) => {
        try {
          const data = await (await fetch(`assets/voice/${id}.mp3`)).arrayBuffer();
          this.bufs.set(id, tighten(this.sfx.ctx, await this.sfx.ctx.decodeAudioData(data)));
        } catch { /* skip that line */ }
      }));
      // A line asked for while decoding (the opening narration) plays now if still fresh.
      const w = this.waiting;
      this.waiting = null;
      if (w && performance.now() - w.at < 2500) this.play(w.id, w.pri);
    })();
    return this.loading;
  }

  length(id) {
    return this.bufs.get(id)?.duration ?? 0;
  }

  play(id, pri = 1) {
    const ctx = this.sfx.ctx, buf = this.bufs.get(id);
    if (ctx && !buf && this.loading && !this.bufs.size) { this.waiting = { id, pri, at: performance.now() }; return; }
    if (!ctx || !buf) return;
    if (this.cur && this.cur.end > ctx.currentTime && this.cur.pri >= pri) return;
    try { this.cur?.src.stop(); } catch { /* already ended */ }
    const src = ctx.createBufferSource();
    const g = ctx.createGain();
    g.gain.value = 1.4;
    src.buffer = buf;
    src.connect(g).connect(this.sfx.master);
    src.start();
    this.cur = { src, pri, end: ctx.currentTime + buf.duration };
    this.onSpeak?.(buf.duration);
  }
}

// Renders the soundtrack, the effects and the narrator lines to raw 16-bit mono
// 44.1 kHz files in brick/data/audio/, plus index.txt (name kind gain samples).
// Voice lines get the same trim/gap/level pass as src/voice.js. Needs ffmpeg.
import fs from 'node:fs';
import { execFileSync } from 'node:child_process';
import '../../src/chip.mjs';
import { SFX } from '../../src/sfx-bank.js';

const root = new URL('../../', import.meta.url);
const dir = new URL('brick/data/audio/', root);
fs.mkdirSync(dir, { recursive: true });
const SR = globalThis.Chip.SR;
const index = [];

function write(name, kind, gain, samples) {
  const b = Buffer.alloc(samples.length * 2);
  for (let i = 0; i < samples.length; i++) b.writeInt16LE(Math.round(Math.max(-1, Math.min(1, samples[i])) * 32767), i * 2);
  fs.writeFileSync(new URL(name + '.raw', dir), b);
  index.push(`${name} ${kind} ${gain} ${samples.length}`);
}

for (const n of ['attract', 'table', 'multiball']) {
  const { samples } = globalThis.Chip.render(fs.readFileSync(new URL(`assets/music/${n}.mml`, root), 'utf8'));
  write(n, 'music', 1, samples);
}
for (const [n, { mml, gain }] of Object.entries(SFX)) write(n, 'sfx', gain, globalThis.Chip.render(mml).samples);

// src/voice.js tighten(), on plain arrays.
const MAX_GAP = 0.32, SILENT = 0.012, TARGET_RMS = 0.11;
function tighten(src) {
  const win = Math.round(SR * 0.01), loud = [];
  for (let i = 0; i < src.length; i += win) {
    let e = 0;
    for (let j = i; j < Math.min(src.length, i + win); j++) e += src[j] * src[j];
    loud.push(Math.sqrt(e / win) > SILENT);
  }
  const first = loud.indexOf(true), last = loud.lastIndexOf(true);
  if (first < 0) return src;
  const keep = [];
  let gap = 0;
  for (let w = first; w <= last; w++) { gap = loud[w] ? 0 : gap + 1; if (gap * 0.01 <= MAX_GAP) keep.push(w); }
  const out = new Float32Array(keep.length * win + win * 2);
  let o = 0, e = 0;
  for (const w of keep) for (let j = w * win; j < Math.min(src.length, (w + 1) * win); j++) { out[o++] = src[j]; e += src[j] * src[j]; }
  const gain = Math.min(4, TARGET_RMS / Math.sqrt(e / Math.max(1, o) || 1e-9));
  for (let i = 0; i < o; i++) out[i] = Math.max(-1, Math.min(1, out[i] * gain));
  return out.subarray(0, o + win * 2);
}
const ids = Object.keys(JSON.parse(fs.readFileSync(new URL('assets/voice/manifest.json', root))));
for (const id of ids) {
  const mp3 = new URL(`assets/voice/${id}.mp3`, root);
  if (!fs.existsSync(mp3)) continue;
  const pcm = execFileSync('ffmpeg', ['-v', 'error', '-i', mp3.pathname, '-f', 's16le', '-ac', '1', '-ar', String(SR), '-'], { maxBuffer: 1 << 28 });
  const s = new Float32Array(pcm.length / 2);
  for (let i = 0; i < s.length; i++) s[i] = pcm.readInt16LE(i * 2) / 32768;
  write('v_' + id, 'voice', 1, tighten(s));
}
fs.writeFileSync(new URL('index.txt', dir), index.join('\n') + '\n');
console.log(`${index.length} sounds`);

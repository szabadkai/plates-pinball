// Textures drawn pixel by pixel (no anti-aliasing) at about one texel per
// millimetre, which is roughly one screen pixel, so detail survives the
// posterised palette instead of blurring into flat bands.
import * as THREE from 'three';
import * as T from './table.js';

function rng(seed) {
  return () => ((seed = (seed * 1664525 + 1013904223) >>> 0) / 4294967296);
}

// Greyscale pixel canvas with crisp drawing helpers.
class Pix {
  constructor(w, h, v = 0) {
    this.w = w; this.h = h;
    this.d = new Uint8ClampedArray(w * h).fill(v);
  }
  set(x, y, v) {
    x = Math.round(x); y = Math.round(y);
    if (x >= 0 && y >= 0 && x < this.w && y < this.h) this.d[y * this.w + x] = v;
  }
  rect(x, y, w, h, v) { for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) this.set(x + i, y + j, v); }
  line(x0, y0, x1, y1, v) {
    const n = Math.max(Math.abs(x1 - x0), Math.abs(y1 - y0), 1);
    for (let i = 0; i <= n; i++) this.set(x0 + ((x1 - x0) * i) / n, y0 + ((y1 - y0) * i) / n, v);
  }
  circle(cx, cy, r, v) {
    const n = Math.ceil(r * 7);
    for (let i = 0; i < n; i++) { const a = (i / n) * Math.PI * 2; this.set(cx + Math.cos(a) * r, cy + Math.sin(a) * r, v); }
  }
  texture(repeat = false) {
    const c = document.createElement('canvas');
    c.width = this.w; c.height = this.h;
    const g = c.getContext('2d');
    const img = g.createImageData(this.w, this.h);
    for (let i = 0; i < this.d.length; i++) { const v = this.d[i]; img.data.set([v, v, v, 255], i * 4); }
    g.putImageData(img, 0, 0);
    const t = new THREE.CanvasTexture(c);
    t.colorSpace = THREE.SRGBColorSpace;
    t.magFilter = THREE.NearestFilter;
    t.minFilter = THREE.NearestMipmapNearestFilter;
    if (repeat) t.wrapS = t.wrapT = THREE.RepeatWrapping;
    return t;
  }
}

// 3x3 glyph strokes for the engraved border, loosely after Reformed Egyptian
// characters: abstract hooks and bars, not real text.
const GLYPHS = ['111|010|011', '101|111|001', '110|011|010', '011|110|111', '100|111|101', '111|001|011', '010|111|100', '101|010|111'].map((g) => g.split('|'));

// Playfield: dark flagstones, an engraved glyph border, the journey map, roots
// from the tree, the great deep at the bottom and rings around the toys.
export function floorTexture() {
  const p = new Pix(T.W, T.L, 60);
  const X = (x) => x, Y = (y) => T.L - y;
  const r = rng(7);
  const SLAB = [76, 82, 88], JOINT = 44, ENGRAVE = 150, BRIGHT = 215, INLAY = 185;

  // Flagstones: staggered slabs, 1 px joints, a few chips.
  for (let gy = 0; gy < T.L; gy += 46) {
    const off = (gy / 46) % 2 ? 31 : 0;
    for (let gx = -off; gx < T.W; gx += 62) {
      p.rect(X(gx) + 1, Y(gy + 46) + 1, 61, 45, SLAB[Math.floor(r() * 3)]);
      for (let k = 0; k < 3; k++) p.set(X(gx + 4 + r() * 54), Y(gy + 4 + r() * 38), JOINT);
    }
  }
  for (let gy = 0; gy < T.L; gy += 46) {
    p.line(0, Y(gy), p.w, Y(gy), JOINT);
    const off = (gy / 46) % 2 ? 31 : 0;
    for (let gx = -off; gx < T.W; gx += 62) p.line(X(gx), Y(gy), X(gx), Y(gy + 46), JOINT);
  }

  // Engraved glyph border inside the outer walls and around the arch.
  const border = [];
  for (let y = 160; y < 790; y += 2) border.push([20, y]);
  for (let i = 0; i <= 240; i++) {
    const a = Math.PI - (i / 240) * Math.PI;
    border.push([256 + 234 * Math.cos(a), 790 + 218 * Math.sin(a)]);
  }
  for (let y = 790; y > 420; y -= 2) border.push([450, y]);
  let gi = 0, acc = 0;
  for (let i = 1; i < border.length; i++) {
    const [x0, y0] = border[i - 1], [x1, y1] = border[i];
    acc += Math.hypot(x1 - x0, y1 - y0);
    if (acc < 6) continue;
    acc = 0;
    const g = GLYPHS[gi++ % GLYPHS.length];
    for (let a = 0; a < 3; a++) for (let b = 0; b < 3; b++) if (g[a][b] === '1') p.set(X(x1) - 1 + b, Y(y1) - 1 + a, INLAY);
  }

  // Journey trail: dashes from Jerusalem (flippers) to the tree.
  const trail = [[234, 200], [200, 260], [150, 330], [180, 420], [270, 450], [320, 520], [260, 575], [170, 600], [234, 760], [234, 800]];
  let dash = 0;
  for (let i = 1; i < trail.length; i++) {
    const [x0, y0] = trail[i - 1], [x1, y1] = trail[i];
    const len = Math.hypot(x1 - x0, y1 - y0);
    for (let s = 0; s < len; s++) {
      dash++;
      if (dash % 10 < 6) p.rect(X(x0 + ((x1 - x0) * s) / len) - 1, Y(y0 + ((y1 - y0) * s) / len) - 1, 2, 2, BRIGHT);
    }
  }

  // Mountains.
  for (const [x, y, s] of [[120, 420, 1], [150, 405, 0.7], [330, 300, 0.8], [360, 290, 1.1], [300, 460, 0.6]]) {
    p.line(X(x - 28 * s), Y(y), X(x), Y(y + 32 * s), ENGRAVE);
    p.line(X(x), Y(y + 32 * s), X(x + 28 * s), Y(y), ENGRAVE);
    p.line(X(x - 9 * s), Y(y + 22 * s), X(x), Y(y + 15 * s), ENGRAVE);
    p.line(X(x), Y(y + 15 * s), X(x + 9 * s), Y(y + 22 * s), ENGRAVE);
  }

  // Liahona compass rose with a ring of ticks; lit half and shaded half per point.
  const cx = 330, cy = 390;
  for (let i = 0; i < 8; i++) {
    const a = (i * Math.PI) / 4, len = i % 2 ? 20 : 40;
    for (let t = 0; t <= len; t++) {
      const w = Math.max(0, 6 * (1 - t / len));
      for (let k = -w; k <= w; k += 0.5) p.set(X(cx + Math.cos(a) * t - Math.sin(a) * k), Y(cy + Math.sin(a) * t + Math.cos(a) * k), k < 0 ? BRIGHT : ENGRAVE);
    }
  }
  p.circle(X(cx), Y(cy), 28, ENGRAVE);
  for (let i = 0; i < 32; i++) { const a = (i / 32) * Math.PI * 2; p.line(X(cx + Math.cos(a) * 31), Y(cy + Math.sin(a) * 31), X(cx + Math.cos(a) * 34), Y(cy + Math.sin(a) * 34), ENGRAVE); }

  // Roots of the tree reaching down from the scoop toward the bumpers.
  for (let k = 0; k < 7; k++) {
    let x = 234 + (k - 3) * 6, y = 800, a = -Math.PI / 2 + (k - 3) * 0.32;
    for (let s = 0; s < 70 + r() * 40; s++) {
      a += (r() - 0.5) * 0.25;
      x += Math.cos(a) * 1.2; y += Math.sin(a) * 1.2;
      p.set(X(x), Y(y), ENGRAVE);
      if (s % 25 === 24) { const b = a + (r() < 0.5 ? 0.7 : -0.7); for (let q = 0; q < 12; q++) p.set(X(x + Math.cos(b) * q), Y(y + Math.sin(b) * q), ENGRAVE); }
    }
  }

  // Rings around the bumpers and the scoop.
  for (const b of T.bumpers) { p.circle(X(b.c[0]), Y(b.c[1]), 30, ENGRAVE); p.circle(X(b.c[0]), Y(b.c[1]), 34, INLAY); }
  p.circle(X(T.scoop.c[0]), Y(T.scoop.c[1]), 22, INLAY);

  // The great deep: wave crests between the flippers and the slings.
  for (let row = 0; row < 4; row++) {
    const y0 = 175 + row * 14;
    for (let x = 100; x < 370; x++) {
      const ph = ((x + row * 9) % 28) / 28;
      const y = y0 + (ph < 0.5 ? ph * 10 : (1 - ph) * 10) - (ph > 0.4 && ph < 0.5 ? 3 : 0);
      p.set(X(x), Y(y), row === 0 ? BRIGHT : ENGRAVE);
    }
  }

  // River under the bumpers.
  for (let k = 0; k < 3; k++)
    for (let x = 14; x <= 454; x++) p.set(X(x), Y(650 + k * 8 + Math.round(Math.sin(x * 0.06 + k) * 4) + (x - 234) * 0.08), k === 1 ? INLAY : ENGRAVE);

  // Title engraved above the waves (3x5 letters).
  const FONT = { T: '111|010|010|010|010', H: '101|101|111|101|101', E: '111|100|110|100|111', R: '110|101|110|101|101', W: '101|101|101|111|101', A: '010|101|111|101|101', N: '101|111|111|111|101', D: '110|101|101|101|110', S: '011|100|010|001|110', ' ': '000|000|000|000|000' };
  const title = 'THE THREE WANDERERS';
  let tx = X(234) - title.length * 2;
  for (const ch of title) {
    const g = FONT[ch].split('|');
    for (let a = 0; a < 5; a++) for (let b = 0; b < 3; b++) if (g[a][b] === '1') p.set(tx + b, Y(258) + a, INLAY);
    tx += 4;
  }

  // Lane arrows engraved in the in- and outlanes.
  for (const lx of [31, 73, 395, 437])
    for (let k = 0; k < 2; k++) {
      const y = 290 - k * 16;
      for (let i = -4; i <= 4; i++) p.set(X(lx + i), Y(y - Math.abs(i)), ENGRAVE);
    }
  return p.texture();
}

// Stone blocks: 16x8 mm bricks with a lit top edge and a shaded bottom edge.
export function stoneTexture() {
  const p = new Pix(64, 32, 60);
  const r = rng(3);
  for (let row = 0; row < 4; row++) {
    const off = row % 2 ? 8 : 0;
    for (let bx = -off; bx < 64; bx += 16) {
      const v = 150 + Math.floor(r() * 3) * 14;
      p.rect(bx + 1, row * 8 + 1, 15, 7, v);
      p.rect(bx + 1, row * 8 + 1, 15, 1, v + 45);
      p.rect(bx + 1, row * 8 + 7, 15, 1, v - 45);
      if (r() < 0.5) p.set(bx + 3 + Math.floor(r() * 10), row * 8 + 3 + Math.floor(r() * 3), v - 40);
    }
  }
  return p.texture(true);
}

export function windowTexture() {
  const p = new Pix(32, 32, 0);
  const r = rng(11);
  for (let y = 2; y < 32; y += 6)
    for (let x = 2; x < 32; x += 5) p.rect(x, y, 2, 3, r() < 0.45 ? 255 : 30);
  return p.texture(true);
}

// Planks: 8 mm boards with dark seams, grain streaks and nail heads.
export function woodTexture() {
  const p = new Pix(64, 64, 120);
  const r = rng(5);
  for (let y = 0; y < 64; y += 8) {
    const v = 110 + Math.floor(r() * 3) * 16;
    p.rect(0, y, 64, 8, v);
    p.rect(0, y, 64, 1, 40);
    p.rect(0, y + 1, 64, 1, v + 30);
    for (let k = 0; k < 4; k++) p.rect(Math.floor(r() * 56), y + 3 + Math.floor(r() * 4), 6 + Math.floor(r() * 12), 1, v - 28);
    const seam = Math.floor(r() * 64);
    p.rect(seam, y, 1, 8, 40);
    p.set((seam + 3) % 64, y + 4, 200);
  }
  return p.texture(true);
}

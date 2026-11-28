// Progress plates for the side margins on wide screens (the same design as the
// Brick build's brick/src/plates.cpp): two engraved golden plates with backglass
// lamps for the game's progress and "the record", a glyph field that engraves itself
// as the score grows. Drawn in palette tones at 96x384 and scaled up crisply.
import { FONT } from './dmd.js';

const W = 96, H = 384;
// 3x3 glyph strokes, as the playfield border in src/textures.js.
const GLYPHS = ['111010011', '101111001', '110011010', '011110111', '100111101', '111001011', '010111100', '101010111'];
const GOLD = ['#0b0805', '#3a2914', '#60441c', '#a07430', '#dcaa4c', '#fff0b0'];
const RECORD_STEP = 10000; // points per engraved glyph
const hexRgb = (h) => { const n = parseInt(h.slice(1), 16); return [(n >> 16) & 255, (n >> 8) & 255, n & 255]; };

export class Plates {
  constructor(left, right) {
    this.canvases = [left, right];
    for (const c of this.canvases) { c.width = W; c.height = H; }
    this.ctx = this.canvases.map((c) => c.getContext('2d'));
    this.img = this.ctx.map((g) => g.createImageData(W, H));
    this.buf = [new Uint8Array(W * H), new Uint8Array(W * H)];
    this.prev = [new Uint8Array(W * H), new Uint8Array(W * H)];
    this.t = 0;
    this.flashes = new Map();
    this.was = new Map();
    this.recordScore = 0;
    this.lastGlyphs = 0;
    this.stylusT = -1;
    this.ramp = null;
    this.wandererPx = null; // gold tone per pixel of the wanderer sprite, -1 transparent
  }

  setRamp(ramp) {
    this.ramp = ramp.map(hexRgb);
    this.dirty = true;
  }

  // Wanderer sprite pixels mapped to gold tones once it has loaded.
  setWanderer(img) {
    const c = document.createElement('canvas');
    c.width = img.naturalWidth; c.height = img.naturalHeight;
    const g = c.getContext('2d');
    g.drawImage(img, 0, 0);
    const d = g.getImageData(0, 0, c.width, c.height).data;
    const gold = GOLD.map(hexRgb);
    const px = new Int8Array(c.width * c.height).fill(-1);
    for (let i = 0; i < px.length; i++) {
      if (d[i * 4 + 3] < 128) continue;
      let best = 0, bd = Infinity;
      gold.forEach(([r, gg, b], k) => { const dd = (r - d[i * 4]) ** 2 + (gg - d[i * 4 + 1]) ** 2 + (b - d[i * 4 + 2]) ** 2; if (dd < bd) { bd = dd; best = k; } });
      px[i] = best;
    }
    this.wandererPx = { w: c.width, h: c.height, px };
  }

  px(x, y, tone) { if (x >= 0 && y >= 0 && x < W && y < H) this.b[y * W + x] = tone; }
  at(x, y) { return x >= 0 && y >= 0 && x < W && y < H ? this.b[y * W + x] : 0; }

  frame() {
    for (let y = 0; y < H; y++)
      for (let x = 0; x < W; x++) {
        const d = Math.min(x, y, W - 1 - x, H - 1 - y);
        let tone = d === 0 ? 0 : d === 1 ? 4 : d === 2 ? 3 : d === 3 ? 2 : d === 10 ? 0 : d === 11 ? 2 : 1;
        if (d > 11 && (y * 37) % 23 === 0 && (x * 7 + y) % 4 !== 0) tone = 2; // brushed streaks
        this.b[y * W + x] = tone;
      }
    let k = this.side * 5;
    for (let x = 12; x + 3 < W - 11; x += 5) { this.glyph(x, 5, k++, 0, 2); this.glyph(x, H - 8, k++, 0, 2); }
    for (let y = 12; y + 3 < H - 11; y += 5) { this.glyph(5, y, k++, 0, 2); this.glyph(W - 8, y, k++, 0, 2); }
    for (const [rx, ry] of [[7, 7], [W - 8, 7], [7, H - 8], [W - 8, H - 8]])
      for (let dy = -2; dy <= 2; dy++)
        for (let dx = -2; dx <= 2; dx++) {
          const d2 = dx * dx + dy * dy;
          if (d2 > 5) continue;
          this.px(rx + dx, ry + dy, d2 === 0 ? 5 : (dx < 0 || dy < 0) && d2 <= 2 ? 4 : d2 <= 2 ? 3 : 0);
        }
  }

  glyph(x, y, k, tone, shade) {
    const g = GLYPHS[(Math.imul(k, 2654435761) >>> 7) % 8];
    for (let r = 0; r < 3; r++)
      for (let c = 0; c < 3; c++)
        if (g[r * 3 + c] === '1') {
          if (shade >= 0 && !(r < 2 && g[(r + 1) * 3 + c] === '1')) this.px(x + c, y + r + 1, shade);
          this.px(x + c, y + r, tone);
        }
  }

  text(s, x, y, tone, scale = 1) {
    for (const ch of s) {
      const gl = FONT[ch];
      if (gl)
        for (let r = 0; r < 7; r++)
          for (let c = 0; c < 5; c++)
            if (gl[r][c] === '#')
              for (let sy = 0; sy < scale; sy++) for (let sx = 0; sx < scale; sx++) this.px(x + c * scale + sx, y + r * scale + sy, tone);
      x += 6 * scale;
    }
  }

  textW(s, scale = 1) { return s.length * 6 * scale - scale; }
  textCx(s, y, tone, scale = 1) { this.text(s, Math.floor((W - this.textW(s, scale)) / 2), y, tone, scale); }
  // Cut into the plate: a dark groove with the lit lower edge.
  engraved(s, y) {
    const x = Math.floor((W - this.textW(s)) / 2);
    this.text(s, x, y + 1, 2);
    this.text(s, x, y, 0);
  }

  // A lamp's look this frame: its state, a flash when it comes on, the light-show
  // sweep, and the attract chase between games.
  lampState(on, y) {
    const k = this.lampIx++, t = this.t, g = this.g;
    if (on && !this.was.get(k)) this.flashes.set(k, t);
    this.was.set(k, on);
    let lit = on;
    const f = this.flashes.get(k);
    if (on && f !== undefined && t - f < 0.8) lit = ((t - f) * 10) % 2 < 1;
    if (g.show > 0) lit = lit || Math.abs(y - (H + 60 - ((t * 700) % (H + 120)))) < 22;
    if (g.state === 'attract' || g.state === 'over') lit = lit || (k + Math.floor(t * 9)) % 6 === 0;
    return lit;
  }

  lamp(cx, cy, r, lit, diamond = false) {
    for (let dy = -r - 1; dy <= r + 1; dy++)
      for (let dx = -r - 1; dx <= r + 1; dx++) {
        const d = diamond ? Math.abs(dx) + Math.abs(dy) * 0.85 : Math.hypot(dx, dy);
        if (d <= r - 1) this.px(cx + dx, cy + dy, lit ? (d <= r * 0.45 && dx <= 0 && dy <= 0 ? 5 : 4) : dx === Math.trunc(-r / 2) && dy === Math.trunc(-r / 2) ? 3 : 2);
        else if (d <= r) this.px(cx + dx, cy + dy, lit ? 3 : 0);
        else if (lit && d <= r + 1 && this.at(cx + dx, cy + dy) < 2) this.px(cx + dx, cy + dy, 2);
      }
  }

  labelLamp(label, y, on) {
    const lit = this.lampState(on, y);
    this.lamp(17, y + 3, 4, lit);
    if (lit) this.text(label, 24, y, 4);
    else { this.text(label, 24, y + 1, 2); this.text(label, 24, y, 0); }
  }

  pic(p, x, y, lit) {
    for (let j = 0; j < p.h; j++)
      for (let i = 0; i < p.w; i++) {
        const v = p.px[j * p.w + i];
        if (v <= 0) continue;
        this.px(x + i, y + j, lit ? (v > 0.8 ? 5 : v > 0.5 ? 4 : 3) : v > 0.6 ? 2 : 0);
      }
  }

  wanderer(x, y, lit) {
    const s = this.wandererPx;
    if (!s) return;
    if (lit) // stepped lantern glow behind a found wanderer, as on the playfield sprite
      for (let j = -2; j < s.h + 1; j++)
        for (let i = -1; i < s.w + 1; i++) {
          const e = Math.hypot((i + 0.5 - s.w / 2) / (s.w / 2 + 1), (j + 0.5 - s.h * 0.5) / (s.h * 0.55));
          if (e < 1 && this.at(x + i, y + j) <= 2) this.px(x + i, y + j, e < 0.55 ? 3 : e < 0.8 ? 2 : this.at(x + i, y + j));
        }
    for (let j = 0; j < s.h; j++)
      for (let i = 0; i < s.w; i++) {
        const k = s.px[j * s.w + i];
        if (k < 0) continue;
        if (lit) this.px(x + i, y + j, k);
        else {
          if (this.at(x + i, y + j + 1) === 1) this.px(x + i, y + j + 1, 2);
          this.px(x + i, y + j, k >= 4 ? 2 : 0); // engraved figure; the lantern keeps a faint gleam
        }
      }
  }

  drawLeft(pics) {
    const g = this.g, t = this.t, play = g.state === 'play';
    this.frame();
    this.engraved('WANDERERS', 15);
    for (let i = 0; i < 3; i++) this.wanderer(10 + i * 26, 26, this.lampState(g.found > i || g.multiball, 40));

    this.engraved('STONES', 64);
    for (let y = 75; y < 130; y++) this.px(48 + Math.round(Math.sin(y * 0.55) * 1.5), y, 0); // the great deep
    for (let i = 0; i < 8; i++) {
      const col = i < 4 ? 0 : 1, row = i % 4, cy = 80 + (3 - row) * 14;
      this.lamp(col ? 62 : 34, cy, 5, this.lampState(g.stones[i], cy), true);
    }

    this.engraved('JOURNEYS', 140);
    const journey = (id) => {
      const running = g.mode?.id === id;
      const done = id === 'bountiful' ? g.journeysDone.size >= 3 : g.journeysDone.has(id);
      return running ? Math.sin(t * 9) > 0 : done;
    };
    this.labelLamp('LIAHONA', 150, journey('liahona'));
    this.labelLamp('IRON ROD', 163, journey('rod'));
    this.labelLamp('STORM', 176, journey('storm'));
    this.labelLamp('BOUNTIFUL', 189, journey('bountiful'));
    const treeLit = play && g.modeReady && !g.mode;
    this.labelLamp('SEEK TREE', 206, treeLit && Math.sin(t * 6) > 0);

    const pp = (name, y, lit) => { const p = pics?.[name]; if (p) this.pic(p, Math.floor((W - p.w) / 2), y, this.lampState(lit, y + 16)); };
    pp('tree', 224, treeLit || g.flash.scoop > 0);
    pp('wave', 268, g.flash.stones > 0);
    pp('plates', 312, g.state === 'over' || g.state === 'initials');
    for (let r = 0; r < 3; r++) for (let c = 0; c < 13; c++) this.glyph(16 + c * 5, 344 + r * 7, 900 + r * 13 + c, 0, 2);
  }

  drawRight() {
    const g = this.g, t = this.t, play = g.state === 'play';
    this.frame();
    this.engraved('BALL', 15);
    for (let n = 1; n <= 3; n++) {
      const x = 21 + (n - 1) * 22, lit = this.lampState(play && g.ball === n, 33);
      if (lit) { this.text(String(n), x + 1, 27, 3, 2); this.text(String(n), x, 26, 5, 2); }
      else { this.text(String(n), x, 27, 2, 2); this.text(String(n), x, 26, 0, 2); }
    }
    if (this.lampState(g.extraBalls > 0, 49)) this.textCx('SHOOT AGAIN', 46, 4);
    else { this.textCx('SHOOT AGAIN', 47, 2); this.textCx('SHOOT AGAIN', 46, 0); }

    this.engraved('BONUS', 62);
    for (let n = 2; n <= 6; n++) {
      const x = 13 + (n - 2) * 15, s = `${n}X`;
      if (this.lampState(play && g.bonusX >= n, 77)) this.text(s, x, 74, 4);
      else { this.text(s, x, 75, 2); this.text(s, x, 74, 0); }
    }

    this.engraved('PATHS', 90);
    for (let i = 0; i < 3; i++) this.lamp(32 + i * 16, 104, 4, this.lampState(play && !!g.lanes?.[i], 104));
    this.labelLamp('KICKBACK', 116, play && g.kickback);
    this.labelLamp('BALL SAVE', 129, play && g.saveTimer > 0 && (g.saveTimer > 3 || Math.sin(t * 12) > 0));
    this.labelLamp('MULTIBALL', 142, play && g.multiball && Math.sin(t * 7) > -0.3);
    this.labelLamp('SKILL SHOT', 155, play && g.time < g.skillUntil && Math.sin(t * 10) > 0);

    // The record: one glyph per RECORD_STEP points, a stylus flash on the newest,
    // gilded on the second pass round the plate, sealed (pulsing) at game over.
    this.engraved('THE RECORD', 174);
    if (g.state !== 'attract') this.recordScore = g.score;
    const cols = 15, rows = 37, cap = cols * rows;
    const glyphs = Math.min(Math.floor(this.recordScore / RECORD_STEP), cap * 2);
    if (glyphs > this.lastGlyphs) this.stylusT = t;
    if (glyphs < this.lastGlyphs) this.stylusT = -1;
    this.lastGlyphs = glyphs;
    const sealed = g.state === 'over' || g.state === 'initials';
    const band = H + 60 - ((t * 700) % (H + 120));
    for (let i = 0; i < Math.min(glyphs, cap); i++) {
      const x = 11 + (i % cols) * 5, y = 186 + Math.floor(i / cols) * 5;
      const gilded = i < glyphs - cap;
      let tone = gilded ? 3 : 0, shade = gilded ? 1 : 2;
      if (sealed && Math.sin(t * 2.5 - y * 0.03) > 0.5) { tone = gilded ? 5 : 3; shade = 1; }
      if (g.show > 0 && Math.abs(y - band) < 18) { tone = 4; shade = 1; }
      if (i === (glyphs - 1) % cap && this.stylusT >= 0 && t - this.stylusT < 0.35) { tone = 5; shade = 3; }
      this.glyph(x, y, i, tone, shade);
    }
  }

  update(dt, game, pics) {
    if (!this.ramp) return;
    this.g = game;
    this.t += dt;
    this.lampIx = 0;
    this.side = 0; this.b = this.buf[0]; this.drawLeft(pics);
    this.side = 1; this.b = this.buf[1]; this.drawRight();
    for (let s = 0; s < 2; s++) {
      const b = this.buf[s], p = this.prev[s];
      let same = !this.dirty;
      for (let i = 0; same && i < b.length; i++) same = b[i] === p[i];
      if (same) continue;
      p.set(b);
      const d = this.img[s].data;
      for (let i = 0; i < b.length; i++) { const c = this.ramp[b[i]]; d[i * 4] = c[0]; d[i * 4 + 1] = c[1]; d[i * 4 + 2] = c[2]; d[i * 4 + 3] = 255; }
      this.ctx[s].putImageData(this.img[s], 0, 0);
    }
    this.dirty = false;
  }
}

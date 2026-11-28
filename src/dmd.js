// 128x32 dot-matrix display drawn as round dots on its own canvas.
const GLYPHS = {
  A: '.###.|#...#|#...#|#####|#...#|#...#|#...#', B: '####.|#...#|#...#|####.|#...#|#...#|####.',
  C: '.###.|#...#|#....|#....|#....|#...#|.###.', D: '####.|#...#|#...#|#...#|#...#|#...#|####.',
  E: '#####|#....|#....|####.|#....|#....|#####', F: '#####|#....|#....|####.|#....|#....|#....',
  G: '.###.|#...#|#....|#.###|#...#|#...#|.####', H: '#...#|#...#|#...#|#####|#...#|#...#|#...#',
  I: '.###.|..#..|..#..|..#..|..#..|..#..|.###.', J: '..###|...#.|...#.|...#.|...#.|#..#.|.##..',
  K: '#...#|#..#.|#.#..|##...|#.#..|#..#.|#...#', L: '#....|#....|#....|#....|#....|#....|#####',
  M: '#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#', N: '#...#|#...#|##..#|#.#.#|#..##|#...#|#...#',
  O: '.###.|#...#|#...#|#...#|#...#|#...#|.###.', P: '####.|#...#|#...#|####.|#....|#....|#....',
  Q: '.###.|#...#|#...#|#...#|#.#.#|#..#.|.##.#', R: '####.|#...#|#...#|####.|#.#..|#..#.|#...#',
  S: '.####|#....|#....|.###.|....#|....#|####.', T: '#####|..#..|..#..|..#..|..#..|..#..|..#..',
  U: '#...#|#...#|#...#|#...#|#...#|#...#|.###.', V: '#...#|#...#|#...#|#...#|#...#|.#.#.|..#..',
  W: '#...#|#...#|#...#|#.#.#|#.#.#|#.#.#|.#.#.', X: '#...#|#...#|.#.#.|..#..|.#.#.|#...#|#...#',
  Y: '#...#|#...#|.#.#.|..#..|..#..|..#..|..#..', Z: '#####|....#|...#.|..#..|.#...|#....|#####',
  0: '.###.|#...#|#..##|#.#.#|##..#|#...#|.###.', 1: '..#..|.##..|..#..|..#..|..#..|..#..|.###.',
  2: '.###.|#...#|....#|...#.|..#..|.#...|#####', 3: '#####|...#.|..#..|...#.|....#|#...#|.###.',
  4: '...#.|..##.|.#.#.|#..#.|#####|...#.|...#.', 5: '#####|#....|####.|....#|....#|#...#|.###.',
  6: '..##.|.#...|#....|####.|#...#|#...#|.###.', 7: '#####|....#|...#.|..#..|.#...|.#...|.#...',
  8: '.###.|#...#|#...#|.###.|#...#|#...#|.###.', 9: '.###.|#...#|#...#|.####|....#|...#.|.##..',
  ',': '.....|.....|.....|.....|.....|..#..|.#...', '.': '.....|.....|.....|.....|.....|.....|..#..',
  '!': '..#..|..#..|..#..|..#..|..#..|.....|..#..', '-': '.....|.....|.....|.###.|.....|.....|.....',
  ':': '.....|..#..|.....|.....|.....|..#..|.....', "'": '..#..|..#..|.....|.....|.....|.....|.....',
  '?': '.###.|#...#|....#|...#.|..#..|.....|..#..', '/': '....#|....#|...#.|..#..|.#...|#....|#....',
  ' ': '.....|.....|.....|.....|.....|.....|.....',
};
export const FONT = {};
for (const [k, v] of Object.entries(GLYPHS)) FONT[k] = v.split('|');

export class DMD {
  constructor(canvas) {
    this.canvas = canvas;
    this.g = canvas.getContext('2d');
    this.buf = new Float32Array(128 * 32);
    this.queue = [];
    this.msg = null;
    this.t = 0;
    this.color = [242, 196, 90];
  }

  clear() {
    this.queue = [];
    this.msg = null;
  }

  setColor(hex) {
    const n = parseInt(hex.slice(1), 16);
    this.color = [(n >> 16) & 255, (n >> 8) & 255, n & 255];
    this.sprites = null;
  }

  // A scene: optional picture (by name, from loadPictures) sliding in on the left,
  // text typed out beside it. A new one replaces the current one.
  message(top, bottom = '', dur = 1.5, style = '', pic = null) {
    this.queue = [{ top, bottom, dur, style, pic }];
    if (this.msg && this.msg.age > 0.5) this.msg = null;
  }

  text(str, x, y, scale = 1, v = 1) {
    for (const ch of str.toUpperCase()) {
      const gl = FONT[ch] || FONT['?'];
      for (let r = 0; r < 7; r++)
        for (let c = 0; c < 5; c++)
          if (gl[r][c] === '#')
            for (let sy = 0; sy < scale; sy++)
              for (let sx = 0; sx < scale; sx++) this.set(x + c * scale + sx, y + r * scale + sy, v);
      x += 6 * scale;
    }
  }

  set(x, y, v) {
    if (x < 0 || y < 0 || x >= 128 || y >= 32) return;
    this.buf[y * 128 + x] = v;
  }

  blit(pic, x0, y0, v = 1, fx = null) {
    for (let y = 0; y < pic.h; y++)
      for (let x = 0; x < pic.w; x++) {
        let k = pic.px[y * pic.w + x];
        if (fx && k > 0) k = fx(x, y, k);
        if (k > 0) this.set(x0 + x, y0 + y, k * v);
      }
  }

  // Small per-picture animations so the big moments move.
  picFx(name, age) {
    const f = Math.floor(age * 8);
    if (name === 'three') {
      // The wanderers appear one after another.
      const shown = Math.floor((age - 0.15) / 0.35);
      const each = this.pics.three.w / 3;
      return (x, y, k) => (Math.floor(x / each) <= shown ? k : 0);
    }
    if (name === 'tree') return (x, y, k) => (k === 1 && (x * 7 + y * 3 + f) % 5 === 0 ? 0.65 : k); // fruit twinkles
    if (name === 'building') return (x, y, k) => (k === 1 && (x * 13 + y * 5 + Math.floor(age * 3)) % 7 === 0 ? 0.35 : k); // windows go dark and light
    if (name === 'wave') return (x, y, k) => (k >= 0.65 && (x + y + f) % 6 === 0 ? 1 : k); // foam glints
    if (name === 'wanderer') return (x, y, k) => (k === 1 && f % 4 === 0 ? 0.85 : k); // lantern flicker
    return null;
  }

  // Text centred between x0 and x1, cut to the first n characters (typing).
  textIn(str, x0, x1, y, scale, n = Infinity) {
    const w = str.length * 6 * scale - scale;
    const room = x1 - x0;
    if (w > room) {
      // Too long for the space beside the picture: scroll it through that space.
      const off = Math.floor((this.t * 30) % (w + room));
      const save = this.buf.slice();
      this.text(str, x1 - off, y, scale);
      for (let yy = y; yy < y + 7 * scale; yy++) for (let xx = 0; xx < x0; xx++) this.buf[yy * 128 + xx] = save[yy * 128 + xx];
      return;
    }
    this.text(str.slice(0, Math.max(0, n)), x0 + Math.floor((room - w) / 2), y, scale);
  }

  sceneWithPic(m) {
    const pic = this.pics?.[m.pic];
    if (!pic) return false;
    const slide = Math.min(1, m.age / 0.3);
    const px = Math.round(-pic.w + (pic.w + 2) * (1 - (1 - slide) ** 2));
    const bob = m.pic === 'wave' ? Math.round(Math.sin(m.age * 5)) : 0;
    this.blit(pic, px, Math.floor((32 - pic.h) / 2) + bob, 1, this.picFx(m.pic, m.age));
    const x0 = pic.w + 5, room = 128 - x0;
    const n = Math.floor((m.age - 0.25) * 30);
    const top = m.top.toUpperCase(), bottom = (m.bottom || '').toUpperCase();
    const bigBottom = bottom && bottom.length * 12 - 2 <= room;
    const bigTop = !bottom && top.length * 12 - 2 <= room;
    if (!bottom) this.textIn(top, x0, 128, bigTop ? 9 : 12, bigTop ? 2 : 1, n);
    else {
      this.textIn(top, x0, 128, bigBottom ? 2 : 6, 1, n);
      this.textIn(bottom, x0, 128, bigBottom ? 13 : 18, bigBottom ? 2 : 1, n - top.length);
    }
    return true;
  }

  centred(str, y, scale = 1, v = 1) {
    const w = str.length * 6 * scale - scale;
    if (w > 128) {
      // Too wide: scroll it.
      const off = Math.floor((this.t * 40) % (w + 128));
      this.text(str, 128 - off, y, scale, v);
    } else this.text(str, Math.floor((128 - w) / 2), y, scale, v);
  }

  update(dt, game) {
    this.t += dt;
    this.buf.fill(0);
    if (this.msg) {
      this.msg.age += dt;
      if (this.msg.age > this.msg.dur) this.msg = null;
    }
    if (!this.msg && this.queue.length) this.msg = { ...this.queue.shift(), age: 0 };
    const m = this.msg;
    if (this.paused) {
      this.centred('PAUSED', 3, 2);
      if (Math.floor(this.t * 2) % 2 === 0) this.centred('TAP TO PLAY', 21, 1, 0.55);
    } else if (game.state === 'initials') {
      this.initials(game);
    } else if (m) {
      const on = m.style !== 'flash' || m.age > 0.7 || Math.floor(m.age * 10) % 2 === 0;
      if (m.pic && this.sceneWithPic(m)) { /* drawn */ }
      else if (on) {
        if (!m.bottom && m.top.length <= 10) this.centred(m.top, 9, 2);
        else if (!m.bottom) this.centred(m.top, 12);
        else if (m.bottom.length <= 10 && m.top.length <= 21) {
          this.centred(m.top, 1);
          this.centred(m.bottom, 12, 2, 1);
        } else {
          this.centred(m.top, 6);
          this.centred(m.bottom, 19);
        }
      }
      if (m.style === 'flash' && m.age < 0.7) for (let x = 0; x < 128; x += 2) { this.set(x, 0, 0.5); this.set(x + 1, 31, 0.5); }
    } else if (game.state === 'play') {
      this.text(`BALL ${game.ball}`, 1, 1, 1, 0.55);
      // Goals take turns in the corner; a running journey keeps it to itself.
      const goals = game.mode ? [`${game.mode.name} ${Math.ceil(game.mode.t)}`] : [
        ...(game.modeReady ? ['TREE LIT'] : []),
        `STONES ${game.stones.filter(Boolean).length}/8`,
        `WANDERER ${game.found}/3`,
        game.journeysDone?.size >= 3 ? 'BOUNTIFUL' : `JOURNEY ${game.journeysDone?.size ?? 0}/3`,
      ];
      const s = goals[Math.floor(this.t / 2.5) % goals.length];
      this.text(s, 128 - s.length * 6, 1, 1, game.mode || s === 'TREE LIT' ? 1 : 0.55);
      if (game.extraBalls) this.text('+', 37, 1, 1, Math.floor(this.t * 3) % 2 ? 1 : 0.55);
      this.centred(game.score.toLocaleString('en-US'), 13, 2);
    } else {
      const phase = Math.floor(this.t / 3) % 4;
      if (phase === 0 && this.pics?.wanderer) this.sceneWithPic({ pic: 'wanderer', top: 'THE THREE', bottom: 'WANDERERS', age: (this.t % 3) + 1 });
      else if (phase === 0) { this.centred('THE THREE', 3, 1); this.centred('WANDERERS', 13, 2); }
      else if (phase === 1) { this.centred(game.state === 'over' ? 'GAME OVER' : 'PRESS START', 6); this.centred('TAP OR SPACE', 19, 1, 0.55); }
      else if (phase === 2 || !game.highs?.length) {
        this.centred(game.highs?.length ? `HIGH SCORE  ${game.highs[0].name}` : 'HIGH SCORE', 3);
        this.centred(game.high.toLocaleString('en-US'), 13, 2);
      } else {
        // The rest of the table, four rows.
        game.highs.slice(1, 5).forEach((h, i) => {
          this.text(`${i + 2} ${h.name.padEnd(3)}`, 2, i * 8, 1, 0.55);
          const sc = h.score.toLocaleString('en-US');
          this.text(sc, 126 - sc.length * 6, i * 8, 1);
        });
        if (game.highs.length < 2) this.centred('BEAT IT', 13);
      }
    }
    this.draw();
  }

  initials(game) {
    const e = game.initials;
    this.centred('ENTER YOUR NAME', 0, 1, 0.55);
    const L = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ ';
    e.letters.forEach((k, i) => {
      const cur = i === e.letters.length - 1;
      const x = 46 + i * 12;
      if (!cur || Math.floor(this.t * 4) % 2 === 0) this.text(L[k] === ' ' ? '-' : L[k], x, 9, 2, cur ? 1 : 0.65);
    });
    this.centred('LEFT LETTER  RIGHT OK', 25, 1, 0.55);
  }

  draw() {
    const c = this.canvas, g = this.g;
    const pitch = c.width / 128;
    if (!(pitch > 0)) return;
    if (!this.sprites || this.sprites.pitch !== pitch) this.makeSprites(pitch);
    g.fillStyle = '#000';
    g.fillRect(0, 0, c.width, c.height);
    for (let y = 0; y < 32; y++)
      for (let x = 0; x < 128; x++) {
        const v = this.buf[y * 128 + x];
        const s = v > 0.8 ? 3 : v > 0.4 ? 2 : v > 0 ? 1 : 0;
        g.drawImage(this.sprites[s], x * pitch, y * pitch);
      }
  }

  makeSprites(pitch) {
    const [r, gr, b] = this.color;
    this.sprites = [0.07, 0.35, 0.65, 1].map((k) => {
      const c = document.createElement('canvas');
      c.width = c.height = Math.ceil(pitch);
      const g = c.getContext('2d');
      g.fillStyle = `rgb(${(r * k) | 0},${(gr * k) | 0},${(b * k) | 0})`;
      g.beginPath();
      g.arc(pitch / 2, pitch / 2, pitch * 0.4, 0, Math.PI * 2);
      g.fill();
      return c;
    });
    this.sprites.pitch = pitch;
  }
}

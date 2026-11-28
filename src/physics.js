// 2D pinball physics on the playfield plane, with ramps as 3D rails.
// No DOM, no three.js: the headless bot sim runs the same code.
import * as T from './table.js';

const R = T.BALL_R;
export const G = 1450; // along-table gravity, mm/s^2 (exaggerated for snap)
const GZ = 6000; // vertical gravity on ramps
const DT = 1 / 960;
const MAXV = 4400;
const RAMP_FRICTION = 320;
const FLIP_UP = 34; // rad/s
const FLIP_DOWN = 20;
const FLIP_ACC = 3200; // rad/s^2: full speed after ~10 ms, so short taps make short strokes
const rad = (d) => (d * Math.PI) / 180;

function segsOf(points, opts) {
  const out = [];
  for (let i = 0; i < points.length - 1; i++) out.push({ a: points[i], b: points[i + 1], ...opts });
  return out;
}

export class Physics {
  constructor(rng = Math.random) {
    this.rng = rng;
    this.segs = [];
    for (const w of T.walls) this.segs.push(...segsOf(w.points, { r: w.r, e: w.e, oneWay: !!w.oneWay, tag: w.tag || 'wall' }));
    for (const s of T.slings) {
      this.segs.push({ a: s.A, b: s.C, r: 5, e: 0.5, tag: 'sling', id: s.side });
      this.segs.push({ a: s.A, b: s.B, r: 5, e: 0.5, tag: 'wall' });
      this.segs.push({ a: s.B, b: s.C, r: 5, e: 0.5, tag: 'wall' });
    }
    this.drops = new Map();
    for (const b of T.banks)
      for (const t of b.targets) {
        const seg = { a: t.a, b: t.b, r: 4, e: 0.3, tag: 'drop', id: t.id, n: t.n, active: true };
        this.segs.push(seg);
        this.drops.set(t.id, seg);
      }
    for (const st of T.stations) this.segs.push({ a: st.a, b: st.b, r: 4, e: 0.25, tag: 'standup', id: st.id, n: st.n });
    this.plungerSeg = { a: [T.plunger.laneX[0], T.plunger.restY], b: [T.plunger.laneX[1], T.plunger.restY], r: 0, e: 0.1, tag: 'plunger' };
    this.segs.push(this.plungerSeg);

    this.circles = [];
    for (const p of T.posts) this.circles.push({ c: p.c, r: p.r, e: p.e, tag: 'post' });
    for (const b of T.bumpers) this.circles.push({ c: b.c, r: b.r, e: 0.5, tag: 'bumper', id: b.id, last: -1 });

    this.ramps = T.ramps.map((r) => {
      const pts = r.path;
      const cum = [0];
      for (let i = 1; i < pts.length; i++) {
        const [x0, y0, h0] = pts[i - 1];
        const [x1, y1, h1] = pts[i];
        cum.push(cum[i - 1] + Math.hypot(x1 - x0, y1 - y0, h1 - h0));
      }
      const { a, b } = r.mouth;
      const n = norm([-(b[1] - a[1]), b[0] - a[0]]);
      return { ...r, cum, total: cum[cum.length - 1], n };
    });

    this.flippers = T.flippers.map((f) => ({
      ...f,
      restA: rad(f.rest),
      upA: rad(f.up),
      angle: rad(f.rest),
      omega: 0,
      pressed: false,
    }));

    this.balls = [];
    this.events = [];
    this.time = 0;
    this.acc = 0;
    this.plungerHeld = false;
    this.plungerCharge = 0;
    this.lastHit = new Map();
  }

  addBall(x = T.ballStart[0], y = T.ballStart[1], vx = 0, vy = 0) {
    const b = { x, y, z: 0, vx, vy, px: x, py: y, ramp: null, held: 0, cool: 0, id: Math.floor(this.rng() * 1e9), still: 0 };
    this.balls.push(b);
    return b;
  }

  setFlipper(side, down) {
    const f = this.flippers.find((f) => f.side === side);
    if (down && !f.pressed) this.events.push({ type: 'flip', side });
    f.pressed = down;
  }

  setPlunger(down) {
    if (!down && this.plungerHeld) this.launch();
    this.plungerHeld = down;
  }

  ballInLane(b) {
    return !b.ramp && b.x > 458 && b.y < 200;
  }

  launch() {
    const charge = this.plungerCharge;
    this.plungerCharge = 0;
    this.plungerSeg.a[1] = this.plungerSeg.b[1] = T.plunger.restY;
    let any = false;
    for (const b of this.balls) {
      if (this.ballInLane(b) && b.y < T.plunger.restY + R + 24) {
        b.y = T.plunger.restY + R + 0.5;
        b.vy = 1400 + charge * 3000 + this.rng() * 40;
        b.vx = 0;
        any = true;
      }
    }
    if (any) this.events.push({ type: 'launch', charge });
  }

  nudge(dx) {
    for (const b of this.balls) if (!b.ramp && !b.held) { b.vx += dx * 140; b.vy += dx ? 90 : 160; }
    this.events.push({ type: 'nudge' });
  }

  hold(ball, t) {
    ball.held = t;
  }

  step(frameDt) {
    this.acc += Math.min(frameDt, 0.05);
    while (this.acc >= DT) {
      this.acc -= DT;
      this.tick(DT);
    }
  }

  tick(dt) {
    this.time += dt;
    if (this.plungerHeld) {
      this.plungerCharge = Math.min(1, this.plungerCharge + dt / 0.9);
      this.plungerSeg.a[1] = this.plungerSeg.b[1] = T.plunger.restY - this.plungerCharge * 28;
    }
    for (const f of this.flippers) {
      const target = f.pressed ? f.upA : f.restA;
      const diff = target - f.angle;
      if (Math.abs(diff) < 1e-6) { f.omega = 0; continue; }
      const want = Math.sign(diff) * (f.pressed ? FLIP_UP : FLIP_DOWN);
      f.omega += Math.max(-FLIP_ACC * dt, Math.min(FLIP_ACC * dt, want - f.omega));
      const stepA = f.omega * dt;
      if (Math.sign(stepA) === Math.sign(diff) && Math.abs(stepA) >= Math.abs(diff)) { f.angle = target; f.omega = 0; continue; }
      // Reversing mid-stroke: it decelerates first, but never leaves its travel.
      const lo = Math.min(f.restA, f.upA), hi = Math.max(f.restA, f.upA);
      f.angle = Math.max(lo, Math.min(hi, f.angle + stepA));
      if (f.angle === lo || f.angle === hi) f.omega = 0;
    }

    for (const b of this.balls) {
      b.px = b.x; b.py = b.y;
      if (b.cool > 0) b.cool -= dt;
      if (b.held > 0) {
        b.held -= dt;
        if (b.held <= 0) {
          b.held = 0;
          b.x = T.scoop.c[0]; b.y = T.scoop.c[1] - 4;
          b.vx = (this.rng() - 0.5) * 260; b.vy = -1250;
          b.cool = 0.5;
          this.events.push({ type: 'eject' });
        }
        continue;
      }
      if (b.ramp) { this.rampTick(b, dt); continue; }

      b.vy -= G * dt;
      const sp = Math.hypot(b.vx, b.vy);
      if (sp > MAXV) { b.vx *= MAXV / sp; b.vy *= MAXV / sp; }
      const damp = 1 - 0.06 * dt;
      b.vx *= damp; b.vy *= damp;
      b.x += b.vx * dt;
      b.y += b.vy * dt;

      for (const s of this.segs) this.collideSeg(b, s);
      for (const c of this.circles) this.collideCircle(b, c);
      for (const f of this.flippers) this.collideFlipper(b, f);
      this.sensors(b);
    }

    // Ball-ball, equal mass.
    for (let i = 0; i < this.balls.length; i++)
      for (let j = i + 1; j < this.balls.length; j++) {
        const p = this.balls[i], q = this.balls[j];
        if (p.ramp || q.ramp || p.held || q.held) continue;
        const dx = q.x - p.x, dy = q.y - p.y;
        const d = Math.hypot(dx, dy);
        if (d >= 2 * R || d === 0) continue;
        const nx = dx / d, ny = dy / d;
        const push = (2 * R - d) / 2;
        p.x -= nx * push; p.y -= ny * push; q.x += nx * push; q.y += ny * push;
        const rel = (q.vx - p.vx) * nx + (q.vy - p.vy) * ny;
        if (rel < 0) {
          const j2 = -rel * 0.95;
          p.vx -= nx * j2; p.vy -= ny * j2; q.vx += nx * j2; q.vy += ny * j2;
        }
      }

    for (let i = this.balls.length - 1; i >= 0; i--) {
      const b = this.balls[i];
      if (b.y < -40 && !b.ramp) {
        this.balls.splice(i, 1);
        this.events.push({ type: 'drain', ball: b });
      }
    }
  }

  cooldown(key, t) {
    const last = this.lastHit.get(key) ?? -1;
    if (this.time - last < t) return false;
    this.lastHit.set(key, this.time);
    return true;
  }

  collideSeg(b, s) {
    if (s.active === false) return;
    const ax = s.a[0], ay = s.a[1];
    const dx = s.b[0] - ax, dy = s.b[1] - ay;
    const len2 = dx * dx + dy * dy;
    let t = ((b.x - ax) * dx + (b.y - ay) * dy) / len2;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const px = ax + dx * t, py = ay + dy * t;
    let nx = b.x - px, ny = b.y - py;
    const d = Math.hypot(nx, ny);
    const minD = R + s.r;
    if (d >= minD || d < 1e-9) return;
    if (s.oneWay && (b.x - ax) * -dy + (b.y - ay) * dx < 0) return;
    nx /= d; ny /= d;
    b.x += nx * (minD - d);
    b.y += ny * (minD - d);
    const vn = b.vx * nx + b.vy * ny;
    if (vn >= 0) return;
    const e = -vn < 60 ? 0 : s.e;
    b.vx -= (1 + e) * vn * nx;
    b.vy -= (1 + e) * vn * ny;

    if (s.tag === 'sling' && -vn > 140 && this.cooldown('sling' + s.id, 0.15)) {
      b.vx += nx * 700; b.vy += ny * 700;
      this.events.push({ type: 'sling', id: s.id });
    } else if (s.tag === 'drop' && -vn > 90 && nx * s.n[0] + ny * s.n[1] > 0.2) {
      s.active = false;
      this.events.push({ type: 'drop', id: s.id });
    } else if (s.tag === 'standup' && -vn > 80 && nx * s.n[0] + ny * s.n[1] > 0.2 && this.cooldown('st' + s.id, 0.25)) {
      this.events.push({ type: 'standup', id: s.id });
    } else if (-vn > 250 && s.tag !== 'plunger') {
      this.events.push({ type: 'hitwall', speed: -vn });
    }
  }

  collideCircle(b, c) {
    let nx = b.x - c.c[0], ny = b.y - c.c[1];
    const d = Math.hypot(nx, ny);
    const minD = R + c.r;
    if (d >= minD || d < 1e-9) return;
    nx /= d; ny /= d;
    b.x = c.c[0] + nx * minD;
    b.y = c.c[1] + ny * minD;
    const vn = b.vx * nx + b.vy * ny;
    if (vn >= 0) return;
    b.vx -= (1 + c.e) * vn * nx;
    b.vy -= (1 + c.e) * vn * ny;
    if (c.tag === 'bumper' && this.cooldown('bump' + c.id, 0.07)) {
      const out = b.vx * nx + b.vy * ny;
      const want = 820;
      if (out < want) { b.vx += nx * (want - out); b.vy += ny * (want - out); }
      this.events.push({ type: 'bumper', id: c.id });
    }
  }

  flipperGeom(f) {
    const tip = [f.p[0] + Math.cos(f.angle) * f.len, f.p[1] + Math.sin(f.angle) * f.len];
    return tip;
  }

  collideFlipper(b, f) {
    const tip = this.flipperGeom(f);
    const ax = f.p[0], ay = f.p[1];
    const dx = tip[0] - ax, dy = tip[1] - ay;
    const len2 = dx * dx + dy * dy;
    let t = ((b.x - ax) * dx + (b.y - ay) * dy) / len2;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const rr = f.r1 + (f.r2 - f.r1) * t;
    const px = ax + dx * t, py = ay + dy * t;
    let nx = b.x - px, ny = b.y - py;
    const d = Math.hypot(nx, ny);
    const minD = R + rr;
    if (d >= minD || d < 1e-9) return;
    nx /= d; ny /= d;
    b.x += nx * (minD - d);
    b.y += ny * (minD - d);
    const cx = px + nx * rr - ax, cy = py + ny * rr - ay;
    const svx = -f.omega * cy, svy = f.omega * cx;
    const rvx = b.vx - svx, rvy = b.vy - svy;
    const vn = rvx * nx + rvy * ny;
    if (vn >= 0) return;
    // A resting flipper's rubber soaks up the hit (live catch); a swinging one bats it.
    const e = -vn < 80 ? 0 : Math.abs(f.omega) < 1 ? 0.18 : 0.42;
    b.lastFlip = this.time;
    b.vx = rvx - (1 + e) * vn * nx + svx;
    b.vy = rvy - (1 + e) * vn * ny + svy;
  }

  sensors(b) {
    for (const r of T.rollovers) {
      if (crossed(b.px, b.py, b.x, b.y, r.a, r.b)) this.events.push({ type: 'rollover', id: r.id, up: b.y > b.py });
    }
    for (const r of this.ramps) {
      const { a, b: mb } = r.mouth;
      if (!crossed(b.px, b.py, b.x, b.y, a, mb)) continue;
      const into = -(b.vx * r.n[0] + b.vy * r.n[1]);
      if (into <= 0) continue;
      b.ramp = { r, s: 0, v: Math.hypot(b.vx, b.vy) * 0.92 };
      this.events.push({ type: 'rampEnter', id: r.id, v: b.ramp.v });
      this.rampTick(b, 0);
      return;
    }
    if (b.cool <= 0 && !b.held) {
      const dx = b.x - T.scoop.c[0], dy = b.y - T.scoop.c[1];
      if (dx * dx + dy * dy < T.scoop.r * T.scoop.r) {
        b.held = 1.0;
        b.vx = b.vy = 0;
        b.x = T.scoop.c[0]; b.y = T.scoop.c[1];
        this.events.push({ type: 'scoop', ball: b });
      }
    }
  }

  rampTick(b, dt) {
    const st = b.ramp;
    const r = st.r;
    let i = 1;
    while (i < r.cum.length - 1 && r.cum[i] < st.s) i++;
    const p0 = r.path[i - 1], p1 = r.path[i];
    const seg = r.cum[i] - r.cum[i - 1];
    const dy = (p1[1] - p0[1]) / seg, dh = (p1[2] - p0[2]) / seg;
    const a = -G * dy - GZ * dh - Math.sign(st.v) * RAMP_FRICTION;
    st.v += a * dt;
    st.s += st.v * dt;
    if (st.s >= r.total) {
      const q0 = r.path[r.path.length - 2], q1 = r.path[r.path.length - 1];
      const d = norm([q1[0] - q0[0], q1[1] - q0[1]]);
      const v = Math.min(Math.abs(st.v), 1800) * 0.8;
      b.x = q1[0]; b.y = q1[1]; b.z = 0;
      b.vx = d[0] * v; b.vy = d[1] * v;
      b.ramp = null;
      this.events.push({ type: 'rampDone', id: r.id });
      return;
    }
    if (st.s <= 0 && st.v < 0) {
      const v = Math.abs(st.v);
      const m = r.path[0];
      b.x = m[0] + r.n[0] * (R + 2); b.y = m[1] + r.n[1] * (R + 2); b.z = 0;
      b.vx = r.n[0] * v; b.vy = r.n[1] * v;
      b.ramp = null;
      this.events.push({ type: 'rampFail', id: r.id });
      return;
    }
    let k = 1;
    while (k < r.cum.length - 1 && r.cum[k] < st.s) k++;
    const u = (st.s - r.cum[k - 1]) / (r.cum[k] - r.cum[k - 1]);
    const A = r.path[k - 1], B = r.path[k];
    b.x = A[0] + (B[0] - A[0]) * u;
    b.y = A[1] + (B[1] - A[1]) * u;
    b.z = A[2] + (B[2] - A[2]) * u;
  }
}

function norm(v) {
  const l = Math.hypot(v[0], v[1]);
  return [v[0] / l, v[1] / l];
}

function side(px, py, a, b) {
  return (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0]);
}

function crossed(x0, y0, x1, y1, a, b) {
  const s0 = side(x0, y0, a, b), s1 = side(x1, y1, a, b);
  if ((s0 > 0) === (s1 > 0)) return false;
  const t0 = side(a[0], a[1], [x0, y0], [x1, y1]), t1 = side(b[0], b[1], [x0, y0], [x1, y1]);
  return (t0 > 0) !== (t1 > 0);
}

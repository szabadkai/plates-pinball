#include "physics.h"
#include <cmath>
#include <algorithm>

static const double R = BALL_R;
static const double G = 1450, GZ = 6000, DT = 1.0 / 960, MAXV = 4400, RAMP_FRICTION = 320;
static const double FLIP_UP = 34, FLIP_DOWN = 20, FLIP_ACC = 3200;
enum { CD_SLING = 0, CD_ST = 2, CD_BUMP = 5 };

static double sgn(double v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }
static double side(double px, double py, double ax, double ay, double bx, double by) {
  return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}
static bool crossed(double x0, double y0, double x1, double y1, double ax, double ay, double bx, double by) {
  double s0 = side(x0, y0, ax, ay, bx, by), s1 = side(x1, y1, ax, ay, bx, by);
  if ((s0 > 0) == (s1 > 0)) return false;
  double t0 = side(ax, ay, x0, y0, x1, y1), t1 = side(bx, by, x0, y0, x1, y1);
  return (t0 > 0) != (t1 > 0);
}

Physics::Physics(std::function<double()> rng) : rng(rng) {
  for (auto &d : SEGS) {
    segs.push_back({d.ax, d.ay, d.bx, d.by, d.r, d.e, d.oneWay != 0, d.tag, d.id, d.nx, d.ny, true});
    if (d.tag == TAG_DROP) dropSeg[d.id] = (int)segs.size() - 1;
    if (d.tag == TAG_PLUNGER) plungerSeg = (int)segs.size() - 1;
  }
  for (auto &c : CIRCLES) circles.push_back({c.cx, c.cy, c.r, c.e, c.bumper != 0, c.id});
  for (int i = 0; i < 2; i++) {
    auto &d = FLIPPERS[i];
    flippers[i] = {d.side, d.px, d.py, d.len, d.r1, d.r2, d.restA, d.upA, d.restA, 0, false};
  }
  for (double &t : lastHit) t = -1e9;
}

Ball &Physics::addBall(double x, double y, double vx, double vy) {
  Ball b;
  b.x = x; b.y = y; b.vx = vx; b.vy = vy; b.px = x; b.py = y;
  b.id = (int)std::floor(rng() * 1e9);
  balls.push_back(b);
  return balls.back();
}

Ball *Physics::find(int id) {
  for (auto &b : balls) if (b.id == id) return &b;
  return nullptr;
}

void Physics::setFlipper(char s, bool down) {
  Flipper &f = flippers[s == 'L' ? 0 : 1];
  if (down && !f.pressed) { Event e{EV_FLIP}; e.side = s; events.push_back(e); }
  f.pressed = down;
}

void Physics::setPlunger(bool down) {
  if (!down && plungerHeld) launch();
  plungerHeld = down;
}

void Physics::launch() {
  double charge = plungerCharge;
  plungerCharge = 0;
  segs[plungerSeg].ay = segs[plungerSeg].by = PLUNGER_REST_Y;
  bool any = false;
  for (auto &b : balls)
    if (ballInLane(b) && b.y < PLUNGER_REST_Y + R + 24) {
      b.y = PLUNGER_REST_Y + R + 0.5;
      b.vy = 1400 + charge * 3000 + rng() * 40;
      b.vx = 0;
      any = true;
    }
  if (any) { Event e{EV_LAUNCH}; e.v = charge; events.push_back(e); }
}

void Physics::nudge(double dx) {
  for (auto &b : balls)
    if (b.ramp < 0 && !b.held) { b.vx += dx * 140; b.vy += dx ? 90 : 160; }
  events.push_back({EV_NUDGE});
}

void Physics::step(double frameDt) {
  acc += std::min(frameDt, 0.05);
  while (acc >= DT) { acc -= DT; tick(DT); }
}

void Physics::tick(double dt) {
  time += dt;
  if (plungerHeld) {
    plungerCharge = std::min(1.0, plungerCharge + dt / 0.9);
    segs[plungerSeg].ay = segs[plungerSeg].by = PLUNGER_REST_Y - plungerCharge * 28;
  }
  for (auto &f : flippers) {
    double target = f.pressed ? f.upA : f.restA;
    double diff = target - f.angle;
    if (std::fabs(diff) < 1e-6) { f.omega = 0; continue; }
    double want = sgn(diff) * (f.pressed ? FLIP_UP : FLIP_DOWN);
    f.omega += std::max(-FLIP_ACC * dt, std::min(FLIP_ACC * dt, want - f.omega));
    double stepA = f.omega * dt;
    if (sgn(stepA) == sgn(diff) && std::fabs(stepA) >= std::fabs(diff)) { f.angle = target; f.omega = 0; continue; }
    double lo = std::min(f.restA, f.upA), hi = std::max(f.restA, f.upA);
    f.angle = std::max(lo, std::min(hi, f.angle + stepA));
    if (f.angle == lo || f.angle == hi) f.omega = 0;
  }

  for (size_t i = 0; i < balls.size(); i++) {
    Ball &b = balls[i];
    b.px = b.x; b.py = b.y;
    if (b.cool > 0) b.cool -= dt;
    if (b.held > 0) {
      b.held -= dt;
      if (b.held <= 0) {
        b.held = 0;
        b.x = SCOOP_X; b.y = SCOOP_Y - 4;
        b.vx = (rng() - 0.5) * 260; b.vy = -1250;
        b.cool = 0.5;
        events.push_back({EV_EJECT});
      }
      continue;
    }
    if (b.ramp >= 0) { rampTick(b, dt); continue; }
    b.vy -= G * dt;
    double sp = std::hypot(b.vx, b.vy);
    if (sp > MAXV) { b.vx *= MAXV / sp; b.vy *= MAXV / sp; }
    double damp = 1 - 0.06 * dt;
    b.vx *= damp; b.vy *= damp;
    b.x += b.vx * dt;
    b.y += b.vy * dt;
    for (auto &s : segs) collideSeg(b, s);
    for (auto &c : circles) collideCircle(b, c);
    for (auto &f : flippers) collideFlipper(b, f);
    sensors(b);
  }

  for (size_t i = 0; i < balls.size(); i++)
    for (size_t j = i + 1; j < balls.size(); j++) {
      Ball &p = balls[i], &q = balls[j];
      if (p.ramp >= 0 || q.ramp >= 0 || p.held || q.held) continue;
      double dx = q.x - p.x, dy = q.y - p.y;
      double d = std::hypot(dx, dy);
      if (d >= 2 * R || d == 0) continue;
      double nx = dx / d, ny = dy / d;
      double push = (2 * R - d) / 2;
      p.x -= nx * push; p.y -= ny * push; q.x += nx * push; q.y += ny * push;
      double rel = (q.vx - p.vx) * nx + (q.vy - p.vy) * ny;
      if (rel < 0) {
        double j2 = -rel * 0.95;
        p.vx -= nx * j2; p.vy -= ny * j2; q.vx += nx * j2; q.vy += ny * j2;
      }
    }

  for (int i = (int)balls.size() - 1; i >= 0; i--) {
    if (balls[i].y < -40 && balls[i].ramp < 0) {
      Event e{EV_DRAIN};
      e.ball = balls[i].id;
      balls.erase(balls.begin() + i);
      events.push_back(e);
    }
  }
}

bool Physics::cooldown(int key, double t) {
  if (time - lastHit[key] < t) return false;
  lastHit[key] = time;
  return true;
}

void Physics::collideSeg(Ball &b, Seg &s) {
  if (!s.active) return;
  double ax = s.ax, ay = s.ay, dx = s.bx - ax, dy = s.by - ay;
  double len2 = dx * dx + dy * dy;
  double t = ((b.x - ax) * dx + (b.y - ay) * dy) / len2;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  double px = ax + dx * t, py = ay + dy * t;
  double nx = b.x - px, ny = b.y - py;
  double d = std::hypot(nx, ny);
  double minD = R + s.r;
  if (d >= minD || d < 1e-9) return;
  if (s.oneWay && (b.x - ax) * -dy + (b.y - ay) * dx < 0) return;
  nx /= d; ny /= d;
  b.x += nx * (minD - d);
  b.y += ny * (minD - d);
  double vn = b.vx * nx + b.vy * ny;
  if (vn >= 0) return;
  double e = -vn < 60 ? 0 : s.e;
  b.vx -= (1 + e) * vn * nx;
  b.vy -= (1 + e) * vn * ny;
  if (s.tag == TAG_SLING && -vn > 140 && cooldown(CD_SLING + s.id, 0.15)) {
    b.vx += nx * 700; b.vy += ny * 700;
    Event ev{EV_SLING}; ev.id = s.id; events.push_back(ev);
  } else if (s.tag == TAG_DROP && -vn > 90 && nx * s.nx + ny * s.ny > 0.2) {
    s.active = false;
    Event ev{EV_DROP}; ev.id = s.id; events.push_back(ev);
  } else if (s.tag == TAG_STANDUP && -vn > 80 && nx * s.nx + ny * s.ny > 0.2 && cooldown(CD_ST + s.id, 0.25)) {
    Event ev{EV_STANDUP}; ev.id = s.id; events.push_back(ev);
  } else if (-vn > 250 && s.tag != TAG_PLUNGER) {
    Event ev{EV_HITWALL}; ev.v = -vn; events.push_back(ev);
  }
}

void Physics::collideCircle(Ball &b, Circle &c) {
  double nx = b.x - c.cx, ny = b.y - c.cy;
  double d = std::hypot(nx, ny);
  double minD = R + c.r;
  if (d >= minD || d < 1e-9) return;
  nx /= d; ny /= d;
  b.x = c.cx + nx * minD;
  b.y = c.cy + ny * minD;
  double vn = b.vx * nx + b.vy * ny;
  if (vn >= 0) return;
  b.vx -= (1 + c.e) * vn * nx;
  b.vy -= (1 + c.e) * vn * ny;
  if (c.bumper && cooldown(CD_BUMP + c.id, 0.07)) {
    double out = b.vx * nx + b.vy * ny, want = 820;
    if (out < want) { b.vx += nx * (want - out); b.vy += ny * (want - out); }
    Event ev{EV_BUMPER}; ev.id = c.id; events.push_back(ev);
  }
}

void Physics::collideFlipper(Ball &b, Flipper &f) {
  double tipx = f.px + std::cos(f.angle) * f.len, tipy = f.py + std::sin(f.angle) * f.len;
  double ax = f.px, ay = f.py, dx = tipx - ax, dy = tipy - ay;
  double len2 = dx * dx + dy * dy;
  double t = ((b.x - ax) * dx + (b.y - ay) * dy) / len2;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  double rr = f.r1 + (f.r2 - f.r1) * t;
  double px = ax + dx * t, py = ay + dy * t;
  double nx = b.x - px, ny = b.y - py;
  double d = std::hypot(nx, ny);
  double minD = R + rr;
  if (d >= minD || d < 1e-9) return;
  nx /= d; ny /= d;
  b.x += nx * (minD - d);
  b.y += ny * (minD - d);
  double cx = px + nx * rr - ax, cy = py + ny * rr - ay;
  double svx = -f.omega * cy, svy = f.omega * cx;
  double rvx = b.vx - svx, rvy = b.vy - svy;
  double vn = rvx * nx + rvy * ny;
  if (vn >= 0) return;
  double e = -vn < 80 ? 0 : std::fabs(f.omega) < 1 ? 0.18 : 0.42;
  b.flipped = true;
  b.lastFlip = time;
  b.vx = rvx - (1 + e) * vn * nx + svx;
  b.vy = rvy - (1 + e) * vn * ny + svy;
}

void Physics::sensors(Ball &b) {
  for (int i = 0; i < N_ROLLOVERS; i++) {
    auto &r = ROLLOVERS[i];
    if (crossed(b.px, b.py, b.x, b.y, r.ax, r.ay, r.bx, r.by)) {
      Event e{EV_ROLLOVER}; e.id = i; e.up = b.y > b.py; events.push_back(e);
    }
  }
  for (int i = 0; i < N_RAMPS; i++) {
    auto &r = RAMPS[i];
    if (!crossed(b.px, b.py, b.x, b.y, r.ma[0], r.ma[1], r.mb[0], r.mb[1])) continue;
    double into = -(b.vx * r.nx + b.vy * r.ny);
    if (into <= 0) continue;
    b.ramp = i; b.rs = 0; b.rv = std::hypot(b.vx, b.vy) * 0.92;
    Event e{EV_RAMP_ENTER}; e.id = i; e.v = b.rv; events.push_back(e);
    rampTick(b, 0);
    return;
  }
  if (b.cool <= 0 && !b.held) {
    double dx = b.x - SCOOP_X, dy = b.y - SCOOP_Y;
    if (dx * dx + dy * dy < SCOOP_R * SCOOP_R) {
      b.held = 1.0;
      b.vx = b.vy = 0;
      b.x = SCOOP_X; b.y = SCOOP_Y;
      Event e{EV_SCOOP}; e.ball = b.id; events.push_back(e);
    }
  }
}

void Physics::rampTick(Ball &b, double dt) {
  const RampDef &r = RAMPS[b.ramp];
  int i = 1;
  while (i < r.n - 1 && r.cum[i] < b.rs) i++;
  const double *p0 = r.path[i - 1], *p1 = r.path[i];
  double seg = r.cum[i] - r.cum[i - 1];
  double dy = (p1[1] - p0[1]) / seg, dh = (p1[2] - p0[2]) / seg;
  double a = -G * dy - GZ * dh - sgn(b.rv) * RAMP_FRICTION;
  b.rv += a * dt;
  b.rs += b.rv * dt;
  if (b.rs >= r.total) {
    const double *q0 = r.path[r.n - 2], *q1 = r.path[r.n - 1];
    double ddx = q1[0] - q0[0], ddy = q1[1] - q0[1], l = std::hypot(ddx, ddy);
    double v = std::min(std::fabs(b.rv), 1800.0) * 0.8;
    b.x = q1[0]; b.y = q1[1]; b.z = 0;
    b.vx = ddx / l * v; b.vy = ddy / l * v;
    int id = b.ramp;
    b.ramp = -1;
    Event e{EV_RAMP_DONE}; e.id = id; events.push_back(e);
    return;
  }
  if (b.rs <= 0 && b.rv < 0) {
    double v = std::fabs(b.rv);
    b.x = r.path[0][0] + r.nx * (R + 2); b.y = r.path[0][1] + r.ny * (R + 2); b.z = 0;
    b.vx = r.nx * v; b.vy = r.ny * v;
    int id = b.ramp;
    b.ramp = -1;
    Event e{EV_RAMP_FAIL}; e.id = id; events.push_back(e);
    return;
  }
  int k = 1;
  while (k < r.n - 1 && r.cum[k] < b.rs) k++;
  double u = (b.rs - r.cum[k - 1]) / (r.cum[k] - r.cum[k - 1]);
  const double *A = r.path[k - 1], *B = r.path[k];
  b.x = A[0] + (B[0] - A[0]) * u;
  b.y = A[1] + (B[1] - A[1]) * u;
  b.z = A[2] + (B[2] - A[2]) * u;
}

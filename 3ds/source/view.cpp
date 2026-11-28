#include "view.h"
#include "colors.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>

namespace {
struct Rd {
  std::vector<uint8_t> d;
  size_t o = 0;
  bool ok = true;
  bool open(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    d.resize(ftell(f));
    fseek(f, 0, SEEK_SET);
    ok = fread(d.data(), 1, d.size(), f) == d.size();
    fclose(f);
    return ok;
  }
  const uint8_t *take(size_t n) { if (o + n > d.size()) { ok = false; return nullptr; } const uint8_t *p = &d[o]; o += n; return p; }
  template <class T> T get() { T v{}; if (const uint8_t *p = take(sizeof(T))) memcpy(&v, p, sizeof(T)); return v; }
  std::string str() { uint8_t n = get<uint8_t>(); const uint8_t *p = take(n); return p ? std::string((const char *)p, n) : ""; }
  template <class T> void arr(std::vector<T> &v, size_t n) { v.resize(n); if (const uint8_t *p = take(n * sizeof(T))) memcpy(v.data(), p, n * sizeof(T)); }
};
} // namespace

bool TableView::load(const std::string &path, const Scene &scene) {
  Rd r;
  if (!r.open(path) || r.get<uint32_t>() != 0x33443357) { fprintf(stderr, "view: cannot read %s (re-run the bake)\n", path.c_str()); return false; }
  W = r.get<uint16_t>(); H = r.get<uint16_t>();
  for (float &m : eye[0].M) m = r.get<float>();
  perPx = r.get<float>();
  yTop = r.get<int16_t>(); yBottom = r.get<int16_t>(); yLane = r.get<int16_t>();
  eyes = std::max(1, std::min(2, (int)r.get<uint8_t>()));
  for (int e = 1; e < eyes; e++) for (float &m : eye[e].M) m = r.get<float>();
  for (int e = 0; e < eyes; e++) { r.arr(eye[e].idx, (size_t)W * H); r.arr(eye[e].depth, (size_t)W * H); }
  ch.resize(r.get<uint16_t>());
  int missing = 0;
  for (auto &c : ch) {
    c.name = r.str();
    c.kind = r.get<uint8_t>();
    c.keys.resize(r.get<uint8_t>());
    for (auto &k : c.keys) {
      std::string s = r.str();
      k.period = r.get<float>();
      std::string body = s.substr(2);
      switch (s[0]) {
      case 'n': {
        size_t a = body.find('.'), b = body.rfind('.');
        k.type = 0;
        k.ix = scene.nodeIx(body.substr(0, a));
        std::string f = body.substr(a + 1, b - a - 1);
        k.field = f == "pos" ? 0 : f == "rot" ? 1 : 2;
        k.comp = body[b + 1] - 'x';
        break;
      }
      case 'm': k.type = 1; k.ix = scene.matIx(body); break;
      case 'l': k.type = 2; k.ix = scene.lightIx(body); break;
      case 'i': {
        size_t a = body.find(':');
        std::string key = body.substr(0, a);
        int n = atoi(body.c_str() + a + 1);
        k.type = 1;
        for (auto &in : scene.inserts) if (in.key == key && in.k == n) k.ix = in.mat;
        break;
      }
      }
      if (k.ix < 0) { missing++; fprintf(stderr, "view: %s has no match in scene.bin\n", s.c_str()); }
    }
    c.states.resize(r.get<uint16_t>());
    for (auto &st : c.states) {
      st.v.resize(c.keys.size());
      for (float &v : st.v) v = r.get<float>();
      for (int e = 0; e < eyes; e++) {
        EyeState &s = st.eye[e];
        s.x = r.get<int16_t>(); s.y = r.get<int16_t>(); s.w = r.get<int16_t>(); s.h = r.get<int16_t>();
        size_t n = (size_t)s.w * s.h;
        if (c.kind == 0) { r.arr(s.t, n); r.arr(s.d, n); }
        else r.arr(s.dt, n);
        if (!r.ok) break;
        for (size_t k = 0; k < n; k++)
          if (c.kind == 0 ? s.t[k] != 255 : s.dt[k] != 0) { s.off.push_back((uint32_t)((s.y + k / s.w) * W + s.x + k % s.w)); s.at.push_back((uint32_t)k); }
      }
    }
    for (size_t i = 0; i < c.keys.size(); i++) {
      float lo = 1e30f, hi = -1e30f;
      for (auto &s : c.states) { lo = std::min(lo, s.v[i]); hi = std::max(hi, s.v[i]); }
      c.keys[i].range = c.keys[i].period > 0 ? c.keys[i].period : std::max(1e-3f, hi - lo);
    }
  }
  if (!r.ok) { fprintf(stderr, "view: %s is truncated\n", path.c_str()); return false; }
  for (int e = 0; e < eyes; e++) {
    eye[e].fb.assign((size_t)W * H, 0);
    eye[e].zb.assign((size_t)W * H, 0xffff);
  }
  picks.assign(ch.size(), 0);
  return missing == 0;
}

void TableView::project(int e, const V3 &w, double &x, double &y, double &d) const {
  const float *M = eye[e].M;
  x = M[0] * w.x + M[1] * w.y + M[2] * w.z + M[3];
  y = M[4] * w.x + M[5] * w.y + M[6] * w.z + M[7];
  d = M[8] * w.x + M[9] * w.y + M[10] * w.z + M[11];
}

double TableView::floorDisparity(double row) const {
  if (eyes < 2) return 0;
  // The floor line down the middle of the playfield: strip row and disparity are both
  // linear in the table y, so interpolate between two of its points.
  double xa[2], ya[2], da[2], xb[2], yb[2], db[2];
  V3 a((255 - TW / 2) * 0.01, 0, 0), b((255 - TW / 2) * 0.01, 0, -10.0);
  for (int e = 0; e < 2; e++) { project(e, a, xa[e], ya[e], da[e]); project(e, b, xb[e], yb[e], db[e]); }
  double u = (row - ya[0]) / (yb[0] - ya[0]);
  return (xa[1] - xa[0]) + u * ((xb[1] - xb[0]) - (xa[1] - xa[0]));
}

void TableView::pickStates(const Scene &scene) {
  for (size_t i = 0; i < ch.size(); i++) picks[i] = pick(scene, ch[i]);
}

float TableView::value(const Scene &scene, const ViewKey &k) const {
  if (k.ix < 0) return 0;
  if (k.type == 1) return scene.mats[k.ix].ei;
  if (k.type == 2) return scene.lights[k.ix].cur;
  const Node &n = scene.nodes[k.ix];
  const V3 &v = k.field == 0 ? n.pos : k.field == 1 ? n.rot : n.scale;
  return (float)(k.comp == 0 ? v.x : k.comp == 1 ? v.y : v.z);
}

int TableView::pick(const Scene &scene, const ViewChannel &c) const {
  float cur[4];
  for (size_t i = 0; i < c.keys.size() && i < 4; i++) cur[i] = value(scene, c.keys[i]);
  int best = 0;
  float bd = 1e30f;
  for (size_t s = 0; s < c.states.size(); s++) {
    float d = 0;
    for (size_t i = 0; i < c.keys.size() && i < 4; i++) {
      const ViewKey &k = c.keys[i];
      float e = cur[i] - c.states[s].v[i];
      if (k.period > 0) e = e - k.period * std::floor(e / k.period + 0.5f);
      d += std::fabs(e) / k.range;
    }
    if (d < bd) { bd = d; best = (int)s; }
  }
  return best;
}

// ---- Sprites, as tone images (src/sprites.js and brick/src/scene.cpp) -------------------
static ToneImg ballImg(int n) {
  ToneImg img;
  img.w = img.h = n;
  img.t.assign((size_t)n * n, 255);
  double r = n / 2.0;
  V3 L = V3(-0.45, 0.6, 0.65).norm();
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      double dx = (x + 0.5 - r) / r, dy = (r - y - 0.5) / r, d2 = dx * dx + dy * dy;
      if (d2 > 1) continue;
      double nz = std::sqrt(1 - d2), lit = dx * L.x + dy * L.y + nz * L.z;
      int k = lit > 0.93 ? 5 : lit > 0.6 ? 4 : lit > 0.25 ? 3 : 2;
      if (d2 > (1 - 1.6 / r) * (1 - 1.6 / r)) k = std::min(k, 1);
      img.t[y * n + x] = fam(F_BALL, k);
    }
  return img;
}

static ToneImg trailImg(int k) {
  static const int N[4] = {4, 3, 3, 2}, TONE[4] = {4, 3, 3, 2};
  ToneImg img;
  int n = N[k];
  img.w = img.h = n;
  img.t.assign((size_t)n * n, 255);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++)
      if (n < 4 || (x >= 1 && x < n - 1) || (y >= 1 && y < n - 1)) img.t[y * n + x] = fam(F_TRAIL, TONE[k]);
  return img;
}

static ToneImg wandererImg(const Img &src) {
  static const uint8_t GOLD[6][3] = {{0x0b, 0x08, 0x05}, {0x3a, 0x29, 0x14}, {0x60, 0x44, 0x1c}, {0xa0, 0x74, 0x30}, {0xdc, 0xaa, 0x4c}, {0xff, 0xf0, 0xb0}};
  const int PX = 4, PY = 2, w = src.w, h = src.h, Wd = w + 2 * PX, Hd = h + PY;
  ToneImg img;
  img.w = Wd; img.h = Hd;
  img.t.assign((size_t)Wd * Hd, 255);
  double cx = Wd / 2.0 - 2, cy = Hd * 0.5, rx = Wd / 2.0, ry = Hd * 0.55;
  for (int y = 0; y < Hd; y++)
    for (int x = 0; x < Wd; x++) {
      double e = std::hypot((x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry);
      if (e < 0.55) img.t[y * Wd + x] = fam(F_HALO, 3); else if (e < 0.8) img.t[y * Wd + x] = fam(F_HALO, 2); else if (e < 1) img.t[y * Wd + x] = fam(F_HALO, 1);
    }
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const uint8_t *d = &src.rgba[(y * w + x) * 4];
      if (d[3] < 128) continue;
      int best = 0, bd = 1 << 30;
      for (int k = 0; k < 6; k++) {
        int dd = (GOLD[k][0] - d[0]) * (GOLD[k][0] - d[0]) + (GOLD[k][1] - d[1]) * (GOLD[k][1] - d[1]) + (GOLD[k][2] - d[2]) * (GOLD[k][2] - d[2]);
        if (dd < bd) { bd = dd; best = k; }
      }
      img.t[y * Wd + x + PX] = fam(F_WANDERER, best);
    }
  return img;
}

void TableView::makeSprites(const Scene &scene) {
  ballN = std::max(6, (int)std::lround((2 * BALL_R * 0.01) / perPx));
  ball = ballImg(ballN);
  for (int k = 0; k < 4; k++) trail[k] = trailImg(k);
  wanderer.assign(1, wandererImg(scene.wandererSrc));
  spritesReady = true;
}

static double jsRound(double v) { return std::floor(v + 0.5); }

// A camera-facing quad at one depth, snapped to the pixel grid, depth-tested.
void TableView::sprite(const ToneImg &img, double sx, double sy, double d, bool bottom, int y0, int dx) {
  int x0 = (int)jsRound(sx - img.w / 2.0) + dx;
  int top = (int)jsRound(bottom ? sy - img.h : sy - img.h / 2.0) - y0;
  uint16_t dd = (uint16_t)std::max(0.0, std::min(65534.0, d));
  mark(x0, top, img.w, img.h);
  for (int j = 0; j < img.h; j++) {
    int y = top + j;
    if (y < 0 || y >= H) continue;
    for (int i = 0; i < img.w; i++) {
      int x = x0 + i;
      uint8_t t = img.t[j * img.w + i];
      if (t == 255 || x < 0 || x >= W) continue;
      int o = y * W + x;
      if (dd > E->zb[o]) continue;
      E->fb[o] = t;
      E->zb[o] = dd;
    }
  }
}

// The ball's shadow from the key light (src/scene.js buildLights): the ball's disc
// projected along the light onto the surface it rolls on, one tone darker where
// that surface is what the camera sees.
void TableView::shadow(const V3 &c, int y0, int dx) {
  static const V3 L = V3(3.5, -9, -7.9).norm();
  const double r = BALL_R * 0.01, h = r; // centre height above its support
  V3 s = c + L * (h / -L.y);
  V3 hz = V3(L.x, 0, L.z).norm();
  V3 side = V3(-hz.z, 0, hz.x);
  const double stretch = 1 / std::fabs(L.y); // 1 / sin(light elevation)
  static std::vector<uint32_t> seen; // pixels darkened this call: seen == stamp
  static uint32_t stamp = 0;
  if (seen.size() != (size_t)W * H) seen.assign((size_t)W * H, 0);
  stamp++;
  int bx0 = W, by0 = H, bx1 = -1, by1 = -1;
  double step = perPx * 0.5;
  for (double u = -r * stretch; u <= r * stretch; u += step)
    for (double v = -r; v <= r; v += step) {
      double e = (u / (r * stretch)) * (u / (r * stretch)) + (v / r) * (v / r);
      if (e > 1) continue;
      V3 p = s + hz * u + side * v;
      double px, py, pd;
      project(ei, p, px, py, pd);
      int x = (int)std::floor(px) + dx, y = (int)std::floor(py) - y0;
      if (x < 0 || y < 0 || x >= W || y >= H) continue;
      int o = y * W + x;
      if (seen[o] == stamp || std::fabs(E->zb[o] - pd) > 24) continue; // 12 mm: the surface under the ball
      seen[o] = stamp;
      bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); by1 = std::max(by1, y);
      E->fb[o] = (uint8_t)((E->fb[o] & 0xf8) | std::max(0, (E->fb[o] & 7) - 2));
    }
  if (bx1 >= 0) mark(bx0, by0, bx1 - bx0 + 1, by1 - by0 + 1);
}

void TableView::mark(int x, int y, int w, int h) {
  int x1 = std::min(W, x + w), y1 = std::min(H, y + h);
  x = std::max(0, x); y = std::max(0, y);
  if (x1 > x && y1 > y) E->dirty.push_back({x, y, x1 - x, y1 - y});
}

void TableView::compose(const Scene &scene, int e, int y0, int dx) {
  if (!spritesReady) makeSprites(scene);
  ei = e;
  E = &eye[e];
  bool shifted = dx != 0 || y0 != 0;
  E->full = shifted || E->lastShifted;
  if (E->full) {
    for (int y = 0; y < H; y++) {
      int sy = std::max(0, std::min(H - 1, y0 + y));
      uint8_t *frow = &E->fb[y * W];
      uint16_t *zrow = &E->zb[y * W];
      const uint8_t *srow = &E->idx[(size_t)sy * W];
      const uint16_t *drow = &E->depth[(size_t)sy * W];
      if (dx == 0) { memcpy(frow, srow, W); memcpy(zrow, drow, W * 2); continue; }
      for (int x = 0; x < W; x++) {
        int sx = x - dx;
        bool in = sx >= 0 && sx < W;
        frow[x] = in ? srow[sx] : 0;
        zrow[x] = in ? drow[sx] : 0xffff;
      }
    }
  } else {
    for (const Rect &r : E->last)
      for (int y = r.y; y < r.y + r.h; y++) {
        size_t o = (size_t)y * W + r.x;
        memcpy(&E->fb[o], &E->idx[o], r.w);
        memcpy(&E->zb[o], &E->depth[o], r.w * 2);
      }
  }
  E->lastShifted = shifted;
  E->dirty.clear();
  // Moving geometry, then light (tone steps add up).
  for (int pass = 0; pass < 2; pass++)
    for (size_t ci = 0; ci < ch.size(); ci++) {
      const ViewChannel &c = ch[ci];
      if (c.kind != pass) continue;
      const EyeState &s = c.states[picks[ci]].eye[e];
      if (s.w == 0) continue;
      mark(s.x + dx, s.y - y0, s.w, s.h);
      if (dx == 0 && y0 == 0) { // unshifted: walk only the pixels that change
        size_t n = s.off.size();
        if (pass == 0)
          for (size_t i = 0; i < n; i++) { uint32_t o = s.off[i], k = s.at[i]; E->fb[o] = s.t[k]; E->zb[o] = s.d[k]; }
        else
          for (size_t i = 0; i < n; i++) { uint32_t o = s.off[i]; int v = (E->fb[o] & 7) + s.dt[s.at[i]]; E->fb[o] = (uint8_t)((E->fb[o] & 0xf8) | (v < 0 ? 0 : v > 5 ? 5 : v)); }
        continue;
      }
      for (int j = 0; j < s.h; j++) {
        int y = s.y + j - y0;
        if (y < 0 || y >= H) continue;
        for (int i = 0; i < s.w; i++) {
          int x = s.x + i + dx;
          if (x < 0 || x >= W) continue;
          int o = y * W + x, k = j * s.w + i;
          if (pass == 0) {
            if (s.t[k] == 255) continue;
            E->fb[o] = s.t[k];
            E->zb[o] = s.d[k];
          } else if (s.dt[k]) {
            E->fb[o] = (uint8_t)((E->fb[o] & 0xf8) | std::max(0, std::min(5, (E->fb[o] & 7) + s.dt[k])));
          }
        }
      }
    }
  // Ball shadows, then sprites.
  for (size_t i = 0; i < scene.ballPos.size(); i++)
    if (scene.ballVisible[i]) shadow(scene.ballPos[i], y0, dx);
  for (auto &sp : scene.sprites) {
    if (!sp.visible) continue;
    double sx, sy, d;
    project(ei, sp.pos, sx, sy, d);
    const ToneImg *img = sp.ball ? &ball : sp.key == "wanderer" ? &wanderer[0] : sp.key.rfind("trail", 0) == 0 ? &trail[atoi(sp.key.c_str() + 5) & 3] : nullptr;
    if (img) sprite(*img, sx, sy, d, sp.bottom, y0, dx);
  }
  E->last = E->dirty;
}

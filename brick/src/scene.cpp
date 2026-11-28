#include "scene.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <algorithm>

const Palette PALETTES[3] = {
  {"gold", false, {"#0b0805", "#3a2914", "#60441c", "#a07430", "#dcaa4c", "#fff0b0"}},
  {"bone", false, {"#0a0a0c", "#2e2e32", "#4c4b4c", "#807d78", "#bdb8ad", "#f4f0e6"}},
  {"gold dither", true, {"#0d0905", "#0d0905", "#0d0905", "#f2c45a", "#f2c45a", "#f2c45a"}},
};

static const double S = 0.01;
static V3 P(double x, double y, double h = 0) { return V3(x - TW / 2, h, -y); }
static void hexRgb(const char *h, uint8_t out[3]) {
  unsigned n = (unsigned)strtoul(h + 1, nullptr, 16);
  out[0] = (n >> 16) & 255; out[1] = (n >> 8) & 255; out[2] = n & 255;
}
static double frand() { return rand() / (RAND_MAX + 1.0); }

struct Reader {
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
  void need(size_t n) { if (o + n > d.size()) { ok = false; o = d.size(); } }
  uint32_t u32() { need(4); if (!ok) return 0; uint32_t v; memcpy(&v, &d[o], 4); o += 4; return v; }
  int32_t i32() { return (int32_t)u32(); }
  float f32() { need(4); if (!ok) return 0; float v; memcpy(&v, &d[o], 4); o += 4; return v; }
  void f32n(float *out, int n) { for (int i = 0; i < n; i++) out[i] = f32(); }
  std::vector<uint8_t> u8s() {
    uint32_t n = u32();
    need((n + 3) / 4 * 4);
    if (!ok) return {};
    std::vector<uint8_t> v(d.begin() + o, d.begin() + o + n);
    o += (n + 3) / 4 * 4;
    return v;
  }
  std::string str() { auto v = u8s(); return std::string(v.begin(), v.end()); }
  std::vector<float> f32s() { uint32_t n = u32(); std::vector<float> v(n); for (auto &x : v) x = f32(); return v; }
  std::vector<uint32_t> u32s() { uint32_t n = u32(); std::vector<uint32_t> v(n); for (auto &x : v) x = u32(); return v; }
};

bool Scene::load(const std::string &sceneBin, const std::string &artBin) {
  Reader r;
  if (!r.open(sceneBin) || r.u32() != 0x314e4950) { fprintf(stderr, "scene: cannot read %s\n", sceneBin.c_str()); return false; }
  textures.resize(r.u32());
  for (auto &t : textures) { t.w = r.u32(); t.h = r.u32(); t.repeat = r.u32(); t.rgba = r.u8s(); }
  mats.resize(r.u32());
  for (auto &m : mats) {
    r.f32n(m.color, 3); r.f32n(m.emissive, 3);
    m.emissiveIntensity = r.f32(); m.roughness = r.f32(); m.metalness = r.f32(); m.envIntensity = r.f32();
    m.flags = r.u32(); m.map = r.i32(); m.emap = r.i32();
    r.f32n(m.mapM, 6); r.f32n(m.emM, 6);
    m.name = r.str();
    m.ei = m.emissiveIntensity;
  }
  nodes.resize(r.u32());
  for (auto &n : nodes) {
    n.name = r.str(); n.parent = r.i32();
    float pm[16]; r.f32n(pm, 16); n.parentM = M4::fromFloats(pm);
    float v[9]; r.f32n(v, 9);
    n.pos = V3(v[0], v[1], v[2]); n.rot = V3(v[3], v[4], v[5]); n.scale = V3(v[6], v[7], v[8]);
  }
  meshes.resize(r.u32());
  for (auto &m : meshes) {
    m.node = r.i32(); m.mat = r.i32(); m.flags = r.u32();
    float e[16]; r.f32n(e, 16); m.m = M4::fromFloats(e);
    m.P = r.f32s(); m.N = r.f32s(); m.U = r.f32s(); m.idx = r.u32s();
  }
  lights.resize(r.u32());
  for (auto &l : lights) {
    l.type = r.u32(); l.name = r.str();
    r.f32n(l.color, 3); l.intensity = r.f32(); r.f32n(l.pos, 3); r.f32n(l.target, 3); r.f32n(l.ground, 3);
    l.distance = r.f32(); l.decay = r.f32();
    l.cast = r.u32(); r.f32n(l.cam, 6); l.bias = r.f32(); l.mapW = r.f32(); l.mapH = r.f32();
    l.cur = l.intensity;
  }
  stars = r.f32s();
  r.f32n(starColor, 3); starSize = r.f32();
  inserts.resize(r.u32());
  for (auto &i : inserts) { i.key = r.str(); i.k = r.u32(); i.mat = r.u32(); i.ty = r.f32(); }
  env.resize(r.u32()); envW = r.u32(); envH = r.u32();
  for (auto &e : env) { e.rough = r.f32(); e.rgb.resize((size_t)envW * envH * 3); r.f32n(e.rgb.data(), (int)e.rgb.size()); }
  if (!r.ok) { fprintf(stderr, "scene: %s is truncated\n", sceneBin.c_str()); return false; }

  Reader a;
  if (!a.open(artBin)) { fprintf(stderr, "scene: cannot read %s\n", artBin.c_str()); return false; }
  wandererSrc.w = a.u32(); wandererSrc.h = a.u32(); wandererSrc.rgba = a.u8s();
  uint32_t np = a.u32();
  for (uint32_t i = 0; i < np; i++) {
    std::string name = a.str();
    Pic p;
    p.w = a.u32(); p.h = a.u32();
    p.px = a.f32s();
    pics[name] = p;
  }
  if (!a.ok) { fprintf(stderr, "scene: %s is truncated\n", artBin.c_str()); return false; }

  char buf[32];
  for (int i = 0; i < 2; i++) {
    snprintf(buf, sizeof buf, "flipper%d", i); nFlipper[i] = nodeIx(buf); mFlipper[i] = matIx(buf);
  }
  nPlunger = nodeIx("plunger"); nSpring = nodeIx("spring");
  for (int i = 0; i < 3; i++) {
    snprintf(buf, sizeof buf, "crystal%d", i); nCrystal[i] = nodeIx(buf);
    snprintf(buf, sizeof buf, "ring%d", i); nRing[i] = nodeIx(buf);
    snprintf(buf, sizeof buf, "bumper%d", i); mBumper[i] = matIx(buf); lBumper[i] = lightIx(buf);
    snprintf(buf, sizeof buf, "station_tgt%d", i); mStTgt[i] = matIx(buf);
    snprintf(buf, sizeof buf, "station_lamp%d", i); mStLamp[i] = matIx(buf);
    snprintf(buf, sizeof buf, "station%d", i); lStation[i] = lightIx(buf);
  }
  mSling[0] = matIx("sling_L"); mSling[1] = matIx("sling_R");
  for (int i = 0; i < 6; i++) { nDrop[i] = nodeIx(std::string("drop_") + DROP_IDS[i]); dropH[i] = 13; }
  mRamp[0] = matIx("ramp_rod"); mRamp[1] = matIx("ramp_building");
  mFruit = matIx("fruit"); mBuilding = matIx("building"); lTree = lightIx("tree");
  for (int i = 0; i < 8; i++) {
    snprintf(buf, sizeof buf, "barge%d", i); nBarge[i] = nodeIx(buf); mBarge[i] = matIx(buf);
    snprintf(buf, sizeof buf, "stone%d", i); nStone[i] = nodeIx(buf);
  }
  for (int i = 0; i < 4; i++) { snprintf(buf, sizeof buf, "lantern%d", i); lLantern[i] = lightIx(buf); }
  int missing = 0;
  for (int v : {nPlunger, nSpring, mFruit, mBuilding, lTree}) missing += v < 0;
  if (missing) fprintf(stderr, "scene: %d named objects missing\n", missing);

  // Wanderer sprites stand where the 3D figures were.
  for (int i = 0; i < 3; i++) {
    const StationDef &st = STATIONS[i];
    double bx = i == 1 ? st.cx + 34 : st.cx - st.nx * 20, by = i == 1 ? st.cy + 6 : st.cy - st.ny * 20;
    Sprite sp;
    sp.key = "wanderer";
    sp.bottom = true;
    sp.pos = P(bx, by, 0) * S;
    stationSprite[i] = (int)sprites.size();
    sprites.push_back(sp);
  }
  updateWorld();
  return true;
}

int Scene::matIx(const std::string &n) const { for (size_t i = 0; i < mats.size(); i++) if (mats[i].name == n) return (int)i; return -1; }
int Scene::nodeIx(const std::string &n) const { for (size_t i = 0; i < nodes.size(); i++) if (nodes[i].name == n) return (int)i; return -1; }
int Scene::lightIx(const std::string &n) const { for (size_t i = 0; i < lights.size(); i++) if (lights[i].name == n) return (int)i; return -1; }

std::vector<int> Scene::insertsOf(const std::string &key) const {
  std::vector<int> v;
  for (auto &i : inserts) if (i.key == key) v.push_back(i.mat);
  return v;
}

void Scene::setPalette(int i) {
  paletteIx = i;
  cache.clear();
  imageVersion++;
}

static Img drawBall(int n, const Palette &pal) {
  Img img;
  img.w = img.h = n;
  img.rgba.assign((size_t)n * n * 4, 0);
  double r = n / 2.0;
  V3 L = V3(-0.45, 0.6, 0.65).norm();
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      double dx = (x + 0.5 - r) / r, dy = (r - y - 0.5) / r, d2 = dx * dx + dy * dy;
      if (d2 > 1) continue;
      double nz = std::sqrt(1 - d2), lit = dx * L.x + dy * L.y + nz * L.z;
      int k = lit > 0.93 ? 5 : lit > 0.6 ? 4 : lit > 0.25 ? 3 : 2;
      if (d2 > (1 - 1.6 / r) * (1 - 1.6 / r)) k = std::min(k, 1);
      uint8_t *o = &img.rgba[(y * n + x) * 4];
      hexRgb(pal.ramp[k], o);
      o[3] = 255;
    }
  return img;
}

static Img wandererSprite(const Img &src, const Palette &pal) {
  static const char *GOLD[6] = {"#0b0805", "#3a2914", "#60441c", "#a07430", "#dcaa4c", "#fff0b0"};
  uint8_t gold[6][3];
  for (int k = 0; k < 6; k++) hexRgb(GOLD[k], gold[k]);
  const int PX = 4, PY = 2, w = src.w, h = src.h, W = w + 2 * PX, H = h + PY;
  Img img;
  img.w = W; img.h = H;
  img.rgba.assign((size_t)W * H * 4, 0);
  auto put = [&](int x, int y, int k) { uint8_t *o = &img.rgba[(y * W + x) * 4]; hexRgb(pal.ramp[k], o); o[3] = 255; };
  double cx = W / 2.0 - 2, cy = H * 0.5, rx = W / 2.0, ry = H * 0.55;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      double e = std::hypot((x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry);
      if (e < 0.55) put(x, y, 3); else if (e < 0.8) put(x, y, 2); else if (e < 1) put(x, y, 1);
    }
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const uint8_t *d = &src.rgba[(y * w + x) * 4];
      if (d[3] < 128) continue;
      int best = 0; double bd = 1e18;
      for (int k = 0; k < 6; k++) {
        double dd = std::pow(gold[k][0] - d[0], 2) + std::pow(gold[k][1] - d[1], 2) + std::pow(gold[k][2] - d[2], 2);
        if (dd < bd) { bd = dd; best = k; }
      }
      put(x + PX, y, best);
    }
  return img;
}

const Img &Scene::image(const std::string &key) {
  auto it = cache.find(key);
  if (it != cache.end()) return it->second;
  const Palette &pal = PALETTES[paletteIx];
  Img img;
  if (key == "wanderer") img = wandererSprite(wandererSrc, pal);
  else if (key.rfind("ball", 0) == 0) img = drawBall(atoi(key.c_str() + 4), pal);
  else if (key.rfind("trail", 0) == 0) {
    int k = atoi(key.c_str() + 5);
    static const int N[4] = {4, 3, 3, 2}, TONE[4] = {4, 3, 3, 2};
    int n = N[k];
    img.w = img.h = n;
    img.rgba.assign((size_t)n * n * 4, 0);
    uint8_t c[3];
    hexRgb(pal.ramp[TONE[k]], c);
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++) {
        bool on = n >= 4 ? ((x >= 1 && x < n - 1) || (y >= 1 && y < n - 1)) : true;
        if (!on) continue;
        uint8_t *o = &img.rgba[(y * n + x) * 4];
        o[0] = c[0]; o[1] = c[1]; o[2] = c[2]; o[3] = 255;
      }
  }
  return cache[key] = img;
}

std::string Scene::ballKey(double perPx) const {
  int n = std::max(6, (int)std::lround((2 * BALL_R * S) / perPx));
  return "ball" + std::to_string(n);
}

void Scene::updateWorld() {
  for (auto &n : nodes) {
    M4 local = M4::trs(n.pos, n.rot, n.scale);
    n.world = (n.parent >= 0 ? nodes[n.parent].world * n.parentM : n.parentM) * local;
  }
}

void Scene::update(double dt, const Physics &phys, const Game &game) {
  t += dt;
  const Flash &f = game.flash;
  auto blink = [&](double rate) { return std::sin(t * rate) > 0 ? 1.0 : 0.0; };
  auto setEI = [&](int m, double v) { if (m >= 0) mats[m].ei = (float)v; };
  auto setLI = [&](int l, double v) { if (l >= 0) lights[l].cur = (float)v; };

  // Balls: a shadow caster and a pixel sprite with a comet trail each.
  while (balls.size() < phys.balls.size()) {
    BallSprites bs;
    Sprite sp;
    sp.ball = true;
    sp.bottom = false;
    bs.sp = (int)sprites.size();
    sprites.push_back(sp);
    for (int k = 0; k < 4; k++) {
      Sprite tr;
      tr.key = "trail" + std::to_string(k);
      tr.bottom = false;
      bs.trail[k] = (int)sprites.size();
      sprites.push_back(tr);
    }
    balls.push_back(bs);
    ballPos.push_back(V3());
    ballVisible.push_back(false);
  }
  for (size_t i = 0; i < balls.size(); i++) {
    BallSprites &bs = balls[i];
    Sprite &sp = sprites[bs.sp];
    bool live = i < phys.balls.size();
    ballVisible[i] = sp.visible = live;
    if (!live) { for (int k = 0; k < 4; k++) sprites[bs.trail[k]].visible = false; bs.hist.clear(); continue; }
    const Ball &b = phys.balls[i];
    double sink = b.held ? -8 : 0;
    V3 pos = P(b.x, b.y, b.z + BALL_R + sink) * S;
    ballPos[i] = pos;
    sp.pos = pos;
    bs.hist.insert(bs.hist.begin(), pos);
    if (bs.hist.size() > 9) bs.hist.resize(9);
    bool fast = !b.held && std::hypot(b.vx, b.vy) > 1400;
    for (int k = 0; k < 4; k++) {
      Sprite &tr = sprites[bs.trail[k]];
      size_t hi = (size_t)(k + 1) * 2;
      tr.visible = fast && hi < bs.hist.size();
      if (hi < bs.hist.size()) tr.pos = bs.hist[hi];
    }
  }

  for (int i = 0; i < 2; i++) {
    if (nFlipper[i] >= 0) nodes[nFlipper[i]].rot.y = phys.flippers[i].angle;
    setEI(mFlipper[i], f.flip[i] > 0 ? 0.9 : 0);
  }
  double pull = phys.plungerCharge * 28;
  if (nPlunger >= 0) nodes[nPlunger].pos = P(PLUNGER_X, phys.plungerY() - 3, 13);
  if (nSpring >= 0) nodes[nSpring].scale.z = 1 - pull / 70;

  for (int i = 0; i < 3; i++) {
    double k = f.bumper[i] > 0 ? 1 : 0;
    setEI(mBumper[i], 0.22 + k * 5 + 0.06 * std::sin(t * 2 + i));
    setLI(lBumper[i], 0.05 + k * 0.5);
    if (nCrystal[i] >= 0) nodes[nCrystal[i]].rot.y += dt * (0.6 + k * 8);
    if (nRing[i] >= 0) nodes[nRing[i]].pos.y = 14 - k * 3;
  }
  for (int s = 0; s < 2; s++) setEI(mSling[s], f.sling[s] > 0 ? 4 : 0.05);

  for (int i = 0; i < 6; i++) {
    bool up = phys.dropActive(i);
    double target = up ? 13 : -16;
    dropH[i] += (target - dropH[i]) * std::min(1.0, dt * (up ? 10 : 25));
    if (nDrop[i] >= 0) nodes[nDrop[i]].pos.y = dropH[i];
  }

  for (int i = 0; i < 3; i++) {
    bool lit = game.litStation == i && game.state == ST_PLAY;
    double gone = game.stationGone[i];
    double want = lit && gone == 0 ? 1 : 0;
    appear[i] += (want - appear[i]) * std::min(1.0, dt * 3);
    double vis = appear[i];
    if (gone > 0) vis = frand() < gone / 1.2 ? 1 : 0;
    sprites[stationSprite[i]].visible = game.state != ST_PLAY || vis > 0.5;
    setLI(lStation[i], (lit ? 0.9 + 0.15 * std::sin(t * 3) : 0.03) + (gone > 0 ? 2 * gone : 0));
    setEI(mStLamp[i], lit ? 2.6 + 0.4 * std::sin(t * 9 + i) : 0.08);
    setEI(mStTgt[i], lit ? 0.3 + 1.6 * blink(7) : 0.05);
    bool goal = game.litShots & (SH_ST0 << i);
    for (int m : insertsOf("station" + std::to_string(i))) setEI(m, goal ? 3.5 * blink(16) : lit ? 3 * blink(7) : 0.05);
  }

  bool mb = game.multiball;
  const char *rampIds[2] = {"rod", "building"};
  for (int r = 0; r < 2; r++) {
    double lit = mb ? blink(9) : 0;
    setEI(mRamp[r], f.ramp[r] > 0 ? 3 * blink(30) : 0.05 + lit * 2);
    bool goal = game.litShots & (r == 0 ? SH_ROD : SH_BUILDING);
    auto ins = insertsOf(rampIds[r]);
    for (size_t k = 0; k < ins.size(); k++)
      setEI(ins[k], goal ? 3.5 * blink(16) : mb ? 3 * blink(9) : ((int)std::floor(t * 4) % 3 == (int)k ? 1.2 : 0.05));
  }
  for (int m : insertsOf("kickback")) setEI(m, game.kickback ? 1.2 + blink(5) * 1.5 : 0.05);
  bool orbitGoal = game.litShots & SH_ORBIT;
  for (int i = 0; i < 3; i++) for (int m : insertsOf("lane" + std::to_string(i))) setEI(m, game.lanes[i] ? 2.6 : 0.05);
  {
    auto ins = insertsOf("orbit");
    for (size_t k = 0; k < ins.size(); k++) setEI(ins[k], orbitGoal ? 3.5 * blink(16) : (int)std::floor(t * 4 + 1) % 3 == (int)k ? 1.2 : 0.05);
  }
  bool treeLit = game.modeReady && !game.hasMode && game.state == ST_PLAY;
  {
    auto ins = insertsOf("scoop");
    for (size_t k = 0; k < ins.size(); k++)
      setEI(ins[k], f.scoop > 0 ? 3 * blink(20) : treeLit ? 3.5 * blink(10) : ((int)std::floor(t * 3) % 2 == (int)k ? 1.2 : 0.05));
  }
  setEI(mFruit, 1.3 + std::sin(t * 1.5) * 0.4 + (f.scoop > 0 ? 4 * blink(20) : 0));
  setLI(lTree, 0.7 + (f.scoop > 0 ? 2 : 0));
  setEI(mBuilding, f.ramp[1] > 0 ? 2.5 * blink(25) : 0.5);

  for (int i = 0; i < 8; i++) {
    bool lit = game.stones[i];
    setEI(mBarge[i], f.stones > 0 ? 4 * blink(18) : lit ? 3.2 : 0.05);
    if (nStone[i] >= 0) nodes[nStone[i]].rot.y += dt * (lit ? 2 : 0.3);
    if (nBarge[i] >= 0) nodes[nBarge[i]].pos.y = 18 + std::sin(t * 1.3 + i) * 1.5;
  }
  for (int i = 0; i < 4; i++) setLI(lLantern[i], 1.3 + std::sin(t * 9 + i * 3) * 0.08);

  if (game.show > 0) {
    double band = std::fmod(t * 1400, 1500) - 200;
    for (auto &in : inserts) {
      double d = std::fabs(in.ty - band);
      mats[in.mat].ei = d < 90 ? 4 : mats[in.mat].ei * 0.3f;
    }
    double strobe = blink(24);
    for (int i = 0; i < 3; i++) setEI(mBumper[i], 0.5 + strobe * 4);
    for (int i = 0; i < 8; i++) setEI(mBarge[i], strobe ? 4 : 0.3);
  }
  updateWorld();
}

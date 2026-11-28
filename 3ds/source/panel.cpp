#include "panel.h"
#include <cmath>
#include <cstring>
#include <cstdlib>

// Drawing primitives follow brick/src/plates.cpp; the layout is the bottom screen's.
static const char *GLYPHS[8] = {"111010011", "101111001", "110011010", "011110111", "100111101", "111001011", "010111100", "101010111"};
static const uint8_t GOLD[6][3] = {{0x0b, 0x08, 0x05}, {0x3a, 0x29, 0x14}, {0x60, 0x44, 0x1c}, {0xa0, 0x74, 0x30}, {0xdc, 0xaa, 0x4c}, {0xff, 0xf0, 0xb0}};
static void hexRgb(const char *h, uint8_t out[3]) {
  unsigned n = (unsigned)strtoul(h + 1, nullptr, 16);
  out[0] = (n >> 16) & 255; out[1] = (n >> 8) & 255; out[2] = n & 255;
}
static const double RECORD_STEP = 10000;
static const int COL[3] = {12, 110, 209}, COLW = 99;
static const int DMD_W = 128 * Panel::DMD_P, DMD_H = 32 * Panel::DMD_P;

void Panel::frame() {
  // The plate never changes: draw it once, copy it every frame.
  static uint8_t cached[W * H];
  static bool ready = false;
  if (ready) { memcpy(buf, cached, sizeof buf); return; }
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      int d = std::min(std::min(x, y), std::min(W - 1 - x, H - 1 - y));
      int tone;
      if (d == 0) tone = 0;
      else if (d == 1) tone = 4;
      else if (d == 2) tone = 3;
      else if (d == 3) tone = 2;
      else if (d == 10) tone = 0;
      else if (d == 11) tone = 2;
      else tone = 1;
      if (d > 11 && (y * 37) % 23 == 0 && (x * 7 + y) % 4 != 0) tone = 2;
      px(x, y, tone);
    }
  int k = 0;
  for (int x = 12; x + 3 < W - 11; x += 5) { glyph(x, 5, k++, 0, 2); glyph(x, H - 8, k++, 0, 2); }
  for (int y = 12; y + 3 < H - 11; y += 5) { glyph(5, y, k++, 0, 2); glyph(W - 8, y, k++, 0, 2); }
  int rv[4][2] = {{7, 7}, {W - 8, 7}, {7, H - 8}, {W - 8, H - 8}};
  for (auto &r : rv)
    for (int dy = -2; dy <= 2; dy++)
      for (int dx = -2; dx <= 2; dx++) {
        int d2 = dx * dx + dy * dy;
        if (d2 > 5) continue;
        px(r[0] + dx, r[1] + dy, d2 == 0 ? 5 : (dx < 0 || dy < 0) && d2 <= 2 ? 4 : d2 <= 2 ? 3 : 0);
      }
  // The display window, sunk into the plate: dark lip above and left, lit below and right.
  int x0 = DMD_X - 3, y0 = DMD_Y - 3, x1 = DMD_X + DMD_W + 2, y1 = DMD_Y + DMD_H + 2;
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      int l = x - x0, r = x1 - x, u = y - y0, b = y1 - y;
      int e = std::min(std::min(l, r), std::min(u, b));
      bool lit = (b == e || r == e) && !(u == e || l == e);
      px(x, y, e == 0 ? (lit ? 3 : 0) : e == 1 ? (lit ? 2 : 0) : 0);
    }
  for (int c = 1; c < 3; c++)
    for (int y = DMD_Y + DMD_H + 8; y < H - 14; y++) { px(COL[c] - 2, y, 0); px(COL[c] - 1, y, 2); }
  memcpy(cached, buf, sizeof buf);
  ready = true;
}

void Panel::glyph(int x, int y, int k, int tone, int shade) {
  const char *gl = GLYPHS[((k * 2654435761u) >> 7) % 8];
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < 3; c++)
      if (gl[r * 3 + c] == '1') {
        if (shade >= 0 && !(r < 2 && gl[(r + 1) * 3 + c] == '1')) px(x + c, y + r + 1, shade);
        px(x + c, y + r, tone);
      }
}

void Panel::text(const std::string &s, int x, int y, int tone, int scale) {
  for (char ch : s) {
    const char *gl = dmdGlyph(ch);
    if (gl)
      for (int r = 0; r < 7; r++)
        for (int c = 0; c < 5; c++)
          if (gl[r * 6 + c] == '#')
            for (int sy = 0; sy < scale; sy++)
              for (int sx = 0; sx < scale; sx++) px(x + c * scale + sx, y + r * scale + sy, tone);
    x += 6 * scale;
  }
}

void Panel::textCx(const std::string &s, int cx, int y, int tone, int scale) { text(s, cx - textW(s, scale) / 2, y, tone, scale); }

void Panel::engraved(const std::string &s, int cx, int y) {
  int x = cx - textW(s) / 2;
  text(s, x, y + 1, 2);
  text(s, x, y, 0);
}

bool Panel::lampState(bool on, int y) {
  int k = lampIx++;
  if (on && !was[k]) flashes[k] = t;
  was[k] = on;
  bool lit = on;
  auto f = flashes.find(k);
  if (on && f != flashes.end() && t - f->second < 0.8) lit = std::fmod((t - f->second) * 10, 2.0) < 1;
  if (g->show > 0) {
    double band = H + 60 - std::fmod(t * 500, H + 120.0);
    lit = lit || std::fabs(y - band) < 18;
  }
  if (g->state == ST_ATTRACT || g->state == ST_OVER) lit = lit || (k + (int)std::floor(t * 9)) % 6 == 0;
  return lit;
}

void Panel::lamp(int cx, int cy, int r, bool lit, bool diamond) {
  for (int dy = -r - 1; dy <= r + 1; dy++)
    for (int dx = -r - 1; dx <= r + 1; dx++) {
      double d = diamond ? std::abs(dx) + std::abs(dy) * 0.85 : std::sqrt((double)(dx * dx + dy * dy));
      if (d <= r - 1) px(cx + dx, cy + dy, lit ? (d <= r * 0.45 && dx <= 0 && dy <= 0 ? 5 : 4) : (dx == -r / 2 && dy == -r / 2 ? 3 : 2));
      else if (d <= r) px(cx + dx, cy + dy, lit ? 3 : 0);
      else if (lit && d <= r + 1 && at(cx + dx, cy + dy) < 2) px(cx + dx, cy + dy, 2);
    }
}

void Panel::labelLamp(const std::string &label, int x, int y, bool on) {
  bool lit = lampState(on, y);
  lamp(x + 5, y + 3, 4, lit);
  if (lit) text(label, x + 12, y, 4);
  else { text(label, x + 12, y + 1, 2); text(label, x + 12, y, 0); }
}

void Panel::wanderer(const Img &src, int x, int y, bool lit) {
  if (lit)
    for (int j = -2; j < src.h + 1; j++)
      for (int i = -1; i < src.w + 1; i++) {
        double e = std::hypot((i + 0.5 - src.w / 2.0) / (src.w / 2.0 + 1), (j + 0.5 - src.h * 0.5) / (src.h * 0.55));
        if (e < 1 && at(x + i, y + j) <= 2) px(x + i, y + j, e < 0.55 ? 3 : e < 0.8 ? 2 : at(x + i, y + j));
      }
  for (int j = 0; j < src.h; j++)
    for (int i = 0; i < src.w; i++) {
      const uint8_t *d = &src.rgba[(j * src.w + i) * 4];
      if (d[3] < 128) continue;
      int best = 0, bd = 1 << 30;
      for (int k = 0; k < 6; k++) {
        int dd = (GOLD[k][0] - d[0]) * (GOLD[k][0] - d[0]) + (GOLD[k][1] - d[1]) * (GOLD[k][1] - d[1]) + (GOLD[k][2] - d[2]) * (GOLD[k][2] - d[2]);
        if (dd < bd) { bd = dd; best = k; }
      }
      if (lit) px(x + i, y + j, best);
      else {
        if (at(x + i, y + j + 1) == 1) px(x + i, y + j + 1, 2);
        px(x + i, y + j, best >= 4 ? 2 : 0);
      }
    }
}

void Panel::update(double dt, const Game &game, const Scene &scene, const DMD &dmd) {
  g = &game;
  t += dt;
  lampIx = 0;
  frame();
  bool play = g->state == ST_PLAY;
  const int top = DMD_Y + DMD_H + 9;

  // Column 1: wanderers, stones, paths, bonus.
  {
    int x = COL[0], cx = x + COLW / 2;
    engraved("WANDERERS", cx, top);
    for (int i = 0; i < 3; i++) wanderer(scene.wandererSrc, x + 8 + i * 29, top + 10, lampState(g->found > i || g->multiball, top + 25));
    int y = top + 47;
    engraved("STONES", cx, y);
    for (int i = 0; i < 8; i++) {
      int cy = y + 15 + (i / 4) * 13;
      lamp(x + 17 + (i % 4) * 22, cy, 5, lampState(g->stones[i], cy), true);
    }
    y += 43;
    engraved("PATHS", cx, y);
    for (int i = 0; i < 3; i++) lamp(cx - 22 + i * 22, y + 15, 4, lampState(play && g->lanes[i], y + 15));
    y += 26;
    engraved("BONUS X", cx, y);
    for (int n = 2; n <= 6; n++) {
      int bx = cx - 26 + (n - 2) * 12;
      bool lit = lampState(play && g->bonusX >= n, y + 12);
      std::string s = std::to_string(n);
      if (lit) text(s, bx, y + 10, 4);
      else { text(s, bx, y + 11, 2); text(s, bx, y + 10, 0); }
    }
  }

  // Column 2: journeys, ball.
  {
    int x = COL[1], cx = x + COLW / 2;
    engraved("JOURNEYS", cx, top);
    auto journey = [&](int id) {
      bool running = g->hasMode && g->mode.id == id;
      bool done = id == M_BOUNTIFUL ? g->journeyCount() >= 3 : (g->journeysDone >> id) & 1;
      return running ? std::sin(t * 9) > 0 : done;
    };
    labelLamp("LIAHONA", x + 6, top + 11, journey(M_LIAHONA));
    labelLamp("IRON ROD", x + 6, top + 24, journey(M_ROD));
    labelLamp("STORM", x + 6, top + 37, journey(M_STORM));
    labelLamp("BOUNTIFUL", x + 6, top + 50, journey(M_BOUNTIFUL));
    bool treeLit = play && g->modeReady && !g->hasMode;
    labelLamp("SEEK TREE", x + 6, top + 66, treeLit && std::sin(t * 6) > 0);
    int y = top + 84;
    engraved("BALL", cx, y);
    for (int n = 1; n <= 3; n++) {
      int bx = cx - 30 + (n - 1) * 24;
      bool lit = lampState(play && g->ball == n, y + 17);
      std::string d(1, (char)('0' + n));
      if (lit) { text(d, bx + 1, y + 11, 3, 2); text(d, bx, y + 10, 5, 2); }
      else { text(d, bx, y + 11, 2, 2); text(d, bx, y + 10, 0, 2); }
    }
    bool lit = lampState(g->extraBalls > 0, y + 30);
    if (lit) textCx("SHOOT AGAIN", cx, y + 29, 4);
    else { textCx("SHOOT AGAIN", cx, y + 30, 2); textCx("SHOOT AGAIN", cx, y + 29, 0); }
  }

  // Column 3: saves and modes, and the record.
  {
    int x = COL[2], cx = x + COLW / 2;
    labelLamp("KICKBACK", x + 6, top + 1, play && g->kickback);
    labelLamp("BALL SAVE", x + 6, top + 14, play && g->saveTimer > 0 && (g->saveTimer > 3 || std::sin(t * 12) > 0));
    labelLamp("MULTIBALL", x + 6, top + 27, play && g->multiball && std::sin(t * 7) > -0.3);
    labelLamp("SKILL SHOT", x + 6, top + 40, play && g->time < g->skillUntil && std::sin(t * 10) > 0);
    int y = top + 57;
    engraved("THE RECORD", cx, y);
    if (g->state != ST_ATTRACT) recordScore = g->score;
    const int cols = 18, rows = (H - 14 - (y + 11)) / 5, cap = cols * rows;
    int glyphs = (int)std::min<int64_t>((int64_t)(recordScore / RECORD_STEP), cap * 2);
    if (glyphs > lastGlyphs) stylusT = t;
    if (glyphs < lastGlyphs) stylusT = -1;
    lastGlyphs = glyphs;
    bool sealed = g->state == ST_OVER || g->state == ST_INITIALS;
    double band = H + 60 - std::fmod(t * 500, H + 120.0);
    for (int i = 0; i < std::min(glyphs, cap); i++) {
      int gx = x + 5 + (i % cols) * 5, gy = y + 11 + (i / cols) * 5;
      bool gilded = i < glyphs - cap;
      int tone = gilded ? 3 : 0, shade = gilded ? 1 : 2;
      if (sealed && std::sin(t * 2.5 - gy * 0.03) > 0.5) { tone = gilded ? 5 : 3; shade = 1; }
      if (g->show > 0 && std::fabs(gy - band) < 14) { tone = 4; shade = 1; }
      bool newest = i == (glyphs - 1) % cap;
      if (newest && stylusT >= 0 && t - stylusT < 0.35) { tone = 5; shade = 3; }
      glyph(gx, gy, i, tone, shade);
    }
  }
  changed = memcmp(buf, prev, sizeof buf) != 0 || memcmp(dmd.levels, prevLevels, sizeof prevLevels) != 0;
  if (changed) { memcpy(prev, buf, sizeof buf); memcpy(prevLevels, dmd.levels, sizeof prevLevels); }
}

// Dots: 2x2 cells with a dim corner so the matrix reads as dots, as the Brick's
// round-dot shader does at larger pitches.
void Panel::dmdPixel(const DMD &dmd, int x, int y, uint8_t out[3]) const {
  static const float K[4] = {0.07f, 0.35f, 0.65f, 1.0f};
  int dx = x - DMD_X, dy = y - DMD_Y;
  float k = K[dmd.levels[(dy / DMD_P) * 128 + dx / DMD_P] & 3];
  if (dx % DMD_P == DMD_P - 1 && dy % DMD_P == DMD_P - 1) k *= 0.3f;
  for (int c = 0; c < 3; c++) out[c] = (uint8_t)(dmd.color[c] * k);
}

void Panel::rgb(const DMD &dmd, int paletteIx, uint8_t *out) const {
  uint8_t ramp[6][3];
  for (int k = 0; k < 6; k++) hexRgb(PALETTES[paletteIx].ramp[k], ramp[k]);
  for (int i = 0; i < W * H; i++) memcpy(out + i * 3, ramp[buf[i]], 3);
  for (int y = DMD_Y; y < DMD_Y + DMD_H; y++)
    for (int x = DMD_X; x < DMD_X + DMD_W; x++) dmdPixel(dmd, x, y, out + (y * W + x) * 3);
}

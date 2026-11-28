#include "plates.h"
#include <cmath>
#include <cstring>
#include <cstdlib>

// 3x3 glyph strokes, the same "Reformed Egyptian"-like set as the playfield border (src/textures.js).
static const char *GLYPHS[8] = {"111010011", "101111001", "110011010", "011110111", "100111101", "111001011", "010111100", "101010111"};
static const char *GOLD[6] = {"#0b0805", "#3a2914", "#60441c", "#a07430", "#dcaa4c", "#fff0b0"};
static void hexRgb(const char *h, uint8_t out[3]) {
  unsigned n = (unsigned)strtoul(h + 1, nullptr, 16);
  out[0] = (n >> 16) & 255; out[1] = (n >> 8) & 255; out[2] = n & 255;
}
static const double RECORD_STEP = 10000; // points per engraved glyph

void Plates::frame() {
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
      // A few faint brushed streaks across the metal.
      if (d > 11 && (y * 37) % 23 == 0 && (x * 7 + y) % 4 != 0) tone = 2;
      px(x, y, tone);
    }
  // Glyph band round the rim.
  int k = side * 5;
  for (int x = 12; x + 3 < W - 11; x += 5) { glyph(x, 5, k++, 0, 2); glyph(x, H - 8, k++, 0, 2); }
  for (int y = 12; y + 3 < H - 11; y += 5) { glyph(5, y, k++, 0, 2); glyph(W - 8, y, k++, 0, 2); }
  // Rivets.
  int rv[4][2] = {{7, 7}, {W - 8, 7}, {7, H - 8}, {W - 8, H - 8}};
  for (auto &r : rv)
    for (int dy = -2; dy <= 2; dy++)
      for (int dx = -2; dx <= 2; dx++) {
        int d2 = dx * dx + dy * dy;
        if (d2 > 5) continue;
        px(r[0] + dx, r[1] + dy, d2 == 0 ? 5 : (dx < 0 || dy < 0) && d2 <= 2 ? 4 : d2 <= 2 ? 3 : 0);
      }
}

void Plates::glyph(int x, int y, int k, int tone, int shade) {
  const char *g = GLYPHS[((k * 2654435761u) >> 7) % 8];
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < 3; c++)
      if (g[r * 3 + c] == '1') {
        if (shade >= 0 && !(r < 2 && g[(r + 1) * 3 + c] == '1')) px(x + c, y + r + 1, shade);
        px(x + c, y + r, tone);
      }
}

void Plates::text(const std::string &s, int x, int y, int tone, int scale) {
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

void Plates::textCx(const std::string &s, int y, int tone, int scale) { text(s, (W - textW(s, scale)) / 2, y, tone, scale); }

// Cut into the plate: a dark groove with the lit lower edge.
void Plates::engraved(const std::string &s, int y) {
  int x = (W - textW(s)) / 2;
  text(s, x, y + 1, 2);
  text(s, x, y, 0);
}

// A lamp's look this frame: its own state, a flash when it comes on, the light-show
// sweep, and the attract chase between games.
bool Plates::lampState(bool on, int y) {
  int k = lampIx++;
  if (on && !was[k]) flashes[k] = t;
  was[k] = on;
  bool lit = on;
  auto f = flashes.find(k);
  if (on && f != flashes.end() && t - f->second < 0.8) lit = std::fmod((t - f->second) * 10, 2.0) < 1;
  if (g->show > 0) {
    double band = H + 60 - std::fmod(t * 700, H + 120.0);
    lit = lit || std::fabs(y - band) < 22;
  }
  if (g->state == ST_ATTRACT || g->state == ST_OVER) lit = lit || (k + (int)std::floor(t * 9)) % 6 == 0;
  return lit;
}

void Plates::lamp(int cx, int cy, int r, bool lit, bool diamond) {
  for (int dy = -r - 1; dy <= r + 1; dy++)
    for (int dx = -r - 1; dx <= r + 1; dx++) {
      double d = diamond ? std::abs(dx) + std::abs(dy) * 0.85 : std::sqrt((double)(dx * dx + dy * dy));
      if (d <= r - 1) px(cx + dx, cy + dy, lit ? (d <= r * 0.45 && dx <= 0 && dy <= 0 ? 5 : 4) : (dx == -r / 2 && dy == -r / 2 ? 3 : 2));
      else if (d <= r) px(cx + dx, cy + dy, lit ? 3 : 0);
      else if (lit && d <= r + 1 && at(cx + dx, cy + dy) < 2) px(cx + dx, cy + dy, 2);
    }
}

void Plates::labelLamp(const std::string &label, int y, bool on) {
  bool lit = lampState(on, y);
  lamp(17, y + 3, 4, lit);
  if (lit) text(label, 24, y, 4);
  else { text(label, 24, y + 1, 2); text(label, 24, y, 0); }
}

void Plates::pic(const Pic &p, int x, int y, bool lit) {
  for (int j = 0; j < p.h; j++)
    for (int i = 0; i < p.w; i++) {
      float v = p.px[j * p.w + i];
      if (v <= 0) continue;
      int tone = lit ? (v > 0.8f ? 5 : v > 0.5f ? 4 : 3) : (v > 0.6f ? 2 : 0);
      px(x + i, y + j, tone);
    }
}

void Plates::wanderer(const Img &src, int x, int y, bool lit) {
  if (lit) // stepped lantern glow behind a found wanderer, as on the playfield sprite
    for (int j = -2; j < src.h + 1; j++)
      for (int i = -1; i < src.w + 1; i++) {
        double e = std::hypot((i + 0.5 - src.w / 2.0) / (src.w / 2.0 + 1), (j + 0.5 - src.h * 0.5) / (src.h * 0.55));
        if (e < 1 && at(x + i, y + j) <= 2) px(x + i, y + j, e < 0.55 ? 3 : e < 0.8 ? 2 : at(x + i, y + j));
      }
  uint8_t gold[6][3];
  for (int k = 0; k < 6; k++) hexRgb(GOLD[k], gold[k]);
  for (int j = 0; j < src.h; j++)
    for (int i = 0; i < src.w; i++) {
      const uint8_t *d = &src.rgba[(j * src.w + i) * 4];
      if (d[3] < 128) continue;
      int best = 0, bd = 1 << 30;
      for (int k = 0; k < 6; k++) {
        int dd = (gold[k][0] - d[0]) * (gold[k][0] - d[0]) + (gold[k][1] - d[1]) * (gold[k][1] - d[1]) + (gold[k][2] - d[2]) * (gold[k][2] - d[2]);
        if (dd < bd) { bd = dd; best = k; }
      }
      if (lit) px(x + i, y + j, best);
      else {
        if (at(x + i, y + j + 1) == 1) px(x + i, y + j + 1, 2);
        px(x + i, y + j, best >= 4 ? 2 : 0); // engraved figure; the lantern keeps a faint gleam
      }
    }
}

void Plates::drawLeft(const Scene &scene) {
  frame();
  bool play = g->state == ST_PLAY;
  engraved("WANDERERS", 15);
  for (int i = 0; i < 3; i++) wanderer(scene.wandererSrc, 10 + i * 26, 26, lampState(g->found > i || g->multiball, 40));

  engraved("STONES", 64);
  for (int y = 75; y < 130; y++) px(48 + (int)std::lround(std::sin(y * 0.55) * 1.5), y, 0); // the great deep
  for (int i = 0; i < 8; i++) {
    int col = i < 4 ? 0 : 1, row = i % 4, cy = 80 + (3 - row) * 14;
    lamp(col ? 62 : 34, cy, 5, lampState(g->stones[i], cy), true);
  }

  engraved("JOURNEYS", 140);
  auto journey = [&](int id) {
    bool running = g->hasMode && g->mode.id == id;
    bool done = id == M_BOUNTIFUL ? g->journeyCount() >= 3 : (g->journeysDone >> id) & 1;
    return running ? std::sin(t * 9) > 0 : done;
  };
  labelLamp("LIAHONA", 150, journey(M_LIAHONA));
  labelLamp("IRON ROD", 163, journey(M_ROD));
  labelLamp("STORM", 176, journey(M_STORM));
  labelLamp("BOUNTIFUL", 189, journey(M_BOUNTIFUL));
  bool treeLit = play && g->modeReady && !g->hasMode;
  labelLamp("SEEK TREE", 206, treeLit && std::sin(t * 6) > 0);

  auto pp = [&](const char *name, int y, bool lit) {
    auto it = scene.pics.find(name);
    if (it != scene.pics.end()) pic(it->second, (W - it->second.w) / 2, y, lampState(lit, y + 16));
  };
  pp("tree", 224, treeLit || g->flash.scoop > 0);
  pp("wave", 268, g->flash.stones > 0);
  pp("plates", 312, g->state == ST_OVER || g->state == ST_INITIALS);
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < 13; c++) glyph(16 + c * 5, 344 + r * 7, 900 + r * 13 + c, 0, 2);
}

void Plates::drawRight() {
  frame();
  bool play = g->state == ST_PLAY;
  engraved("BALL", 15);
  for (int n = 1; n <= 3; n++) {
    int x = 21 + (n - 1) * 22;
    bool lit = lampState(play && g->ball == n, 33);
    std::string d(1, (char)('0' + n));
    if (lit) { text(d, x + 1, 27, 3, 2); text(d, x, 26, 5, 2); }
    else { text(d, x, 27, 2, 2); text(d, x, 26, 0, 2); }
  }
  {
    bool lit = lampState(g->extraBalls > 0, 49);
    if (lit) textCx("SHOOT AGAIN", 46, 4);
    else { textCx("SHOOT AGAIN", 47, 2); textCx("SHOOT AGAIN", 46, 0); }
  }

  engraved("BONUS", 62);
  for (int n = 2; n <= 6; n++) {
    int x = 13 + (n - 2) * 15;
    bool lit = lampState(play && g->bonusX >= n, 77);
    std::string s = std::to_string(n) + "X";
    if (lit) { text(s, x, 74, 4); }
    else { text(s, x, 75, 2); text(s, x, 74, 0); }
  }

  engraved("PATHS", 90);
  for (int i = 0; i < 3; i++) lamp(32 + i * 16, 104, 4, lampState(play && g->lanes[i], 104));
  labelLamp("KICKBACK", 116, play && g->kickback);
  labelLamp("BALL SAVE", 129, play && g->saveTimer > 0 && (g->saveTimer > 3 || std::sin(t * 12) > 0));
  labelLamp("MULTIBALL", 142, play && g->multiball && std::sin(t * 7) > -0.3);
  labelLamp("SKILL SHOT", 155, play && g->time < g->skillUntil && std::sin(t * 10) > 0);

  // The record: one glyph per RECORD_STEP points, a stylus flash on the newest,
  // gilded on the second pass round the plate, sealed (pulsing) at game over.
  engraved("THE RECORD", 174);
  if (g->state != ST_ATTRACT) recordScore = g->score;
  const int cols = 15, rows = 37, cap = cols * rows;
  int glyphs = (int)std::min<int64_t>((int64_t)(recordScore / RECORD_STEP), cap * 2);
  if (glyphs > lastGlyphs) stylusT = t;
  if (glyphs < lastGlyphs) stylusT = -1;
  lastGlyphs = glyphs;
  bool sealed = g->state == ST_OVER || g->state == ST_INITIALS;
  double band = H + 60 - std::fmod(t * 700, H + 120.0);
  for (int i = 0; i < std::min(glyphs, cap); i++) {
    int x = 11 + (i % cols) * 5, y = 186 + (i / cols) * 5;
    bool gilded = i < glyphs - cap;
    int tone = gilded ? 3 : 0, shade = gilded ? 1 : 2;
    if (sealed && std::sin(t * 2.5 - y * 0.03) > 0.5) { tone = gilded ? 5 : 3; shade = 1; }
    if (g->show > 0 && std::fabs(y - band) < 18) { tone = 4; shade = 1; }
    bool newest = i == (glyphs - 1) % cap;
    if (newest && stylusT >= 0 && t - stylusT < 0.35) { tone = 5; shade = 3; }
    glyph(x, y, i, tone, shade);
  }
}

void Plates::update(double dt, const Game &game, const Scene &scene) {
  g = &game;
  t += dt;
  lampIx = 0;
  side = 0;
  drawLeft(scene);
  side = 1;
  drawRight();
  bool diff = paletteIx != scene.paletteIx || memcmp(buf, prev, sizeof buf) != 0;
  changed = diff;
  if (!diff) return;
  memcpy(prev, buf, sizeof buf);
  paletteIx = scene.paletteIx;
  uint8_t ramp[6][3];
  for (int k = 0; k < 6; k++) hexRgb(PALETTES[paletteIx].ramp[k], ramp[k]);
  Img *out[2] = {&left, &right};
  for (int s = 0; s < 2; s++) {
    out[s]->w = W; out[s]->h = H;
    out[s]->rgba.resize((size_t)W * H * 4);
    for (int i = 0; i < W * H; i++) {
      const uint8_t *c = ramp[buf[s][i]];
      uint8_t *o = &out[s]->rgba[i * 4];
      o[0] = c[0]; o[1] = c[1]; o[2] = c[2]; o[3] = 255;
    }
  }
}

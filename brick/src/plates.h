// The side bars on the Brick: two engraved golden plates with backglass-style lamps
// for the game's progress, and "the record", a glyph field that engraves itself as
// the score grows. Drawn in palette tones at the table's pixel scale (96x384 each).
#pragma once
#include "scene.h"

class Plates {
public:
  static const int W = 96, H = 384;
  Img left, right;      // RGBA, current palette
  bool changed = true;  // set when either image differs from the last frame
  void update(double dt, const Game &game, const Scene &scene);

private:
  uint8_t buf[2][W * H];  // palette tone 0..5 per pixel
  uint8_t prev[2][W * H];
  int side = 0;           // plate being drawn
  int lampIx = 0;         // running lamp number, for chase patterns
  double t = 0;
  int paletteIx = -1;
  const Game *g = nullptr;
  std::map<int, double> flashes; // lamp number -> time it lit
  std::map<int, bool> was;
  int64_t recordScore = 0;  // score shown by the record (kept through attract)
  int lastGlyphs = 0;
  double stylusT = -1;

  void px(int x, int y, int tone) { if (x >= 0 && y >= 0 && x < W && y < H) buf[side][y * W + x] = (uint8_t)tone; }
  int at(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H ? buf[side][y * W + x] : 0; }
  void frame();
  void text(const std::string &s, int x, int y, int tone, int scale = 1);
  void engraved(const std::string &s, int y);  // centred, cut into the plate
  void textCx(const std::string &s, int y, int tone, int scale = 1);
  int textW(const std::string &s, int scale = 1) const { return (int)s.size() * 6 * scale - scale; }
  bool lampState(bool on, int y);
  void lamp(int cx, int cy, int r, bool on, bool diamond = false);
  void labelLamp(const std::string &label, int y, bool on);
  void glyph(int x, int y, int k, int tone, int shade);
  void pic(const Pic &p, int x, int y, bool lit);
  void wanderer(const Img &src, int x, int y, bool lit);
  void drawLeft(const Scene &scene);
  void drawRight();
};

// The bottom screen: one engraved golden plate (the Brick's progress plates,
// brick/src/plates.cpp, laid out in three columns) with the dot-matrix display set
// into its top. Drawn in palette tones; the display dots in the display colour.
#pragma once
#include "scene.h"

class Panel {
public:
  static const int W = 320, H = 240;
  static const int DMD_X = 32, DMD_Y = 12, DMD_P = 2; // display window: 128x32 dots at 2 px
  uint8_t buf[W * H]; // tones
  bool changed = true; // plate or display differs from the previous frame
  void update(double dt, const Game &game, const Scene &scene, const DMD &dmd);
  // Colour of the display dot pixel at screen (x, y) inside the window.
  void dmdPixel(const DMD &dmd, int x, int y, uint8_t out[3]) const;
  // RGB of the whole screen (host shots): tones through the palette, display on top.
  void rgb(const DMD &dmd, int paletteIx, uint8_t *out /* W*H*3, row-major */) const;

private:
  int lampIx = 0;
  double t = 0;
  const Game *g = nullptr;
  std::map<int, double> flashes;
  std::map<int, bool> was;
  int64_t recordScore = 0;
  int lastGlyphs = 0;
  double stylusT = -1;
  uint8_t prev[W * H];
  uint8_t prevLevels[128 * 32];

  void px(int x, int y, int tone) { if (x >= 0 && y >= 0 && x < W && y < H) buf[y * W + x] = (uint8_t)tone; }
  int at(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H ? buf[y * W + x] : 0; }
  void frame();
  void text(const std::string &s, int x, int y, int tone, int scale = 1);
  void engraved(const std::string &s, int cx, int y);
  void textCx(const std::string &s, int cx, int y, int tone, int scale = 1);
  int textW(const std::string &s, int scale = 1) const { return (int)s.size() * 6 * scale - scale; }
  bool lampState(bool on, int y);
  void lamp(int cx, int cy, int r, bool on, bool diamond = false);
  void labelLamp(const std::string &label, int x, int y, bool on);
  void glyph(int x, int y, int k, int tone, int shade);
  void wanderer(const Img &src, int x, int y, bool lit);
};

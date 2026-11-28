// Port of src/dmd.js: the 128x32 dot-matrix display, drawn into an RGBA image.
#pragma once
#include "game.h"
#include <map>
#include <functional>

const char *dmdGlyph(char c); // 5x7 font rows joined by '|', or null

struct Pic { int w = 0, h = 0; std::vector<float> px; };

class DMD {
public:
  float buf[128 * 32];
  std::deque<DmdMsg> q;
  bool hasMsg = false;
  DmdMsg msg;
  double age = 0, t = 0;
  bool paused = false;
  std::map<std::string, Pic> pics;
  uint8_t color[3] = {242, 196, 90};
  // Output image: the dots at `pitch` px inside a framed border, RGBA.
  int pitch = 4, border = 6;
  uint8_t levels[128 * 32]; // 0..3 per dot, drawn as round dots by the renderer
  int imageW() const { return 128 * pitch + 2 * border; }
  int imageH() const { return 32 * pitch + 2 * border; }
  // Worth showing: a scene is playing, or the game isn't in normal play.
  bool wanted = true;

  void message(const DmdMsg &m);
  void queue(const DmdMsg &m) { q.push_back(m); }
  void setColor(const char *hex);
  void update(double dt, const Game &g);

private:
  void text(const std::string &s, int x, int y, int scale = 1, float v = 1);
  void set(int x, int y, float v) { if (x >= 0 && y >= 0 && x < 128 && y < 32) buf[y * 128 + x] = v; }
  void blit(const Pic &p, int x0, int y0, float v, std::function<float(int, int, float)> fx);
  std::function<float(int, int, float)> picFx(const std::string &name, double age);
  void textIn(const std::string &s, int x0, int x1, int y, int scale, int n);
  bool sceneWithPic(const DmdMsg &m, double age);
  void centred(const std::string &s, int y, int scale = 1, float v = 1);
  void initials(const Game &g);
  void draw();
};

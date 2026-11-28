// The table on the top screen, in stereo: the baked strips (3ds/data/table.bin), one per
// eye, a 240-row window of which follows the ball; the animated parts' baked states
// picked from the values scene.cpp computes, and the pixel sprites (balls, trails,
// wanderers) depth-tested on top. Everything is palette tone indices (0..5, the material
// family in the top 5 bits, see colors.h) until the final colour lookup.
#pragma once
#include "scene.h"
#include <cstdint>
#include <string>
#include <vector>

struct ViewKey { int type = 0, ix = -1, field = 0, comp = 0; float period = 0, range = 1; };
struct EyeState {
  int x = 0, y = 0, w = 0, h = 0;
  std::vector<uint8_t> t; std::vector<uint16_t> d; std::vector<int8_t> dt;
  // The same pixels as a sparse list (strip offset, rect index) of the ones that change.
  std::vector<uint32_t> off, at;
};
struct ViewState { std::vector<float> v; EyeState eye[2]; };
struct ViewChannel { std::string name; int kind = 0; std::vector<ViewKey> keys; std::vector<ViewState> states; };

struct Rect { int x, y, w, h; };
struct ToneImg { int w = 0, h = 0; std::vector<uint8_t> t; }; // 255 = transparent

struct Eye {
  float M[12];                // world -> strip x, y, depth16
  std::vector<uint8_t> idx;   // the bake
  std::vector<uint16_t> depth;
  std::vector<uint8_t> fb;    // composed strip, W x H tones
  std::vector<uint16_t> zb;
  std::vector<Rect> dirty;    // what this frame drew over the bake
  bool full = true;           // or everything
  std::vector<Rect> last;
  bool lastShifted = true;
};

class TableView {
public:
  static const int SCREEN_W = 400, SCREEN_H = 240;
  int W = 0, H = 0, eyes = 1;
  float perPx = 0.02f;
  int yTop = 0, yBottom = 0, yLane = 0; // window top rows: highest, lowest in play, ball in the lane
  std::vector<ViewChannel> ch;
  Eye eye[2];

  bool load(const std::string &path, const Scene &scene);
  void project(int e, const V3 &w, double &x, double &y, double &d) const;
  // Right-eye minus left-eye x of the playfield floor seen at strip row y.
  double floorDisparity(double y) const;
  void pickStates(const Scene &scene); // once per frame, before compose
  // Fill eye e's strip, shifted by (dx, -y0) pixels (shake). Only the regions the last
  // frame drew over are restored from the bake, unless the frame moved.
  void compose(const Scene &scene, int e, int y0, int dx);
  void invalidate() { eye[0].lastShifted = eye[1].lastShifted = true; }

private:
  std::vector<int> picks;
  std::vector<ToneImg> wanderer;
  ToneImg ball, trail[4];
  int ballN = 0;
  bool spritesReady = false;
  Eye *E = nullptr;
  int ei = 0;
  float value(const Scene &scene, const ViewKey &k) const;
  int pick(const Scene &scene, const ViewChannel &c) const;
  void sprite(const ToneImg &img, double sx, double sy, double d, bool bottom, int y0, int dx);
  void shadow(const V3 &ballWorld, int y0, int dx);
  void mark(int x, int y, int w, int h);
  void makeSprites(const Scene &scene);
};

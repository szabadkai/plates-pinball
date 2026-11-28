// GLES 3 renderer standing in for three.js: shadow map, a lit geometry pass into
// colour + normal + depth targets (MeshStandardMaterial lighting), pixel sprites,
// then the posterising post pass from src/post.js.
#pragma once
#include "scene.h"
#include "gl.h"
#include <map>

struct Camera {
  double fov = 22, aspect = 1, near = 0.5, far = 60;
  V3 pos;
  M4 rot; // camera orientation (columns: right, up, back)
  M4 world() const { M4 w = rot; w.e[12] = pos.x; w.e[13] = pos.y; w.e[14] = pos.z; return w; }
  M4 view() const { return world().inverse(); }
  M4 proj() const { return M4::perspective(fov, aspect, near, far); }
  V3 project(const V3 &p) const { return (proj() * view()).point(p); }
};

class Renderer {
public:
  bool init(Scene &scene, int iw, int ih, int shadowW, int shadowH, bool gles);
  void render(Scene &scene, const Camera &cam, int paletteIx, bool raw);
  // Draw the post result and the DMD image into the default framebuffer.
  void present(int drawW, int drawH, const int view[4], const uint8_t *dmdLevels, const float dmdColor[3], float pitch, float border, const int dmdRect[4],
               const Img *plates[2] = nullptr, bool platesChanged = false, const int plateRects[2][4] = nullptr);
  // Per-pass timing (glFinish between passes) when `timing` is set: shadow, geometry, sprites, post.
  bool timing = false;
  float darkLight = 0.04f;  // point lights dimmer than this are skipped
  int dynDiv = 4;           // moving-part shadow map is the static one divided by this
  bool lowp = true;         // half-precision lighting maths (GLES only)
  float roughNoSpec = 0.7f; // materials this rough replace GGX with a constant (specK)
  float specK = 0.005f;
  bool dyn5 = false;        // 5-tap PCF on the moving-part shadow map
  bool halfGlow = true;     // glow halo computed at half resolution
  bool noDirSpec = true;    // the rough-material constant also stands in for key/rim GGX
  int knob = 0; // benchmark switches: 1 no point lights, 2 no shadow lookups, 4 no post, 8 unlit
  double ms[4] = {0, 0, 0, 0};
  int timed = 0;
  uint64_t stamp();
  void readPixels(int w, int h, std::vector<uint8_t> &out);
  void readPost(std::vector<uint8_t> &out);
  int iw = 0, ih = 0;
  bool hdr = false;

private:
  bool gles = true;
  GLuint progDmd = 0, shadowDynFbo = 0, shadowDynTex = 0;
  bool staticShadow = false;
  GLuint progDepth = 0, progSprite = 0, progStars = 0, progPost = 0, progBlit = 0;
  GLuint vao = 0, vbo = 0, ibo = 0;
  GLuint ballVao = 0, ballVbo = 0, ballIbo = 0; int ballCount = 0;
  GLuint starVao = 0, starVbo = 0; int starCount = 0;
  GLuint quadVao = 0, quadVbo = 0;
  GLuint envTex[3] = {0, 0, 0}, texs[4] = {0, 0, 0, 0};
  GLuint shadowFbo = 0, shadowTex = 0; int shadowW = 0, shadowH = 0;
  GLuint sceneFbo = 0, colorTex = 0, normalTex = 0, depthTex = 0;
  GLuint postFbo = 0, postTex = 0, glowFbo = 0, glowTex = 0, progGlow = 0;
  GLuint dmdTex = 0, plateTex[2] = {0, 0};
  struct Range { GLsizei count = 0; size_t offset = 0; };
  Range stCastSingle, stCastDouble;
  std::vector<Range> nodeCast;
  struct Draw { int node, mat, recv; Range r; GLuint prog; };
  std::vector<Draw> draws;
  std::map<int, GLuint> variants;
  int dynW = 0, dynH = 0;
  int envLevelOf[64];
  int irrLevel = 0;
  std::map<std::string, GLuint> spriteTex;
  int spriteVersion = -1;
  GLuint compile(const char *vs, const char *fs, const char *name, const std::string &defines = "");
  GLuint spriteTexture(Scene &scene, const std::string &key);
};

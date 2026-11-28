// The baked table scene (brick/data/scene.bin) and its animation, a port of
// TableScene.update() in src/scene.js, plus the pixel sprites from src/sprites.js.
#pragma once
#include "vmath.h"
#include "game.h"
#include "dmd.h"
#include <string>
#include <vector>
#include <map>

struct Material {
  float color[3], emissive[3], emissiveIntensity, roughness, metalness, envIntensity;
  uint32_t flags; // 1 flat, 2 double-sided, 4 unlit, 8 invisible
  int map, emap;
  float mapM[6], emM[6];
  std::string name;
  float ei; // current emissive intensity
};
struct Node { std::string name; int parent; M4 parentM; V3 pos, rot, scale; M4 world; };
struct MeshDef { int node, mat; uint32_t flags; M4 m; std::vector<float> P, N, U; std::vector<uint32_t> idx; };
struct LightDef {
  int type; std::string name;
  float color[3], intensity, pos[3], target[3], ground[3], distance, decay;
  bool cast; float cam[6], bias, mapW, mapH;
  float cur;
};
struct Texture { int w, h; bool repeat; std::vector<uint8_t> rgba; };
struct EnvLevel { float rough; std::vector<float> rgb; };
struct Img { int w = 0, h = 0; std::vector<uint8_t> rgba; };
struct Sprite {
  std::string key;    // image cache key; balls pick theirs from the on-screen size
  bool ball = false, bottom = true, visible = false;
  V3 pos;
};

struct Palette { const char *name; bool dither; const char *ramp[6]; };
extern const Palette PALETTES[3];

class Scene {
public:
  std::vector<Texture> textures;
  std::vector<Material> mats;
  std::vector<Node> nodes;
  std::vector<MeshDef> meshes;
  std::vector<LightDef> lights;
  std::vector<float> stars;
  float starColor[3], starSize;
  std::vector<EnvLevel> env;
  int envW = 0, envH = 0;
  struct Insert { std::string key; int k, mat; float ty; };
  std::vector<Insert> inserts;
  Img wandererSrc;
  std::map<std::string, Pic> pics;

  std::vector<Sprite> sprites;
  std::vector<V3> ballPos;      // shadow casters, world
  std::vector<bool> ballVisible;
  int paletteIx = 0;
  int imageVersion = 0;         // bumps when cached sprite images change

  bool load(const std::string &sceneBin, const std::string &artBin);
  int matIx(const std::string &name) const;
  int nodeIx(const std::string &name) const;
  int lightIx(const std::string &name) const;
  void setPalette(int i);
  const Img &image(const std::string &key);
  std::string ballKey(double perPx) const;
  void update(double dt, const Physics &phys, const Game &game);
  void updateWorld();

private:
  double t = 0;
  std::map<std::string, Img> cache;
  struct BallSprites { int sp; int trail[4]; std::vector<V3> hist; };
  std::vector<BallSprites> balls;
  int stationSprite[3] = {-1, -1, -1};
  double appear[3] = {0, 0, 0};
  double dropH[6];
  std::vector<int> insertsOf(const std::string &key) const;
  // Cached lookups.
  int nFlipper[2], mFlipper[2], nPlunger, nSpring, nCrystal[3], nRing[3], mBumper[3], lBumper[3], mSling[2];
  int nDrop[6], mStTgt[3], mStLamp[3], lStation[3], mRamp[2], mFruit, mBuilding, lTree, nBarge[8], nStone[8], mBarge[8], lLantern[4];
};

// THE THREE WANDERERS, native build for the TrimUI Brick (MinUI pak) and macOS.
// Port of src/main.js: loop, camera, input, high scores.
#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <random>
#include <string>
#include <vector>
#include "gl.h"
#include "physics.h"
#include "game.h"
#include "dmd.h"
#include "audio.h"
#include "scene.h"
#include "render.h"
#include "plates.h"

static std::mt19937 gen;
static double rnd() { return std::uniform_real_distribution<double>(0, 1)(gen); }

static std::string dataDir, saveDir;
static bool fileExists(const std::string &p) { FILE *f = fopen(p.c_str(), "rb"); if (f) fclose(f); return f != nullptr; }

// ---- Game IO: display, sound, saves -------------------------------------------------
struct IO : GameIO {
  DMD *dmd = nullptr;
  Audio *audio = nullptr;
  Game *game = nullptr;
  void message(const DmdMsg &m) override { dmd->message(m); }
  void queue(const DmdMsg &m) override { dmd->queue(m); }
  void sfx(const char *name) override { audio->sfx(name); }
  void voice(const std::string &id, int pri) override { audio->voice(id, pri); }
  double voiceLength(const std::string &id) override { return audio->voiceLength(id); }
  void highsChanged() override {
    FILE *f = fopen((saveDir + "/highs.txt").c_str(), "w");
    if (!f) return;
    for (auto &h : game->highs) fprintf(f, "%s\t%lld\n", h.name.c_str(), (long long)h.score);
    fclose(f);
  }
};

static void loadHighs(Game &g) {
  FILE *f = fopen((saveDir + "/highs.txt").c_str(), "r");
  if (!f) return;
  char line[128];
  while (fgets(line, sizeof line, f)) {
    char *tab = strchr(line, '\t');
    if (!tab) continue;
    *tab = 0;
    g.highs.push_back({line, atoll(tab + 1)});
  }
  fclose(f);
}

static int loadSetting(const char *name, int def) {
  FILE *f = fopen((saveDir + "/" + name).c_str(), "r");
  if (!f) return def;
  int v = def;
  if (fscanf(f, "%d", &v) != 1) v = def;
  fclose(f);
  return v;
}
static void saveSetting(const char *name, int v) {
  FILE *f = fopen((saveDir + "/" + name).c_str(), "w");
  if (f) { fprintf(f, "%d\n", v); fclose(f); }
}

// ---- Camera (src/main.js fitCamera / updateCamera) ----------------------------------
static Camera camera;
static struct { V3 base, up, right; double u = 0, uMin = 0, uMax = 0, uLane = 0, perPx = 0.01, t = 0; } cam;
static V3 W3(double x, double y, double h) { return V3((x - TW / 2) * 0.01, h * 0.01, -y * 0.01); }
static void placeCam(double u) { camera.pos = cam.base + cam.up * u; }

static void fitCamera(double aspect, int ih) {
  camera.aspect = aspect;
  camera.fov = 22;
  double pitch = 62 * M_PI / 180;
  V3 dir(0, std::sin(pitch), std::cos(pitch));
  V3 target = W3(TW / 2, 300, 0);
  V3 edges[2] = {W3(4, 200, 0), W3(506, 200, 0)};
  double lo = 2, hi = 60;
  auto place = [&](double d) { camera.pos = target + dir * d; camera.rot = M4::lookRot(camera.pos, target, V3(0, 1, 0)); };
  for (int k = 0; k < 40; k++) {
    double mid = (lo + hi) / 2;
    place(mid);
    bool fits = true;
    for (auto &p : edges) fits = fits && std::fabs(camera.project(p).x) <= 1;
    if (fits) hi = mid; else lo = mid;
  }
  place(hi);
  cam.base = camera.pos;
  cam.up = V3(camera.rot.e[4], camera.rot.e[5], camera.rot.e[6]);
  cam.right = V3(camera.rot.e[0], camera.rot.e[1], camera.rot.e[2]);
  cam.perPx = (2 * hi * std::tan(camera.fov * M_PI / 360)) / ih;
  auto solve = [&](const V3 &p, double ndcY) {
    double a = -12, b = 12;
    for (int k = 0; k < 50; k++) {
      double m = (a + b) / 2;
      placeCam(m);
      if (camera.project(p).y > ndcY) a = m; else b = m;
    }
    return (a + b) / 2;
  };
  cam.uMin = solve(W3(TW / 2, 72, 0), -1);
  cam.uMax = solve(W3(236, 1085, 240), 1);
  cam.uLane = solve(W3(480, -28, 0), -1);
  if (cam.uMax < cam.uMin) cam.uMin = cam.uMax = (cam.uMin + cam.uMax) / 2;
  cam.uLane = std::min(cam.uLane, cam.uMin);
  cam.u = cam.uMin;
  placeCam(cam.u);
}

static double jsRound(double v) { return std::floor(v + 0.5); }

static void updateCamera(double dt, const Physics &phys, const Game &game) {
  cam.t += dt;
  double want;
  const Ball *low = nullptr;
  for (auto &b : phys.balls) if (!b.held && (!low || b.y < low->y)) low = &b;
  double tanH = std::tan(camera.fov * M_PI / 360);
  if (game.state == ST_PLAY && low) {
    double ly = low->y + std::max(-150.0, std::min(150.0, low->vy * 0.12));
    V3 p = W3(low->x, ly, low->z);
    placeCam(cam.u);
    double ndc = camera.project(p).y;
    double depth = -camera.view().point(p).z;
    want = cam.u + (ndc + 0.25) * depth * tanH;
  } else {
    want = (cam.uMin + cam.uMax) / 2 + std::sin(cam.t * 0.35) * (cam.uMax - cam.uMin) / 2;
  }
  bool laneBall = false;
  if (game.state == ST_PLAY) for (auto &b : phys.balls) laneBall = laneBall || (phys.ballInLane(b) && b.y < 160);
  want = laneBall ? cam.uLane : std::max(cam.uMin, std::min(cam.uMax, want));
  cam.u += (want - cam.u) * (1 - std::exp(-dt * 7));
  placeCam(jsRound(cam.u / cam.perPx) * cam.perPx);
  if (game.shake > 0.5) {
    auto k = [&]() { return jsRound((rnd() * 2 - 1) * game.shake); };
    camera.pos = camera.pos + cam.right * (k() * cam.perPx) + cam.up * (k() * cam.perPx);
  }
}

// ---- Input ---------------------------------------------------------------------------
// Brick joystick (MinUI tg5040 platform.h): B 0, A 1, Y 2, X 3, L1 4, R1 5, SELECT 6,
// START 7, MENU 8; d-pad on hat 0; L2/R2 on axes 2 and 5.
enum Act { A_LEFT, A_RIGHT, A_PLUNGE, A_START, A_NUDGE_L, A_NUDGE_R, A_NUDGE_UP, A_PALETTE, A_MENU, A_RAW, A_QUIT };
enum Src { S_KEY_L1, S_KEY_L2, S_KEY_L3, S_KEY_R1, S_KEY_R2, S_KEY_R3, S_JOY_L1, S_JOY_L2, S_JOY_HAT_L, S_JOY_R1, S_JOY_R2, S_JOY_A, S_JOY_HAT_R };

struct App {
  Physics *phys;
  Game *game;
  DMD *dmd;
  Audio *audio;
  Scene *scene;
  bool paused = false, quit = false, raw = false;
  unsigned held[2] = {0, 0}; // per side, bitmask of sources
  int plungeHeld = 0;
  double overAt = -1e9, now = 0;

  void flip(int side, int src, bool down) {
    unsigned before = held[side];
    if (down) held[side] |= 1u << src; else held[side] &= ~(1u << src);
    char s = side ? 'R' : 'L';
    if (down && !before) {
      if (unpause()) return;
      if (game->state == ST_PLAY && !game->tilted) phys->setFlipper(s, true);
      else if (game->state == ST_INITIALS) game->initialsInput(s);
      else if (side == 1) startGame();
    } else if (!down && before && !held[side]) {
      phys->setFlipper(s, false);
    }
  }
  bool unpause() {
    if (!paused) return false;
    paused = dmd->paused = false;
    audio->pause(false);
    return true;
  }
  void pause() {
    if (game->state == ST_PLAY) {
      paused = dmd->paused = true;
      phys->setFlipper('L', false);
      phys->setFlipper('R', false);
      phys->setPlunger(false);
      held[0] = held[1] = 0;
      plungeHeld = 0;
    }
  }
  void startGame() {
    if (now - overAt <= 1.2) return;
    game->hints = !loadSetting("taught", 0);
    saveSetting("taught", 1);
    game->start();
  }
  void plunge(bool down) {
    plungeHeld += down ? 1 : -1;
    if (plungeHeld < 0) plungeHeld = 0;
    if (down) {
      if (unpause()) return;
      if (game->state == ST_INITIALS) { game->initialsInput('R'); return; }
      if (game->state != ST_PLAY) { startGame(); return; }
      if (plungeHeld == 1) phys->setPlunger(true);
    } else if (game->state == ST_PLAY && plungeHeld == 0) phys->setPlunger(false);
  }
  void act(Act a, bool down) {
    switch (a) {
    case A_PLUNGE: plunge(down); break;
    case A_START:
      if (!down) break;
      if (unpause()) break;
      if (game->state == ST_PLAY) pause();
      else plunge(true), plunge(false);
      break;
    case A_NUDGE_L: if (down && game->state == ST_PLAY && !paused) phys->nudge(-1); break;
    case A_NUDGE_R: if (down && game->state == ST_PLAY && !paused) phys->nudge(1); break;
    case A_NUDGE_UP: if (down && game->state == ST_PLAY && !paused) phys->nudge(0); break;
    case A_PALETTE:
      if (down) { int p = (scene->paletteIx + 1) % 3; setPalette(p); saveSetting("palette", p); }
      break;
    case A_MENU:
      if (!down) break;
      if (paused || game->state != ST_PLAY) quit = true;
      else pause();
      break;
    case A_RAW: if (down) raw = !raw; break;
    case A_QUIT: if (down) quit = true; break;
    default: break;
    }
  }
  void setPalette(int p) {
    scene->setPalette(p);
    dmd->setColor(PALETTES[p].ramp[4]);
  }
};

// ---- Bot for headless checks: flips when a ball comes down onto a flipper. ----------
static void bot(App &app, double dt) {
  static double plungeT = 0;
  Physics &ph = *app.phys;
  if (app.game->state != ST_PLAY) { if (app.now - app.overAt > 1.5) app.startGame(); return; }
  for (int s = 0; s < 2; s++) {
    bool want = false;
    for (auto &b : ph.balls)
      if (!b.held && b.ramp < 0 && b.y < 175 && b.y > 60 && b.vy < 0 && (s == 0 ? b.x < 234 : b.x >= 234) && b.x < 458) want = true;
    if (want != ph.flippers[s].pressed) app.flip(s, s ? S_KEY_R1 : S_KEY_L1, want);
  }
  bool lane = false;
  for (auto &b : ph.balls) lane = lane || (ph.ballInLane(b) && b.y < 80 && std::fabs(b.vy) < 1);
  if (lane && !ph.plungerHeld) { app.plunge(true); plungeT = 0; }
  if (ph.plungerHeld) { plungeT += dt; if (plungeT > 0.7) app.plunge(false); }
}

static void writePPM(const std::string &path, int w, int h, const std::vector<uint8_t> &px) {
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", w, h);
  for (int y = h - 1; y >= 0; y--)
    for (int x = 0; x < w; x++) fwrite(&px[((size_t)y * w + x) * 4], 1, 3, f);
  fclose(f);
}

int main(int argc, char **argv) {
  std::string shot;
  int frames = 0, seed = -1;
  bool useBot = false, postShot = false, startPlay = false;
  int startPalette = -1;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--shot" && i + 1 < argc) shot = argv[++i];
    else if (a == "--frames" && i + 1 < argc) frames = atoi(argv[++i]);
    else if (a == "--seed" && i + 1 < argc) seed = atoi(argv[++i]);
    else if (a == "--palette" && i + 1 < argc) startPalette = atoi(argv[++i]);
    else if (a == "--bot") useBot = true;
    else if (a == "--post") postShot = true;
    else if (a == "--play") startPlay = true;
    else if (a == "--data" && i + 1 < argc) dataDir = argv[++i];
  }
  gen.seed(seed >= 0 ? (unsigned)seed : (unsigned)SDL_GetPerformanceCounter());
  srand(seed >= 0 ? seed : (unsigned)time(nullptr));

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_TIMER) != 0) {
    fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  char *base = SDL_GetBasePath();
  std::string basePath = base ? base : "./";
  SDL_free(base);
  if (dataDir.empty()) dataDir = fileExists(basePath + "data/scene.bin") ? basePath + "data" : basePath + "../data";
  saveDir = basePath.substr(0, basePath.size() - 1);
  if (const char *ud = getenv("PIN_SAVE")) saveDir = ud;

#ifdef BRICK
  const bool gles = true;
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
  Uint32 winFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN;
#else
  const bool gles = false;
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
  Uint32 winFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN;
#endif
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
  SDL_Window *win = SDL_CreateWindow("The Three Wanderers", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1024, 768, winFlags);
  if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
  SDL_GLContext ctx = SDL_GL_CreateContext(win);
  if (!ctx) { fprintf(stderr, "GL context: %s\n", SDL_GetError()); return 1; }
  SDL_GL_SetSwapInterval(1);
  if (!glLoad()) return 1;
  SDL_ShowCursor(SDL_DISABLE);
  for (int i = 0; i < SDL_NumJoysticks(); i++) {
    SDL_Joystick *j = SDL_JoystickOpen(i);
    if (j) fprintf(stderr, "joystick %d: %s (%d buttons, %d axes, %d hats)\n", i, SDL_JoystickName(j), SDL_JoystickNumButtons(j), SDL_JoystickNumAxes(j), SDL_JoystickNumHats(j));
  }

  Scene scene;
  if (!scene.load(dataDir + "/scene.bin", dataDir + "/art.bin")) return 1;
  Physics phys(rnd);
  DMD dmd;
  dmd.pics = scene.pics;
  Audio audio;
  if (shot.empty()) audio.open(dataDir + "/audio");
  IO io;
  io.dmd = &dmd;
  io.audio = &audio;
  Game game(phys, io, rnd);
  io.game = &game;
  loadHighs(game);

  // Layout on the 1024x768 screen: the table at 2x in the middle; the display slides in
  // over its top only while it has something to show.
  int winW, winH, drawW, drawH;
  SDL_GetWindowSize(win, &winW, &winH);
  SDL_GL_GetDrawableSize(win, &drawW, &drawH);
  double k = drawW / 1024.0;
  const int SCALE = 2;
  const int IW = getenv("PIN_IW") ? atoi(getenv("PIN_IW")) : 320, IH = getenv("PIN_IH") ? atoi(getenv("PIN_IH")) : 384;
  int view[4] = {(int)((1024 - IW * SCALE) / 2 * k), 0, (int)(IW * SCALE * k), (int)(IH * SCALE * k)};
  double overlay = 1;
  int shadowW = 1024, shadowH = 2048;
  if (const char *s = getenv("PIN_SHADOW")) { shadowW = atoi(s); shadowH = shadowW * 2; }
  Renderer ren;
  if (const char *v = getenv("PIN_DARK")) ren.darkLight = (float)atof(v);
  if (const char *v = getenv("PIN_DYNDIV")) ren.dynDiv = atoi(v);
  ren.lowp = gles && !fileExists(saveDir + "/highp");
  if (const char *v = getenv("PIN_NOSPEC")) ren.roughNoSpec = (float)atof(v);
  if (getenv("PIN_DYN5")) ren.dyn5 = true;
  if (getenv("PIN_FULLGLOW")) ren.halfGlow = false;
  if (getenv("PIN_NODIRSPEC")) ren.noDirSpec = true;
  if (const char *v = getenv("PIN_SPECK")) ren.specK = (float)atof(v);
  if (!ren.init(scene, IW, IH, shadowW, shadowH, gles)) return 1;
  fitCamera((double)IW / IH, IH);

  App app{&phys, &game, &dmd, &audio, &scene};
  Plates plates;
  int pal = startPalette >= 0 ? startPalette : loadSetting("palette", 0);
  app.setPalette(std::max(0, std::min(2, pal)));
  if (startPlay) game.start();

  // Startup benchmark (a file named "bench" next to the binary): the same play frame
  // with single features switched off, glFinish-timed, logged for tuning.
  if (fileExists(saveDir + "/bench")) {
    game.start();
    for (int i = 0; i < 90; i++) { phys.step(1.0 / 60); game.update(1.0 / 60); scene.update(1.0 / 60, phys, game); updateCamera(1.0 / 60, phys, game); }
    const char *names[] = {"full", "no point lights", "no shadow lookups", "no post", "unlit", "unlit+no post", "full again"};
    const int knobs[] = {0, 1, 2, 4, 8, 12, 0};
    double f = 1000.0 / SDL_GetPerformanceFrequency();
    for (int v = 0; v < 7; v++) {
      ren.knob = knobs[v];
      double total = 0, gpu = 0;
      for (int i = 0; i < 45; i++) {
        Uint64 a0 = ren.stamp();
        ren.render(scene, camera, scene.paletteIx, false);
        Uint64 a1 = ren.stamp();
        int r0[4] = {0, 0, 0, 0};
        ren.present(drawW, drawH, view, dmd.levels, nullptr, 1, 1, r0);
        SDL_GL_SwapWindow(win);
        Uint64 a2 = ren.stamp();
        if (i >= 5) { gpu += (a1 - a0) * f; total += (a2 - a0) * f; }
      }
      fprintf(stderr, "bench %-18s render %.1f ms, with present+swap %.1f ms\n", names[v], gpu / 40, total / 40);
    }
    ren.knob = 0;
    game.state = ST_ATTRACT;
    phys.balls.clear();
    fflush(stderr);
  }

  Uint64 last = SDL_GetPerformanceCounter();
  double freq = (double)SDL_GetPerformanceFrequency();
  GState prevState = game.state;
  int frame = 0;
  struct Perf { double cpu = 0, present = 0, swap = 0, t = 0; int frames = 0; } perf;
  const bool perfLog = fileExists(saveDir + "/perf"); // per-pass timings in log.txt every 5 s
  float axes[2] = {0, 0};
  while (!app.quit) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
      case SDL_QUIT: app.quit = true; break;
      case SDL_KEYDOWN:
      case SDL_KEYUP: {
        if (e.key.repeat) break;
        bool d = e.type == SDL_KEYDOWN;
        switch (e.key.keysym.scancode) {
        case SDL_SCANCODE_LSHIFT: app.flip(0, S_KEY_L1, d); break;
        case SDL_SCANCODE_Z: app.flip(0, S_KEY_L2, d); break;
        case SDL_SCANCODE_LEFT: app.flip(0, S_KEY_L3, d); break;
        case SDL_SCANCODE_RSHIFT: app.flip(1, S_KEY_R1, d); break;
        case SDL_SCANCODE_SLASH: app.flip(1, S_KEY_R2, d); break;
        case SDL_SCANCODE_RIGHT: app.flip(1, S_KEY_R3, d); break;
        case SDL_SCANCODE_SPACE: case SDL_SCANCODE_RETURN: case SDL_SCANCODE_DOWN: app.act(A_PLUNGE, d); break;
        case SDL_SCANCODE_X: app.act(A_NUDGE_L, d); break;
        case SDL_SCANCODE_PERIOD: app.act(A_NUDGE_R, d); break;
        case SDL_SCANCODE_UP: app.act(A_NUDGE_UP, d); break;
        case SDL_SCANCODE_P: app.act(A_PALETTE, d); break;
        case SDL_SCANCODE_G: app.act(A_RAW, d); break;
        case SDL_SCANCODE_ESCAPE: app.act(A_MENU, d); break;
        case SDL_SCANCODE_Q: app.act(A_QUIT, d); break;
        case SDL_SCANCODE_POWER: app.act(A_QUIT, d); break;
        default: break;
        }
        break;
      }
      case SDL_JOYBUTTONDOWN:
      case SDL_JOYBUTTONUP: {
        bool d = e.type == SDL_JOYBUTTONDOWN;
        switch (e.jbutton.button) {
        case 0: app.act(A_PLUNGE, d); break;          // B
        case 1: app.flip(1, S_JOY_A, d); break;       // A
        case 2: app.act(A_NUDGE_L, d); break;         // Y
        case 3: app.act(A_NUDGE_UP, d); break;        // X
        case 4: app.flip(0, S_JOY_L1, d); break;      // L1
        case 5: app.flip(1, S_JOY_R1, d); break;      // R1
        case 6: app.act(A_PALETTE, d); break;         // SELECT
        case 7: app.act(A_START, d); break;           // START
        case 8: app.act(A_MENU, d); break;            // MENU
        case 102: app.act(A_QUIT, d); break;          // POWER
        default: break;
        }
        break;
      }
      case SDL_JOYHATMOTION: {
        static Uint8 prev = 0;
        Uint8 v = e.jhat.value;
        auto edge = [&](Uint8 bit, auto fn) { bool was = prev & bit, is = v & bit; if (was != is) fn(is); };
        edge(SDL_HAT_LEFT, [&](bool d) { app.flip(0, S_JOY_HAT_L, d); });
        edge(SDL_HAT_RIGHT, [&](bool d) { app.flip(1, S_JOY_HAT_R, d); });
        edge(SDL_HAT_DOWN, [&](bool d) { app.act(A_PLUNGE, d); });
        edge(SDL_HAT_UP, [&](bool d) { app.act(A_NUDGE_UP, d); });
        prev = v;
        break;
      }
      case SDL_JOYAXISMOTION: {
        int ax = e.jaxis.axis == 2 ? 0 : e.jaxis.axis == 5 ? 1 : -1;
        if (ax < 0) break;
        bool was = axes[ax] > 0.5f, is = e.jaxis.value > 16000;
        axes[ax] = is ? 1.f : 0.f;
        if (was != is) app.flip(ax, ax ? S_JOY_R2 : S_JOY_L2, is);
        break;
      }
      default: break;
      }
    }

    Uint64 nowC = SDL_GetPerformanceCounter();
    bool timed = perfLog && frame % 10 == 0;
    ren.timing = timed;
    double dt = shot.empty() ? std::max(0.0, std::min(0.05, (nowC - last) / freq)) : 1.0 / 60;
    last = nowC;
    app.now += dt;
    if (useBot) bot(app, dt);
    if (!app.paused) {
      if (game.state == ST_PLAY) phys.step(dt);
      game.update(dt);
    }
    if (prevState != ST_OVER && game.state == ST_OVER) app.overAt = app.now;
    prevState = game.state;
    scene.update(dt, phys, game);
    if (timed) perf.cpu += (SDL_GetPerformanceCounter() - nowC) * 1000.0 / freq;
    if (shot.empty()) audio.music(game.state == ST_PLAY ? (game.multiball ? "multiball" : "table") : "attract");
    updateCamera(dt, phys, game);
    dmd.update(dt, game);
    ren.render(scene, camera, scene.paletteIx, app.raw);
    Uint64 perfMark = timed ? ren.stamp() : 0;
    overlay += ((dmd.wanted ? 1.0 : 0.0) - overlay) * std::min(1.0, dt * 14);
    int dw = dmd.imageW(), dh = dmd.imageH();
    int dmdRect[4] = {(int)((1024 - dw) / 2 * k), (int)((10 - (1 - overlay) * (dh + 14)) * k), (int)(dw * k), (int)(dh * k)};
    if (overlay < 0.01) dmdRect[3] = 0;
    float dcol[3] = {dmd.color[0] / 255.f, dmd.color[1] / 255.f, dmd.color[2] / 255.f};
    plates.update(dt, game, scene);
    const Img *plateImgs[2] = {&plates.left, &plates.right};
    int plateRects[2][4] = {{0, 0, view[0], view[3]}, {view[0] + view[2], 0, drawW - view[0] - view[2], view[3]}};
    ren.present(drawW, drawH, view, dmd.levels, dcol, (float)(dmd.pitch * k), (float)(dmd.border * k), dmdRect, plateImgs, plates.changed, plateRects);
    if (timed) perf.present += (ren.stamp() - perfMark) * 1000.0 / freq;
    frame++;
    if (!shot.empty() && frame >= frames) {
      std::vector<uint8_t> px;
      int sw = drawW, sh = drawH;
      if (postShot) { ren.readPost(px); sw = IW; sh = IH; }
      else ren.readPixels(drawW, drawH, px);
      writePPM(shot, sw, sh, px);
      fprintf(stderr, "wrote %s (%dx%d) state=%d score=%lld balls=%zu\n", shot.c_str(), drawW, drawH, game.state, (long long)game.score, phys.balls.size());
      break;
    }
    Uint64 swap0 = SDL_GetPerformanceCounter();
    SDL_GL_SwapWindow(win);
    if (timed) perf.swap += (SDL_GetPerformanceCounter() - swap0) * 1000.0 / freq;
    perf.frames++;
    perf.t += dt;
    if (perf.t >= 5 && ren.timed) {
      double n = ren.timed;
      fprintf(stderr, "perf: %.1f fps | ms per frame (sampled): cpu %.1f, shadow %.1f, geometry %.1f, sprites %.1f, post %.1f, dmd+present %.1f, swap %.1f | balls %zu\n",
              perf.frames / perf.t, perf.cpu / n, ren.ms[0] / n, ren.ms[1] / n, ren.ms[2] / n, ren.ms[3] / n, perf.present / n, perf.swap / n, phys.balls.size());
      fflush(stderr);
      perf = Perf();
      for (double &m : ren.ms) m = 0;
      ren.timed = 0;
    }
  }
  audio.close();
  SDL_GL_DeleteContext(ctx);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}

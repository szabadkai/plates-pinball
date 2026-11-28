// The game shell shared by the 3DS build and the host test build: game IO, input
// actions, the scrolling camera, stereo convergence, saves and the test bot. A port of the parts of
// brick/src/main.cpp that are not SDL or GL.
#pragma once
#include "physics.h"
#include "game.h"
#include "dmd.h"
#include "audio.h"
#include "scene.h"
#include "view.h"
#include "panel.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>

enum Act { A_LEFT, A_RIGHT, A_PLUNGE, A_START, A_NUDGE_L, A_NUDGE_R, A_NUDGE_UP, A_PALETTE, A_MENU, A_QUIT };

struct Shell : GameIO {
  std::string dataDir, saveDir;
  std::mt19937 gen;
  double rnd() { return std::uniform_real_distribution<double>(0, 1)(gen); }

  Scene scene;
  TableView view;
  Panel panel;
  DMD dmd;
  Audio audio;
  bool audioOn = false;
  Physics *phys = nullptr;
  Game *game = nullptr;

  bool paused = false, quit = false;
  unsigned held[2] = {0, 0};
  int plungeHeld = 0;
  double overAt = -1e9, now = 0;
  GState prevState = ST_ATTRACT;
  int shakeX = 0;
  // Camera: the top row of the 240-row window into the strip.
  double camY = 0, camT = 0;
  int row = 0;
  double panelDt = 0;
  int panelTick = 0;
  bool stereo = false; // compose the right eye too (the 3D slider is up)
  int conv = 0;        // right-eye shift that puts the playfield near the ball at screen depth


  // ---- GameIO ----
  void message(const DmdMsg &m) override { dmd.message(m); }
  void queue(const DmdMsg &m) override { dmd.queue(m); }
  void sfx(const char *name) override { if (audioOn) audio.sfx(name); }
  void voice(const std::string &id, int pri) override { if (audioOn) audio.voice(id, pri); }
  double voiceLength(const std::string &id) override { return audioOn ? audio.voiceLength(id) : 0; }
  void highsChanged() override {
    FILE *f = fopen((saveDir + "/highs.txt").c_str(), "w");
    if (!f) return;
    for (auto &h : game->highs) fprintf(f, "%s\t%lld\n", h.name.c_str(), (long long)h.score);
    fclose(f);
  }

  void loadHighs() {
    FILE *f = fopen((saveDir + "/highs.txt").c_str(), "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof line, f)) {
      char *tab = strchr(line, '\t');
      if (!tab) continue;
      *tab = 0;
      game->highs.push_back({line, atoll(tab + 1)});
    }
    fclose(f);
  }
  int loadSetting(const char *name, int def) {
    FILE *f = fopen((saveDir + "/" + name).c_str(), "r");
    if (!f) return def;
    int v = def;
    if (fscanf(f, "%d", &v) != 1) v = def;
    fclose(f);
    return v;
  }
  void saveSetting(const char *name, int v) {
    FILE *f = fopen((saveDir + "/" + name).c_str(), "w");
    if (f) { fprintf(f, "%d\n", v); fclose(f); }
  }

  bool init(bool withAudio) {
    if (!scene.load(dataDir + "/scene.bin", dataDir + "/art.bin")) return false;
    if (!view.load(dataDir + "/table.bin", scene)) return false;
    dmd.pics = scene.pics;
    if (withAudio) audioOn = audio.open(dataDir + "/audio");
    phys = new Physics([this] { return rnd(); });
    game = new Game(*phys, *this, [this] { return rnd(); });
    loadHighs();
    camY = row = view.yBottom;
    setPalette(std::max(0, std::min(3, loadSetting("palette", 0))));
    return true;
  }

  // 0..2: the palettes; 3: colour (each part its own ramp, the plate and display in gold).
  int look = 0;
  bool colour = false;
  void setPalette(int p) {
    look = p;
    colour = p == 3;
    if (colour) p = 0;
    scene.setPalette(p);
    dmd.setColor(PALETTES[p].ramp[4]);
  }

  // ---- Input (brick/src/main.cpp App) ----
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
    paused = dmd.paused = false;
    if (audioOn) audio.pause(false);
    return true;
  }
  void pause() {
    if (game->state == ST_PLAY) {
      paused = dmd.paused = true;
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
      if (down) { static const int NEXT[4] = {3, 2, 0, 1}; int p = NEXT[look]; setPalette(p); saveSetting("palette", p); } // gold, colour, bone, dither
      break;
    case A_MENU:
      if (!down) break;
      if (paused || game->state != ST_PLAY) quit = true;
      else pause();
      break;
    case A_QUIT: if (down) quit = true; break;
    default: break;
    }
  }

  // ---- Camera (brick/src/main.cpp updateCamera, in strip rows) ----
  void updateCamera(double dt) {
    camT += dt;
    double want;
    const Ball *low = nullptr;
    for (auto &b : phys->balls) if (!b.held && (!low || b.y < low->y)) low = &b;
    if (game->state == ST_PLAY && low) {
      double ly = low->y + std::max(-150.0, std::min(150.0, low->vy * 0.12));
      double x, y, d;
      view.project(0, V3((low->x - TW / 2) * 0.01, low->z * 0.01, -ly * 0.01), x, y, d);
      want = y - TableView::SCREEN_H * 0.625; // the ball a quarter of the way down from the centre
    } else {
      want = (view.yTop + view.yBottom) / 2.0 - std::sin(camT * 0.35) * (view.yBottom - view.yTop) / 2.0;
    }
    bool laneBall = false;
    if (game->state == ST_PLAY) for (auto &b : phys->balls) laneBall = laneBall || (phys->ballInLane(b) && b.y < 160);
    want = laneBall ? view.yLane : std::max((double)view.yTop, std::min((double)view.yBottom, want));
    camY += (want - camY) * (1 - std::exp(-dt * 7));
    row = (int)std::floor(camY + 0.5);
    shakeX = 0;
    if (game->shake > 0.5) {
      auto k = [&]() { return (int)std::floor((rnd() * 2 - 1) * game->shake + 0.5); };
      shakeX = k();
      row += k();
    }
    row = std::max(0, std::min(view.H - TableView::SCREEN_H, row));
    // Stereo: the right eye moves by -conv so the playfield where the ball usually is
    // (150 rows down) sits at screen depth; the rest recedes or stands out from it.
    conv = (int)std::floor(view.floorDisparity(row + 150) + 0.5);
  }

  // Optional stage timing: clock() in ms; ms[] accumulates physics+rules, scene,
  // display+panel, compose.
  double (*clock)() = nullptr;
  double ms[4] = {0, 0, 0, 0};

  // One frame of simulation and drawing into view.fb / panel.buf.
  void frame(double dt) {
    double t0 = clock ? clock() : 0, t1;
    auto lap = [&](int i) { if (clock) { t1 = clock(); ms[i] += t1 - t0; t0 = t1; } };
    now += dt;
    if (!paused) {
      if (game->state == ST_PLAY) phys->step(dt);
      game->update(dt);
    }
    if (prevState != ST_OVER && game->state == ST_OVER) overAt = now;
    prevState = game->state;
    lap(0);
    scene.update(dt, *phys, *game);
    if (audioOn) audio.music(game->state == ST_PLAY ? (game->multiball ? "multiball" : "table") : "attract");
    updateCamera(dt);
    lap(1);
    // The display and plate run at 30 Hz: their blinks and scrolls don't need more.
    panelDt += dt;
    panel.changed = false;
    if (++panelTick % 2 == 0) {
      dmd.update(panelDt, *game);
      panel.update(panelDt, *game, scene, dmd);
      panelDt = 0;
    }
    lap(2);
    view.pickStates(scene);
    view.compose(scene, 0, 0, shakeX);
    if (stereo && view.eyes > 1) view.compose(scene, 1, 0, shakeX);
    lap(3);
  }

  // ---- Bot for headless checks (brick/src/main.cpp bot) ----
  double plungeT = 0;
  void bot(double dt) {
    Physics &ph = *phys;
    if (game->state != ST_PLAY) { if (now - overAt > 1.5) startGame(); return; }
    for (int s = 0; s < 2; s++) {
      bool want = false;
      for (auto &b : ph.balls)
        if (!b.held && b.ramp < 0 && b.y < 175 && b.y > 60 && b.vy < 0 && (s == 0 ? b.x < 234 : b.x >= 234) && b.x < 458) want = true;
      if (want != ph.flippers[s].pressed) flip(s, 0, want);
    }
    bool lane = false;
    for (auto &b : ph.balls) lane = lane || (ph.ballInLane(b) && b.y < 80 && std::fabs(b.vy) < 1);
    if (lane && !ph.plungerHeld) { plunge(true); plungeT = 0; }
    if (ph.plungerHeld) { plungeT += dt; if (plungeT > 0.7) plunge(false); }
  }
};

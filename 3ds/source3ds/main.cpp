// THE THREE WANDERERS on the New 3DS: the table scrolls on the top screen, in stereo 3D
// with the slider up; the dot-matrix display and progress plate fill the bottom one.
#include <3ds.h>
#include <sys/stat.h>
#include <cstring>
#include "app.h"
#include "colors.h"
#include "SDL.h"

static uint16_t lut[256];
static int lutLook = -1, panelFam = 0; // the plate stays gold in colour mode

static uint16_t rgb565(const uint8_t *c) { return (uint16_t)(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)); }

static void makeLut(const Shell &sh) {
  uint8_t rgb[256][3];
  buildLut(sh.scene.paletteIx, sh.colour, rgb);
  for (int i = 0; i < 256; i++) lut[i] = rgb565(rgb[i]);
  panelFam = sh.colour ? F_BRASS << 3 : 0;
  lutLook = sh.look;
}

// The framebuffers are column-major from the bottom-left: (x, y) is at x * 240 + 239 - y.
// 8-row bands keep both the strided reads and the column writes in cache.
// r is in strip coordinates; the screen shows strip rows [row, row + 240), strip
// column x at screen column x + xoff.
static void blitTop(gfx3dSide_t side, const Eye &e, int W, int row, int xoff, Rect r) {
  int rx0 = std::max(r.x, -xoff), ry0 = std::max(r.y, row), rx1 = std::min(r.x + r.w, 400 - xoff), ry1 = std::min(r.y + r.h, row + 240);
  rx0 = std::max(rx0, 0); rx1 = std::min(rx1, W);
  if (rx1 <= rx0 || ry1 <= ry0) return;
  u16 *fb = (u16 *)gfxGetFramebuffer(GFX_TOP, side, nullptr, nullptr);
  for (int yb = ry0; yb < ry1; yb += 8) {
    int n = std::min(8, ry1 - yb);
    for (int x = rx0; x < rx1; x++) {
      const uint8_t *s = &e.fb[yb * W + x];
      u16 *d = fb + (x + xoff) * 240 + 239 - (yb - row);
      for (int k = 0; k < n; k++) d[-k] = lut[s[k * W]];
    }
  }
}

// Columns a shifted eye leaves uncovered at the screen edges.
static void clearEdges(gfx3dSide_t side, int xoff) {
  u16 *fb = (u16 *)gfxGetFramebuffer(GFX_TOP, side, nullptr, nullptr);
  for (int x = 0; x < 400; x++)
    if (x < xoff || x >= 400 + xoff)
      for (int y = 0; y < 240; y++) fb[x * 240 + y] = lut[0];
}

static void blitBottom(const Panel &p, const DMD &dmd) {
  u16 *fb = (u16 *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, nullptr, nullptr);
  for (int yb = 0; yb < Panel::H; yb += 8)
    for (int x = 0; x < Panel::W; x++) {
      const uint8_t *s = &p.buf[yb * Panel::W + x];
      u16 *d = fb + x * 240 + 239 - yb;
      for (int k = 0; k < 8; k++) d[-k] = lut[s[k * Panel::W] | panelFam];
    }
  uint8_t c[3];
  for (int y = Panel::DMD_Y; y < Panel::DMD_Y + 32 * Panel::DMD_P; y++)
    for (int x = Panel::DMD_X; x < Panel::DMD_X + 128 * Panel::DMD_P; x++) {
      p.dmdPixel(dmd, x, y, c);
      fb[x * 240 + 239 - y] = rgb565(c);
    }
}

// Double buffering: the buffer being drawn shows frame N-2, so it needs what frame N or
// frame N-2 drew over the bake, or everything after a scroll, shake, eye shift or palette
// change. Each eye keeps its own history.
struct Damage { std::vector<Rect> rects; bool full = true; int row = -1, xoff = 0; };
static Damage hist[2][2];
static bool panelHist[2] = {true, true};

static void present(const Shell &sh, bool fullNow) {
  const TableView &v = sh.view;
  int eyes = sh.stereo && v.eyes > 1 ? 2 : 1;
  for (int e = 0; e < eyes; e++) {
    const Eye &E = v.eye[e];
    int xoff = e ? -sh.conv : 0;
    gfx3dSide_t side = e ? GFX_RIGHT : GFX_LEFT;
    Damage now{E.dirty, fullNow || E.full, sh.row, xoff};
    Damage &old = hist[e][1], &mid = hist[e][0];
    if (now.full || old.full || old.row != now.row || mid.row != now.row || old.xoff != xoff || mid.xoff != xoff) {
      if (xoff) clearEdges(side, xoff);
      blitTop(side, E, v.W, sh.row, xoff, {0, 0, v.W, v.H});
    } else {
      for (auto *rs : {&now.rects, &old.rects})
        for (const Rect &r : *rs) blitTop(side, E, v.W, sh.row, xoff, r);
    }
    hist[e][1] = hist[e][0];
    hist[e][0] = now;
  }
  if (sh.panel.changed || fullNow || panelHist[1]) blitBottom(sh.panel, sh.dmd);
  panelHist[1] = panelHist[0];
  panelHist[0] = sh.panel.changed || fullNow;
}

#ifdef PIN_AUTOTEST
// Scripted check for Azahar: the bot plays, both framebuffers are dumped at fixed
// frames to sdmc:/wanderers_dump (tools/decode_dump.py), CPU time per frame is logged.
static FILE *alog = nullptr;
static double tickMs() { return svcGetSystemTick() * 1000.0 / SYSCLOCK_ARM11; }
static void dumpScreens(int frame) {
  char p[96];
  const struct { gfxScreen_t s; const char *n; int w; } scr[2] = {{GFX_TOP, "top", 400}, {GFX_BOTTOM, "bot", 320}};
  for (auto &c : scr) {
    snprintf(p, sizeof p, "sdmc:/wanderers_dump/%05d_%s.raw", frame, c.n);
    FILE *f = fopen(p, "wb");
    if (!f) continue;
    u32 wh[2] = {(u32)c.w, 240};
    fwrite(wh, 4, 2, f);
    fwrite(gfxGetFramebuffer(c.s, GFX_LEFT, nullptr, nullptr), 2, c.w * 240, f);
    fclose(f);
  }
}
#endif

static Shell *gShell = nullptr;
static aptHookCookie hook;
static void onApt(APT_HookType t, void *) {
  if (gShell && (t == APTHOOK_ONSUSPEND || t == APTHOOK_ONSLEEP)) gShell->pause();
}

static void fail(const char *what) {
  consoleInit(GFX_BOTTOM, nullptr);
  printf("\n The Three Wanderers could not start:\n %s\n\n Press START to exit.\n", what);
  while (aptMainLoop()) {
    hidScanInput();
    if (hidKeysDown() & KEY_START) break;
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
  }
  gfxExit();
}

int main() {
  osSetSpeedupEnable(true);
  gfxInitDefault();
  gfxSet3D(false);
  romfsInit();
  mkdir("sdmc:/3ds", 0777);
  mkdir("sdmc:/3ds/wanderers", 0777);

  static Shell sh;
  gShell = &sh;
  sh.dataDir = "romfs:";
  sh.saveDir = "sdmc:/3ds/wanderers";
  sh.gen.seed((unsigned)osGetTime());
  srand((unsigned)osGetTime());
  if (!sh.init(true)) { fail("romfs data missing or out of date"); return 0; }
  aptHook(&hook, onApt, nullptr);
  gfxSetScreenFormat(GFX_TOP, GSP_RGB565_OES);
  gfxSetScreenFormat(GFX_BOTTOM, GSP_RGB565_OES);
  gfxSetDoubleBuffering(GFX_TOP, true);
  gfxSetDoubleBuffering(GFX_BOTTOM, true);

  u64 last = svcGetSystemTick();
#ifdef PIN_AUTOTEST
  mkdir("sdmc:/wanderers_dump", 0777);
  alog = fopen("sdmc:/wanderers_dump/log.txt", "w");
  fprintf(alog, "audio %s\n", sh.audioOn ? "on" : SDL_GetError());
  int frameNo = 0;
  sh.clock = tickMs;
  double blitMs = 0;
  double cpuSum = 0, cpuMax = 0;
#endif
  while (aptMainLoop() && !sh.quit) {
    hidScanInput();
    u32 down = hidKeysDown(), up = hidKeysUp();
    auto edge = [&](u32 key, auto fn) { if (down & key) fn(true); if (up & key) fn(false); };
    // Left flipper: L, ZL, d-pad left. Right flipper: R, ZR, A, d-pad right.
    const u32 LK[3] = {KEY_L, KEY_ZL, KEY_DLEFT}, RK[4] = {KEY_R, KEY_ZR, KEY_A, KEY_DRIGHT};
    for (int i = 0; i < 3; i++) edge(LK[i], [&](bool d) { sh.flip(0, i, d); });
    for (int i = 0; i < 4; i++) edge(RK[i], [&](bool d) { sh.flip(1, i, d); });
    edge(KEY_B, [&](bool d) { sh.act(A_PLUNGE, d); });
    edge(KEY_DDOWN, [&](bool d) { sh.act(A_PLUNGE, d); });
    edge(KEY_START, [&](bool d) { sh.act(A_START, d); });
    edge(KEY_X, [&](bool d) { sh.act(A_NUDGE_UP, d); });
    edge(KEY_DUP, [&](bool d) { sh.act(A_NUDGE_UP, d); });
    edge(KEY_Y, [&](bool d) { sh.act(A_NUDGE_L, d); });
    edge(KEY_CPAD_LEFT, [&](bool d) { sh.act(A_NUDGE_L, d); });
    edge(KEY_CPAD_RIGHT, [&](bool d) { sh.act(A_NUDGE_R, d); });
    edge(KEY_CPAD_UP, [&](bool d) { sh.act(A_NUDGE_UP, d); });
    // SELECT: palette or colour; while paused it leaves the game.
    edge(KEY_SELECT, [&](bool d) { sh.act(sh.paused ? A_MENU : A_PALETTE, d); });
    if (down & KEY_TOUCH) { if (!sh.unpause() && sh.game->state != ST_PLAY) sh.act(A_START, true); }

    u64 nowT = svcGetSystemTick();
    double dt = std::max(0.0, std::min(0.05, (nowT - last) / (double)SYSCLOCK_ARM11));
    last = nowT;
#ifdef PIN_AUTOTEST
    dt = 1.0 / 60;
    sh.bot(dt);
#endif
    // 3D: the slider turns the right eye on; its depth is baked, so it is on or off.
    bool want3d = osGet3DSliderState() > 0.05f;
#ifdef PIN_AUTOTEST
    want3d = true; // time the stereo path
#endif
    bool stereoChanged = want3d != sh.stereo;
    if (stereoChanged) { sh.stereo = want3d; gfxSet3D(want3d); sh.view.invalidate(); }
    sh.frame(dt);
    bool newPalette = lutLook != sh.look || stereoChanged;
    if (newPalette) makeLut(sh);
#ifdef PIN_AUTOTEST
    double b0 = tickMs();
#endif
    present(sh, newPalette);
#ifdef PIN_AUTOTEST
    blitMs += tickMs() - b0;
    {
      double ms = (svcGetSystemTick() - nowT) * 1000.0 / SYSCLOCK_ARM11;
      cpuSum += ms; cpuMax = std::max(cpuMax, ms);
      if (++frameNo % 120 == 0) {
        fprintf(alog, "frame %d: cpu %.2f ms avg, %.2f ms max; state %d ball %d score %lld balls %d\n", frameNo, cpuSum / 120, cpuMax, (int)sh.game->state,
                sh.game->ball, (long long)sh.game->score, (int)sh.phys->balls.size());
        fprintf(alog, "  stages ms: physics+rules %.2f, scene %.2f, display+panel %.2f, compose %.2f, blit %.2f\n", sh.ms[0] / 120, sh.ms[1] / 120, sh.ms[2] / 120, sh.ms[3] / 120, blitMs / 120);
        fflush(alog);
        cpuSum = cpuMax = 0;
        blitMs = 0;
        for (double &m : sh.ms) m = 0;
      }
      static const int DUMPS[] = {90, 400, 900, 1500, 2400, 3600};
      for (int d : DUMPS) if (frameNo == d) dumpScreens(d);
      if (frameNo >= (getenv("PIN_FRAMES") ? 3600 : 1300)) sh.quit = true;
    }
#endif
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
  }
  if (sh.audioOn) sh.audio.close();
  aptUnhook(&hook);
  romfsExit();
  gfxExit();
  return 0;
}

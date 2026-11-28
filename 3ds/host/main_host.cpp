// Host test build: runs the 3DS shell headless and writes both screens to a PPM
// (top 400x240 above the bottom 320x240), with a frame-time summary.
//   wanderers3ds [--frames N] [--shot out.ppm] [--bot] [--play] [--seed S] [--palette P (3 = colour)] [--every K]
#include "app.h"
#include "colors.h"
#include <chrono>
#include <cstring>
#include <vector>

// Both screens as the console shows them: the top 400x240 above the bottom 320x240.
// With `anaglyph` the top screen is red (left eye) / cyan (right eye) to check depth.
static bool anaglyph = false;
static void writeShot(Shell &sh, const std::string &path) {
  const int W = 400, H = 480;
  const TableView &v = sh.view;
  std::vector<uint8_t> img(W * H * 3, 0);
  uint8_t ramp[256][3];
  buildLut(sh.scene.paletteIx, sh.colour, ramp);
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 400; x++) {
      const uint8_t *l = ramp[v.eye[0].fb[(sh.row + y) * v.W + x]];
      uint8_t *o = &img[(y * W + x) * 3];
      if (!anaglyph || v.eyes < 2) { memcpy(o, l, 3); continue; }
      int xr = x + sh.conv; // the right eye is shown shifted by -conv
      const uint8_t *r = xr >= 0 && xr < v.W ? ramp[v.eye[1].fb[(sh.row + y) * v.W + xr]] : ramp[0];
      auto lum = [](const uint8_t *c) { return (uint8_t)((c[0] * 3 + c[1] * 6 + c[2]) / 10); };
      o[0] = lum(l); o[1] = o[2] = lum(r);
    }
  std::vector<uint8_t> bot(320 * 240 * 3);
  sh.panel.rgb(sh.dmd, sh.scene.paletteIx, bot.data());
  for (int y = 0; y < 240; y++) memcpy(&img[((240 + y) * W + 40) * 3], &bot[y * 320 * 3], 320 * 3);
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", W, H);
  fwrite(img.data(), 1, img.size(), f);
  fclose(f);
}

int main(int argc, char **argv) {
  Shell sh;
  sh.dataDir = "data";
  sh.saveDir = "build/host-save";
  std::string shot;
  int frames = 600, seed = 1, every = 0, palette = -1;
  bool useBot = false, play = false, check = false;
  TableView ref; // --check: a full redraw every frame must match the incremental one
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--shot" && i + 1 < argc) shot = argv[++i];
    else if (a == "--frames" && i + 1 < argc) frames = atoi(argv[++i]);
    else if (a == "--seed" && i + 1 < argc) seed = atoi(argv[++i]);
    else if (a == "--every" && i + 1 < argc) every = atoi(argv[++i]);
    else if (a == "--palette" && i + 1 < argc) palette = atoi(argv[++i]);
    else if (a == "--data" && i + 1 < argc) sh.dataDir = argv[++i];
    else if (a == "--bot") useBot = true;
    else if (a == "--play") play = true;
    else if (a == "--check") check = true;
    else if (a == "--anaglyph") anaglyph = true;
  }
  sh.gen.seed(seed);
  srand(seed);
  if (system(("mkdir -p " + sh.saveDir).c_str()) != 0) return 1;
  if (!sh.init(false)) return 1;
  if (palette >= 0) sh.setPalette(palette);
  sh.stereo = true;
  if (check && !ref.load(sh.dataDir + "/table.bin", sh.scene)) return 1;
  int mismatches = 0;
  if (play) sh.startGame();
  double worst = 0, total = 0;
  int64_t best = 0;
  for (int f = 0; f < frames; f++) {
    auto t0 = std::chrono::steady_clock::now();
    if (useBot) sh.bot(1.0 / 60);
    sh.frame(1.0 / 60);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    worst = std::max(worst, ms); total += ms;
    best = std::max(best, sh.game->score);
    if (check) {
      ref.invalidate();
      ref.pickStates(sh.scene);
      for (int e = 0; e < ref.eyes; e++) {
        ref.compose(sh.scene, e, 0, sh.shakeX);
        if (ref.eye[e].fb != sh.view.eye[e].fb && mismatches++ < 3) fprintf(stderr, "frame %d eye %d: incremental redraw differs\n", f, e);
      }
    }
    if (every > 0 && !shot.empty() && f % every == 0) {
      char p[512];
      snprintf(p, sizeof p, "%s_%05d.ppm", shot.c_str(), f);
      writeShot(sh, p);
    }
  }
  fprintf(stderr, "%d frames: %.2f ms avg, %.2f ms worst; state %d, ball %d, score %lld (best %lld), balls on table %zu, row %d, conv %d\n",
          frames, total / frames, worst, (int)sh.game->state, sh.game->ball, (long long)sh.game->score, (long long)best, sh.phys->balls.size(), sh.row, sh.conv);
  if (check) fprintf(stderr, "check: %d mismatching frames\n", mismatches);
  if (!shot.empty() && every == 0) writeShot(sh, shot);
  return 0;
}

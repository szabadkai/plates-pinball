#include "dmd.h"
#include <cmath>
#include <cstring>
#include <algorithm>

static const char *glyph(char c) {
  switch (c) {
  case 'A': return ".###.|#...#|#...#|#####|#...#|#...#|#...#"; case 'B': return "####.|#...#|#...#|####.|#...#|#...#|####.";
  case 'C': return ".###.|#...#|#....|#....|#....|#...#|.###."; case 'D': return "####.|#...#|#...#|#...#|#...#|#...#|####.";
  case 'E': return "#####|#....|#....|####.|#....|#....|#####"; case 'F': return "#####|#....|#....|####.|#....|#....|#....";
  case 'G': return ".###.|#...#|#....|#.###|#...#|#...#|.####"; case 'H': return "#...#|#...#|#...#|#####|#...#|#...#|#...#";
  case 'I': return ".###.|..#..|..#..|..#..|..#..|..#..|.###."; case 'J': return "..###|...#.|...#.|...#.|...#.|#..#.|.##..";
  case 'K': return "#...#|#..#.|#.#..|##...|#.#..|#..#.|#...#"; case 'L': return "#....|#....|#....|#....|#....|#....|#####";
  case 'M': return "#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#"; case 'N': return "#...#|#...#|##..#|#.#.#|#..##|#...#|#...#";
  case 'O': return ".###.|#...#|#...#|#...#|#...#|#...#|.###."; case 'P': return "####.|#...#|#...#|####.|#....|#....|#....";
  case 'Q': return ".###.|#...#|#...#|#...#|#.#.#|#..#.|.##.#"; case 'R': return "####.|#...#|#...#|####.|#.#..|#..#.|#...#";
  case 'S': return ".####|#....|#....|.###.|....#|....#|####."; case 'T': return "#####|..#..|..#..|..#..|..#..|..#..|..#..";
  case 'U': return "#...#|#...#|#...#|#...#|#...#|#...#|.###."; case 'V': return "#...#|#...#|#...#|#...#|#...#|.#.#.|..#..";
  case 'W': return "#...#|#...#|#...#|#.#.#|#.#.#|#.#.#|.#.#."; case 'X': return "#...#|#...#|.#.#.|..#..|.#.#.|#...#|#...#";
  case 'Y': return "#...#|#...#|.#.#.|..#..|..#..|..#..|..#.."; case 'Z': return "#####|....#|...#.|..#..|.#...|#....|#####";
  case '0': return ".###.|#...#|#..##|#.#.#|##..#|#...#|.###."; case '1': return "..#..|.##..|..#..|..#..|..#..|..#..|.###.";
  case '2': return ".###.|#...#|....#|...#.|..#..|.#...|#####"; case '3': return "#####|...#.|..#..|...#.|....#|#...#|.###.";
  case '4': return "...#.|..##.|.#.#.|#..#.|#####|...#.|...#."; case '5': return "#####|#....|####.|....#|....#|#...#|.###.";
  case '6': return "..##.|.#...|#....|####.|#...#|#...#|.###."; case '7': return "#####|....#|...#.|..#..|.#...|.#...|.#...";
  case '8': return ".###.|#...#|#...#|.###.|#...#|#...#|.###."; case '9': return ".###.|#...#|#...#|.####|....#|...#.|.##..";
  case ',': return ".....|.....|.....|.....|.....|..#..|.#..."; case '.': return ".....|.....|.....|.....|.....|.....|..#..";
  case '!': return "..#..|..#..|..#..|..#..|..#..|.....|..#.."; case '-': return ".....|.....|.....|.###.|.....|.....|.....";
  case ':': return ".....|..#..|.....|.....|.....|..#..|....."; case '\'': return "..#..|..#..|.....|.....|.....|.....|.....";
  case '?': return ".###.|#...#|....#|...#.|..#..|.....|..#.."; case '/': return "....#|....#|...#.|..#..|.#...|#....|#....";
  case '+': return ".....|..#..|..#..|#####|..#..|..#..|.....";
  case ' ': return ".....|.....|.....|.....|.....|.....|.....";
  default: return nullptr;
  }
}

const char *dmdGlyph(char c) { return glyph(c); }

static std::string upper(std::string s) { for (char &c : s) c = (char)toupper((unsigned char)c); return s; }

void DMD::message(const DmdMsg &m) {
  q.clear();
  q.push_back(m);
  if (hasMsg && age > 0.5) hasMsg = false;
}

void DMD::setColor(const char *hex) {
  unsigned n = (unsigned)strtoul(hex + 1, nullptr, 16);
  color[0] = (n >> 16) & 255; color[1] = (n >> 8) & 255; color[2] = n & 255;
}

void DMD::text(const std::string &str, int x, int y, int scale, float v) {
  for (char ch : upper(str)) {
    const char *gl = glyph(ch);
    if (!gl) gl = glyph('?');
    for (int r = 0; r < 7; r++)
      for (int c = 0; c < 5; c++)
        if (gl[r * 6 + c] == '#')
          for (int sy = 0; sy < scale; sy++)
            for (int sx = 0; sx < scale; sx++) set(x + c * scale + sx, y + r * scale + sy, v);
    x += 6 * scale;
  }
}

void DMD::blit(const Pic &p, int x0, int y0, float v, std::function<float(int, int, float)> fx) {
  for (int y = 0; y < p.h; y++)
    for (int x = 0; x < p.w; x++) {
      float k = p.px[y * p.w + x];
      if (fx && k > 0) k = fx(x, y, k);
      if (k > 0) set(x0 + x, y0 + y, k * v);
    }
}

std::function<float(int, int, float)> DMD::picFx(const std::string &name, double a) {
  int f = (int)std::floor(a * 8);
  if (name == "three") {
    int shown = (int)std::floor((a - 0.15) / 0.35);
    double each = pics["three"].w / 3.0;
    return [=](int x, int, float k) { return std::floor(x / each) <= shown ? k : 0.f; };
  }
  if (name == "tree") return [=](int x, int y, float k) { return k == 1 && (x * 7 + y * 3 + f) % 5 == 0 ? 0.65f : k; };
  if (name == "building") { int s = (int)std::floor(a * 3); return [=](int x, int y, float k) { return k == 1 && (x * 13 + y * 5 + s) % 7 == 0 ? 0.35f : k; }; }
  if (name == "wave") return [=](int x, int y, float k) { return k >= 0.65f && (x + y + f) % 6 == 0 ? 1.f : k; };
  if (name == "wanderer") return [=](int, int, float k) { return k == 1 && f % 4 == 0 ? 0.85f : k; };
  return nullptr;
}

void DMD::textIn(const std::string &str, int x0, int x1, int y, int scale, int n) {
  int w = (int)str.size() * 6 * scale - scale;
  int room = x1 - x0;
  if (w > room) {
    int off = (int)std::floor(std::fmod(t * 30, (double)(w + room)));
    float save[128 * 32];
    memcpy(save, buf, sizeof buf);
    text(str, x1 - off, y, scale);
    for (int yy = y; yy < y + 7 * scale && yy < 32; yy++)
      for (int xx = 0; xx < x0; xx++) buf[yy * 128 + xx] = save[yy * 128 + xx];
    return;
  }
  text(str.substr(0, std::max(0, std::min(n, (int)str.size()))), x0 + (room - w) / 2, y, scale);
}

bool DMD::sceneWithPic(const DmdMsg &m, double a) {
  auto it = pics.find(m.pic);
  if (m.pic.empty() || it == pics.end()) return false;
  const Pic &pic = it->second;
  double slide = std::min(1.0, a / 0.3);
  int px = (int)std::lround(-pic.w + (pic.w + 2) * (1 - (1 - slide) * (1 - slide)));
  int bob = m.pic == "wave" ? (int)std::lround(std::sin(a * 5)) : 0;
  blit(pic, px, (32 - pic.h) / 2 + bob, 1, picFx(m.pic, a));
  int x0 = pic.w + 5, room = 128 - x0;
  int n = (int)std::floor((a - 0.25) * 30);
  std::string top = upper(m.top), bottom = upper(m.bottom);
  bool bigBottom = !bottom.empty() && (int)bottom.size() * 12 - 2 <= room;
  bool bigTop = bottom.empty() && (int)top.size() * 12 - 2 <= room;
  if (bottom.empty()) textIn(top, x0, 128, bigTop ? 9 : 12, bigTop ? 2 : 1, n);
  else {
    textIn(top, x0, 128, bigBottom ? 2 : 6, 1, n);
    textIn(bottom, x0, 128, bigBottom ? 13 : 18, bigBottom ? 2 : 1, n - (int)top.size());
  }
  return true;
}

void DMD::centred(const std::string &str, int y, int scale, float v) {
  int w = (int)str.size() * 6 * scale - scale;
  if (w > 128) {
    int off = (int)std::floor(std::fmod(t * 40, (double)(w + 128)));
    text(str, 128 - off, y, scale, v);
  } else text(str, (128 - w) / 2, y, scale, v);
}

void DMD::update(double dt, const Game &game) {
  t += dt;
  std::fill(buf, buf + 128 * 32, 0.f);
  if (hasMsg) {
    age += dt;
    if (age > msg.dur) hasMsg = false;
  }
  if (!hasMsg && !q.empty()) { msg = q.front(); q.pop_front(); hasMsg = true; age = 0; }
  wanted = paused || hasMsg || game.state != ST_PLAY;
  if (paused) {
    centred("PAUSED", 3, 2);
    if ((int)std::floor(t * 2) % 2 == 0) centred("START  MENU QUITS", 21, 1, 0.55f);
  } else if (game.state == ST_INITIALS) {
    initials(game);
  } else if (hasMsg) {
    const DmdMsg &m = msg;
    bool flash = m.style == "flash";
    bool on = !flash || age > 0.7 || (int)std::floor(age * 10) % 2 == 0;
    if (!m.pic.empty() && sceneWithPic(m, age)) {
    } else if (on) {
      if (m.bottom.empty() && m.top.size() <= 10) centred(m.top, 9, 2);
      else if (m.bottom.empty()) centred(m.top, 12);
      else if (m.bottom.size() <= 10 && m.top.size() <= 21) { centred(m.top, 1); centred(m.bottom, 12, 2, 1); }
      else { centred(m.top, 6); centred(m.bottom, 19); }
    }
    if (flash && age < 0.7)
      for (int x = 0; x < 128; x += 2) { set(x, 0, 0.5f); set(x + 1, 31, 0.5f); }
  } else if (game.state == ST_PLAY) {
    text("BALL " + std::to_string(game.ball), 1, 1, 1, 0.55f);
    std::vector<std::string> goals;
    if (game.hasMode) goals.push_back(game.mode.name + " " + std::to_string((int)std::ceil(game.mode.t)));
    else {
      if (game.modeReady) goals.push_back("TREE LIT");
      int st = 0;
      for (bool s : game.stones) st += s;
      goals.push_back("STONES " + std::to_string(st) + "/8");
      goals.push_back("WANDERER " + std::to_string(game.found) + "/3");
      goals.push_back(game.journeyCount() >= 3 ? "BOUNTIFUL" : "JOURNEY " + std::to_string(game.journeyCount()) + "/3");
    }
    const std::string &s = goals[(size_t)std::floor(t / 2.5) % goals.size()];
    text(s, 128 - (int)s.size() * 6, 1, 1, game.hasMode || s == "TREE LIT" ? 1 : 0.55f);
    if (game.extraBalls) text("+", 37, 1, 1, (int)std::floor(t * 3) % 2 ? 1 : 0.55f);
    centred(commas(game.score), 13, 2);
  } else {
    int phase = (int)std::floor(t / 3) % 4;
    if (phase == 0 && pics.count("wanderer")) sceneWithPic({"THE THREE", "WANDERERS", 99, "", "wanderer"}, std::fmod(t, 3.0) + 1);
    else if (phase == 0) { centred("THE THREE", 3, 1); centred("WANDERERS", 13, 2); }
    else if (phase == 1) { centred(game.state == ST_OVER ? "GAME OVER" : "PRESS START", 6); centred("PRESS START", 19, 1, 0.55f); }
    else if (phase == 2 || game.highs.empty()) {
      centred(!game.highs.empty() ? "HIGH SCORE  " + game.highs[0].name : "HIGH SCORE", 3);
      centred(commas(game.high()), 13, 2);
    } else {
      for (size_t i = 1; i < game.highs.size() && i < 5; i++) {
        std::string nm = game.highs[i].name;
        while (nm.size() < 3) nm += ' ';
        text(std::to_string(i + 1) + " " + nm, 2, (int)(i - 1) * 8, 1, 0.55f);
        std::string sc = commas(game.highs[i].score);
        text(sc, 126 - (int)sc.size() * 6, (int)(i - 1) * 8, 1);
      }
      if (game.highs.size() < 2) centred("BEAT IT", 13);
    }
  }
  draw();
}

void DMD::initials(const Game &g) {
  static const char L[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ ";
  centred("ENTER YOUR NAME", 0, 1, 0.55f);
  const auto &letters = g.initials.letters;
  for (size_t i = 0; i < letters.size(); i++) {
    bool cur = i == letters.size() - 1;
    int x = 46 + (int)i * 12;
    char c = L[letters[i]];
    if (!cur || (int)std::floor(t * 4) % 2 == 0) text(std::string(1, c == ' ' ? '-' : c), x, 9, 2, cur ? 1 : 0.65f);
  }
  centred("LEFT LETTER  RIGHT OK", 25, 1, 0.55f);
}

void DMD::draw() {
  for (int i = 0; i < 128 * 32; i++) {
    float v = buf[i];
    levels[i] = v > 0.8f ? 3 : v > 0.4f ? 2 : v > 0 ? 1 : 0;
  }
}

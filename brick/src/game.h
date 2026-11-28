// Port of src/game.js (rules) and src/lines.js (narration script).
#pragma once
#include "physics.h"
#include <string>
#include <vector>
#include <deque>
#include <cstdint>

struct Line { const char *id, *top, *bottom, *pic, *style; double dur; int pri; bool say; };
const Line *lineFor(const std::string &id);

struct DmdMsg { std::string top, bottom; double dur; std::string style, pic; };

struct GameIO {
  virtual void message(const DmdMsg &m) = 0;     // replaces the current display scene
  virtual void queue(const DmdMsg &m) = 0;       // plays after the current one
  virtual void sfx(const char *name) = 0;
  virtual void voice(const std::string &id, int pri) = 0;
  virtual double voiceLength(const std::string &id) = 0;
  virtual void highsChanged() = 0;
  virtual ~GameIO() {}
};

enum GState { ST_ATTRACT, ST_PLAY, ST_INITIALS, ST_OVER };
enum Shot { SH_ROD = 1, SH_BUILDING = 2, SH_ORBIT = 4, SH_ST0 = 8, SH_ST1 = 16, SH_ST2 = 32 };
enum ModeId { M_LIAHONA, M_ROD, M_STORM, M_BOUNTIFUL };
struct Mode { int id; std::string name; double t; int64_t total; int hits, streak; };
struct High { std::string name; int64_t score; };

struct Flash {
  double bumper[3] = {0, 0, 0}, sling[2] = {0, 0}, scoop = 0, stones = 0, station[3] = {0, 0, 0}, ramp[2] = {0, 0}, flip[2] = {0, 0};
};

std::string commas(int64_t n);

class Game {
public:
  Game(Physics &ph, GameIO &io, std::function<double()> rng);
  GState state = ST_ATTRACT;
  int64_t score = 0;
  std::vector<High> highs;
  bool hints = false, hintsTouch = false;
  double show = 0, shake = 0;
  Flash flash;
  int ball = 1;
  bool stones[N_BARGES];
  int found = 0, litStation = 1;
  double stationGone[3] = {0, 0, 0};
  bool multiball = false;
  double saveTimer = 0;
  bool saveArmed = true;
  double bankReset[2] = {0, 0};
  int scoopAward = 0;
  double serveDelay = 0, endTimer = 0;
  int laneQueue = 0;
  double autoPlunge = 0, time = 0;
  bool hasMode = false;
  Mode mode;
  int modeIndex = 0;
  bool modeReady = true;
  int litShots = 0;
  int comboN = 0; double comboT = -10;
  bool lanes[3] = {false, false, false};
  int bonusX = 1;
  double skillUntil = 0;
  int journeysDone = 0; // bitmask of liahona/rod/storm
  int extraBalls = 0;
  bool extraGiven = false;
  int hintStage = 0;
  bool launched = false;
  bool tilted = false, kickback = true, skillArmed = true;
  std::vector<double> nudges;
  struct { std::vector<int> letters; double t; } initials;

  int64_t high() const { return highs.empty() ? 0 : highs[0].score; }
  int journeyCount() const { return __builtin_popcount(journeysDone); }
  void start();
  void update(double dt);
  void initialsInput(char side);

private:
  Physics &phys;
  GameIO &io;
  std::function<double()> rng;
  void resetGameState();
  void celebrate(double secs, double sh = 3);
  void onNudge();
  void laneDone(int i);
  void laneChange(char side);
  void serve();
  void say(const std::string &id, const std::string *bottom = nullptr);
  void say(const std::string &id, const std::string &bottom) { say(id, &bottom); }
  void add(int64_t n) { score += n; }
  void lightStone();
  void raiseBank(int side);
  void onEvent(const Event &e);
  void fireKickback();
  void findNephite(int id);
  void startMultiball();
  bool trySkill(Ball *ball);
  bool shot(int s);
  int64_t modeScore(int64_t n);
  void pointLiahona(int notShot);
  int64_t bountifulShot(int s);
  void startMode();
  void startBountiful();
  void endMode(bool announce);
  void onScoop(int ballId);
  void onDrain();
  void endBall();
  void finishInitials();
  void updateHints();
};

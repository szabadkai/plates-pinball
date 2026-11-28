// Port of src/physics.js: 2D pinball physics on the playfield plane, ramps as 3D rails.
#pragma once
#include <cstdint>
#include <vector>
#include <functional>

enum SegTag { TAG_WALL, TAG_SLING, TAG_DROP, TAG_STANDUP, TAG_PLUNGER };
struct SegDef { double ax, ay, bx, by, r, e; int oneWay, tag, id; double nx, ny; };
struct CircleDef { double cx, cy, r, e; int bumper, id; };
struct RampDef { const char *id; int n; double path[16][3]; double cum[16]; double total, nx, ny; double ma[2], mb[2]; };
struct FlipperDef { char side; double px, py, len, r1, r2, restA, upA; };
struct LineDef { double ax, ay, bx, by; };
struct BankTarget { int drop; double cx, cy; };
struct BankDef { char side; BankTarget targets[3]; };
struct StationDef { double cx, cy, nx, ny; };

#include "gen_table.h"

constexpr int N_ROLLOVERS = sizeof(ROLLOVERS) / sizeof(ROLLOVERS[0]);
constexpr int N_RAMPS = sizeof(RAMPS) / sizeof(RAMPS[0]);

enum EvType { EV_FLIP, EV_LAUNCH, EV_NUDGE, EV_EJECT, EV_SLING, EV_DROP, EV_STANDUP, EV_HITWALL, EV_BUMPER,
              EV_ROLLOVER, EV_RAMP_ENTER, EV_RAMP_DONE, EV_RAMP_FAIL, EV_SCOOP, EV_DRAIN };
struct Event { int type; int id = -1; int side = 0; bool up = false; double v = 0; int ball = -1; };

struct Seg { double ax, ay, bx, by, r, e; bool oneWay; int tag, id; double nx, ny; bool active; };
struct Circle { double cx, cy, r, e; bool bumper; int id; };
struct Flipper { char side; double px, py, len, r1, r2, restA, upA, angle, omega; bool pressed; };
struct Ball {
  double x, y, z = 0, vx, vy, px, py;
  int ramp = -1; double rs = 0, rv = 0; // ramp index, distance along it, speed
  double held = 0, cool = 0;
  bool flipped = false; double lastFlip = 0;
  int id;
};

class Physics {
public:
  std::function<double()> rng;
  std::vector<Seg> segs;
  std::vector<Circle> circles;
  Flipper flippers[2];
  std::vector<Ball> balls;
  std::vector<Event> events;
  double time = 0, acc = 0;
  bool plungerHeld = false;
  double plungerCharge = 0;
  int plungerSeg = -1;
  int dropSeg[6];
  double lastHit[8];

  explicit Physics(std::function<double()> rng);
  Ball &addBall(double x = BALL_START_X, double y = BALL_START_Y, double vx = 0, double vy = 0);
  Ball *find(int id);
  void setFlipper(char side, bool down);
  void setPlunger(bool down);
  bool ballInLane(const Ball &b) const { return b.ramp < 0 && b.x > 458 && b.y < 200; }
  void launch();
  void nudge(double dx);
  void hold(Ball &b, double t) { b.held = t; }
  bool dropActive(int i) const { return segs[dropSeg[i]].active; }
  void setDrop(int i, bool up) { segs[dropSeg[i]].active = up; }
  double plungerY() const { return segs[plungerSeg].ay; }
  void step(double frameDt);
  void tick(double dt);

private:
  bool cooldown(int key, double t);
  void collideSeg(Ball &b, Seg &s);
  void collideCircle(Ball &b, Circle &c);
  void collideFlipper(Ball &b, Flipper &f);
  void sensors(Ball &b);
  void rampTick(Ball &b, double dt);
};

#include "game.h"
#include <cmath>
#include <algorithm>
#include <cstring>

static const Line LINES[] = {
  {"start", "THE THREE", "WANDERERS", "wanderer", "flash", 3.4, 3, true},
  {"ball2", "BALL 2", "", "", "", 1.6, 2, true},
  {"ball3", "BALL 3", "", "", "", 1.6, 2, true},
  {"found1", "WANDERER FOUND", "1 OF 3", "wanderer", "flash", 2.4, 2, true},
  {"found2", "WANDERER FOUND", "2 OF 3", "wanderer", "flash", 2.4, 2, true},
  {"multiball", "TRANSLATED", "MULTIBALL", "three", "flash", 3.4, 3, true},
  {"superjackpot", "SUPER JACKPOT", "500,000", "three", "flash", 2.6, 3, true},
  {"jackpot", "JACKPOT", "250,000", "", "flash", 1.8, 2, true},
  {"rod", "HOLD TO", "THE ROD", "tree", "", 1.8, 1, true},
  {"building", "WHAT FOLLY", "20,000", "building", "", 1.8, 1, true},
  {"bank", "BARGE BUILT", "STONE LIT", "barge", "", 1.8, 1, true},
  {"kickbackLit", "BARGE BUILT", "KICKBACK", "barge", "", 1.8, 1, true},
  {"crossing", "THE CROSSING", "500,000", "wave", "flash", 3, 3, true},
  {"scoop", "FRUIT OF THE TREE", "75,000", "tree", "", 1.8, 1, true},
  {"orbit", "WILDERNESS", "LOOP", "", "", 1.2, 0, false},
  {"kickback", "KICKBACK", "", "", "flash", 1.2, 2, true},
  {"saved", "BALL SAVED", "", "", "flash", 1.4, 2, true},
  {"bonus", "BONUS", "0", "", "", 2, 2, true},
  {"mbover", "MULTIBALL", "OVER", "", "", 1.4, 0, false},
  {"modeReady", "JOURNEY LIT", "SHOOT THE TREE", "tree", "", 2.2, 2, true},
  {"liahona", "LIAHONA", "FOLLOW THE POINTER", "wanderer", "flash", 2.6, 3, true},
  {"liahonaHit", "LIAHONA", "0", "", "", 1.4, 0, false},
  {"rodMode", "IRON ROD", "RAMP THE ROD", "tree", "flash", 2.6, 3, true},
  {"rodHit", "IRON ROD", "0", "tree", "", 1.4, 0, false},
  {"distracted", "DISTRACTED", "STREAK LOST", "building", "", 1.6, 1, true},
  {"storm", "JAREDITE STORM", "HIT EVERYTHING", "wave", "flash", 2.6, 3, true},
  {"modeTotal", "JOURNEY TOTAL", "0", "", "", 2.2, 2, true},
  {"combo", "COMBO", "X2", "", "flash", 1.2, 1, true},
  {"skill", "SKILL SHOT", "250,000", "wanderer", "flash", 2, 3, true},
  {"lanes", "PATH WALKED", "BONUS X2", "wanderer", "", 1.8, 1, true},
  {"tiltWarn", "WARNING", "", "", "flash", 1.4, 2, true},
  {"tilt", "TILT", "", "", "flash", 2.6, 3, true},
  {"gameover", "GAME OVER", "0", "plates", "flash", 4, 3, true},
  {"shootAgain", "SHOOT AGAIN", "", "", "flash", 2, 3, true},
  {"bountiful", "LAND BOUNTIFUL", "ALL SHOTS LIT", "three", "flash", 3.4, 3, true},
  {"bountifulHit", "BOUNTIFUL", "0", "tree", "", 1.4, 1, false},
  {"bountifulTotal", "BOUNTIFUL TOTAL", "0", "three", "flash", 2.6, 3, true},
};

const Line *lineFor(const std::string &id) {
  for (auto &l : LINES) if (id == l.id) return &l;
  return nullptr;
}

std::string commas(int64_t n) {
  std::string s = std::to_string(n < 0 ? -n : n), out;
  int c = 0;
  for (int i = (int)s.size() - 1; i >= 0; i--) {
    out.insert(out.begin(), s[i]);
    if (++c % 3 == 0 && i > 0) out.insert(out.begin(), ',');
  }
  return n < 0 ? "-" + out : out;
}

static const int HIGHS = 5;
static const char LETTERS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ ";
static const int N_LETTERS = 27;
static const int BOUNTIFUL_SHOTS = SH_ROD | SH_BUILDING | SH_ORBIT | SH_ST0 | SH_ST1 | SH_ST2;
static int sideIx(char s) { return s == 'L' ? 0 : 1; }

Game::Game(Physics &ph, GameIO &io, std::function<double()> rng) : phys(ph), io(io), rng(rng) { resetGameState(); }

void Game::resetGameState() {
  ball = 1;
  score = 0;
  for (bool &s : stones) s = false;
  found = 0;
  litStation = 1;
  for (double &g : stationGone) g = 0;
  multiball = false;
  saveTimer = 0;
  saveArmed = true;
  bankReset[0] = bankReset[1] = 0;
  scoopAward = 0;
  serveDelay = endTimer = 0;
  laneQueue = 0;
  autoPlunge = 0;
  time = 0;
  hasMode = false;
  modeIndex = 0;
  modeReady = true;
  litShots = 0;
  comboN = 0; comboT = -10;
  for (bool &l : lanes) l = false;
  bonusX = 1;
  skillUntil = 0;
  journeysDone = 0;
  extraBalls = 0;
  extraGiven = false;
  hintStage = 0;
  launched = false;
}

void Game::celebrate(double secs, double sh) {
  show = std::max(show, secs);
  shake = std::max(shake, sh);
}

void Game::start() {
  resetGameState();
  state = ST_PLAY;
  for (int i = 0; i < 6; i++) phys.setDrop(i, true);
  phys.balls.clear();
  serve();
  say("start");
  io.sfx("start");
}

void Game::onNudge() {
  if (tilted) return;
  std::vector<double> keep;
  for (double t : nudges) if (time - t < 6) keep.push_back(t);
  nudges = keep;
  nudges.push_back(time);
  if (nudges.size() == 3) say("tiltWarn");
  if (nudges.size() >= 4) {
    tilted = true;
    phys.setFlipper('L', false);
    phys.setFlipper('R', false);
    say("tilt");
    io.sfx("drain");
  }
}

void Game::laneDone(int i) {
  if (lanes[i]) { add(2000); return; }
  lanes[i] = true;
  add(5000);
  io.sfx("lane");
  if (lanes[0] && lanes[1] && lanes[2]) {
    lanes[0] = lanes[1] = lanes[2] = false;
    bonusX = std::min(6, bonusX + 1);
    add(25000);
    say("lanes", "BONUS X" + std::to_string(bonusX));
    show = std::max(show, 0.8);
  }
}

void Game::laneChange(char side) {
  bool l0 = lanes[0], l1 = lanes[1], l2 = lanes[2];
  if (side == 'L') { lanes[0] = l1; lanes[1] = l2; lanes[2] = l0; }
  else { lanes[0] = l2; lanes[1] = l0; lanes[2] = l1; }
}

void Game::serve() {
  bonusX = 1;
  tilted = false;
  nudges.clear();
  phys.addBall();
  skillArmed = true;
  kickback = true;
  saveArmed = true;
  saveTimer = 0;
}

void Game::say(const std::string &id, const std::string *bottom) {
  const Line *L = lineFor(id);
  if (!L) return;
  double dur = std::max(L->dur, L->say ? io.voiceLength(id) + 0.4 : 0.0);
  io.message({L->top, bottom ? *bottom : L->bottom, dur, L->style, L->pic});
  if (L->say) io.voice(id, L->pri);
}

void Game::lightStone() {
  int i = -1;
  for (int k = 0; k < N_BARGES; k++) if (!stones[k]) { i = k; break; }
  if (i < 0) return;
  stones[i] = true;
  flash.stones = 0.6;
  bool all = true;
  for (bool s : stones) all = all && s;
  if (all) {
    add(500000);
    say("crossing");
    io.sfx("crossing");
    for (bool &s : stones) s = false;
    flash.stones = 2.5;
    celebrate(2.5);
    if (!extraGiven) {
      extraGiven = true;
      extraBalls++;
      io.queue({"THE CROSSING", "EXTRA BALL", 2.2, "flash", "barge"});
    }
  } else {
    io.sfx("stone");
  }
}

void Game::update(double dt) {
  for (double &t : flash.bumper) t = std::max(0.0, t - dt);
  for (double &t : flash.station) t = std::max(0.0, t - dt);
  for (int k = 0; k < 2; k++) {
    flash.sling[k] = std::max(0.0, flash.sling[k] - dt);
    flash.flip[k] = std::max(0.0, flash.flip[k] - dt);
    flash.ramp[k] = std::max(0.0, flash.ramp[k] - dt);
  }
  flash.scoop = std::max(0.0, flash.scoop - dt);
  flash.stones = std::max(0.0, flash.stones - dt);
  for (double &g : stationGone) g = std::max(0.0, g - dt);
  show = std::max(0.0, show - dt);
  shake = std::max(0.0, shake - dt * 12);

  std::vector<Event> events;
  events.swap(phys.events);
  for (auto &e : events) onEvent(e);

  if (state == ST_INITIALS) {
    initials.t -= dt;
    if (initials.t <= 0) finishInitials();
    return;
  }
  if (state != ST_PLAY) return;
  time += dt;
  updateHints();
  if (hasMode) {
    mode.t -= dt;
    if (mode.t <= 0) endMode(true);
  }
  if (saveTimer > 0) saveTimer -= dt;
  for (int s = 0; s < 2; s++)
    if (bankReset[s] > 0) {
      bankReset[s] -= dt;
      if (bankReset[s] <= 0) raiseBank(s);
    }
  if (serveDelay > 0) {
    serveDelay -= dt;
    if (serveDelay <= 0) serve();
  }
  bool laneBall = false;
  for (auto &b : phys.balls) laneBall = laneBall || phys.ballInLane(b);
  if (laneQueue > 0 && autoPlunge <= 0 && !laneBall) {
    laneQueue--;
    phys.addBall();
    autoPlunge = 0.7;
  }
  if (autoPlunge > 0) {
    autoPlunge -= dt;
    if (autoPlunge <= 0) { phys.plungerCharge = 0.75; phys.launch(); }
  }
  if (endTimer > 0) {
    endTimer -= dt;
    if (endTimer <= 0) endBall();
  }
}

void Game::raiseBank(int side) {
  const BankDef &bank = BANKS[side];
  for (auto &t : bank.targets)
    for (auto &b : phys.balls)
      if (std::hypot(b.x - t.cx, b.y - t.cy) < 30) { bankReset[side] = 0.3; return; }
  for (auto &t : bank.targets) phys.setDrop(t.drop, true);
  io.sfx("reset");
}

void Game::onEvent(const Event &e) {
  if (state != ST_PLAY) return;
  if (e.type == EV_NUDGE) { onNudge(); return; }
  if (tilted && e.type != EV_DRAIN && e.type != EV_EJECT && e.type != EV_LAUNCH) return;
  switch (e.type) {
  case EV_FLIP:
    flash.flip[sideIx((char)e.side)] = 0.08;
    io.sfx("flip");
    laneChange((char)e.side);
    break;
  case EV_BUMPER:
    add(1000);
    if (hasMode && mode.id == M_STORM) modeScore(25000);
    flash.bumper[e.id] = 0.18;
    shake = std::max(shake, 1.0);
    io.sfx("bumper");
    break;
  case EV_SLING:
    add(110);
    flash.sling[e.id] = 0.12;
    io.sfx("sling");
    break;
  case EV_DROP: {
    add(5000);
    if (hasMode && mode.id == M_STORM) modeScore(50000);
    io.sfx("drop");
    char side = DROP_IDS[e.id][0];
    int s = sideIx(side);
    bool all = true;
    for (auto &t : BANKS[s].targets) all = all && !phys.dropActive(t.drop);
    if (all) {
      add(25000);
      if (hasMode && mode.id == M_STORM) mode.t += 5;
      if (!hasMode && !modeReady) { modeReady = true; say("modeReady"); }
      else say(side == 'L' && !kickback ? "kickbackLit" : "bank");
      if (side == 'L') kickback = true;
      lightStone();
      bankReset[s] = 1.4;
    }
    break;
  }
  case EV_STANDUP:
    if (trySkill(nullptr)) break;
    if (shot(SH_ST0 << e.id)) break;
    if (e.id == litStation && stationGone[e.id] == 0) findNephite(e.id);
    else { add(2000); io.sfx("drop"); }
    break;
  case EV_RAMP_ENTER: io.sfx("rampUp"); break;
  case EV_RAMP_DONE: {
    flash.ramp[e.id] = 0.8;
    lightStone();
    if (shot(e.id == 0 ? SH_ROD : SH_BUILDING)) break;
    if (multiball) {
      add(250000);
      say("jackpot");
      io.sfx("jackpot");
      celebrate(1.2, 2);
    } else {
      add(20000);
      say(e.id == 0 ? "rod" : "building");
      io.sfx("ramp");
    }
    break;
  }
  case EV_ROLLOVER:
    if (e.id == R_orbitL && e.up) {
      add(15000);
      lightStone();
      if (!shot(SH_ORBIT)) say("orbit");
    } else if (e.id >= R_lane0 && e.id <= R_lane2 && !e.up) laneDone(e.id - R_lane0);
    else if ((e.id == R_inL || e.id == R_inR) && !e.up) { add(1000); io.sfx("lane"); }
    else if (e.id == R_outL && !e.up && kickback) fireKickback();
    else if ((e.id == R_outL || e.id == R_outR) && !e.up) { add(5000); io.sfx("lane"); }
    break;
  case EV_SCOOP: onScoop(e.ball); break;
  case EV_EJECT: io.sfx("eject"); break;
  case EV_LAUNCH:
    launched = true;
    io.sfx("launch");
    if (saveArmed) { saveTimer = 10; saveArmed = false; }
    if (skillArmed) { skillUntil = time + 4.5; skillArmed = false; }
    break;
  case EV_DRAIN: onDrain(); break;
  default: break;
  }
}

void Game::fireKickback() {
  for (auto &b : phys.balls)
    if (b.ramp < 0 && b.x < 50 && b.y < 270 && b.y > 150) {
      b.y = 240; b.vx = 30; b.vy = 2500;
      kickback = false;
      add(5000);
      say("kickback");
      io.sfx("launch");
      return;
    }
}

void Game::findNephite(int id) {
  found++;
  add(50000LL * found);
  stationGone[id] = 1.2;
  flash.station[id] = 1.2;
  io.sfx("nephite");
  if (found >= 3 && multiball) {
    found = 0;
    add(500000);
    say("superjackpot");
    io.sfx("jackpot");
    celebrate(2.5);
  } else if (found >= 3) {
    found = 0;
    startMultiball();
  } else {
    say(found == 1 ? "found1" : "found2");
  }
  int others[2], n = 0;
  for (int i = 0; i < 3; i++) if (i != id) others[n++] = i;
  litStation = others[(int)std::floor(rng() * 2)];
}

void Game::startMultiball() {
  multiball = true;
  say("multiball");
  io.sfx("multiball");
  celebrate(3);
  saveTimer = std::max(saveTimer, 12.0);
  for (double d : {0.6, 1.6}) phys.hold(phys.addBall(SCOOP_X, SCOOP_Y), d);
}

bool Game::trySkill(Ball *b) {
  if (time > skillUntil) return false;
  bool fresh = false;
  if (b) fresh = !b->flipped;
  else for (auto &x : phys.balls) fresh = fresh || !x.flipped;
  if (!fresh) return false;
  skillUntil = 0;
  add(250000);
  say("skill");
  io.sfx("jackpot");
  celebrate(1.2, 2);
  return true;
}

bool Game::shot(int s) {
  if (hasMode && mode.id == M_BOUNTIFUL && (litShots & s)) {
    say("bountifulHit", commas(bountifulShot(s)));
    io.sfx("jackpot");
    celebrate(0.8, 2);
    return true;
  }
  if (s == SH_ROD || s == SH_BUILDING || s == SH_ORBIT) {
    bool chained = time - comboT < 3.5;
    comboN = chained ? comboN + 1 : 0;
    comboT = time;
    if (chained) {
      add(40000LL * comboN);
      say("combo", "X" + std::to_string(comboN + 1));
      return true;
    }
  }
  if (!hasMode) return false;
  if (mode.id == M_LIAHONA && (litShots & s)) {
    mode.hits++;
    say("liahonaHit", commas(modeScore(100000LL * mode.hits)));
    io.sfx("stone");
    pointLiahona(s);
    return true;
  }
  if (mode.id == M_ROD && s == SH_ROD) {
    say("rodHit", commas(modeScore(150000 + 50000LL * mode.streak++)));
    return true;
  }
  if (mode.id == M_ROD && s == SH_BUILDING && mode.streak) {
    mode.streak = 0;
    say("distracted");
    return true;
  }
  return false;
}

int64_t Game::modeScore(int64_t n) {
  add(n);
  if (hasMode) mode.total += n;
  return n;
}

void Game::pointLiahona(int notShot) {
  int all[] = {SH_ROD, SH_BUILDING, SH_ORBIT, SH_ST0, SH_ST2}, shots[5], n = 0;
  for (int s : all) if (s != notShot) shots[n++] = s;
  litShots = shots[(int)std::floor(rng() * n)];
}

int64_t Game::bountifulShot(int s) {
  mode.hits++;
  litShots &= ~s;
  if (!litShots) litShots = BOUNTIFUL_SHOTS;
  return modeScore(150000LL * mode.hits);
}

void Game::startMode() {
  if (journeyCount() >= 3) { startBountiful(); return; }
  int ids[3], n = 0;
  for (int j : {M_LIAHONA, M_ROD, M_STORM}) if (!(journeysDone & (1 << j))) ids[n++] = j;
  int id = ids[modeIndex++ % n];
  const char *line = id == M_ROD ? "rodMode" : id == M_LIAHONA ? "liahona" : "storm";
  mode = {id, lineFor(line)->top, id == M_STORM ? 25.0 : 30.0, 0, 0, 0};
  hasMode = true;
  modeReady = false;
  litShots = id == M_ROD ? SH_ROD : 0;
  if (id == M_LIAHONA) pointLiahona(0);
  say(line);
}

void Game::startBountiful() {
  mode = {M_BOUNTIFUL, "BOUNTIFUL", 45, 0, 0, 0};
  hasMode = true;
  modeReady = false;
  litShots = BOUNTIFUL_SHOTS;
  say("bountiful");
  io.sfx("multiball");
  celebrate(4, 4);
  saveTimer = std::max(saveTimer, 15.0);
  multiball = true;
  for (double d : {0.8, 1.8}) phys.hold(phys.addBall(SCOOP_X, SCOOP_Y), d);
}

void Game::endMode(bool announce) {
  if (mode.id == M_BOUNTIFUL) journeysDone = 0;
  else journeysDone |= 1 << mode.id;
  if (announce) say(mode.id == M_BOUNTIFUL ? "bountifulTotal" : "modeTotal", commas(mode.total));
  hasMode = false;
  litShots = 0;
}

void Game::onScoop(int ballId) {
  add(10000);
  flash.scoop = 1.2;
  io.sfx("scoop");
  Ball *b = phys.find(ballId);
  if (!b) return;
  if (trySkill(b)) { phys.hold(*b, 1.5); return; }
  if (modeReady && !hasMode && !multiball) {
    startMode();
    if ((b = phys.find(ballId))) phys.hold(*b, 2.2);
    return;
  }
  std::string bottom;
  switch (scoopAward++ % 4) {
  case 0: add(75000); bottom = "75,000"; break;
  case 1: lightStone(); bottom = "STONE LIT"; break;
  case 2: saveTimer = std::max(saveTimer, 10.0); bottom = "BALL SAVE"; break;
  default: add(25000); bottom = "WANDERER NEAR"; break;
  }
  say("scoop", bottom);
  if ((b = phys.find(ballId))) phys.hold(*b, 1.5);
}

void Game::onDrain() {
  int left = (int)phys.balls.size();
  if (saveTimer > 0) {
    say("saved");
    io.sfx("save");
    laneQueue++;
    return;
  }
  if (left + laneQueue >= 2) return;
  if (laneQueue > 0) return;
  if (left == 1) {
    if (multiball) { multiball = false; say("mbover"); }
    if (hasMode && mode.id == M_BOUNTIFUL) endMode(true);
    return;
  }
  multiball = false;
  if (hasMode) endMode(false);
  io.sfx("drain");
  shake = std::max(shake, 2.0);
  int nStones = 0;
  for (bool s : stones) nStones += s;
  int64_t bonus = tilted ? 0 : (int64_t)(nStones * 10000 + found * 15000 + 5000) * bonusX;
  add(bonus);
  say("bonus", (bonusX > 1 ? std::to_string(bonusX) + "X " : std::string()) + commas(bonus));
  endTimer = 2.2;
}

void Game::endBall() {
  if (extraBalls > 0) {
    extraBalls--;
    say("shootAgain");
    serveDelay = 0.6;
    return;
  }
  if (ball >= 3) {
    say("gameover", commas(score));
    io.sfx("over");
    if (score > 0 && ((int)highs.size() < HIGHS || score > highs[HIGHS - 1].score)) {
      state = ST_INITIALS;
      initials.letters = {0};
      initials.t = 40;
    } else state = ST_OVER;
    return;
  }
  ball++;
  say(ball == 2 ? "ball2" : "ball3");
  serveDelay = 0.6;
}

void Game::initialsInput(char side) {
  initials.t = std::max(initials.t, 15.0);
  auto &L = initials.letters;
  if (side == 'L') { L.back() = (L.back() + 1) % N_LETTERS; io.sfx("letter"); return; }
  io.sfx("lane");
  if (L.size() < 3) L.push_back(L.back());
  else finishInitials();
}

void Game::finishInitials() {
  std::string name;
  for (int i : initials.letters) name += LETTERS[i];
  size_t a = name.find_first_not_of(' '), b = name.find_last_not_of(' ');
  name = a == std::string::npos ? "???" : name.substr(a, b - a + 1);
  highs.push_back({name, score});
  std::stable_sort(highs.begin(), highs.end(), [](const High &x, const High &y) { return x.score > y.score; });
  if ((int)highs.size() > HIGHS) highs.resize(HIGHS);
  state = ST_OVER;
  io.highsChanged();
}

void Game::updateHints() {
  if (!hints || hintStage >= 2) return;
  bool lane = false;
  for (auto &b : phys.balls) lane = lane || phys.ballInLane(b);
  if (hintStage == 0 && lane && !launched && time > 3.6) {
    hintStage = 1;
    io.message({"HOLD B", "LET GO TO LAUNCH", 5, "", ""});
  } else if (hintStage <= 1 && launched && time > 4) {
    hintStage = 2;
    io.message({"L/R OR LEFT/A", "TO FLIP", 3.5, "", ""});
  }
}

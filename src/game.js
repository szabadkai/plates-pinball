// Rules: scoring, the wandering Nephites, barge stones, multiball, journeys and
// the Land Bountiful wizard mode.
import * as T from './table.js';
import { LINES } from './lines.js';

const NOOP = { message() {}, play() {} };

export class Game {
  constructor(phys, { dmd = NOOP, sfx = NOOP, voice = NOOP, rng = Math.random } = {}) {
    this.phys = phys;
    this.dmd = dmd;
    this.voice = voice;
    this.sfx = sfx;
    this.rng = rng;
    this.state = 'attract';
    this.score = 0;
    this.highs = []; // [{ name, score }], best first; main.js loads and saves them
    this.hints = null; // { touch } on a player's first game: control hints on the display
    this.show = 0; // light show timer for the renderer
    this.shake = 0; // screen shake strength, decays
    this.flash = { bumper: [0, 0, 0], sling: { L: 0, R: 0 }, scoop: 0, stones: 0, station: [0, 0, 0], ramp: { rod: 0, building: 0 }, flip: { L: 0, R: 0 } };
    this.resetGameState();
  }

  resetGameState() {
    this.ball = 1;
    this.score = 0;
    this.stones = new Array(T.barges.length).fill(false);
    this.found = 0;
    this.litStation = 1;
    this.stationGone = [0, 0, 0]; // dissolve timers for the renderer
    this.multiball = false;
    this.saveTimer = 0;
    this.saveArmed = true;
    this.bankReset = { L: 0, R: 0 };
    this.scoopAward = 0;
    this.serveDelay = 0;
    this.endTimer = 0;
    this.laneQueue = 0; // saved balls waiting for a clear lane, auto-plunged
    this.autoPlunge = 0;
    this.time = 0;
    this.mode = null; // the running Tree of Life journey
    this.modeIndex = 0;
    this.modeReady = true; // the tree starts the next journey
    this.litShots = new Set();
    this.combo = { n: 0, t: -10 };
    this.lanes = [false, false, false];
    this.bonusX = 1;
    this.skillUntil = 0;
    this.journeysDone = new Set();
    this.extraBalls = 0;
    this.extraGiven = false;
    this.hintStage = 0;
    this.launched = false;
  }

  get high() {
    return this.highs[0]?.score ?? 0;
  }

  // A few seconds of every insert chasing, plus screen shake, for the big moments.
  celebrate(secs, shake = 3) {
    this.show = Math.max(this.show, secs);
    this.shake = Math.max(this.shake, shake);
  }

  start() {
    this.resetGameState();
    this.state = 'play';
    for (const s of this.phys.drops.values()) s.active = true;
    this.phys.balls.length = 0;
    this.serve();
    this.say('start');
    this.sfx.play('start');
  }

  // Nudges: three inside six seconds warn, a fourth tilts the ball (flippers
  // dead, no scoring, no bonus) until it drains.
  onNudge() {
    if (this.tilted) return;
    this.nudges = (this.nudges || []).filter((t) => this.time - t < 6);
    this.nudges.push(this.time);
    if (this.nudges.length === 3) this.say('tiltWarn');
    if (this.nudges.length >= 4) {
      this.tilted = true;
      for (const side of ['L', 'R']) this.phys.setFlipper(side, false);
      this.say('tilt');
      this.sfx.play('drain');
    }
  }

  // Top lanes: light all three for the next bonus multiplier. The flippers shift
  // the lit lanes (lane change), as on real tables.
  laneDone(i) {
    if (this.lanes[i]) { this.add(2000); return; }
    this.lanes[i] = true;
    this.add(5000);
    this.sfx.play('lane');
    if (this.lanes.every(Boolean)) {
      this.lanes = [false, false, false];
      this.bonusX = Math.min(6, this.bonusX + 1);
      this.add(25000);
      this.say('lanes', `BONUS X${this.bonusX}`);
      this.show = Math.max(this.show || 0, 0.8);
    }
  }

  laneChange(side) {
    const l = this.lanes;
    this.lanes = side === 'L' ? [l[1], l[2], l[0]] : [l[2], l[0], l[1]];
  }

  serve() {
    this.bonusX = 1;
    this.tilted = false;
    this.nudges = [];
    this.phys.addBall();
    this.skillArmed = true;
    this.kickback = true;
    this.saveArmed = true;
    this.saveTimer = 0;
  }

  // Show a narrated moment on the display and play its voice line.
  say(id, bottom) {
    const L = LINES[id];
    // The scene stays up at least as long as its voice line.
    const dur = Math.max(L.dur, L.say && this.voice.length ? this.voice.length(id) + 0.4 : 0);
    this.dmd.message(L.top, bottom ?? L.bottom ?? '', dur, L.style || '', L.pic || null);
    if (L.say) this.voice.play(id, L.pri ?? 1);
  }

  add(n) {
    this.score += n;
  }

  lightStone() {
    const i = this.stones.indexOf(false);
    if (i < 0) return;
    this.stones[i] = true;
    this.flash.stones = 0.6;
    if (this.stones.every(Boolean)) {
      this.add(500000);
      this.say('crossing');
      this.sfx.play('crossing');
      this.stones.fill(false);
      this.flash.stones = 2.5;
      this.celebrate(2.5);
      if (!this.extraGiven) {
        this.extraGiven = true;
        this.extraBalls++;
        this.dmd.queue?.push({ top: 'THE CROSSING', bottom: 'EXTRA BALL', dur: 2.2, style: 'flash', pic: 'barge' });
      }
    } else {
      this.sfx.play('stone');
    }
  }

  update(dt) {
    const ph = this.phys;
    for (const k of ['bumper', 'station']) this.flash[k] = this.flash[k].map((t) => Math.max(0, t - dt));
    for (const k of ['L', 'R']) {
      this.flash.sling[k] = Math.max(0, this.flash.sling[k] - dt);
      this.flash.flip[k] = Math.max(0, this.flash.flip[k] - dt);
    }
    for (const k of ['rod', 'building']) this.flash.ramp[k] = Math.max(0, this.flash.ramp[k] - dt);
    this.flash.scoop = Math.max(0, this.flash.scoop - dt);
    this.flash.stones = Math.max(0, this.flash.stones - dt);
    this.stationGone = this.stationGone.map((t) => Math.max(0, t - dt));
    this.show = Math.max(0, this.show - dt);
    this.shake = Math.max(0, this.shake - dt * 12);

    const events = ph.events;
    ph.events = [];
    for (const e of events) this.onEvent(e);

    if (this.state === 'initials') {
      this.initials.t -= dt;
      if (this.initials.t <= 0) this.finishInitials();
      return;
    }
    if (this.state !== 'play') return;
    this.time += dt;
    this.updateHints();
    if (this.mode) {
      this.mode.t -= dt;
      if (this.mode.t <= 0) this.endMode(true);
    }
    if (this.saveTimer > 0) this.saveTimer -= dt;
    for (const side of ['L', 'R']) {
      if (this.bankReset[side] > 0) {
        this.bankReset[side] -= dt;
        if (this.bankReset[side] <= 0) this.raiseBank(side);
      }
    }
    if (this.serveDelay > 0) {
      this.serveDelay -= dt;
      if (this.serveDelay <= 0) this.serve();
    }
    if (this.laneQueue > 0 && this.autoPlunge <= 0 && !this.phys.balls.some((b) => this.phys.ballInLane(b))) {
      this.laneQueue--;
      this.phys.addBall();
      this.autoPlunge = 0.7;
    }
    if (this.autoPlunge > 0) {
      this.autoPlunge -= dt;
      if (this.autoPlunge <= 0) { this.phys.plungerCharge = 0.75; this.phys.launch(); }
    }
    if (this.endTimer > 0) {
      this.endTimer -= dt;
      if (this.endTimer <= 0) this.endBall();
    }
  }

  raiseBank(side) {
    const bank = T.banks.find((b) => b.side === side);
    const blocked = bank.targets.some((t) => this.phys.balls.some((b) => Math.hypot(b.x - t.c[0], b.y - t.c[1]) < 30));
    if (blocked) { this.bankReset[side] = 0.3; return; }
    for (const t of bank.targets) this.phys.drops.get(t.id).active = true;
    this.sfx.play('reset');
  }

  onEvent(e) {
    if (this.state !== 'play') return;
    if (e.type === 'nudge') { this.onNudge(); return; }
    if (this.tilted && !['drain', 'eject', 'launch'].includes(e.type)) return;
    switch (e.type) {
      case 'flip': this.flash.flip[e.side] = 0.08; this.sfx.play('flip'); this.laneChange(e.side); break;
      case 'bumper':
        this.add(1000);
        if (this.mode?.id === 'storm') this.modeScore(25000);
        this.flash.bumper[e.id] = 0.18;
        this.shake = Math.max(this.shake, 1);
        this.sfx.play('bumper');
        break;
      case 'sling':
        this.add(110);
        this.flash.sling[e.id] = 0.12;
        this.sfx.play('sling');
        break;
      case 'drop': {
        this.add(5000);
        if (this.mode?.id === 'storm') this.modeScore(50000);
        this.sfx.play('drop');
        const side = e.id[0];
        const bank = T.banks.find((b) => b.side === side);
        if (bank.targets.every((t) => !this.phys.drops.get(t.id).active)) {
          this.add(25000);
          if (this.mode?.id === 'storm') this.mode.t += 5;
          if (!this.mode && !this.modeReady) { this.modeReady = true; this.say('modeReady'); }
          else this.say(side === 'L' && !this.kickback ? 'kickbackLit' : 'bank');
          if (side === 'L') this.kickback = true;
          this.lightStone();
          this.bankReset[side] = 1.4;
        }
        break;
      }
      case 'standup':
        if (this.trySkill()) break;
        if (this.shot('station' + e.id)) break;
        if (e.id === this.litStation && this.stationGone[e.id] === 0) this.findNephite(e.id);
        else { this.add(2000); this.sfx.play('drop'); }
        break;
      case 'rampEnter': this.sfx.play('rampUp'); break;
      case 'rampFail': break;
      case 'rampDone': {
        this.flash.ramp[e.id] = 0.8;
        this.lightStone();
        if (this.shot(e.id)) break;
        if (this.multiball) {
          this.add(250000);
          this.say('jackpot');
          this.sfx.play('jackpot');
          this.celebrate(1.2, 2);
        } else {
          this.add(20000);
          this.say(e.id === 'rod' ? 'rod' : 'building');
          this.sfx.play('ramp');
        }
        break;
      }
      case 'rollover':
        if (e.id === 'orbitL' && e.up) {
          this.add(15000);
          this.lightStone();
          if (!this.shot('orbit')) this.say('orbit');
        } else if (e.id.startsWith('lane') && !e.up) this.laneDone(+e.id[4]);
        else if (e.id.startsWith('in') && !e.up) { this.add(1000); this.sfx.play('lane'); }
        else if (e.id === 'outL' && !e.up && this.kickback) this.fireKickback();
        else if (e.id.startsWith('out') && !e.up) { this.add(5000); this.sfx.play('lane'); }
        break;
      case 'scoop': this.onScoop(e.ball); break;
      case 'eject': this.sfx.play('eject'); break;
      case 'launch':
        this.launched = true;
        this.sfx.play('launch');
        if (this.saveArmed) { this.saveTimer = 10; this.saveArmed = false; }
        if (this.skillArmed) { this.skillUntil = this.time + 4.5; this.skillArmed = false; }
        break;
      case 'drain': this.onDrain(); break;
      case 'hitwall': break;
    }
  }

  // Left outlane kickback: fires the ball back up the side channel.
  fireKickback() {
    const b = this.phys.balls.find((b) => !b.ramp && b.x < 50 && b.y < 270 && b.y > 150);
    if (!b) return;
    b.y = 240; b.vx = 30; b.vy = 2500;
    this.kickback = false;
    this.add(5000);
    this.say('kickback');
    this.sfx.play('launch');
  }

  findNephite(id) {
    this.found++;
    this.add(50000 * this.found);
    this.stationGone[id] = 1.2;
    this.flash.station[id] = 1.2;
    this.sfx.play('nephite');
    if (this.found >= 3 && this.multiball) {
      this.found = 0;
      this.add(500000);
      this.say('superjackpot');
      this.sfx.play('jackpot');
      this.celebrate(2.5);
    } else if (this.found >= 3) {
      this.found = 0;
      this.startMultiball();
    } else {
      this.say(this.found === 1 ? 'found1' : 'found2');
    }
    const others = [0, 1, 2].filter((i) => i !== id);
    this.litStation = others[Math.floor(this.rng() * others.length)];
  }

  startMultiball() {
    this.multiball = true;
    this.say('multiball');
    this.sfx.play('multiball');
    this.celebrate(3);
    this.saveTimer = Math.max(this.saveTimer, 12);
    for (const d of [0.6, 1.6]) {
      const b = this.phys.addBall(T.scoop.c[0], T.scoop.c[1]);
      this.phys.hold(b, d);
    }
  }

  // Skill shot: the plunge lands in the tree or on a wanderer before any flipper touch.
  trySkill(ball) {
    if (this.time > this.skillUntil) return false;
    const fresh = ball ? ball.lastFlip === undefined : this.phys.balls.some((b) => b.lastFlip === undefined);
    if (!fresh) return false;
    this.skillUntil = 0;
    this.add(250000);
    this.say('skill');
    this.sfx.play('jackpot');
    this.celebrate(1.2, 2);
    return true;
  }

  // A major shot: combos, and whatever the running journey wants. Returns true
  // when the journey used it (so the plain shot callout is skipped).
  shot(name) {
    if (this.mode?.id === 'bountiful' && this.litShots.has(name)) {
      this.say('bountifulHit', this.bountifulShot(name).toLocaleString('en-US'));
      this.sfx.play('jackpot');
      this.celebrate(0.8, 2);
      return true;
    }
    if (['rod', 'building', 'orbit'].includes(name)) {
      const chained = this.time - this.combo.t < 3.5;
      this.combo = { n: chained ? this.combo.n + 1 : 0, t: this.time };
      if (chained) {
        this.add(40000 * this.combo.n);
        this.say('combo', `X${this.combo.n + 1}`);
        return true;
      }
    }
    const m = this.mode;
    if (!m) return false;
    if (m.id === 'liahona' && this.litShots.has(name)) {
      m.hits++;
      this.say('liahonaHit', this.modeScore(100000 * m.hits).toLocaleString('en-US'));
      this.sfx.play('stone');
      this.pointLiahona(name);
      return true;
    }
    if (m.id === 'rod' && name === 'rod') {
      this.say('rodHit', this.modeScore(150000 + 50000 * m.streak++).toLocaleString('en-US'));
      return true;
    }
    if (m.id === 'rod' && name === 'building' && m.streak) {
      m.streak = 0;
      this.say('distracted');
      return true;
    }
    return false;
  }

  modeScore(n) {
    this.add(n);
    if (this.mode) this.mode.total += n;
    return n;
  }

  pointLiahona(not) {
    const shots = ['rod', 'building', 'orbit', 'station0', 'station2'].filter((s) => s !== not);
    this.litShots = new Set([shots[Math.floor(this.rng() * shots.length)]]);
  }

  // Land Bountiful: every major shot lit, each one worth more than the last,
  // until all of them are collected and they relight.
  bountifulShot(name) {
    const m = this.mode;
    m.hits++;
    this.litShots.delete(name);
    if (!this.litShots.size) this.litShots = new Set(BOUNTIFUL_SHOTS);
    return this.modeScore(150000 * m.hits);
  }

  startMode() {
    if (this.journeysDone.size >= 3) return this.startBountiful();
    const ids = ['liahona', 'rod', 'storm'].filter((j) => !this.journeysDone.has(j));
    const id = ids[this.modeIndex++ % ids.length];
    const line = id === 'rod' ? 'rodMode' : id;
    this.mode = { id, name: LINES[line].top, t: id === 'storm' ? 25 : 30, total: 0, hits: 0, streak: 0 };
    this.modeReady = false;
    this.litShots = new Set(id === 'rod' ? ['rod'] : []);
    if (id === 'liahona') this.pointLiahona();
    this.say(line);
  }

  startBountiful() {
    this.mode = { id: 'bountiful', name: 'BOUNTIFUL', t: 45, total: 0, hits: 0, streak: 0 };
    this.modeReady = false;
    this.litShots = new Set(BOUNTIFUL_SHOTS);
    this.say('bountiful');
    this.sfx.play('multiball');
    this.celebrate(4, 4);
    this.saveTimer = Math.max(this.saveTimer, 15);
    this.multiball = true;
    for (const d of [0.8, 1.8]) this.phys.hold(this.phys.addBall(T.scoop.c[0], T.scoop.c[1]), d);
  }

  endMode(announce) {
    if (this.mode.id === 'bountiful') this.journeysDone.clear();
    else this.journeysDone.add(this.mode.id);
    if (announce) this.say(this.mode.id === 'bountiful' ? 'bountifulTotal' : 'modeTotal', this.mode.total.toLocaleString('en-US'));
    this.mode = null;
    this.litShots = new Set();
  }

  onScoop(ball) {
    this.add(10000);
    this.flash.scoop = 1.2;
    this.sfx.play('scoop');
    if (this.trySkill(ball)) { this.phys.hold(ball, 1.5); return; }
    if (this.modeReady && !this.mode && !this.multiball) {
      this.startMode();
      this.phys.hold(ball, 2.2);
      return;
    }
    const awards = [
      () => { this.add(75000); return ['FRUIT OF THE TREE', '75,000']; },
      () => { this.lightStone(); return ['FRUIT OF THE TREE', 'STONE LIT']; },
      () => { this.saveTimer = Math.max(this.saveTimer, 10); return ['FRUIT OF THE TREE', 'BALL SAVE']; },
      () => { this.add(25000); return ['FRUIT OF THE TREE', 'WANDERER NEAR']; },
    ];
    const [a, b] = awards[this.scoopAward++ % awards.length]();
    this.say('scoop', b);
    this.phys.hold(ball, 1.5);
  }

  onDrain() {
    const left = this.phys.balls.length;
    if (this.saveTimer > 0) {
      this.say('saved');
      this.sfx.play('save');
      this.laneQueue++;
      return;
    }
    if (left + this.laneQueue >= 2) return;
    if (this.laneQueue > 0) return;
    if (left === 1) {
      if (this.multiball) { this.multiball = false; this.say('mbover'); }
      if (this.mode?.id === 'bountiful') this.endMode(true);
      return;
    }
    this.multiball = false;
    if (this.mode) this.endMode(false);
    this.sfx.play('drain');
    this.shake = Math.max(this.shake, 2);
    const bonus = this.tilted ? 0 : (this.stones.filter(Boolean).length * 10000 + this.found * 15000 + 5000) * this.bonusX;
    this.add(bonus);
    this.say('bonus', (this.bonusX > 1 ? `${this.bonusX}X ` : '') + bonus.toLocaleString('en-US'));
    this.endTimer = 2.2;
  }

  endBall() {
    if (this.extraBalls > 0) {
      this.extraBalls--;
      this.say('shootAgain');
      this.serveDelay = 0.6;
      return;
    }
    if (this.ball >= 3) {
      this.say('gameover', this.score.toLocaleString('en-US'));
      this.sfx.play('over');
      if (this.score > 0 && (this.highs.length < HIGHS || this.score > this.highs[HIGHS - 1].score)) {
        this.state = 'initials';
        this.initials = { letters: [0], t: 40 };
      } else this.state = 'over';
      return;
    }
    this.ball++;
    this.say(this.ball === 2 ? 'ball2' : 'ball3');
    this.serveDelay = 0.6;
  }

  // High score entry: left flipper steps the letter, right accepts it.
  initialsInput(side) {
    const e = this.initials;
    e.t = Math.max(e.t, 15);
    if (side === 'L') { e.letters[e.letters.length - 1] = (e.letters.at(-1) + 1) % LETTERS.length; this.sfx.play('letter'); return; }
    this.sfx.play('lane');
    if (e.letters.length < 3) e.letters.push(e.letters.at(-1));
    else this.finishInitials();
  }

  finishInitials() {
    const name = this.initials.letters.map((i) => LETTERS[i]).join('').trim() || '???';
    this.highs.push({ name, score: this.score });
    this.highs.sort((a, b) => b.score - a.score);
    this.highs.length = Math.min(this.highs.length, HIGHS);
    this.state = 'over';
    this.onHighs?.(this.highs);
  }

  // First game only: teach the plunger, then the flippers.
  updateHints() {
    const h = this.hints;
    if (!h || this.hintStage >= 2) return;
    const lane = this.phys.balls.some((b) => this.phys.ballInLane(b));
    if (this.hintStage === 0 && lane && !this.launched && this.time > 3.6) {
      this.hintStage = 1;
      this.dmd.message(h.touch ? 'HOLD RIGHT SIDE' : 'HOLD SPACE', 'LET GO TO LAUNCH', 5);
    } else if (this.hintStage <= 1 && this.launched && this.time > 4) {
      this.hintStage = 2;
      this.hintAt = this.time;
      this.dmd.message(h.touch ? 'TAP LEFT OR RIGHT' : 'SHIFT OR ARROWS', 'TO FLIP', 3.5);
    }
  }
}

const HIGHS = 5;
const LETTERS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ ';
const BOUNTIFUL_SHOTS = ['rod', 'building', 'orbit', 'station0', 'station1', 'station2'];

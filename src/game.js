// Rules: scoring, the wandering Nephites, barge stones, multiball.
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
    this.high = 0;
    this.flash = { bumper: [0, 0, 0], sling: { L: 0, R: 0 }, scoop: 0, stones: 0, station: [0, 0, 0], ramp: { rod: 0, building: 0 } };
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
    this.skillUntil = 0;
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

  serve() {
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
    } else {
      this.sfx.play('stone');
    }
  }

  update(dt) {
    const ph = this.phys;
    for (const k of ['bumper', 'station']) this.flash[k] = this.flash[k].map((t) => Math.max(0, t - dt));
    for (const k of ['L', 'R']) this.flash.sling[k] = Math.max(0, this.flash.sling[k] - dt);
    for (const k of ['rod', 'building']) this.flash.ramp[k] = Math.max(0, this.flash.ramp[k] - dt);
    this.flash.scoop = Math.max(0, this.flash.scoop - dt);
    this.flash.stones = Math.max(0, this.flash.stones - dt);
    this.stationGone = this.stationGone.map((t) => Math.max(0, t - dt));

    const events = ph.events;
    ph.events = [];
    for (const e of events) this.onEvent(e);

    if (this.state !== 'play') return;
    this.time += dt;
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
    switch (e.type) {
      case 'flip': this.sfx.play('flip'); break;
      case 'bumper':
        this.add(1000);
        if (this.mode?.id === 'storm') this.modeScore(25000);
        this.flash.bumper[e.id] = 0.18;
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
        } else if (e.id.startsWith('in') && !e.up) { this.add(1000); this.sfx.play('lane'); }
        else if (e.id === 'outL' && !e.up && this.kickback) this.fireKickback();
        else if (e.id.startsWith('out') && !e.up) { this.add(5000); this.sfx.play('lane'); }
        break;
      case 'scoop': this.onScoop(e.ball); break;
      case 'eject': this.sfx.play('eject'); break;
      case 'launch':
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
    return true;
  }

  // A major shot: combos, and whatever the running journey wants. Returns true
  // when the journey used it (so the plain shot callout is skipped).
  shot(name) {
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

  startMode() {
    const ids = ['liahona', 'rod', 'storm'];
    const id = ids[this.modeIndex++ % ids.length];
    const line = id === 'rod' ? 'rodMode' : id;
    this.mode = { id, name: LINES[line].top, t: id === 'storm' ? 25 : 30, total: 0, hits: 0, streak: 0 };
    this.modeReady = false;
    this.litShots = new Set(id === 'rod' ? ['rod'] : []);
    if (id === 'liahona') this.pointLiahona();
    this.say(line);
  }

  endMode(announce) {
    if (announce) this.say('modeTotal', this.mode.total.toLocaleString('en-US'));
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
      return;
    }
    this.multiball = false;
    if (this.mode) this.endMode(false);
    this.sfx.play('drain');
    const bonus = this.stones.filter(Boolean).length * 10000 + this.found * 15000;
    this.add(bonus);
    this.say('bonus', bonus.toLocaleString('en-US'));
    this.endTimer = 2.2;
  }

  endBall() {
    if (this.ball >= 3) {
      this.state = 'over';
      this.high = Math.max(this.high, this.score);
      this.say('gameover', this.score.toLocaleString('en-US'));
      this.sfx.play('over');
      return;
    }
    this.ball++;
    this.say(this.ball === 2 ? 'ball2' : 'ball3');
    this.serveDelay = 0.6;
  }
}

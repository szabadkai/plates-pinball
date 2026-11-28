// Headless bot: plays games with the real physics and rules, fails on broken
// states (NaN, ball outside the table, stuck balls, games that never end) and
// reports how often each feature gets hit.
// node tools/sim.mjs [games=40] [seed=1]
import { Physics } from '../src/physics.js';
import { Game } from '../src/game.js';
import * as T from '../src/table.js';

const games = +(process.argv[2] || 40);
const MAXT = +(process.env.MAXT || 900);
let playTime = 0;
let seed = +(process.argv[3] || 1);
const rng = () => ((seed = (seed * 1664525 + 1013904223) >>> 0) / 4294967296);

const counts = {};
const count = (k) => (counts[k] = (counts[k] || 0) + 1);
const scores = [];
let failures = 0;
const fail = (msg) => { failures++; console.log('FAIL', msg); };

for (let g = 0; g < games; g++) {
  const ph = new Physics(rng);
  const game = new Game(ph, { rng });
  const origEvent = game.onEvent.bind(game);
  game.onEvent = (e) => {
    count(e.type + (e.id !== undefined ? ':' + e.id : ''));
    if (e.type === 'drain') count(e.ball.x < 52 ? 'drainedAt:outlaneL' : e.ball.x > 416 && e.ball.x < 458 ? 'drainedAt:outlaneR' : 'drainedAt:centre');
    origEvent(e);
  };
  game.start();
  const dt = 1 / 120;
  let t = 0;
  let laneWait = 0;
  const still = new Map();
  const held = { L: 0, R: 0 };
  while (game.state === 'play' && t < MAXT) {
    t += dt;
    // Bot: flip when a ball is over a flipper and coming down, with some slop.
    for (const f of ph.flippers) {
      const near = ph.balls.some((b) => !b.ramp && !b.held && Math.hypot(b.x - (f.p[0] + (f.side === 'L' ? 40 : -40)), b.y - (f.p[1] + 5)) < 55 && b.vy < 300 && Math.hypot(b.vx, b.vy) > 60);
      if (near && held[f.side] <= 0 && rng() < 0.5) held[f.side] = 0.12 + rng() * 0.15;
      held[f.side] -= dt;
      ph.setFlipper(f.side, held[f.side] > 0);
    }
    const inLane = ph.balls.some((b) => ph.ballInLane(b) && b.y < 100);
    if (inLane) {
      laneWait += dt;
      if (laneWait > 0.3 && !ph.plungerHeld) ph.setPlunger(true);
      if (laneWait > (ph.launchAt ??= 0.5 + rng() * 0.9)) { ph.setPlunger(false); laneWait = 0; ph.launchAt = undefined; }
    } else if (ph.plungerHeld) ph.setPlunger(false);
    ph.step(dt);
    game.update(dt);
    for (const b of ph.balls) {
      if (![b.x, b.y, b.vx, b.vy].every(Number.isFinite)) { fail(`game ${g}: NaN`); game.state = 'over'; }
      (b.hist ??= []).push(`${t.toFixed(3)} ${b.x.toFixed(0)},${b.y.toFixed(0)} v${b.vx.toFixed(0)},${b.vy.toFixed(0)} ${b.ramp ? 'ramp' : ''}${b.held ? 'held' : ''} n${ph.balls.length}`);
      if (b.hist.length > 12) b.hist.shift();
      if (!b.ramp && (b.x < 0 || b.x > T.W || b.y > T.L + 20)) { if (process.env.TRACE) console.log(b.hist.join('\n')); fail(`game ${g}: ball outside at ${b.x.toFixed(0)},${b.y.toFixed(0)}`); game.state = 'over'; }
      const moving = Math.hypot(b.vx, b.vy) > 25 || b.held || b.ramp || ph.ballInLane(b);
      const s = moving ? 0 : (still.get(b) || 0) + dt;
      still.set(b, s);
      if (s > 6) {
        fail(`game ${g}: ball stuck at ${b.x.toFixed(0)},${b.y.toFixed(0)}`);
        b.y = -100; // drop it so the run continues
      }
    }
  }
  playTime += t;
  if (game.state === 'play' && MAXT >= 900) fail(`game ${g}: never ended (${t.toFixed(0)}s)`);
  scores.push(game.score);
}

scores.sort((a, b) => a - b);
console.log(`games ${games}  failures ${failures}`);
console.log(`score median ${scores[scores.length >> 1].toLocaleString()}  max ${scores[scores.length - 1].toLocaleString()}`);
console.log(`play ${(playTime / 60).toFixed(0)} min, outlane drains/min ${(((counts['drainedAt:outlaneL'] || 0) + (counts['drainedAt:outlaneR'] || 0)) / (playTime / 60)).toFixed(2)}, centre drains/min ${((counts['drainedAt:centre'] || 0) / (playTime / 60)).toFixed(2)}`);
const keys = Object.keys(counts).sort();
for (const k of keys) console.log(`  ${k.padEnd(18)} ${(counts[k] / games).toFixed(1)}/game`);
process.exit(failures ? 1 : 0);

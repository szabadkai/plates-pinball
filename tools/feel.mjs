// Gameplay feel metrics from bot play: how long the ball goes untouched by the
// flippers, where it spends its time, how fast it moves in the lower half.
// node tools/feel.mjs [games=20] [seed=1]
import { Physics } from '../src/physics.js';
import { Game } from '../src/game.js';

const games = +(process.argv[2] || 20);
let seed = +(process.argv[3] || 1);
const rng = () => ((seed = (seed * 1664525 + 1013904223) >>> 0) / 4294967296);
const gaps = [], longWhere = {}, region = { low: 0, mid: 0, top: 0 }, lowSpeeds = [];
let ballTime = 0;
for (let g = 0; g < games; g++) {
  const ph = new Physics(rng), game = new Game(ph, { rng });
  game.start();
  const held = { L: 0, R: 0 }, last = new Map();
  let t = 0, lw = 0;
  while (game.state === 'play' && t < 240) {
    t += 1 / 120;
    for (const f of ph.flippers) {
      const near = ph.balls.some((b) => !b.ramp && !b.held && Math.hypot(b.x - (f.p[0] + (f.side === 'L' ? 40 : -40)), b.y - 135) < 55 && b.vy < 300 && Math.hypot(b.vx, b.vy) > 60);
      if (near && held[f.side] <= 0 && rng() < 0.5) held[f.side] = 0.12 + rng() * 0.15;
      held[f.side] -= 1 / 120;
      ph.setFlipper(f.side, held[f.side] > 0);
    }
    if (ph.balls.some((b) => ph.ballInLane(b) && b.y < 100)) { lw += 1 / 120; if (lw > 0.3) ph.setPlunger(true); if (lw > 0.6 + rng() * 0.8) { ph.setPlunger(false); lw = 0; } }
    ph.step(1 / 120);
    game.update(1 / 120);
    for (const b of ph.balls) {
      if (ph.ballInLane(b) || b.held) continue;
      ballTime += 1 / 120;
      region[b.y < 330 ? 'low' : b.y < 640 ? 'mid' : 'top'] += 1 / 120;
      if (b.y < 330 && !b.ramp) lowSpeeds.push(Math.hypot(b.vx, b.vy));
      (b.trail ??= []).push([b.x, b.y]);
      if (b.trail.length > 2400) b.trail.shift();
      if (b.lastFlip !== undefined && b.lastFlip !== last.get(b)) {
        const gap = last.has(b) ? b.lastFlip - last.get(b) : 0;
        if (gap > 5) {
          // Where did a long excursion spend its time? 40 mm cells.
          for (const [x, y] of b.trail.slice(-Math.round(gap * 120))) { const k = `${Math.round(x / 40) * 40},${Math.round(y / 40) * 40}`; longWhere[k] = (longWhere[k] || 0) + 1 / 120; }
        }
        if (last.has(b)) gaps.push(b.lastFlip - last.get(b));
        last.set(b, b.lastFlip);
      }
    }
  }
}
const q = (a, p) => { const s = [...a].sort((x, y) => x - y); return s[Math.floor(s.length * p)] ?? 0; };
const real = gaps.filter((x) => x > 0.4); // touches closer than that are one flip
console.log(`flipper gaps (s): median ${q(real, 0.5).toFixed(1)}  p75 ${q(real, 0.75).toFixed(1)}  p90 ${q(real, 0.9).toFixed(1)}  (${real.length})`);
console.log(`time share: low ${(region.low / ballTime * 100).toFixed(0)}%  mid ${(region.mid / ballTime * 100).toFixed(0)}%  top ${(region.top / ballTime * 100).toFixed(0)}%`);
console.log(`excursions over 5 s: ${real.filter((x) => x > 5).length} (${(real.filter((x) => x > 5).length / real.length * 100).toFixed(1)}%), p99 ${q(real, 0.99).toFixed(1)} s, max ${q(real, 0.9999).toFixed(1)} s`);
console.log('long-excursion hot spots (x,y: seconds): ' + Object.entries(longWhere).sort((a, b) => b[1] - a[1]).slice(0, 10).map(([k, v]) => `${k}:${v.toFixed(0)}`).join('  '));
console.log(`lower-half speed (mm/s): median ${q(lowSpeeds, 0.5).toFixed(0)}  p90 ${q(lowSpeeds, 0.9).toFixed(0)}`);

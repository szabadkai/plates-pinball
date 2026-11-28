// Table layout, shared by physics, rules and renderer.
// Units are millimetres in table space: x left->right, y from the flippers up the
// table. The playfield runs x 14..454 (centre 234), the shooter lane x 462..498.

export const W = 520;
export const L = 1040;
export const BALL_R = 13.5;
export const CX = 234;
const mx = (x) => 2 * CX - x;
const mp = ([x, y]) => [mx(x), y];

const RAIL = 4;

// Polylines become chains of capsule segments.
const walls = [];
function wall(points, opts = {}) {
  walls.push({ points, r: RAIL, e: 0.45, ...opts });
}

// Top arch: half ellipse from the left wall over to the lane's outer wall.
const arch = [];
for (let i = 0; i <= 28; i++) {
  const a = Math.PI - (i / 28) * Math.PI;
  arch.push([256 + 246 * Math.cos(a), 790 + 230 * Math.sin(a)]);
}
wall([[10, 0], [10, 790], ...arch.slice(1, -1), [502, 790], [502, 0]], { tag: 'outer' });

// Shooter lane inner wall.
wall([[458, 0], [458, 790]], { tag: 'lane' });

// Inlane / outlane guides with the slings beside them.
// The guide runs on into the flipper's base, flush with its top surface, so a
// ball rolling down the inlane carries onto the flipper instead of resting in a dip.
const guideL = [[50, 324], [50, 185], [154, 134]];
// Lane guides above the outlanes: one-way, they turn balls rolling down the side
// walls toward the inlanes instead of straight into the outlanes.
wall([[10, 446], [40, 404]], { oneWay: true, tag: 'laneGuide' });
wall([[428, 404], [458, 446]], { oneWay: true, tag: 'laneGuide' });
wall(guideL);
wall(guideL.map(mp));

// Left orbit: inner wall and a one-way gate that lets balls up and turns
// returning balls toward the left drop targets.
wall([[62, 612], [62, 790]]);
wall([[10, 588], [70, 538]], { oneWay: true, tag: 'orbitGate' });

// Top-right: lane gate (balls leave the lane, nothing falls back in) and a guide
// that sends balls coming over the arch toward the bumpers.
wall([[458, 790], [502, 812]], { oneWay: true, tag: 'laneGate' });
wall([[458, 790], [392, 738]]);

// Tree-of-life scoop lane at the top centre.
// Roof slopes down to the left, away from the top-lane posts beside it.
wall([[210, 800], [210, 882], [258, 904], [258, 800]]);

// Ramp bases: the mouth is a sensor line, these walls close the pocket behind it.
wall([[100, 615], [62, 680]]);
wall([[150, 640], [140, 705], [62, 732]]);
wall([[368, 615], [406, 680], [406, 732], [328, 705], [318, 640]]);
// Close the pocket between the right ramp and the lane wall; balls used to drop
// out of it straight down the wall into the right outlane.
wall([[368, 615], [458, 585]]);

// Slings: kicking face from the top corner down to the flipper end.
function sling(A, B, C, side) {
  return { side, A, B, C };
}
const slingL = sling([94, 300], [94, 212], [136, 186], 'L');
const slingR = sling(mp(slingL.A), mp(slingL.B), mp(slingL.C), 'R');
export const slings = [slingL, slingR];

// Posts (rubber) and lanterns on top of the inlane guides.
export const posts = [
  // Outlane posts: the entrance beside them is 28 mm, barely a ball.
  { c: [50, 333], r: 8, e: 0.65, lantern: true },
  { c: mp([50, 333]), r: 8, e: 0.65, lantern: true },
  { c: [62, 793], r: 6, e: 0.6 },
];

export const bumpers = [
  // Tight cluster: balls dropping off the ramp bases fall clear of it instead of
  // being kicked back up into the top bowls over and over.
  { id: 0, c: [210, 660], r: 18 },
  { id: 1, c: [258, 660], r: 18 },
  { id: 2, c: [234, 604], r: 18 },
];

// Drop target banks: three targets along a line, facing the flippers.
function bank(centre, dir, side) {
  const n = side === 'L' ? [dir[1], -dir[0]] : [-dir[1], dir[0]];
  const targets = [-26, 0, 26].map((t, i) => {
    const c = [centre[0] + dir[0] * t, centre[1] + dir[1] * t];
    return {
      id: `${side}${i}`,
      c,
      n,
      a: [c[0] - dir[0] * 11, c[1] - dir[1] * 11],
      b: [c[0] + dir[0] * 11, c[1] + dir[1] * 11],
    };
  });
  const back = [
    [centre[0] - dir[0] * 40 - n[0] * 9, centre[1] - dir[1] * 40 - n[1] * 9],
    [centre[0] + dir[0] * 40 - n[0] * 9, centre[1] + dir[1] * 40 - n[1] * 9],
  ];
  return { side, centre, dir, n, targets, back };
}
const dl = [0.3, 0.954];
export const banks = [bank([105, 500], dl, 'L'), bank(mp([105, 500]), [-dl[0], dl[1]], 'R')];
for (const b of banks) wall(b.back, { e: 0.3 });

// The three Nephite stations: stand-up targets where a wanderer can appear.
function standup(id, c, n, label) {
  const t = [-n[1], n[0]];
  return { id, c, n, label, a: [c[0] - t[0] * 15, c[1] - t[1] * 15], b: [c[0] + t[0] * 15, c[1] + t[1] * 15] };
}
export const stations = [
  standup(0, [140, 830], [0.6, -0.8], 'WAGON'),
  standup(1, [CX, 522], [0, -1], 'CROSSING'),
  standup(2, mp([140, 830]), [-0.6, -0.8], 'CABIN'),
];

// The centre target stands in the open: give it a pointed back so balls can't rest on it.
wall([stations[1].a, [CX, 537], stations[1].b], { e: 0.3 });

export const scoop = { c: [CX, 862], r: 13 };

// Ramps: mouth line (a->b, front normal faces the player) and a 3D path
// [x, y, h] the ball rides once it crosses the mouth.
export const ramps = [
  {
    id: 'rod',
    name: 'IRON ROD',
    mouth: { a: [150, 640], b: [100, 615] },
    path: [
      [125, 628, 0], [110, 690, 14], [102, 770, 38], [112, 858, 60], [148, 930, 78],
      [124, 982, 86], [76, 968, 88], [46, 890, 82], [34, 770, 70], [32, 620, 54],
      [36, 470, 36], [46, 380, 18], [73, 305, 0],
    ],
    style: 'aqueduct',
  },
  {
    id: 'building',
    name: 'GREAT BUILDING',
    mouth: { a: [368, 615], b: [318, 640] },
    path: [
      [343, 628, 0], [358, 690, 14], [368, 770, 38], [378, 850, 60], [395, 925, 80],
      [430, 972, 90], [470, 948, 90], [480, 870, 84], [478, 760, 74], [470, 620, 58],
      [458, 480, 40], [444, 385, 20], [395, 305, 0],
    ],
    style: 'trestle',
  },
];

// Rollover sensors (lines the ball crosses).
// Top lanes under the arch, right of the scoop: three lanes between four posts.
export const topLanes = [282, 322, 362];
for (const x of [262, 302, 342, 382]) wall([[x, 884], [x, 934]], { tag: 'lanePost' });

export const rollovers = [
  ...topLanes.map((x, i) => ({ id: `lane${i}`, a: [x - 14, 906], b: [x + 14, 906] })),
  { id: 'orbitL', a: [14, 650], b: [58, 650] },
  { id: 'inL', a: [56, 250], b: [90, 250] },
  { id: 'inR', a: mp([56, 250]), b: mp([90, 250]) },
  { id: 'outL', a: [14, 250], b: [46, 250] },
  { id: 'outR', a: mp([14, 250]), b: mp([46, 250]) },
];

export const flippers = [
  { side: 'L', p: [150, 130], len: 70, r1: 9, r2: 6, rest: -28, up: 30 },
  { side: 'R', p: [318, 130], len: 70, r1: 9, r2: 6, rest: 180 + 28, up: 180 - 30 },
];

export const plunger = { x: 480, restY: 40, laneX: [462, 498] };
export const ballStart = [480, 40 + BALL_R + 0.5];

// Eight Jaredite barges outside the side rails, each with a stone to light.
export const barges = [];
for (let i = 0; i < 4; i++) {
  const y = 420 + i * 120;
  barges.push({ id: i, c: [-14, y], side: 'L' });
  barges.push({ id: 4 + i, c: [526, y], side: 'R' });
}
barges.sort((a, b) => a.id - b.id);

export const lanterns = [
  { c: [50, 333], h: 46 },
  { c: mp([50, 333]), h: 46 },
  { c: [30, 600], h: 52 },
  { c: [438, 600], h: 52 },
];

export { walls };

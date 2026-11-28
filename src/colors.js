// Colour mode: every material belongs to a family with its own six-tone ramp, so the
// posterised look keeps its bands but each part gets a colour. Used by the browser post
// pass and the 3DS bake (3ds/bake/strip.js); 3ds/source/colors.h repeats the ramps.
import * as THREE from 'three';

export const FAMILIES = [
  ['floor', ['#07060c', '#161834', '#262c56', '#3d4c86', '#6a82b8', '#b8d0f0']], // night slate
  ['stone', ['#0c0806', '#3a2a1e', '#64482e', '#94704a', '#c8a274', '#f4dcb0']], // sandstone
  ['wood', ['#0b0604', '#33190c', '#5a2e14', '#8a4c22', '#c07a3a', '#f0b878']],
  ['rubber', ['#0c0405', '#3c0c14', '#6c1420', '#a42430', '#dc4a48', '#ff9a88']],
  ['metal', ['#06080a', '#1e2630', '#384656', '#5c7286', '#94aabc', '#e0eef6']],
  ['brass', ['#0b0805', '#3a2914', '#60441c', '#a07430', '#dcaa4c', '#fff0b0']], // rail caps
  ['dark', ['#050506', '#121216', '#22222a', '#34343e', '#50505c', '#80808c']],
  ['ivory', ['#0a0908', '#3a3530', '#6a6258', '#a49a8a', '#dcd2bc', '#fffaf0']],
  ['leaf', ['#040805', '#10281a', '#1c4a2a', '#2e7a3a', '#5cb04c', '#b8e888']],
  ['rock', ['#070707', '#1e1c1e', '#34302f', '#4e4846', '#78706a', '#b0a89c']],
  ['bark', ['#0a0705', '#2e2216', '#503a24', '#7c5c3a', '#b08a5e', '#e8cfa0']],
  ['lamp', ['#0c0704', '#3c200a', '#6c3a10', '#b0641c', '#f0a030', '#fff0a0']],
  ['crystal', ['#040a0c', '#0c2a36', '#145060', '#228a9c', '#48d0dc', '#c8fcff']],
  ['fruit', ['#0c0a06', '#3a3420', '#6c6038', '#b0a060', '#f0e090', '#fffce0']],
  ['roof', ['#040908', '#102a28', '#1a4844', '#2a7068', '#4ea898', '#a0e0d0']],
  ['sling', ['#0c0604', '#3c1408', '#6c240c', '#b04018', '#f07028', '#ffc080']],
  ['target', ['#0c0408', '#3a0c24', '#681844', '#a42c6c', '#e0589c', '#ffb0d8']], // drop targets
  ['station', ['#04060c', '#0c1840', '#183070', '#2852b0', '#4c88e8', '#b0d8ff']],
  ['sky', ['#06070c', '#202838', '#404c68', '#7084a8', '#b0c4e0', '#f0f8ff']], // moon, stars, barge stones
  ['ins_red', ['#0c0404', '#3c0a0a', '#6c1212', '#b02020', '#f04040', '#ffa0a0']], // also banners
  ['ins_green', ['#040a04', '#0c3010', '#145a1c', '#20942c', '#44d84c', '#b8ffb0']],
  ['ins_blue', ['#04060c', '#0c1840', '#183070', '#2852b0', '#4c88e8', '#b0d8ff']],
  // 3DS sprites (the browser draws its sprites in their own colours).
  ['ball', ['#06080a', '#2a3038', '#4c5864', '#7c8c9c', '#bccad6', '#ffffff']],
  ['trail', ['#0c0a06', '#3a3420', '#6c6038', '#b0a060', '#f0e090', '#fffce0']],
  ['wanderer', ['#0b0805', '#3a2914', '#60441c', '#a07430', '#dcaa4c', '#fff0b0']],
  ['halo', ['#0c0704', '#3c200a', '#6c3a10', '#b0641c', '#f0a030', '#fff0a0']],
];
export const F = Object.fromEntries(FAMILIES.map(([n], i) => [n, i]));

// 6 x 32 ramp texture (row = family, column = tone); rows past the list are sky, which
// is also what an empty pixel (background) reads as.
export function familyTexture() {
  const data = new Uint8Array(6 * 32 * 4);
  for (let f = 0; f < 32; f++)
    for (let k = 0; k < 6; k++) {
      const hex = (FAMILIES[f] ?? FAMILIES[F.sky])[1][k];
      data.set([parseInt(hex.slice(1, 3), 16), parseInt(hex.slice(3, 5), 16), parseInt(hex.slice(5, 7), 16), 255], (f * 6 + k) * 4);
    }
  const t = new THREE.DataTexture(data, 6, 32);
  t.magFilter = t.minFilter = THREE.NearestFilter;
  t.needsUpdate = true;
  return t;
}

// material -> family for a built TableScene: named materials first, then by look.
export function familyClassifier(table) {
  const famOf = new Map();
  const m = table.mats;
  const set = (mat, f) => mat && famOf.set(mat, F[f]);
  set(m.floor, 'floor'); set(m.stone, 'stone'); set(m.stoneMm, 'stone'); set(m.wood, 'wood'); set(m.woodMm, 'wood');
  set(m.rubber, 'rubber'); set(m.metal, 'metal'); set(m.cap, 'brass'); set(m.dark, 'dark'); set(m.plastic, 'ivory');
  set(m.foliage, 'leaf'); set(m.rock, 'rock');
  table.flippers.forEach((f) => set(f.mat, 'ivory'));
  table.bumpers.forEach((b) => set(b.mat, 'crystal'));
  for (const s of ['L', 'R']) set(table.slingBands[s].material, 'sling');
  for (const [, d] of table.drops) set(d.m.material, 'target');
  table.stations.forEach((s) => { set(s.tgt.material, 'station'); set(s.lamp.material, 'lamp'); });
  const insFam = { rod: 'ins_blue', building: 'lamp', orbit: 'ins_green', scoop: 'ivory', kickback: 'ins_red' };
  for (const [key, list] of Object.entries(table.inserts)) list.forEach((x) => set(x.material, insFam[key] ?? (key.startsWith('station') ? 'station' : 'lamp')));
  set(table.rampMats.rod, 'ins_blue'); set(table.rampMats.building, 'lamp');
  set(table.fruitMat, 'fruit'); set(table.buildingMat, 'stone');
  table.barges.forEach((b) => set(b.mat, 'sky'));
  const hex = (c) => (c ? c.getHex() : 0);
  const unknown = new Set();
  const classify = (mat) => {
    if (famOf.has(mat)) return famOf.get(mat);
    let f;
    if (mat.isMeshBasicMaterial || mat.isPointsMaterial) f = 'sky';
    else if (hex(mat.color) === 0) f = 'dark';
    else if (mat.flatShading && hex(mat.emissive) === 0xfff4d8) f = 'bark';
    else if (mat.flatShading && hex(mat.emissive) === 0xfff0c0) f = 'leaf';
    else if (mat.flatShading && hex(mat.color) === 0x5a5a5a) f = 'roof';
    else if (hex(mat.emissive) === 0xffe8b0 && hex(mat.color) === 0x777777) f = 'ins_red'; // banners
    else if (hex(mat.emissive) !== 0 && hex(mat.color) === 0x777777) f = 'lamp';
    else if (mat.map === m.wood.map) f = 'wood';
    else if (hex(mat.color) === 0xa0a0a0) f = 'stone'; // aqueduct floor
    else { f = 'ivory'; unknown.add(hex(mat.color).toString(16)); }
    famOf.set(mat, F[f]);
    return F[f];
  };
  return { classify, unknown };
}

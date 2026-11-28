import * as THREE from 'three';
import * as T from './table.js';
import { Physics } from './physics.js';
import { Game } from './game.js';
import { TableScene } from './scene.js';
import { makePost, PALETTES } from './post.js';
import { familyClassifier } from './colors.js';
import { DMD } from './dmd.js';
import { Sfx } from './sfx.js';
import { Voice } from './voice.js';
import { Music } from './music.js';
import { loadPictures } from './dmdart.js';
import { Plates } from './plates.js';

const app = document.getElementById('app');
const canvas = document.getElementById('view');
const dmdCanvas = document.getElementById('dmd');

const renderer = new THREE.WebGLRenderer({ canvas, antialias: false, powerPreference: 'high-performance' });
renderer.setPixelRatio(1);
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFShadowMap;
renderer.shadowMap.autoUpdate = false;

const phys = new Physics();
const dmd = new DMD(dmdCanvas);
const sfx = new Sfx();
const voice = new Voice(sfx);
const music = new Music(sfx);
voice.onSpeak = (secs) => music.duck(secs);
const game = new Game(phys, { dmd, sfx, voice });
const store = {
  get(k, d) { try { return JSON.parse(localStorage.getItem('tw.' + k)) ?? d; } catch { return d; } },
  set(k, v) { try { localStorage.setItem('tw.' + k, JSON.stringify(v)); } catch { /* private mode */ } },
};
game.highs = store.get('highs', []);
game.onHighs = (h) => store.set('highs', h);
const touch = matchMedia('(hover: none)').matches;
loadPictures().then((pics) => (dmd.pics = pics));
const table = new TableScene(renderer);
// Progress plates fill the side margins when the window is wide enough; on phones
// (portrait) there is no margin and they stay hidden.
const plates = new Plates(document.getElementById('plateL'), document.getElementById('plateR'));
let platesOn = false;
{
  const fig = table.figImg;
  const set = () => fig.naturalWidth && plates.setWanderer(fig);
  if (fig.complete) set(); else fig.addEventListener('load', set);
}
const post = makePost();
const camera = new THREE.PerspectiveCamera(32, 1, 0.5, 60);
// Normal pass: view-space normals like MeshNormalMaterial, plus the material's colour
// family in alpha for the colour palette (set per object as it draws).
const normalMat = new THREE.ShaderMaterial({
  uniforms: { fam: { value: 0 } },
  vertexShader: 'varying vec3 vN; void main() { vN = normalize(normalMatrix * normal); gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }',
  fragmentShader: 'uniform float fam; varying vec3 vN; void main() { gl_FragColor = vec4(normalize(vN) * 0.5 + 0.5, fam / 31.0); }',
});
{
  const { classify } = familyClassifier(table);
  function setFam(r, s, c, g, material) {
    if (material !== normalMat) return;
    normalMat.uniforms.fam.value = this.userData.fam;
    normalMat.uniformsNeedUpdate = true;
  }
  table.scene.traverse((o) => {
    if (!o.material || o.material.colorWrite === false) return;
    o.userData.fam = classify(o.material);
    o.onBeforeRender = setFam;
  });
}
let rtColor, rtNormal;
let paletteIx = 0;

function setPalette(i) {
  paletteIx = i;
  const p = PALETTES[i];
  post.setPalette(p);
  table.setRamp(p.ramp);
  plates.setRamp(p.ramp);
  dmd.setColor(p.light);
  document.documentElement.style.setProperty('--ink', p.light);
  document.documentElement.style.setProperty('--ground', p.dark);
}
setPalette(PALETTES.findIndex((p) => p.mode === 'colour'));

// Camera: the table fills the width; the camera pans along its own up axis
// (a pure screen-space shift for the focal plane) to follow the ball, in whole-pixel
// steps so the pixel art doesn't swim.
const cam = { base: new THREE.Vector3(), up: new THREE.Vector3(), u: 0, uMin: 0, uMax: 0, perPx: 0.01, t: 0 };
const W3 = (x, y, h) => new THREE.Vector3((x - T.W / 2) * 0.01, h * 0.01, -y * 0.01);
const vtmp = new THREE.Vector3();

function placeCam(u) {
  camera.position.copy(cam.base).addScaledVector(cam.up, u);
  camera.updateMatrixWorld();
}

function fitCamera(aspect, ih) {
  camera.aspect = aspect;
  camera.fov = 22;
  camera.updateProjectionMatrix();
  const pitch = THREE.MathUtils.degToRad(62);
  const dir = new THREE.Vector3(0, Math.sin(pitch), Math.cos(pitch));
  const target = W3(T.W / 2, 300, 0);
  const edges = [W3(4, 200, 0), W3(506, 200, 0)];
  let lo = 2, hi = 60;
  for (let k = 0; k < 40; k++) {
    const mid = (lo + hi) / 2;
    camera.position.copy(target).addScaledVector(dir, mid);
    camera.lookAt(target);
    camera.updateMatrixWorld();
    const fits = edges.every((p) => Math.abs(vtmp.copy(p).project(camera).x) <= 1);
    if (fits) hi = mid; else lo = mid;
  }
  camera.position.copy(target).addScaledVector(dir, hi);
  camera.lookAt(target);
  camera.updateMatrixWorld();
  cam.base.copy(camera.position);
  cam.up.set(0, 1, 0).applyQuaternion(camera.quaternion);
  cam.right = new THREE.Vector3(1, 0, 0).applyQuaternion(camera.quaternion);
  cam.perPx = (2 * hi * Math.tan(THREE.MathUtils.degToRad(camera.fov / 2))) / ih;
  // Pan limits: apron at the bottom edge, the tree top at the top edge.
  const solve = (p, ndcY) => {
    let a = -12, b = 12;
    for (let k = 0; k < 50; k++) {
      const m = (a + b) / 2;
      placeCam(m);
      if (vtmp.copy(p).project(camera).y > ndcY) a = m; else b = m;
    }
    return (a + b) / 2;
  };
  cam.uMin = solve(W3(T.W / 2, 72, 0), -1); // flipper tips sit just above the bottom edge
  cam.uMax = solve(W3(236, 1085, 240), 1);
  cam.uLane = solve(W3(480, -28, 0), -1); // low enough to show the plunger
  if (cam.uMax < cam.uMin) cam.uMin = cam.uMax = (cam.uMin + cam.uMax) / 2;
  cam.uLane = Math.min(cam.uLane, cam.uMin);
  cam.u = cam.uMin;
  placeCam(cam.u);
}

function updateCamera(dt) {
  cam.t += dt;
  let want;
  const live = phys.balls.filter((b) => !b.held);
  if (game.state === 'play' && live.length) {
    // Follow the ball nearest the flippers, leading it a little.
    const b = live.reduce((a, c) => (c.y < a.y ? c : a));
    const ly = b.y + Math.max(-150, Math.min(150, b.vy * 0.12));
    const p = W3(b.x, ly, b.z || 0);
    placeCam(cam.u);
    const ndc = vtmp.copy(p).project(camera).y;
    const depth = -vtmp.copy(p).applyMatrix4(camera.matrixWorldInverse).z;
    want = cam.u + (ndc + 0.25) * depth * Math.tan(THREE.MathUtils.degToRad(camera.fov / 2));
  } else {
    want = (cam.uMin + cam.uMax) / 2 + Math.sin(cam.t * 0.35) * (cam.uMax - cam.uMin) / 2;
  }
  const laneBall = game.state === 'play' && phys.balls.some((b) => phys.ballInLane(b) && b.y < 160);
  want = laneBall ? cam.uLane : Math.max(cam.uMin, Math.min(cam.uMax, want));
  cam.u += (want - cam.u) * (1 - Math.exp(-dt * 7));
  placeCam(Math.round(cam.u / cam.perPx) * cam.perPx);
  // Shake in whole pixels so the pixel art stays crisp.
  if (game.shake > 0.5) {
    const k = () => Math.round((Math.random() * 2 - 1) * game.shake);
    camera.position.addScaledVector(cam.right, k() * cam.perPx).addScaledVector(cam.up, k() * cam.perPx);
    camera.updateMatrixWorld();
  }
}

function resize() {
  const dpr = window.devicePixelRatio || 1;
  const vw = window.innerWidth, vh = window.innerHeight;
  const cw = Math.min(vw, Math.round(vh * 0.6));
  app.style.width = cw + 'px';
  const dmdH = Math.round(cw / 4);
  dmdCanvas.style.width = cw + 'px';
  dmdCanvas.style.height = dmdH + 'px';
  dmdCanvas.width = Math.round(cw * dpr);
  dmdCanvas.height = Math.round((cw * dpr) / 4);
  const gh = vh - dmdH;
  const physW = cw * dpr, physH = gh * dpr;
  const scale = Math.max(1, Math.floor(physW / 360));
  const iw = Math.floor(physW / scale), ih = Math.floor(physH / scale);
  canvas.width = iw;
  canvas.height = ih;
  canvas.style.width = (iw * scale) / dpr + 'px';
  canvas.style.height = (ih * scale) / dpr + 'px';
  renderer.setSize(iw, ih, false);
  rtColor?.dispose();
  rtNormal?.dispose();
  const opts = { minFilter: THREE.NearestFilter, magFilter: THREE.NearestFilter };
  rtColor = new THREE.WebGLRenderTarget(iw, ih, { ...opts, type: THREE.HalfFloatType, depthTexture: new THREE.DepthTexture(iw, ih) });
  rtNormal = new THREE.WebGLRenderTarget(iw, ih, opts);
  post.mat.uniforms.res.value.set(iw, ih);
  fitCamera(iw / ih, ih);
  // Plates: as tall as the window allows in whole device pixels per plate pixel,
  // centred in each margin, never over the game.
  const side = (vw - cw) / 2;
  let s = Math.floor((vh * dpr) / 384) / dpr;
  if (s * 96 > side - 8) s = Math.floor(((side - 8) * dpr) / 96) / dpr;
  platesOn = s * dpr >= 1 && s * 96 >= 72;
  for (const [i, c] of [document.getElementById('plateL'), document.getElementById('plateR')].entries()) {
    c.style.display = platesOn ? 'block' : 'none';
    if (!platesOn) continue;
    c.style.width = 96 * s + 'px';
    c.style.height = 384 * s + 'px';
    c.style.top = Math.round((vh - 384 * s) / 2) + 'px';
    const x = (side - 96 * s) / 2;
    c.style.left = Math.round(i === 0 ? x : vw - side + x) + 'px';
  }
  post.mat.uniforms.near.value = camera.near;
  post.mat.uniforms.far.value = camera.far;
}
window.addEventListener('resize', resize);
resize();

// Input.
let overAt = 0;
let paused = false;
function startOrPlunge(down) {
  if (game.state === 'initials') { if (down) game.initialsInput('R'); return; }
  if (game.state !== 'play') {
    if (down && performance.now() - overAt > 1200) {
      game.hints = store.get('taught', false) ? null : { touch };
      store.set('taught', true);
      game.start();
    }
    return;
  }
  phys.setPlunger(down);
}
const keys = {
  ShiftLeft: 'L', KeyZ: 'L', ArrowLeft: 'L',
  ShiftRight: 'R', Slash: 'R', ArrowRight: 'R',
};
// Leaving the tab pauses the game and the audio; the next tap or key resumes.
document.addEventListener('visibilitychange', () => {
  if (document.hidden) {
    if (game.state === 'play') {
      paused = dmd.paused = true;
      for (const s of ['L', 'R']) phys.setFlipper(s, false);
      phys.setPlunger(false);
    }
    sfx.ctx?.suspend();
  } else if (!paused) sfx.ctx?.resume().catch(() => {});
});
function unpause() {
  if (!paused) return false;
  paused = dmd.paused = false;
  return true;
}

window.addEventListener('keydown', (e) => {
  if (e.repeat) return;
  if (unpause()) { e.preventDefault(); return; }
  if (keys[e.code]) {
    if (game.state === 'play' && !game.tilted) phys.setFlipper(keys[e.code], true);
    else if (game.state === 'initials') game.initialsInput(keys[e.code]);
    e.preventDefault();
  }
  else if (e.code === 'Space' || e.code === 'Enter' || e.code === 'ArrowDown') { startOrPlunge(true); e.preventDefault(); }
  else if (e.code === 'KeyP') setPalette((paletteIx + 1) % PALETTES.length);
  else if (e.code === 'KeyG') post.mat.uniforms.raw.value ^= 1;
  else if (e.code === 'KeyX' && game.state === 'play') phys.nudge(-1);
  else if (e.code === 'Period' && game.state === 'play') phys.nudge(1);
});
window.addEventListener('keyup', (e) => {
  if (keys[e.code]) phys.setFlipper(keys[e.code], false);
  else if (e.code === 'Space' || e.code === 'Enter' || e.code === 'ArrowDown') { if (game.state === 'play') phys.setPlunger(false); }
});

const pointers = new Map();
// A quick upward swipe while holding a flipper nudges the table (sideways if the
// swipe leans left or right).
const swipes = new Map();
window.addEventListener('pointermove', (e) => {
  const s = swipes.get(e.pointerId);
  if (!s || s.done || game.state !== 'play' || e.timeStamp - s.t > 280) return;
  const dx = e.clientX - s.x, dy = e.clientY - s.y;
  if (dy > -38) return;
  s.done = true;
  phys.nudge(Math.abs(dx) > 28 ? Math.sign(dx) : 0);
});
function sideHeld(side) {
  for (const s of pointers.values()) if (s === side) return true;
  return false;
}
window.addEventListener('pointerdown', (e) => {
  if (e.target.closest('button')) return;
  if (unpause()) return;
  const side = e.clientX < window.innerWidth / 2 ? 'L' : 'R';
  if (game.state === 'initials') { game.initialsInput(side); return; }
  if (game.state !== 'play') { startOrPlunge(true); return; }
  pointers.set(e.pointerId, side);
  swipes.set(e.pointerId, { x: e.clientX, y: e.clientY, t: e.timeStamp, done: false });
  if (!game.tilted) phys.setFlipper(side, true);
  if (side === 'R' && phys.balls.some((b) => phys.ballInLane(b))) phys.setPlunger(true);
});
const release = (e) => {
  const side = pointers.get(e.pointerId);
  swipes.delete(e.pointerId);
  if (!side) return;
  pointers.delete(e.pointerId);
  if (!sideHeld(side)) {
    phys.setFlipper(side, false);
    if (side === 'R') phys.setPlunger(false);
  }
};
window.addEventListener('pointerup', release);
// Audio may only start inside a user gesture, and a touch's pointerdown isn't one
// (its end is), so unlock only from these.
for (const t of ['touchend', 'pointerup', 'mousedown', 'click', 'keydown']) window.addEventListener(t, () => { sfx.unlock(); voice.load(); }, { capture: true });
window.addEventListener('touchend', () => (sfx.haptics = 'vibrate' in navigator), { capture: true, once: true });
window.addEventListener('pointercancel', release);
document.getElementById('palette').addEventListener('click', () => setPalette((paletteIx + 1) % PALETTES.length));

// Loop.
let last = performance.now();
let prevState = game.state;
function frame(now) {
  const dt = Math.max(0, Math.min(0.05, (now - last) / 1000));
  last = now;
  if (!paused) {
    if (game.state === 'play') phys.step(dt);
    game.update(dt);
  }
  if (prevState !== 'over' && game.state === 'over') overAt = now;
  prevState = game.state;
  table.update(dt, phys, game);
  if (sfx.ctx) music.play(game.state === 'play' ? (game.multiball ? 'multiball' : 'table') : 'attract');
  updateCamera(dt);
  dmd.update(dt, game);
  if (platesOn) plates.update(dt, game, dmd.pics);
  renderFrame();
  requestAnimationFrame(frame);
}

function renderFrame() {
  const scene = table.scene;
  renderer.shadowMap.needsUpdate = true;
  table.sprites.update(camera, canvas.width, canvas.height);
  renderer.setRenderTarget(rtColor);
  renderer.render(scene, camera);
  table.sprites.group.visible = false;
  scene.overrideMaterial = normalMat;
  renderer.setRenderTarget(rtNormal);
  renderer.render(scene, camera);
  scene.overrideMaterial = null;
  table.sprites.group.visible = true;
  const u = post.mat.uniforms;
  u.tColor.value = rtColor.texture;
  u.tDepth.value = rtColor.depthTexture;
  u.tNormal.value = rtNormal.texture;
  post.render(renderer);
}

// For automated checks: step the simulation by hand when rAF is throttled.
window.__pin = { phys, game, table, renderer, camera, post, cam, music, step(n = 1, dt = 1 / 60) { for (let i = 0; i < n; i++) frame(last + dt * 1000); } };
requestAnimationFrame(frame);

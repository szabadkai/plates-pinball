// 3DS bake: renders the real TableScene through the real post pass with an
// orthographic camera (same 62 degree pitch as the browser), so panning on the
// 3DS is a plain 2D scroll of one tall strip. Writes 3ds/data/table.bin:
//   the strip as palette tone indices (0..5, material family in the top 5 bits) plus a depth buffer for sprites,
//   and "channels": every animated part rendered in each of a few states and
//   stored as the pixels that differ from the strip (abs: tones + depth for
//   moving geometry; delta: tone steps for lamps and lights, so they add up).
import * as THREE from 'three';
import * as T from '../../src/table.js';
import { TableScene } from '../../src/scene.js';
import { makePost, PALETTES } from '../../src/post.js';
import { FAMILIES, F, familyClassifier } from '../../src/colors.js';

const log = (s) => (document.getElementById('log').textContent += '\n' + s);
const params = new URLSearchParams(location.search);
const W = 400;                                // top screen width
// The table scrolls on the top screen (400x240): the strip is as tall as the table, and
// the 3DS pans a 240-row window over it. A second strip is the right eye's view for
// the stereo 3D: the same camera turned STEREO radians about its up axis through the
// playfield, so depth becomes horizontal disparity and rows stay aligned.
const SCREEN_H = 240, MARGIN = 4;
const PXW = +(params.get('pxw') ?? 264); // playfield (x 4..506) width in pixels
const STEREO = +(params.get('stereo') ?? 0.11);

const renderer = new THREE.WebGLRenderer({ antialias: false, preserveDrawingBuffer: true });
renderer.setPixelRatio(1);
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFShadowMap;
renderer.shadowMap.autoUpdate = false;
const table = new TableScene(renderer);
for (const s of table.stations) s.fig.visible = false;
table.sprites.group.visible = false;
const scene = table.scene;

// ---- Camera -------------------------------------------------------------------------
const S = 0.01;
const W3 = (x, y, h) => new THREE.Vector3((x - T.W / 2) * S, h * S, -y * S);
const pitch = THREE.MathUtils.degToRad(62);
const dir = new THREE.Vector3(0, Math.sin(pitch), Math.cos(pitch));
const target = W3(255, 300, 0);
// Distance of the browser's perspective camera (fov 22, phone aspect) so the
// post pass's depth thresholds see the same numbers.
let D;
{
  const pc = new THREE.PerspectiveCamera(22, 0.6, 0.5, 60);
  let lo = 2, hi = 60;
  for (let k = 0; k < 40; k++) {
    const mid = (lo + hi) / 2;
    pc.position.copy(target).addScaledVector(dir, mid);
    pc.lookAt(target);
    pc.updateMatrixWorld();
    const fits = [W3(4, 200, 0), W3(506, 200, 0)].every((p) => Math.abs(p.clone().project(pc).x) <= 1);
    if (fits) hi = mid; else lo = mid;
  }
  D = hi;
}
const cam = new THREE.OrthographicCamera(-1, 1, 1, -1, 0.5, 60);
cam.position.copy(target).addScaledVector(dir, D);
cam.lookAt(target);
cam.updateMatrixWorld();
const vy = (p) => p.clone().applyMatrix4(cam.matrixWorldInverse).y;
const perPx = (502 * S) / PXW;
const topV = vy(W3(236, 1085, 240)) + MARGIN * perPx;
const lowV = Math.min(vy(W3(T.W / 2, 72, 0)), vy(W3(480, -28, 0))) - MARGIN * perPx;
const H = Math.ceil((topV - lowV) / perPx);
const up = new THREE.Vector3(0, 1, 0).applyQuaternion(cam.quaternion);
cam.position.addScaledVector(up, topV - (H / 2) * perPx);
cam.left = -(W / 2) * perPx; cam.right = (W / 2) * perPx;
cam.top = (H / 2) * perPx; cam.bottom = -(H / 2) * perPx;
cam.updateProjectionMatrix();
cam.updateMatrixWorld();
// Right eye: turned about the up axis through the playfield point the camera aims at.
const camR = cam.clone();
{
  const pivot = target.clone().addScaledVector(up, topV - (H / 2) * perPx);
  const turn = (a) => {
    const q = new THREE.Quaternion().setFromAxisAngle(up, a);
    camR.position.copy(cam.position).sub(pivot).applyQuaternion(q).add(pivot);
    camR.quaternion.copy(cam.quaternion).premultiply(q);
    camR.updateMatrixWorld();
  };
  turn(STEREO);
  // Nearer things must sit further left in the right eye (in front of the screen).
  const dx = (p) => p.clone().applyMatrix4(camR.matrixWorldInverse).x - p.clone().applyMatrix4(cam.matrixWorldInverse).x;
  if (dx(W3(236, 600, 200)) > dx(W3(236, 600, 0))) turn(-STEREO);
}
const Z0 = D - 15; // depth16 = (view depth - Z0) * 200, i.e. half millimetres
const project = (p) => {
  const v = p.clone().applyMatrix4(cam.matrixWorldInverse);
  return { x: W / 2 + v.x / perPx, y: H / 2 - v.y / perPx, d: (-v.z - Z0) * 200 };
};
log(`strip ${W}x${H}, ${PXW.toFixed(1)} px playfield, ${(1 / (perPx / S)).toFixed(3)} px/mm, camera distance ${D.toFixed(2)}`);

// ---- Render pipeline (src/main.js renderFrame) with an orthographic depth -------------
renderer.setSize(W, H, false);
const opts = { minFilter: THREE.NearestFilter, magFilter: THREE.NearestFilter };
const rtColor = new THREE.WebGLRenderTarget(W, H, { ...opts, type: THREE.HalfFloatType, depthTexture: new THREE.DepthTexture(W, H) });
const rtNormal = new THREE.WebGLRenderTarget(W, H, opts);
const rtDepth = new THREE.WebGLRenderTarget(W, H, opts);
const normalMat = new THREE.MeshNormalMaterial();
const post = makePost();
post.setPalette(PALETTES[0]);
post.mat.fragmentShader = post.mat.fragmentShader.replace(
  /float z = texture2D\(tDepth, uv\)\.x \* 2\.0 - 1\.0;\s*return [^;]*;/,
  'return near + texture2D(tDepth, uv).x * (far - near);',
);
if (!post.mat.fragmentShader.includes('return near + texture2D')) throw new Error('post.js linDepth changed: update the ortho patch');
post.mat.needsUpdate = true;
const pu = post.mat.uniforms;
pu.res.value.set(W, H);
pu.near.value = cam.near;
pu.far.value = cam.far;
const depthEnc = new THREE.ShaderMaterial({
  uniforms: { tDepth: { value: rtColor.depthTexture }, near: { value: cam.near }, far: { value: cam.far }, z0: { value: Z0 } },
  vertexShader: 'varying vec2 vUv; void main(){ vUv = uv; gl_Position = vec4(position.xy, 0.0, 1.0); }',
  fragmentShader: `uniform sampler2D tDepth; uniform float near, far, z0; varying vec2 vUv;
    void main() {
      float z = texture2D(tDepth, vUv).x;
      float d = z >= 1.0 ? 65535.0 : clamp(floor((near + z * (far - near) - z0) * 200.0 + 0.5), 0.0, 65534.0);
      float hi = floor(d / 256.0);
      gl_FragColor = vec4(hi / 255.0, (d - hi * 256.0) / 255.0, 0.0, 1.0);
    }`,
  depthTest: false, depthWrite: false,
});
const encScene = new THREE.Scene();
{ const q = new THREE.Mesh(new THREE.PlaneGeometry(2, 2), depthEnc); q.frustumCulled = false; encScene.add(q); }
const ortho1 = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1);

const ramp = PALETTES[0].ramp.map((h) => [parseInt(h.slice(1, 3), 16), parseInt(h.slice(3, 5), 16), parseInt(h.slice(5, 7), 16)]);
const gl = renderer.getContext();
let worstErr = 0;
let curCam = cam;
function render() {
  renderer.shadowMap.needsUpdate = true;
  renderer.setRenderTarget(rtColor);
  renderer.render(scene, curCam);
  scene.overrideMaterial = normalMat;
  renderer.setRenderTarget(rtNormal);
  renderer.render(scene, curCam);
  scene.overrideMaterial = null;
  pu.tColor.value = rtColor.texture;
  pu.tDepth.value = rtColor.depthTexture;
  pu.tNormal.value = rtNormal.texture;
  post.render(renderer);
  const rgba = new Uint8Array(W * H * 4);
  gl.readPixels(0, 0, W, H, gl.RGBA, gl.UNSIGNED_BYTE, rgba);
  const idx = new Uint8Array(W * H);
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const o = ((H - 1 - y) * W + x) * 4;
      let best = 0, bd = 1e9;
      for (let k = 0; k < 6; k++) {
        const d = Math.abs(rgba[o] - ramp[k][0]) + Math.abs(rgba[o + 1] - ramp[k][1]) + Math.abs(rgba[o + 2] - ramp[k][2]);
        if (d < bd) { bd = d; best = k; }
      }
      worstErr = Math.max(worstErr, bd);
      idx[y * W + x] = best;
    }
  const fam = familyPass();
  for (let i = 0; i < W * H; i++) idx[i] |= fam[i] << 3;
  renderer.setRenderTarget(rtDepth);
  renderer.render(encScene, ortho1);
  const dp = new Uint8Array(W * H * 4);
  renderer.readRenderTargetPixels(rtDepth, 0, 0, W, H, dp);
  renderer.setRenderTarget(null);
  const depth = new Uint16Array(W * H);
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const o = ((H - 1 - y) * W + x) * 4;
      depth[y * W + x] = dp[o] * 256 + dp[o + 1];
    }
  return { idx, depth };
}

// ---- Animated parts -------------------------------------------------------------------
// keys name the values brick/src/scene.cpp computes each frame:
//   n:<node>.<pos|rot|scale>.<x|y|z>   m:<material> (emissive intensity)
//   l:<light> (intensity)              i:<insert key>:<k> (insert material)
const P = (x, y, h) => new THREE.Vector3(x - T.W / 2, h, -y);
const rad = THREE.MathUtils.degToRad;
const channels = [];
const ch = (name, kind, keys, states, apply) => channels.push({ name, kind, keys, states, apply });
const lin = (a, b, n) => Array.from({ length: n }, (_, i) => a + ((b - a) * i) / (n - 1));
const cross = (as, bs) => as.flatMap((a) => bs.map((b) => [a, b]));

T.flippers.forEach((f, i) => {
  const fl = table.flippers[i];
  ch('flipper' + i, 'abs', [{ key: `n:flipper${i}.rot.y` }, { key: `m:flipper${i}` }],
    cross(lin(rad(f.rest), rad(f.up), 10), [0, 0.9]),
    ([a, e]) => { fl.rotation.y = a; fl.mat.emissiveIntensity = e; });
});
ch('plunger', 'abs', [{ key: 'n:spring.scale.z' }], lin(0, 1, 7).map((c) => [1 - (c * 28) / 70]), ([sz]) => {
  const charge = ((1 - sz) * 70) / 28;
  table.plunger.g.position.copy(P(T.plunger.x, T.plunger.restY - charge * 28 - 3, 13));
  table.plunger.spring.scale.z = sz;
});
table.bumpers.forEach((b, i) => {
  ch('bumper' + i, 'abs', [{ key: `m:bumper${i}` }, { key: `n:crystal${i}.rot.y`, period: Math.PI / 2 }],
    cross([0.22, 5.22], lin(0, Math.PI / 2, 7).slice(0, 6)),
    ([e, r]) => { const k = e > 1 ? 1 : 0; b.mat.emissiveIntensity = e; b.light.intensity = 0.05 + k * 0.5; b.ring.position.y = 14 - k * 3; b.crystal.rotation.y = r; });
});
for (const s of ['L', 'R']) ch('sling_' + s, 'delta', [{ key: 'm:sling_' + s }], [[0.05], [4]], ([e]) => (table.slingBands[s].material.emissiveIntensity = e));
for (const [id, d] of table.drops) ch('drop_' + id, 'abs', [{ key: `n:drop_${id}.pos.y` }], [[13], [6], [-1], [-8], [-16]], ([h]) => (d.m.position.y = h));
table.stations.forEach((s, i) => {
  ch('stlight' + i, 'delta', [{ key: 'l:station' + i }], [[0.03], [0.9], [1.9], [2.9]], ([v]) => (s.light.intensity = v));
  ch('stlamp' + i, 'delta', [{ key: 'm:station_lamp' + i }], [[0.08], [2.6]], ([v]) => (s.lamp.material.emissiveIntensity = v));
  ch('sttgt' + i, 'delta', [{ key: 'm:station_tgt' + i }], [[0.05], [0.3], [1.9]], ([v]) => (s.tgt.material.emissiveIntensity = v));
});
for (const [key, list] of Object.entries(table.inserts))
  list.forEach((m, k) => ch(`ins_${key}_${k}`, 'delta', [{ key: `i:${key}:${k}` }], [[0.05], [1.2], [2.7], [3.5]], ([v]) => (m.material.emissiveIntensity = v)));
for (const id of ['rod', 'building']) ch('ramp_' + id, 'delta', [{ key: 'm:ramp_' + id }], [[0.05], [2.05], [3]], ([v]) => (table.rampMats[id].emissiveIntensity = v));
ch('fruit', 'delta', [{ key: 'm:fruit' }], [[0.9], [1.3], [1.7], [5.3]], ([v]) => (table.fruitMat.emissiveIntensity = v));
ch('tree', 'delta', [{ key: 'l:tree' }], [[0.7], [2.7]], ([v]) => (table.treeLight.intensity = v));
ch('building', 'delta', [{ key: 'm:building' }], [[0.5], [2.5]], ([v]) => (table.buildingMat.emissiveIntensity = v));
table.barges.forEach((b, i) => {
  ch('barge' + i, 'delta', [{ key: 'm:barge' + i }], [[0.05], [0.3], [3.2], [4]], ([v]) => (b.mat.emissiveIntensity = v));
  ch('stone' + i, 'abs', [{ key: `n:stone${i}.rot.y`, period: Math.PI }], lin(0, Math.PI, 5).slice(0, 4).map((r) => [r]), ([r]) => (b.stone.rotation.y = r));
});

// Base: every part at rest, lamps off, as scene.cpp starts out.
for (const c of channels) { c.base = c.name === 'fruit' ? [1.3] : c.states[0]; c.apply(c.base); }
table.lanternLights.forEach((l) => (l.intensity = 1.3));
table.barges.forEach((b) => (b.g.position.y = 18));
scene.updateMatrixWorld(true);


// ---- Colour families (src/colors.js) --------------------------------------------------
// Every pixel also gets a material family in its top 5 bits (tone in the low 3), so the
// 3DS colour mode can give each part its own ramp. Families come from an ID pass that
// swaps every material for a flat colour carrying the family number.
const FAMS = FAMILIES.map(([n]) => n);
const { classify, unknown } = familyClassifier(table);
const idMats = FAMS.map((_, i) => new THREE.MeshBasicMaterial({ color: new THREE.Color().setRGB(i / 31, 0, 0, THREE.LinearSRGBColorSpace) }));
const idPts = FAMS.map((_, i) => new THREE.PointsMaterial({ color: new THREE.Color().setRGB(i / 31, 0, 0, THREE.LinearSRGBColorSpace), size: 1.2, sizeAttenuation: false }));
const rtId = new THREE.WebGLRenderTarget(W, H, opts);
function familyPass() {
  const saved = [];
  scene.traverse((o) => {
    if (!o.material || o.material.colorWrite === false) return;
    const f = classify(o.material);
    saved.push([o, o.material]);
    o.material = o.isPoints ? idPts[f] : idMats[f];
  });
  const bg = scene.background;
  scene.background = new THREE.Color().setRGB(F.sky / 31, 0, 0, THREE.LinearSRGBColorSpace);
  renderer.setRenderTarget(rtId);
  renderer.render(scene, curCam);
  scene.background = bg;
  for (const [o, m] of saved) o.material = m;
  const px = new Uint8Array(W * H * 4);
  renderer.readRenderTargetPixels(rtId, 0, 0, W, H, px);
  const fam = new Uint8Array(W * H);
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) fam[y * W + x] = Math.round((px[((H - 1 - y) * W + x) * 4] * 31) / 255);
  return fam;
}

// ---- Bake -----------------------------------------------------------------------------
class Writer {
  constructor() { this.parts = []; this.size = 0; }
  push(a) { this.parts.push(a); this.size += a.byteLength; }
  u8(...v) { this.push(new Uint8Array(v)); }
  u16(...v) { const b = new DataView(new ArrayBuffer(v.length * 2)); v.forEach((x, i) => b.setUint16(i * 2, x, true)); this.push(new Uint8Array(b.buffer)); }
  i16(...v) { const b = new DataView(new ArrayBuffer(v.length * 2)); v.forEach((x, i) => b.setInt16(i * 2, x, true)); this.push(new Uint8Array(b.buffer)); }
  u32(...v) { const b = new DataView(new ArrayBuffer(v.length * 4)); v.forEach((x, i) => b.setUint32(i * 4, x, true)); this.push(new Uint8Array(b.buffer)); }
  f32(...v) { const b = new DataView(new ArrayBuffer(v.length * 4)); v.forEach((x, i) => b.setFloat32(i * 4, x, true)); this.push(new Uint8Array(b.buffer)); }
  str(s) { const e = new TextEncoder().encode(s); this.u8(e.length); this.push(e); }
  bytes(a) { this.push(new Uint8Array(a.buffer, a.byteOffset, a.byteLength)); }
}

const t0 = performance.now();
const eyes = [cam, camR];
const baseImg = eyes.map((c) => { curCam = c; return render(); });
log(`base views rendered in ${(performance.now() - t0).toFixed(0)} ms`);

const w = new Writer();
w.u32(0x33443357); // 'W3D3': tone | family << 3
w.u16(W, H);
// world (three units) -> strip x, y, depth16: three affine rows per eye
const affine = (c) => {
  const m = c.matrixWorldInverse.elements; // column-major
  const row = (r) => [m[r], m[4 + r], m[8 + r], m[12 + r]];
  const rx = row(0).map((v) => v / perPx); rx[3] += W / 2;
  const ry = row(1).map((v) => -v / perPx); ry[3] += H / 2;
  const rz = row(2).map((v) => -v * 200); rz[3] -= Z0 * 200;
  return [...rx, ...ry, ...rz];
};
w.f32(...affine(cam));
w.f32(perPx);
// Pan rows (top of the 240-row window): highest, lowest in play, with a ball in the lane.
const yTop = MARGIN;
const yBottom = Math.round(project(W3(T.W / 2, 72, 0)).y) - SCREEN_H;
const yLane = Math.max(yBottom, Math.round(project(W3(480, -28, 0)).y) - SCREEN_H);
w.i16(yTop, yBottom, yLane);
log(`pan rows: top ${yTop}, bottom ${yBottom}, lane ${yLane}`);
w.u8(eyes.length);
w.f32(...affine(camR));
for (const b of baseImg) { w.bytes(b.idx); w.bytes(b.depth); }

w.u16(channels.length);
let nStates = 0, overlayBytes = 0;
for (const c of channels) {
  w.str(c.name);
  w.u8(c.kind === 'abs' ? 0 : 1, c.keys.length);
  for (const k of c.keys) { w.str(k.key); w.f32(k.period ?? 0); }
  w.u16(c.states.length);
  for (const s of c.states) {
    w.f32(...s);
    c.apply(s);
    scene.updateMatrixWorld(true);
    eyes.forEach((e, ei) => {
      curCam = e;
      const img = render();
      const base = baseImg[ei];
      let x0 = W, y0 = H, x1 = -1, y1 = -1;
      const changed = new Uint8Array(W * H);
      for (let i = 0; i < W * H; i++) {
        const diff = img.idx[i] !== base.idx[i] || (c.kind === 'abs' && Math.abs(img.depth[i] - base.depth[i]) > 1);
        if (!diff) continue;
        changed[i] = 1;
        const x = i % W, y = (i / W) | 0;
        x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y);
      }
      if (x1 < 0) { w.i16(0, 0, 0, 0); return; }
      const rw = x1 - x0 + 1, rh = y1 - y0 + 1;
      w.i16(x0, y0, rw, rh);
      if (c.kind === 'abs') {
        const t = new Uint8Array(rw * rh), d = new Uint16Array(rw * rh);
        for (let y = 0; y < rh; y++)
          for (let x = 0; x < rw; x++) {
            const i = (y0 + y) * W + x0 + x;
            t[y * rw + x] = changed[i] ? img.idx[i] : 255;
            d[y * rw + x] = img.depth[i];
          }
        w.bytes(t); w.bytes(d);
        overlayBytes += rw * rh * 3;
      } else {
        const t = new Int8Array(rw * rh);
        for (let y = 0; y < rh; y++)
          for (let x = 0; x < rw; x++) {
            const i = (y0 + y) * W + x0 + x;
            t[y * rw + x] = (img.idx[i] & 7) - (base.idx[i] & 7);
          }
        w.bytes(t);
        overlayBytes += rw * rh;
      }
      nStates++;
    });
    c.apply(c.base);
  }
}
scene.updateMatrixWorld(true);
log(`${channels.length} channels, ${nStates} eye states, ${(overlayBytes / 1024).toFixed(0)} KB overlays, palette error ${worstErr}, unknown materials ${[...unknown].join(' ') || 'none'}, ${((performance.now() - t0) / 1000).toFixed(1)} s`);

const blob = new Blob(w.parts);
const r = await fetch('3ds/data/table.bin', { method: 'PUT', body: blob });
log(r.ok ? `table.bin: ${blob.size} bytes` : 'PUT failed ' + r.status);

// Preview: the strip in the gold palette.
const pv = document.getElementById('preview');
pv.width = W; pv.height = H;
pv.style.width = W * 2 + 'px';
const g = pv.getContext('2d');
const im = g.createImageData(W, H);
for (let i = 0; i < W * H; i++) im.data.set([...ramp[baseImg[0].idx[i] & 7], 255], i * 4);
g.putImageData(im, 0, 0);

const png = await new Promise((res) => pv.toBlob(res, 'image/png'));
await fetch('3ds/data/strip.png', { method: 'PUT', body: png });
await fetch('3ds/data/bake_log.txt', { method: 'PUT', body: document.getElementById('log').textContent });

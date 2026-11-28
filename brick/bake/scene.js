// Builds the real TableScene and writes what the native renderer needs:
//   brick/data/scene.bin  textures, materials, animated nodes, meshes, lights, stars,
//                         inserts and image-based-lighting lookups
//   brick/data/art.bin    the wanderer sprite and the dot-matrix pictures
import * as THREE from 'three';
import { TableScene } from '../../src/scene.js';
import { loadPictures } from '../../src/dmdart.js';

const log = (s) => (document.getElementById('log').textContent += '\n' + s);

class Writer {
  constructor() { this.parts = []; this.size = 0; }
  push(buf) { this.parts.push(buf); this.size += buf.byteLength; }
  u32(...v) { this.push(new Uint32Array(v).buffer); }
  i32(...v) { this.push(new Int32Array(v).buffer); }
  f32(...v) { this.push(new Float32Array(v.flat()).buffer); }
  u8s(a) { this.u32(a.length); const b = new Uint8Array(Math.ceil(a.length / 4) * 4); b.set(a); this.push(b.buffer); }
  f32s(a) { this.u32(a.length); this.push(new Float32Array(a).buffer); }
  u32s(a) { this.u32(a.length); this.push(new Uint32Array(a).buffer); }
  str(s) { this.u8s(new TextEncoder().encode(s)); }
  blob() { return new Blob(this.parts); }
}

async function put(name, blob) {
  const r = await fetch('brick/data/' + name, { method: 'PUT', body: blob });
  if (!r.ok) throw new Error('PUT ' + name + ' ' + r.status);
  log(`${name}: ${blob.size} bytes`);
}

const renderer = new THREE.WebGLRenderer({ canvas: document.createElement('canvas') });
const table = new TableScene(renderer);
for (const s of table.stations) s.fig.visible = false; // update() hides them every frame
table.sprites.group.visible = false;
table.scene.updateMatrixWorld(true);

// Animated nodes, named for brick/src/scene_anim.cpp.
const dyn = [];
const dynIx = new Map();
const addDyn = (name, obj) => { dynIx.set(obj, dyn.length); dyn.push({ name, obj }); };
table.flippers.forEach((p, i) => addDyn('flipper' + i, p));
addDyn('plunger', table.plunger.g);
addDyn('spring', table.plunger.spring);
table.bumpers.forEach((b, i) => { addDyn('crystal' + i, b.crystal); addDyn('ring' + i, b.ring); });
for (const [id, d] of table.drops) addDyn('drop_' + id, d.m);
table.barges.forEach((b, i) => { addDyn('barge' + i, b.g); addDyn('stone' + i, b.stone); });

// Named materials and lights (the ones update() changes).
const matName = new Map();
const nameMat = (n, m) => matName.set(m, n);
table.flippers.forEach((p, i) => nameMat('flipper' + i, p.mat));
table.bumpers.forEach((b, i) => nameMat('bumper' + i, b.mat));
for (const s of ['L', 'R']) nameMat('sling_' + s, table.slingBands[s].material);
table.stations.forEach((s, i) => { nameMat('station_tgt' + i, s.tgt.material); nameMat('station_lamp' + i, s.lamp.material); });
for (const id of ['rod', 'building']) nameMat('ramp_' + id, table.rampMats[id]);
nameMat('fruit', table.fruitMat);
nameMat('building', table.buildingMat);
table.barges.forEach((b, i) => nameMat('barge' + i, b.mat));
const lightName = new Map();
table.bumpers.forEach((b, i) => lightName.set(b.light, 'bumper' + i));
table.stations.forEach((s, i) => lightName.set(s.light, 'station' + i));
lightName.set(table.treeLight, 'tree');
table.lanternLights.forEach((l, i) => lightName.set(l, 'lantern' + i));

// Collect meshes, materials, textures.
const meshes = [], mats = [], matIx = new Map(), texs = [], texIx = new Map();
let stars = null;
function texOf(t) {
  if (!t) return -1;
  const key = t.source.uuid + ':' + t.wrapS;
  if (!texIx.has(key)) { texIx.set(key, texs.length); texs.push(t); }
  return texIx.get(key);
}
function matOf(m) {
  if (!matIx.has(m)) { matIx.set(m, mats.length); mats.push(m); }
  return matIx.get(m);
}
function owner(o) {
  for (let p = o; p; p = p.parent) if (dynIx.has(p)) return p;
  return null;
}
function visible(o) {
  for (let p = o; p; p = p.parent) if (!p.visible) return false;
  return true;
}
table.scene.traverse((o) => {
  if (o.isPoints) { stars = o; return; }
  if (!o.isMesh || !visible(o)) return;
  const own = owner(o);
  const m = own ? new THREE.Matrix4().copy(own.matrixWorld).invert().multiply(o.matrixWorld) : o.matrixWorld.clone();
  meshes.push({ o, node: own ? dynIx.get(own) : -1, mat: matOf(o.material), m });
});

for (const m of mats) { texOf(m.map); texOf(m.emissiveMap); }
const w = new Writer();
w.u32(0x314e4950); // 'PIN1'

w.u32(texs.length);
for (const t of texs) {
  const img = t.image;
  const c = document.createElement('canvas');
  c.width = img.width; c.height = img.height;
  const g = c.getContext('2d');
  g.drawImage(img, 0, 0);
  w.u32(img.width, img.height, t.wrapS === THREE.RepeatWrapping ? 1 : 0);
  w.u8s(g.getImageData(0, 0, img.width, img.height).data);
}

const uvm = (t) => { if (!t) return [1, 0, 0, 1, 0, 0]; t.updateMatrix(); const e = t.matrix.elements; return [e[0], e[1], e[3], e[4], e[6], e[7]]; };
w.u32(mats.length);
for (const m of mats) {
  const basic = m.isMeshBasicMaterial;
  const flags = (m.flatShading ? 1 : 0) | (m.side === THREE.DoubleSide ? 2 : 0) | (basic ? 4 : 0) | (m.colorWrite === false ? 8 : 0);
  const em = m.emissive ?? new THREE.Color(0);
  w.f32([m.color.r, m.color.g, m.color.b], [em.r, em.g, em.b], m.emissiveIntensity ?? 0, m.roughness ?? 1, m.metalness ?? 0, m.envMap ? (m.envMapIntensity ?? 1) : 0);
  w.u32(flags);
  w.i32(texOf(m.map), texOf(m.emissiveMap));
  w.f32(uvm(m.map), uvm(m.emissiveMap));
  w.str(matName.get(m) ?? '');
}

w.u32(dyn.length);
for (const { name, obj } of dyn) {
  w.str(name);
  const par = owner(obj.parent);
  w.i32(par ? dynIx.get(par) : -1);
  const pm = par ? new THREE.Matrix4().copy(par.matrixWorld).invert().multiply(obj.parent.matrixWorld) : obj.parent.matrixWorld;
  w.f32(pm.elements);
  w.f32(obj.position.toArray(), [obj.rotation.x, obj.rotation.y, obj.rotation.z], obj.scale.toArray());
}

w.u32(meshes.length);
for (const { o, node, mat, m } of meshes) {
  const g = o.geometry;
  const pos = g.attributes.position, nor = g.attributes.normal, uv = g.attributes.uv;
  const n = pos.count;
  const P = new Float32Array(n * 3), N = new Float32Array(n * 3), U = new Float32Array(n * 2);
  for (let i = 0; i < n; i++) {
    P.set([pos.getX(i), pos.getY(i), pos.getZ(i)], i * 3);
    if (nor) N.set([nor.getX(i), nor.getY(i), nor.getZ(i)], i * 3);
    if (uv) U.set([uv.getX(i), uv.getY(i)], i * 2);
  }
  const idx = g.index ? Array.from(g.index.array) : Array.from({ length: n }, (_, i) => i);
  w.i32(node, mat);
  w.u32((o.castShadow ? 1 : 0) | (o.receiveShadow ? 2 : 0));
  w.f32(m.elements);
  w.f32s(P); w.f32s(N); w.f32s(U); w.u32s(idx);
}

const lights = [];
table.scene.traverse((o) => { if (o.isLight) lights.push(o); });
w.u32(lights.length);
for (const l of lights) {
  const type = l.isHemisphereLight ? 0 : l.isDirectionalLight ? 1 : 2;
  w.u32(type);
  w.str(lightName.get(l) ?? '');
  const p = new THREE.Vector3().setFromMatrixPosition(l.matrixWorld);
  const tgt = l.target ? new THREE.Vector3().setFromMatrixPosition(l.target.matrixWorld) : new THREE.Vector3();
  const gc = l.groundColor ?? new THREE.Color(0);
  w.f32([l.color.r, l.color.g, l.color.b], l.intensity, p.toArray(), tgt.toArray(), [gc.r, gc.g, gc.b], l.distance ?? 0, l.decay ?? 0);
  const sc = l.shadow?.camera;
  w.u32(l.castShadow ? 1 : 0);
  w.f32(sc ? [sc.left, sc.right, sc.top, sc.bottom, sc.near, sc.far] : [0, 0, 0, 0, 0, 0], l.shadow?.bias ?? 0, l.shadow ? [l.shadow.mapSize.x, l.shadow.mapSize.y] : [0, 0]);
}

{
  const sp = stars.geometry.attributes.position, out = [];
  const v = new THREE.Vector3();
  for (let i = 0; i < sp.count; i++) { v.fromBufferAttribute(sp, i).applyMatrix4(stars.matrixWorld); out.push(v.x, v.y, v.z); }
  w.f32s(out);
  const c = stars.material.color;
  w.f32([c.r, c.g, c.b], stars.material.size);
}

const ins = [];
for (const [key, list] of Object.entries(table.inserts)) list.forEach((m, k) => ins.push({ key, k, mat: matIx.get(m.material), ty: -m.position.z }));
w.u32(ins.length);
for (const i of ins) { w.str(i.key); w.u32(i.k, i.mat); w.f32(i.ty); }

// Image-based lighting: the PMREM environment sampled exactly as MeshStandardMaterial
// does (textureCubeUV) into small equirect maps, one per roughness in use.
{
  const env = table.env;
  const H = env.image.height;
  const maxMip = Math.log2(H) - 2;
  const defines = { CUBEUV_TEXEL_WIDTH: 1 / (3 * Math.max(2 ** maxMip, 7 * 16)), CUBEUV_TEXEL_HEIGHT: 1 / H, CUBEUV_MAX_MIP: maxMip + '.0', ENVMAP_TYPE_CUBE_UV: '' };
  const EW = 64, EH = 32;
  const rough = [...new Set(mats.filter((m) => m.envMap).map((m) => m.roughness)), 1];
  const rt = new THREE.WebGLRenderTarget(EW, EH, { type: THREE.FloatType });
  const mat = new THREE.ShaderMaterial({
    defines,
    uniforms: { envMap: { value: env }, rough: { value: 0 } },
    vertexShader: 'varying vec2 vUv; void main(){ vUv = uv; gl_Position = vec4(position.xy, 0.0, 1.0); }',
    fragmentShader: `
      #include <common>
      uniform sampler2D envMap; uniform float rough; varying vec2 vUv;
      #include <cube_uv_reflection_fragment>
      void main() {
        float lon = (vUv.x - 0.5) * 2.0 * PI, lat = (vUv.y - 0.5) * PI;
        vec3 d = vec3(cos(lat) * sin(lon), sin(lat), cos(lat) * cos(lon));
        gl_FragColor = vec4(textureCubeUV(envMap, d, rough).rgb, 1.0);
      }`,
  });
  const quad = new THREE.Mesh(new THREE.PlaneGeometry(2, 2), mat);
  const sc = new THREE.Scene();
  sc.add(quad);
  const cam = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1);
  w.u32(rough.length, EW, EH);
  const buf = new Float32Array(EW * EH * 4);
  for (const r of rough) {
    mat.uniforms.rough.value = r;
    renderer.setRenderTarget(rt);
    renderer.render(sc, cam);
    renderer.readRenderTargetPixels(rt, 0, 0, EW, EH, buf);
    const rgb = [];
    for (let i = 0; i < EW * EH; i++) rgb.push(buf[i * 4], buf[i * 4 + 1], buf[i * 4 + 2]);
    w.f32(r);
    w.push(new Float32Array(rgb).buffer);
  }
  renderer.setRenderTarget(null);
  log(`env: H=${H} rough=${rough.join(',')} sample=${buf.slice(0, 3).map((v) => v.toFixed(3)).join(',')}`);
}

log(`textures ${texs.length}, materials ${mats.length}, nodes ${dyn.length}, meshes ${meshes.length}, lights ${lights.length}, inserts ${ins.length}`);
await put('scene.bin', w.blob());

// Art: wanderer sprite pixels and the dot-matrix pictures.
{
  const a = new Writer();
  const img = await new Promise((ok, bad) => { const i = new Image(); i.onload = () => ok(i); i.onerror = bad; i.src = 'sprites/wanderer/wanderer.png'; });
  const c = document.createElement('canvas');
  c.width = img.naturalWidth; c.height = img.naturalHeight;
  const g = c.getContext('2d');
  g.drawImage(img, 0, 0);
  a.u32(c.width, c.height);
  a.u8s(g.getImageData(0, 0, c.width, c.height).data);
  const pics = await loadPictures();
  const names = Object.keys(pics);
  a.u32(names.length);
  for (const n of names) { a.str(n); a.u32(pics[n].w, pics[n].h); a.f32s(Array.from(pics[n].px)); }
  log('pictures: ' + names.join(', '));
  await put('art.bin', a.blob());
}
log('done');
window.__baked = true;

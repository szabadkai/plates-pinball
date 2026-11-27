// Pixel sprites living in the 3D scene: camera-facing quads scaled so one texel
// is one screen pixel, snapped to the pixel grid, depth-tested against the table.
// They write alpha 0 into the colour target so the post pass passes their
// palette colours through untouched.
import * as THREE from 'three';

const hexRgb = (h) => { const n = parseInt(h.slice(1), 16); return [(n >> 16) & 255, (n >> 8) & 255, n & 255]; };

function spriteMaterial(tex) {
  return new THREE.ShaderMaterial({
    uniforms: { map: { value: tex } },
    vertexShader: 'varying vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }',
    fragmentShader: 'uniform sampler2D map; varying vec2 vUv; void main(){ vec4 t = texture2D(map, vUv); if (t.a < 0.5) discard; gl_FragColor = vec4(t.rgb, 0.0); }',
  });
}

function canvasTex(c) {
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.NoColorSpace;
  t.magFilter = t.minFilter = THREE.NearestFilter;
  t.generateMipmaps = false;
  return t;
}

// Ball: shaded sphere with a palette-ramp ramp, a hard highlight and a rim.
export function drawBall(n, ramp) {
  const c = document.createElement('canvas');
  c.width = c.height = n;
  const g = c.getContext('2d');
  const img = g.createImageData(n, n);
  const r = n / 2;
  const L = new THREE.Vector3(-0.45, 0.6, 0.65).normalize();
  for (let y = 0; y < n; y++)
    for (let x = 0; x < n; x++) {
      const dx = (x + 0.5 - r) / r, dy = (r - y - 0.5) / r;
      const d2 = dx * dx + dy * dy;
      if (d2 > 1) continue;
      const nz = Math.sqrt(1 - d2);
      const lit = dx * L.x + dy * L.y + nz * L.z;
      let k = lit > 0.93 ? 5 : lit > 0.6 ? 4 : lit > 0.25 ? 3 : 2;
      if (d2 > (1 - 1.6 / r) ** 2) k = Math.min(k, 1); // rim
      const [R, G, B] = hexRgb(ramp[k]);
      const i = (y * n + x) * 4;
      img.data.set([R, G, B, 255], i);
    }
  g.putImageData(img, 0, 0);
  return c;
}

// Wanderer silhouettes cut from the concept art: dark pixels in a box become the
// figure, downsampled by coverage, then given a lit rim and a lantern.
export function cutSilhouette(img, box, h, ramp) {
  const [x0, y0, x1, y1] = box;
  const sw = x1 - x0, sh = y1 - y0;
  const src = document.createElement('canvas');
  src.width = sw; src.height = sh;
  const sg = src.getContext('2d');
  sg.drawImage(img, x0, y0, sw, sh, 0, 0, sw, sh);
  const d = sg.getImageData(0, 0, sw, sh).data;
  // Full-res dark mask, then keep the component under the box centre and fill its holes.
  const dark = new Uint8Array(sw * sh);
  for (let i = 0; i < sw * sh; i++) dark[i] = d[i * 4] * 0.3 + d[i * 4 + 1] * 0.59 + d[i * 4 + 2] * 0.11 < 135 ? 1 : 0;
  let seed = -1, best = 1e9;
  for (let y = Math.floor(sh * 0.3); y < sh * 0.7; y++)
    for (let x = Math.floor(sw * 0.25); x < sw * 0.6; x++) {
      const i = y * sw + x;
      const dist = Math.hypot(x - sw * 0.42, y - sh * 0.5);
      if (dark[i] && dist < best) { best = dist; seed = i; }
    }
  const fig = new Uint8Array(sw * sh);
  const flood = (start, ok, mark) => {
    const st = [start];
    mark[start] = 1;
    while (st.length) {
      const i = st.pop(), x = i % sw, y = (i / sw) | 0;
      for (const [nx, ny] of [[x + 1, y], [x - 1, y], [x, y + 1], [x, y - 1]]) {
        if (nx < 0 || ny < 0 || nx >= sw || ny >= sh) continue;
        const j = ny * sw + nx;
        if (!mark[j] && ok(j)) { mark[j] = 1; st.push(j); }
      }
    }
  };
  if (seed >= 0) flood(seed, (j) => dark[j], fig);
  const outside = new Uint8Array(sw * sh);
  for (let x = 0; x < sw; x++) for (const y of [0, sh - 1]) { const i = y * sw + x; if (!fig[i] && !outside[i]) flood(i, (j) => !fig[j], outside); }
  for (let y = 0; y < sh; y++) for (const x of [0, sw - 1]) { const i = y * sw + x; if (!fig[i] && !outside[i]) flood(i, (j) => !fig[j], outside); }
  const w = Math.max(1, Math.round((h * sw) / sh));
  const mask = Array.from({ length: h }, () => new Array(w).fill(0));
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      let on = 0, tot = 0;
      for (let sy = Math.floor((y * sh) / h); sy < Math.floor(((y + 1) * sh) / h); sy++)
        for (let sx = Math.floor((x * sw) / w); sx < Math.floor(((x + 1) * sw) / w); sx++) {
          if (fig[sy * sw + sx]) on++;
          tot++;
        }
      mask[y][x] = tot && on / tot > 0.45 ? 1 : 0;
    }
  // Pad for the rim and a stepped lantern-glow halo behind the figure, as in the concept.
  const PX = 5, PY = 3;
  const W = w + 2 * PX, H = h + PY + 1;
  const at = (x, y) => {
    const mx = x - PX, my = y - 1;
    return mx >= 0 && my >= 0 && mx < w && my < h ? mask[my][mx] : 0;
  };
  const c = document.createElement('canvas');
  c.width = W; c.height = H;
  const g = c.getContext('2d');
  const out = g.createImageData(W, H);
  const put = (x, y, k) => out.data.set([...hexRgb(ramp[k]), 255], (y * W + x) * 4);
  const cx = W / 2, cy = H * 0.55, rx = W / 2, ry = H * 0.55;
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const e = Math.hypot((x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry);
      if (at(x, y)) {
        // Lantern light from the front: rim on the left and top edges.
        put(x, y, !at(x - 1, y) || !at(x, y - 1) ? 2 : 0);
      } else if (at(x + 1, y) || at(x, y + 1) || at(x - 1, y) || at(x, y - 1)) {
        put(x, y, 0); // outline
      } else if (e < 0.5) put(x, y, 4);
      else if (e < 0.75) put(x, y, 3);
      else if (e < 1) put(x, y, 2);
    }
  g.putImageData(out, 0, 0);
  return c;
}

// The hand-traced wanderer (sprites/wanderer/wanderer.png, drawn in the gold
// ramp) recoloured to the current ramp, on a stepped lantern-glow halo.
const GOLD = ['#0b0805', '#3a2914', '#60441c', '#a07430', '#dcaa4c', '#fff0b0'];
export function wandererSprite(img, ramp) {
  const w = img.naturalWidth, h = img.naturalHeight;
  const src = document.createElement('canvas');
  src.width = w; src.height = h;
  const sg = src.getContext('2d');
  sg.drawImage(img, 0, 0);
  const d = sg.getImageData(0, 0, w, h).data;
  const gold = GOLD.map(hexRgb);
  const PX = 4, PY = 2;
  const W = w + 2 * PX, H = h + PY;
  const c = document.createElement('canvas');
  c.width = W; c.height = H;
  const g = c.getContext('2d');
  const out = g.createImageData(W, H);
  const put = (x, y, k) => out.data.set([...hexRgb(ramp[k]), 255], (y * W + x) * 4);
  const cx = W / 2 - 2, cy = H * 0.5, rx = W / 2, ry = H * 0.55;
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const e = Math.hypot((x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry);
      if (e < 0.55) put(x, y, 3); else if (e < 0.8) put(x, y, 2); else if (e < 1) put(x, y, 1);
    }
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const i = (y * w + x) * 4;
      if (d[i + 3] < 128) continue;
      let best = 0, bd = 1e9;
      gold.forEach(([r, gg, b], k) => { const dd = (r - d[i]) ** 2 + (gg - d[i + 1]) ** 2 + (b - d[i + 2]) ** 2; if (dd < bd) { bd = dd; best = k; } });
      put(x + PX, y, best);
    }
  g.putImageData(out, 0, 0);
  return c;
}

export class SpriteLayer {
  constructor(scene) {
    this.scene = scene;
    this.group = new THREE.Group();
    scene.add(this.group);
    this.items = [];
    this.v = new THREE.Vector3();
  }

  add(canvas, anchor = 'bottom') {
    const geo = new THREE.PlaneGeometry(1, 1);
    if (anchor === 'bottom') geo.translate(0, 0.5, 0);
    const tex = canvasTex(canvas);
    const mesh = new THREE.Mesh(geo, spriteMaterial(tex));
    mesh.frustumCulled = false;
    this.group.add(mesh);
    const it = { mesh, tex, w: canvas.width, h: canvas.height, anchor, pos: new THREE.Vector3() };
    this.items.push(it);
    return it;
  }

  setCanvas(it, canvas) {
    it.tex.dispose();
    it.tex = canvasTex(canvas);
    it.mesh.material.uniforms.map.value = it.tex;
    it.w = canvas.width;
    it.h = canvas.height;
  }

  // Scale each quad to one texel per pixel at its depth and snap it to the grid.
  update(camera, iw, ih) {
    const tanH = Math.tan(THREE.MathUtils.degToRad(camera.fov / 2));
    for (const it of this.items) {
      if (!it.mesh.visible) continue;
      const v = this.v.copy(it.pos).applyMatrix4(camera.matrixWorldInverse);
      const perPx = (2 * -v.z * tanH) / ih;
      if (it.sizer) {
        const c = it.sizer(perPx);
        if (c !== it.canvas) { this.setCanvas(it, c); it.canvas = c; }
      }
      it.mesh.scale.set(it.w * perPx, it.h * perPx, 1);
      it.mesh.quaternion.copy(camera.quaternion);
      const p = this.v.copy(it.pos).project(camera);
      let sx = (p.x * 0.5 + 0.5) * iw, sy = (p.y * 0.5 + 0.5) * ih;
      const halfX = it.w % 2 ? 0.5 : 0;
      sx = Math.round(sx - halfX) + halfX;
      if (it.anchor === 'bottom') sy = Math.round(sy);
      else { const halfY = it.h % 2 ? 0.5 : 0; sy = Math.round(sy - halfY) + halfY; }
      p.x = (sx / iw) * 2 - 1;
      p.y = (sy / ih) * 2 - 1;
      it.mesh.position.copy(p.unproject(camera));
    }
  }
}

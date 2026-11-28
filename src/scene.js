// Builds the 3D table from the shared layout and animates it from game state.
// Built in table millimetres inside a root group scaled to 1 unit = 100 mm.
import * as THREE from 'three';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';
import * as T from './table.js';
import { floorTexture, stoneTexture, windowTexture, woodTexture } from './textures.js';
import { SpriteLayer, drawBall, wandererSprite } from './sprites.js';


const S = 0.01;
const P = (x, y, h = 0) => new THREE.Vector3(x - T.W / 2, h, -y);
const angleOf = (a, b) => Math.atan2(b[1] - a[1], b[0] - a[0]);

function std(color, opts = {}) {
  return new THREE.MeshStandardMaterial({ color, roughness: 0.85, metalness: 0, ...opts });
}
function glowMat(intensity = 0.1, color = 0xffffff) {
  return std(0x777777, { emissive: color, emissiveIntensity: intensity });
}

function shadowed(m, cast = true, receive = true) {
  m.castShadow = cast;
  m.receiveShadow = receive;
  return m;
}

// Extrude a table-space polygon up to height h.
function extrudePoly(points, h, mat, bevel = 0) {
  const shape = new THREE.Shape(points.map(([x, y]) => new THREE.Vector2(x - T.W / 2, y)));
  const g = new THREE.ExtrudeGeometry(shape, { depth: h, bevelEnabled: bevel > 0, bevelSize: bevel, bevelThickness: bevel, bevelSegments: 1 });
  g.rotateX(-Math.PI / 2);
  return shadowed(new THREE.Mesh(g, mat));
}

export class TableScene {
  constructor(renderer) {
    this.scene = new THREE.Scene();
    this.scene.background = new THREE.Color(0x000000);
    const pmrem = new THREE.PMREMGenerator(renderer);
    this.env = pmrem.fromScene(new RoomEnvironment(), 0.04).texture;
    this.root = new THREE.Group();
    this.root.scale.setScalar(S);
    this.scene.add(this.root);
    this.t = 0;
    this.mats = {
      floor: std(0xffffff, { map: floorTexture(), roughness: 0.95 }),
      stone: std(0x8c8c8c, { map: stoneTexture() }),
      wood: std(0x9a9a9a, { map: woodTexture() }),
      rubber: std(0xd8d8d8, { roughness: 0.5 }),
      metal: std(0xc8c8c8, { metalness: 0.9, roughness: 0.3, envMap: this.env }),
      dark: std(0x262626),
      plastic: std(0xf4f4f4, { roughness: 0.35 }),
      foliage: std(0x8a8a8a, { roughness: 1, flatShading: true }),
      rock: std(0x3a3a3a, { roughness: 1, flatShading: true }),
      cap: std(0x8a8a8a, { roughness: 0.6, metalness: 0.4, envMap: this.env }),
    };
    // Extruded shapes get UVs in millimetres: tile these once per 64 mm.
    const perMm = (t, w, h) => { const c = t.clone(); c.repeat.set(1 / w, 1 / h); c.needsUpdate = true; return c; };
    this.mats.woodMm = std(0x606060, { map: perMm(this.mats.wood.map, 64, 64) });
    this.mats.stoneMm = std(0x8c8c8c, { map: perMm(this.mats.stone.map, 64, 32) });
    this.buildLights();
    this.buildFloor();
    this.buildWalls();
    this.buildSlings();
    this.buildPosts();
    this.buildBumpers();
    this.buildTargets();
    this.buildStations();
    this.buildRamps();
    this.buildFlippers();
    this.buildPlunger();
    this.buildScoopAndTree();
    this.buildInserts();
    this.buildBarges();
    this.buildBackdrop();
    this.buildBalls();
    this.sprites = new SpriteLayer(this.scene);
    this.ramp = null;
    this.figImg = new Image();
    this.figImg.onload = () => this.ramp && this.setRamp(this.ramp);
    this.figImg.src = 'sprites/wanderer/wanderer.png';
  }

  // Sprites are drawn in palette colours, so they are rebuilt when it changes.
  setRamp(ramp) {
    this.ramp = ramp;
    this.ballCache = new Map();
    for (const b of this.ballSprites ?? []) b.canvas = null;
    if (!this.figImg.complete || !this.figImg.naturalWidth) return;
    this.stations.forEach((st, i) => {
      const c = wandererSprite(this.figImg, ramp);
      if (st.sprite) this.sprites.setCanvas(st.sprite, c);
      else {
        st.sprite = this.sprites.add(c, 'bottom');
        st.sprite.pos.copy(st.fig.position).multiplyScalar(S);
      }
    });
  }

  // Trail dots behind a fast ball: k = 0 nearest (brightest, biggest).
  trailCanvas(k) {
    const key = 'trail' + k;
    if (!this.ballCache.has(key)) {
      const n = [4, 3, 3, 2][k], tone = this.ramp[[4, 3, 3, 2][k]];
      const c = document.createElement('canvas');
      c.width = c.height = n;
      const g = c.getContext('2d');
      g.fillStyle = tone;
      if (n >= 4) { g.fillRect(1, 0, n - 2, n); g.fillRect(0, 1, n, n - 2); } else g.fillRect(0, 0, n, n);
      this.ballCache.set(key, c);
    }
    return this.ballCache.get(key);
  }

  ballCanvas(perPx) {
    const n = Math.max(6, Math.round((2 * T.BALL_R * S) / perPx));
    if (!this.ballCache.has(n)) this.ballCache.set(n, drawBall(n, this.ramp));
    return this.ballCache.get(n);
  }

  add(obj) {
    this.root.add(obj);
    return obj;
  }

  buildLights() {
    this.scene.add(new THREE.HemisphereLight(0x8899aa, 0x111111, 0.16));
    const rim = new THREE.DirectionalLight(0xffffff, 0.7);
    rim.position.set(1.5, 4, -14);
    rim.target.position.set(0, 0, -5);
    this.scene.add(rim, rim.target);
    const key = new THREE.DirectionalLight(0xffffff, 1.9);
    key.position.set(-3.5, 9, 2.5);
    key.target.position.set(0, 0, -5.4);
    key.castShadow = true;
    key.shadow.mapSize.set(1024, 2048);
    const sc = key.shadow.camera;
    sc.left = -4; sc.right = 4; sc.top = 7; sc.bottom = -7; sc.near = 1; sc.far = 25;
    key.shadow.bias = -0.0015;
    this.scene.add(key, key.target);
    this.key = key;
  }

  pointLight(x, y, h, intensity, dist = 2.4, color = 0xffe2b0) {
    const l = new THREE.PointLight(color, intensity, dist, 2);
    l.position.copy(P(x, y, h)).multiplyScalar(S);
    this.scene.add(l);
    return l;
  }

  buildFloor() {
    const g = new THREE.PlaneGeometry(T.W, T.L);
    g.rotateX(-Math.PI / 2);
    const m = shadowed(new THREE.Mesh(g, this.mats.floor), false, true);
    m.position.copy(P(T.W / 2, T.L / 2, 0));
    this.add(m);
    // Cabinet ledges outside the side rails, where the barges ride.
    for (const [x0, x1] of [[-60, 6], [506, 580]]) {
      const ledge = extrudePoly([[x0, -40], [x1, -40], [x1, 1000], [x0, 1000]], 18, this.mats.woodMm);
      this.add(ledge);
    }
    // Apron.
    const ap = this.mats.woodMm;
    this.add(extrudePoly([[6, -40], [190, -40], [190, 18], [140, 92], [52, 138], [6, 160]], 22, ap, 2));
    this.add(extrudePoly([[278, -40], [462, -40], [462, 160], [416, 138], [328, 92], [278, 18]], 22, ap, 2));
  }

  buildWalls() {
    const box = new THREE.BoxGeometry(1, 1, 1);
    for (const w of T.walls) {
      const h = w.tag === 'outer' ? 44 : w.tag === 'lane' ? 32 : w.oneWay ? 10 : 26;
      const mat = w.oneWay ? this.mats.metal : this.mats.stone;
      for (let i = 0; i < w.points.length - 1; i++) {
        const a = w.points[i], b = w.points[i + 1];
        const len = Math.hypot(b[0] - a[0], b[1] - a[1]);
        const g = box.clone();
        const uv = g.attributes.uv;
        for (let k = 0; k < uv.count; k++) uv.setXY(k, uv.getX(k) * (len / 64), uv.getY(k) * (h / 32));
        const m = shadowed(new THREE.Mesh(g, mat));
        m.scale.set(len + 2, h, w.oneWay ? 4 : 2 * w.r + 4);
        m.position.copy(P((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, h / 2));
        m.rotation.y = angleOf(a, b);
        this.add(m);
        if (!w.oneWay) {
          // Bright cap along the top so rails read as lines after dithering.
          const cap = new THREE.Mesh(box, this.mats.cap);
          cap.scale.set(len + 2, 2, 2 * w.r + 5);
          cap.position.copy(m.position).setY(h + 1);
          cap.rotation.y = m.rotation.y;
          this.add(cap);
        }
      }
      if (!w.oneWay)
        for (const p of w.points.slice(1, -1)) {
          const c = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(w.r + 2, w.r + 2, h, 8), mat));
          c.position.copy(P(p[0], p[1], h / 2));
          this.add(c);
        }
    }
  }

  buildSlings() {
    this.slingBands = {};
    for (const s of T.slings) {
      this.add(extrudePoly([s.A, s.B, s.C], 24, this.mats.stoneMm, 1));
      const len = Math.hypot(s.C[0] - s.A[0], s.C[1] - s.A[1]);
      const band = shadowed(new THREE.Mesh(new THREE.BoxGeometry(len, 14, 6), glowMat(0.05)));
      const mid = [(s.A[0] + s.C[0]) / 2, (s.A[1] + s.C[1]) / 2];
      const n = [s.side === 'L' ? 1 : -1, 0];
      band.position.copy(P(mid[0] + n[0] * 4, mid[1] + 2, 12));
      band.rotation.y = angleOf(s.A, s.C);
      this.add(band);
      this.slingBands[s.side] = band;
    }
  }

  buildPosts() {
    for (const p of T.posts) {
      const m = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(p.r, p.r, 22, 12), this.mats.rubber));
      m.position.copy(P(p.c[0], p.c[1], 11));
      this.add(m);
    }
    this.lanternLights = [];
    for (const l of T.lanterns) {
      const post = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(2.5, 3, l.h, 6), this.mats.wood));
      post.position.copy(P(l.c[0], l.c[1], l.h / 2));
      const lamp = new THREE.Mesh(new THREE.BoxGeometry(9, 11, 9), glowMat(2.2, 0xffd9a0));
      lamp.position.copy(P(l.c[0], l.c[1], l.h + 5));
      const cap = shadowed(new THREE.Mesh(new THREE.ConeGeometry(8, 6, 4), this.mats.dark));
      cap.position.copy(P(l.c[0], l.c[1], l.h + 13));
      cap.rotation.y = Math.PI / 4;
      this.add(post); this.add(lamp); this.add(cap);
      this.lanternLights.push(this.pointLight(l.c[0], l.c[1], l.h + 10, 1.4, 2.6));
    }
  }

  buildBumpers() {
    this.bumpers = T.bumpers.map((b) => {
      const g = new THREE.Group();
      g.position.copy(P(b.c[0], b.c[1], 0));
      const base = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(b.r + 2, b.r + 4, 10, 20), this.mats.metal));
      base.position.y = 5;
      const ring = shadowed(new THREE.Mesh(new THREE.TorusGeometry(b.r, 3, 6, 20), this.mats.rubber));
      ring.rotation.x = Math.PI / 2;
      ring.position.y = 14;
      const mat = glowMat(0.5);
      const crystal = shadowed(new THREE.Mesh(new THREE.OctahedronGeometry(13, 0), mat), true, false);
      crystal.scale.set(1, 1.5, 1);
      crystal.position.y = 34;
      g.add(base, ring, crystal);
      this.add(g);
      const light = this.pointLight(b.c[0], b.c[1], 40, 0.05, 1.1, 0xffffff);
      return { crystal, mat, light, ring };
    });
  }

  buildTargets() {
    this.drops = new Map();
    for (const bank of T.banks) {
      for (const t of bank.targets) {
        const m = shadowed(new THREE.Mesh(new THREE.BoxGeometry(22, 26, 5), glowMat(0.05)));
        m.position.copy(P(t.c[0], t.c[1], 13));
        m.rotation.y = angleOf(t.a, t.b);
        this.add(m);
        this.drops.set(t.id, { m, h: 13 });
      }
    }
  }

  nephite() {
    const g = new THREE.Group();
    const robe = std(0x9a9a9a);
    const body = shadowed(new THREE.Mesh(new THREE.ConeGeometry(10, 36, 8), robe));
    body.position.y = 18;
    const head = shadowed(new THREE.Mesh(new THREE.SphereGeometry(5.5, 8, 6), std(0xcfcfcf)));
    head.position.y = 40;
    const brim = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(9.5, 9.5, 1.5, 12), this.mats.dark));
    brim.position.y = 44.5;
    const crown = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(4.5, 5.5, 7, 10), this.mats.dark));
    crown.position.y = 48.5;
    const staff = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(1, 1, 58, 5), this.mats.wood));
    staff.position.set(9, 29, 0);
    staff.rotation.z = -0.08;
    const lamp = new THREE.Mesh(new THREE.SphereGeometry(2.6, 6, 4), glowMat(3, 0xffe2b0));
    lamp.position.set(11, 58, 0);
    g.add(body, head, brim, crown, staff, lamp);
    return g;
  }

  buildStations() {
    this.stations = T.stations.map((st) => {
      const tgt = shadowed(new THREE.Mesh(new THREE.BoxGeometry(30, 22, 4), glowMat(0.05)));
      tgt.position.copy(P(st.c[0], st.c[1], 11));
      tgt.rotation.y = angleOf(st.a, st.b);
      this.add(tgt);
      const fig = this.nephite();
      const back = st.id === 1 ? [st.c[0] + 34, st.c[1] + 6] : [st.c[0] - st.n[0] * 20, st.c[1] - st.n[1] * 20];
      fig.position.copy(P(back[0], back[1], 0));
      fig.rotation.y = Math.atan2(st.n[0], st.n[1]) + Math.PI;
      this.add(fig);
      const light = this.pointLight(back[0] + st.n[0] * 10, back[1] + st.n[1] * 10, 60, 0, 2.2);
      // A lantern post beside each station; its lamp burns while a wanderer is there.
      const side = [-st.n[1] * 16, st.n[0] * 16];
      const post = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(1.6, 2, 38, 6), this.mats.wood));
      post.position.copy(P(back[0] + side[0], back[1] + side[1], 19));
      const arm = shadowed(new THREE.Mesh(new THREE.BoxGeometry(8, 1.6, 1.6), this.mats.wood));
      arm.position.copy(post.position).add(new THREE.Vector3(3, 18, 0));
      const lamp = new THREE.Mesh(new THREE.BoxGeometry(4, 6, 4), glowMat(0.05, 0xffd9a0));
      lamp.position.copy(arm.position).add(new THREE.Vector3(4, -4, 0));
      this.add(post); this.add(arm); this.add(lamp);
      return { tgt, fig, light, lamp, appear: 0 };
    });
  }

  buildRamps() {
    this.rampMats = {};
    for (const r of T.ramps) {
      const pts = r.path.map(([x, y, h]) => P(x, y, h));
      let top = 0;
      r.path.forEach((p, i) => { if (p[2] >= r.path[top][2]) top = i; });
      const railMat = glowMat(0.05);
      this.rampMats[r.id] = railMat;
      const lateral = pts.map((p, i) => {
        const a = pts[Math.max(0, i - 1)], b = pts[Math.min(pts.length - 1, i + 1)];
        const d = new THREE.Vector3().subVectors(b, a).setY(0).normalize();
        return new THREE.Vector3(-d.z, 0, d.x);
      });
      // Up section: solid ramp with walls. Down section: a wireform.
      const floorPos = [];
      const idx = [];
      for (let i = 0; i <= top; i++) {
        const w = 22;
        floorPos.push(...pts[i].clone().addScaledVector(lateral[i], w).toArray(), ...pts[i].clone().addScaledVector(lateral[i], -w).toArray());
        if (i > 0) { const k = (i - 1) * 2; idx.push(k, k + 1, k + 2, k + 1, k + 3, k + 2); }
      }
      const fg = new THREE.BufferGeometry();
      fg.setAttribute('position', new THREE.Float32BufferAttribute(floorPos, 3));
      fg.setIndex(idx);
      fg.computeVertexNormals();
      const floorMat = r.style === 'aqueduct' ? std(0xa0a0a0, { side: THREE.DoubleSide }) : std(0x8a8a8a, { side: THREE.DoubleSide, map: this.mats.wood.map });
      this.add(shadowed(new THREE.Mesh(fg, floorMat)));
      for (const sgn of [1, -1]) {
        const rail = new THREE.CatmullRomCurve3(pts.slice(0, top + 1).map((p, i) => p.clone().addScaledVector(lateral[i], 22 * sgn).setY(p.y + 10)));
        this.add(shadowed(new THREE.Mesh(new THREE.TubeGeometry(rail, 40, 3, 5), railMat)));
        const wire = new THREE.CatmullRomCurve3(pts.slice(top).map((p, i) => p.clone().addScaledVector(lateral[top + i], 9 * sgn).setY(p.y + 6)));
        this.add(shadowed(new THREE.Mesh(new THREE.TubeGeometry(wire, 60, 2.4, 5), this.mats.metal)));
      }
      const under = new THREE.CatmullRomCurve3(pts.slice(top).map((p) => p.clone().setY(p.y - 3)));
      this.add(shadowed(new THREE.Mesh(new THREE.TubeGeometry(under, 60, 2.4, 5), this.mats.metal)));
      // Supports.
      for (let i = 1; i < r.path.length - 1; i++) {
        const [x, y, h] = r.path[i];
        if (h < 12) continue;
        if (r.style === 'aqueduct' && i <= top) {
          const pil = shadowed(new THREE.Mesh(new THREE.BoxGeometry(12, h, 12), this.mats.stone));
          pil.position.copy(P(x, y, h / 2));
          this.add(pil);
        } else {
          for (const sgn of [1, -1]) {
            const post = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(1.8, 1.8, h, 5), r.style === 'trestle' ? this.mats.wood : this.mats.metal));
            post.position.copy(P(x, y, h / 2).addScaledVector(lateral[i], 12 * sgn));
            post.rotation.z = 0.12 * sgn;
            this.add(post);
          }
        }
      }
    }
  }

  buildFlippers() {
    this.flippers = T.flippers.map((f) => {
      const shape = new THREE.Shape();
      const n = 10;
      for (let i = 0; i <= n; i++) {
        const a = Math.PI / 2 + (i / n) * Math.PI;
        const px = Math.cos(a) * f.r1, py = Math.sin(a) * f.r1;
        i === 0 ? shape.moveTo(px, py) : shape.lineTo(px, py);
      }
      for (let i = 0; i <= n; i++) {
        const a = -Math.PI / 2 + (i / n) * Math.PI;
        shape.lineTo(f.len + Math.cos(a) * f.r2, Math.sin(a) * f.r2);
      }
      const g = new THREE.ExtrudeGeometry(shape, { depth: 18, bevelEnabled: true, bevelSize: 1.5, bevelThickness: 1.5, bevelSegments: 1 });
      g.rotateX(-Math.PI / 2);
      const mat = this.mats.plastic.clone();
      mat.emissive = new THREE.Color(0xffe2b0);
      mat.emissiveIntensity = 0;
      const m = shadowed(new THREE.Mesh(g, mat));
      const pivot = new THREE.Group();
      pivot.position.copy(P(f.p[0], f.p[1], 1));
      pivot.add(m);
      const cap = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(5, 5, 4, 10), this.mats.metal));
      cap.position.y = 21;
      pivot.add(cap);
      this.add(pivot);
      pivot.mat = mat;
      pivot.side = f.side;
      return pivot;
    });
  }

  buildPlunger() {
    const g = new THREE.Group();
    const rod = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(3.5, 3.5, 70, 8), this.mats.metal));
    rod.rotation.x = Math.PI / 2;
    rod.position.z = 35;
    const tip = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(9, 9, 6, 12), this.mats.rubber));
    tip.rotation.x = Math.PI / 2;
    tip.position.z = 3;
    const pts = [];
    for (let i = 0; i <= 120; i++) { const a = i * 0.45; pts.push(new THREE.Vector3(Math.cos(a) * 8, Math.sin(a) * 8, 10 + i * 0.4)); }
    const spring = shadowed(new THREE.Mesh(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 160, 1.3, 4), this.mats.metal));
    g.add(rod, tip, spring);
    g.position.copy(P(T.plunger.x, T.plunger.restY, 13));
    this.add(g);
    this.plunger = { g, spring };
  }

  buildScoopAndTree() {
    const hole = new THREE.Mesh(new THREE.CircleGeometry(T.scoop.r + 3, 16), std(0x000000));
    hole.rotation.x = -Math.PI / 2;
    hole.position.copy(P(T.scoop.c[0], T.scoop.c[1], 0.5));
    this.add(hole);
    const rim = shadowed(new THREE.Mesh(new THREE.TorusGeometry(T.scoop.r + 4, 2.5, 6, 16), this.mats.metal));
    rim.rotation.x = Math.PI / 2;
    rim.position.copy(P(T.scoop.c[0], T.scoop.c[1], 2));
    this.add(rim);

    // Tree of life beyond the top arch, after the Iron Rod concept: a pale, faintly
    // glowing trunk of twisted strands, roots gripping the ground, a wide umbrella
    // canopy of leaf clumps hung with glowing fruit.
    const tree = new THREE.Group();
    tree.position.copy(P(236, 1075, 0));
    const bark = std(0xd8d8d8, { roughness: 0.9, flatShading: true, emissive: 0xfff4d8, emissiveIntensity: 0.18 });
    const tube = (pts, r, seg = 24) => shadowed(new THREE.Mesh(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts.map(([x, y, z]) => new THREE.Vector3(x, y, z))), seg, r, 5), bark));
    for (let k = 0; k < 3; k++) {
      const pts = [];
      for (let i = 0; i <= 8; i++) {
        const y = i * 15, a = k * 2.1 + i * 0.55, rr = 7 - i * 0.35 + (i === 0 ? 6 : 0);
        pts.push([Math.cos(a) * rr, y, Math.sin(a) * rr]);
      }
      tree.add(tube(pts, 6 - k * 0.8));
    }
    for (let k = 0; k < 7; k++) {
      const a = (k / 7) * Math.PI * 2 + 0.3, len = 34 + (k % 3) * 12;
      tree.add(tube([[0, 12, 0], [Math.cos(a) * len * 0.5, 4, Math.sin(a) * len * 0.5], [Math.cos(a) * len, 0, Math.sin(a) * len]], 3, 10));
    }
    for (let k = 0; k < 8; k++) {
      const a = (k / 8) * Math.PI * 2, out = 55 + (k % 3) * 20;
      tree.add(tube([[0, 105, 0], [Math.cos(a) * out * 0.45, 135, Math.sin(a) * out * 0.3], [Math.cos(a) * out, 150 + (k % 2) * 14, Math.sin(a) * out * 0.6]], 2.6, 12));
    }
    const leafGeo = new THREE.DodecahedronGeometry(1, 0);
    const leaves = std(0xc8c8c8, { roughness: 1, flatShading: true, emissive: 0xfff0c0, emissiveIntensity: 0.14 });
    const r = (s) => (Math.sin(s * 91.7) * 0.5 + 0.5);
    for (let i = 0; i < 64; i++) {
      const a = i * 2.399, d = Math.sqrt((i + 0.5) / 64) * 125;
      const lf = shadowed(new THREE.Mesh(leafGeo, leaves));
      const sz = 11 + r(i + 3) * 8;
      lf.scale.set(sz * 1.3, sz * 0.75, sz);
      lf.rotation.set(r(i) * 3, r(i + 1) * 3, 0);
      lf.position.set(Math.cos(a) * d, 168 - (d / 125) ** 2 * 26 + r(i + 7) * 12, Math.sin(a) * d * 0.55 + 10);
      tree.add(lf);
    }
    this.fruitMat = glowMat(1.5, 0xfff2c0);
    const fruitGeo = new THREE.SphereGeometry(4.6, 6, 4);
    for (let i = 0; i < 36; i++) {
      const a = i * 2.399 + 0.7, d = Math.sqrt((i + 0.5) / 36) * 118;
      const f = new THREE.Mesh(fruitGeo, this.fruitMat);
      f.position.set(Math.cos(a) * d, 150 - (d / 118) ** 2 * 26, Math.sin(a) * d * 0.55 + 18);
      tree.add(f);
    }
    this.add(tree);
    this.treeLight = this.pointLight(236, 1040, 170, 0.7, 3.2, 0xfff0c8);
  }

  buildInserts() {
    // Arrow lamps set into the playfield in front of each shot.
    const tri = new THREE.Shape([new THREE.Vector2(0, 9), new THREE.Vector2(-7, -5), new THREE.Vector2(7, -5)]);
    const triGeo = new THREE.ShapeGeometry(tri);
    triGeo.rotateX(-Math.PI / 2);
    this.inserts = {};
    const put = (key, x, y, dir) => {
      const m = new THREE.Mesh(triGeo, glowMat(0.05));
      m.position.copy(P(x, y, 0.6));
      m.rotation.y = Math.atan2(dir[1], dir[0]) - Math.PI / 2;
      this.add(m);
      (this.inserts[key] ??= []).push(m);
    };
    const shot = (key, at, dir, n = 3) => {
      for (let i = 0; i < n; i++) put(key, at[0] - dir[0] * i * 22, at[1] - dir[1] * i * 22, dir);
    };
    const nrm = ([x, y]) => { const l = Math.hypot(x, y); return [x / l, y / l]; };
    shot('rod', [140, 585], nrm([-0.45, 1]));
    shot('building', [328, 585], nrm([0.45, 1]));
    shot('orbit', [36, 510], [0, 1]);
    shot('scoop', [234, 780], [0, 1], 2);
    shot('kickback', [31, 300], [0, 1], 2);
    T.topLanes.forEach((x, i) => put('lane' + i, x, 920, [0, -1]));
    for (const st of T.stations) put('station' + st.id, st.c[0] + st.n[0] * 30, st.c[1] + st.n[1] * 30, [-st.n[0], -st.n[1]]);
  }

  // Jaredite barges, "tight like unto a dish": a bowl hull, a domed lid with a
  // banded seam, and the shining stone set in a window at the bow.
  buildBarges() {
    const wood = std(0xd0d0d0, { map: this.mats.wood.map, flatShading: true });
    const bowlGeo = new THREE.SphereGeometry(1, 16, 8, 0, Math.PI * 2, Math.PI / 2, Math.PI / 2);
    const lidGeo = new THREE.SphereGeometry(1, 16, 6, 0, Math.PI * 2, 0, Math.PI / 2);
    this.barges = T.barges.map((b) => {
      const g = new THREE.Group();
      g.position.copy(P(b.c[0], b.c[1], 16));
      const hull = shadowed(new THREE.Mesh(bowlGeo, wood));
      hull.scale.set(15, 9, 38);
      const lid = shadowed(new THREE.Mesh(lidGeo, wood));
      lid.scale.set(14, 7, 36);
      const band = shadowed(new THREE.Mesh(new THREE.TorusGeometry(1, 0.08, 4, 20), this.mats.metal));
      band.rotation.x = Math.PI / 2;
      band.scale.set(15, 38, 15);
      const mat = glowMat(0.05, 0xfff4d0);
      const stone = new THREE.Mesh(new THREE.BoxGeometry(5, 5, 3), mat);
      stone.position.set(0, 3, 36);
      const hatch = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(4, 4, 2, 8), this.mats.dark));
      hatch.position.set(0, 7, -8);
      g.add(hull, lid, band, stone, hatch);
      g.rotation.y = b.side === 'L' ? 0.08 : -0.08;
      this.add(g);
      return { g, mat, stone };
    });
  }

  buildBackdrop() {
    // Mesas and a night sky behind the top arch.
    const mesa = (x, y, w, h, d) => {
      const pts = [[-w / 2, 0], [-w / 2 + 10, h * 0.7], [-w / 2 + 22, h], [w / 2 - 25, h], [w / 2 - 12, h * 0.8], [w / 2, 0]];
      const shape = new THREE.Shape(pts.map(([a, b]) => new THREE.Vector2(a, b)));
      const g = new THREE.ExtrudeGeometry(shape, { depth: d, bevelEnabled: false });
      const m = shadowed(new THREE.Mesh(g, this.mats.rock), false, true);
      m.position.copy(P(x, y, 0));
      this.add(m);
    };
    const starPos = [];
    for (let i = 0; i < 140; i++) starPos.push((Math.random() - 0.5) * 1400, 260 + Math.random() * 500, -1350 - Math.random() * 100);
    const sg = new THREE.BufferGeometry();
    sg.setAttribute('position', new THREE.Float32BufferAttribute(starPos, 3));
    this.add(new THREE.Points(sg, new THREE.PointsMaterial({ color: new THREE.Color(3, 3, 3), size: 1.2, sizeAttenuation: false })));
    const moonShape = new THREE.Shape();
    moonShape.absarc(0, 0, 26, 0, Math.PI * 2, false);
    const bite = new THREE.Path();
    bite.absarc(11, 7, 23, 0, Math.PI * 2, true);
    moonShape.holes.push(bite);
    const moon = new THREE.Mesh(new THREE.ShapeGeometry(moonShape), new THREE.MeshBasicMaterial({ color: new THREE.Color(4, 4, 4) }));
    moon.position.copy(P(120, 1330, 520));
    this.add(moon);

    // Wagon of the first wanderer, top left beyond the arch.
    const wagon = new THREE.Group();
    const bed = shadowed(new THREE.Mesh(new THREE.BoxGeometry(40, 10, 20), this.mats.wood));
    bed.position.y = 14;
    const cover = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(12, 12, 38, 10, 1, false, 0, Math.PI), std(0xd0d0d0)));
    cover.rotation.z = Math.PI / 2;
    cover.rotation.y = Math.PI / 2;
    cover.position.y = 19;
    cover.rotation.set(0, 0, Math.PI / 2);
    cover.rotateX(-Math.PI / 2);
    wagon.add(bed, cover);
    for (const [wx, wz] of [[-14, 11], [14, 11], [-14, -11], [14, -11]]) {
      const wh = shadowed(new THREE.Mesh(new THREE.TorusGeometry(7, 1.5, 4, 10), this.mats.wood));
      wh.position.set(wx, 8, wz);
      wagon.add(wh);
    }
    wagon.position.copy(P(48, 975, 0));
    wagon.rotation.y = 0.5;
    this.add(wagon);

    // The great and spacious building on its cliff, top right; the right ramp ends at its door.
    const cliff = shadowed(new THREE.Mesh(new THREE.DodecahedronGeometry(1, 1), this.mats.rock));
    cliff.scale.set(70, 88, 60);
    cliff.position.copy(P(462, 1010, 0));
    this.add(cliff);
    // Tiers of lit windows, corner towers with spires and flags, battlements.
    this.buildingMat = std(0x8a8a8a, { map: this.mats.stone.map, emissiveMap: windowTexture(), emissive: 0xffe8b0, emissiveIntensity: 0.5 });
    const roof = std(0x5a5a5a, { flatShading: true });
    let h = 82;
    const tiers = [[80, 46, 50], [62, 36, 40], [46, 30, 30], [26, 22, 20]];
    tiers.forEach(([w, hh, d], i) => {
      const c = P(466, 1020, h + hh / 2);
      const tier = shadowed(new THREE.Mesh(new THREE.BoxGeometry(w, hh, d), this.buildingMat));
      tier.position.copy(c);
      this.add(tier);
      for (let k = -w / 2 + 3; k <= w / 2 - 3; k += 7) {
        const merlon = shadowed(new THREE.Mesh(new THREE.BoxGeometry(4, 5, 4), this.mats.stone));
        merlon.position.copy(c).add(new THREE.Vector3(k, hh / 2 + 2.5, d / 2 - 2));
        this.add(merlon);
      }
      if (i < 2)
        for (const sx of [-1, 1]) {
          const tw = shadowed(new THREE.Mesh(new THREE.CylinderGeometry(6, 6.5, hh + 16, 8), this.buildingMat));
          tw.position.copy(c).add(new THREE.Vector3(sx * (w / 2 + 2), 8, d / 2 - 4));
          const spire = shadowed(new THREE.Mesh(new THREE.ConeGeometry(7.5, 16, 8), roof));
          spire.position.copy(tw.position).add(new THREE.Vector3(0, (hh + 16) / 2 + 8, 0));
          const pole = new THREE.Mesh(new THREE.CylinderGeometry(0.6, 0.6, 12, 4), this.mats.dark);
          pole.position.copy(spire.position).add(new THREE.Vector3(0, 13, 0));
          const flag = new THREE.Mesh(new THREE.BoxGeometry(8, 4, 0.6), glowMat(0.3, 0xffe8b0));
          flag.position.copy(pole.position).add(new THREE.Vector3(4, 4, 0));
          this.add(tw); this.add(spire); this.add(pole); this.add(flag);
        }
      h += hh;
    });
    this.buildingLight = this.pointLight(450, 975, 140, 0.15, 2, 0xffe8b0);
  }

  buildBalls() {
    this.ballGeo = new THREE.SphereGeometry(T.BALL_R, 20, 14);
    this.ballMat = std(0xffffff, { metalness: 0.6, roughness: 0.2, envMap: this.env, envMapIntensity: 1.2, emissive: 0xffffff, emissiveIntensity: 0.45 });
    this.ballShadowMat = new THREE.MeshBasicMaterial({ colorWrite: false, depthWrite: false });
    this.ballMeshes = [];
  }

  update(dt, phys, game) {
    this.t += dt;
    const t = this.t;
    const f = game.flash;
    const blink = (rate) => (Math.sin(t * rate) > 0 ? 1 : 0);

    // Balls.
    this.ballSprites ??= [];
    while (this.ballMeshes.length < phys.balls.length) {
      const m = new THREE.Mesh(this.ballGeo, this.ballShadowMat);
      m.castShadow = true;
      this.add(m);
      this.ballMeshes.push(m);
      const sp = this.sprites.add(drawBall(8, this.ramp), 'centre');
      sp.sizer = (perPx) => this.ballCanvas(perPx);
      sp.trail = [0, 1, 2, 3].map((k) => {
        const tr = this.sprites.add(this.trailCanvas(k), 'centre');
        tr.sizer = () => this.trailCanvas(k);
        return tr;
      });
      sp.hist = [];
      this.ballSprites.push(sp);
    }
    this.ballMeshes.forEach((m, i) => {
      const b = phys.balls[i];
      const sp = this.ballSprites[i];
      m.visible = sp.mesh.visible = !!b;
      if (!b) { sp.trail.forEach((tr) => (tr.mesh.visible = false)); sp.hist.length = 0; return; }
      const sink = b.held ? -8 : 0;
      m.position.copy(P(b.x, b.y, (b.z || 0) + T.BALL_R + sink));
      sp.pos.copy(m.position).multiplyScalar(S);
      // Comet trail: where the ball was 2, 4, 6 and 8 frames ago, only when it's fast.
      sp.hist.unshift(sp.pos.clone());
      sp.hist.length = Math.min(sp.hist.length, 9);
      const fast = !b.held && Math.hypot(b.vx, b.vy) > 1400;
      sp.trail.forEach((tr, k) => {
        const h = sp.hist[(k + 1) * 2];
        tr.mesh.visible = fast && !!h;
        if (h) tr.pos.copy(h);
      });
    });

    phys.flippers.forEach((pf, i) => {
      const fl = this.flippers[i];
      fl.rotation.y = pf.angle;
      fl.mat.emissiveIntensity = (f.flip?.[fl.side] ?? 0) > 0 ? 0.9 : 0;
    });
    const pull = phys.plungerCharge * 28;
    this.plunger.g.position.copy(P(T.plunger.x, phys.plungerSeg.a[1] - 3, 13));
    this.plunger.spring.scale.z = 1 - pull / 70;

    this.bumpers.forEach((b, i) => {
      const k = f.bumper[i] > 0 ? 1 : 0;
      b.mat.emissiveIntensity = 0.22 + k * 5 + 0.06 * Math.sin(t * 2 + i);
      b.light.intensity = 0.05 + k * 0.5;
      b.crystal.rotation.y += dt * (0.6 + k * 8);
      b.ring.position.y = 14 - k * 3;
    });
    for (const side of ['L', 'R']) this.slingBands[side].material.emissiveIntensity = f.sling[side] > 0 ? 4 : 0.05;

    for (const [id, d] of this.drops) {
      const up = phys.drops.get(id).active;
      const target = up ? 13 : -16;
      d.h += (target - d.h) * Math.min(1, dt * (up ? 10 : 25));
      d.m.position.y = d.h;
    }

    this.stations.forEach((s, i) => {
      const lit = game.litStation === i && game.state === 'play';
      const gone = game.stationGone[i];
      // The lit wanderer fades in; a found one flickers away.
      const want = lit && gone === 0 ? 1 : 0;
      s.appear += (want - s.appear) * Math.min(1, dt * 3);
      let vis = s.appear;
      if (gone > 0) vis = Math.random() < gone / 1.2 ? 1 : 0;
      s.fig.visible = false;
      if (s.sprite) s.sprite.mesh.visible = game.state !== 'play' || vis > 0.5;
      s.light.intensity = (lit ? 0.9 + 0.15 * Math.sin(t * 3) : 0.03) + (gone > 0 ? 2 * gone : 0);
      s.lamp.material.emissiveIntensity = lit ? 2.6 + 0.4 * Math.sin(t * 9 + i) : 0.08;
      s.tgt.material.emissiveIntensity = lit ? 0.3 + 1.6 * blink(7) : 0.05;
      const goal = game.litShots?.has('station' + i);
      for (const m of this.inserts['station' + i]) m.material.emissiveIntensity = goal ? 3.5 * blink(16) : lit ? 3 * blink(7) : 0.05;
    });

    const mb = game.multiball;
    for (const id of ['rod', 'building']) {
      const lit = mb ? blink(9) : 0;
      this.rampMats[id].emissiveIntensity = f.ramp[id] > 0 ? 3 * blink(30) : 0.05 + lit * 2;
      const goal = game.litShots?.has(id);
      this.inserts[id].forEach((m, k) => (m.material.emissiveIntensity = goal ? 3.5 * blink(16) : mb ? 3 * blink(9) : (Math.floor(t * 4) % 3 === k ? 1.2 : 0.05)));
    }
    this.inserts.kickback.forEach((m) => (m.material.emissiveIntensity = game.kickback ? 1.2 + blink(5) * 1.5 : 0.05));
    const orbitGoal = game.litShots?.has('orbit');
    T.topLanes.forEach((_, i) => { for (const m of this.inserts['lane' + i]) m.material.emissiveIntensity = game.lanes?.[i] ? 2.6 : 0.05; });
    this.inserts.orbit.forEach((m, k) => (m.material.emissiveIntensity = orbitGoal ? 3.5 * blink(16) : Math.floor(t * 4 + 1) % 3 === k ? 1.2 : 0.05));
    const treeLit = game.modeReady && !game.mode && game.state === 'play';
    this.inserts.scoop.forEach((m, k) => (m.material.emissiveIntensity = f.scoop > 0 ? 3 * blink(20) : treeLit ? 3.5 * blink(10) : (Math.floor(t * 3) % 2 === k ? 1.2 : 0.05)));
    this.fruitMat.emissiveIntensity = 1.3 + Math.sin(t * 1.5) * 0.4 + (f.scoop > 0 ? 4 * blink(20) : 0);
    this.treeLight.intensity = 0.7 + (f.scoop > 0 ? 2 : 0);
    this.buildingMat.emissiveIntensity = f.ramp.building > 0 ? 2.5 * blink(25) : 0.5;

    this.barges.forEach((b, i) => {
      const lit = game.stones[i];
      b.mat.emissiveIntensity = f.stones > 0 ? 4 * blink(18) : lit ? 3.2 : 0.05;
      b.stone.rotation.y += dt * (lit ? 2 : 0.3);
      b.g.position.y = 18 + Math.sin(t * 1.3 + i) * 1.5;
    });
    this.lanternLights.forEach((l, i) => (l.intensity = 1.3 + Math.sin(t * 9 + i * 3) * 0.08));

    // Light show for the big moments: a bright band sweeps up the playfield
    // through every insert, with the bumpers and barges strobing.
    if (game.show > 0) {
      this.showInserts ??= Object.values(this.inserts).flat();
      const band = ((t * 1400) % 1500) - 200;
      for (const m of this.showInserts) {
        const d = Math.abs(this.tableY(m) - band);
        m.material.emissiveIntensity = d < 90 ? 4 : m.material.emissiveIntensity * 0.3;
      }
      const strobe = blink(24);
      this.bumpers.forEach((b) => (b.mat.emissiveIntensity = 0.5 + strobe * 4));
      this.barges.forEach((b) => (b.mat.emissiveIntensity = strobe ? 4 : 0.3));
    }
  }

  tableY(m) {
    return m.userData.ty ??= -m.position.z;
  }
}

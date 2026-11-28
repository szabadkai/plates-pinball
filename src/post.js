// Post pass: HDR scene + depth + normals -> outlined, posterised pixel-art image
// (flat tone bands from a small palette ramp). The old ordered dither stays as
// an alternative palette mode.
import * as THREE from 'three';
import { familyTexture } from './colors.js';

export const PALETTES = [
  { name: 'gold', mode: 'bands', ramp: ['#0b0805', '#3a2914', '#60441c', '#a07430', '#dcaa4c', '#fff0b0'] },
  // Colour: each material family its own ramp (src/colors.js); the ramp here is for the
  // sprites, display and plates.
  { name: 'colour', mode: 'colour', ramp: ['#0b0805', '#3a2914', '#60441c', '#a07430', '#dcaa4c', '#fff0b0'] },
  { name: 'bone', mode: 'bands', ramp: ['#0a0a0c', '#2e2e32', '#4c4b4c', '#807d78', '#bdb8ad', '#f4f0e6'] },
  { name: 'gold dither', mode: 'dither', ramp: ['#0d0905', '#0d0905', '#0d0905', '#f2c45a', '#f2c45a', '#f2c45a'] },
];
for (const p of PALETTES) { p.dark = p.ramp[0]; p.light = p.ramp[4]; }

export function makePost() {
  const mat = new THREE.ShaderMaterial({
    uniforms: {
      tColor: { value: null },
      tDepth: { value: null },
      tNormal: { value: null },
      res: { value: new THREE.Vector2(1, 1) },
      near: { value: 0.1 },
      far: { value: 100 },
      ramp: { value: Array.from({ length: 6 }, () => new THREE.Color()) },
      dither: { value: 0 },
      colour: { value: 0 },
      famRamp: { value: familyTexture() },
      exposure: { value: 2.3 },
      raw: { value: 0 },
    },
    vertexShader: /* glsl */ `
      varying vec2 vUv;
      void main() { vUv = uv; gl_Position = vec4(position.xy, 0.0, 1.0); }
    `,
    fragmentShader: /* glsl */ `
      uniform sampler2D tColor, tDepth, tNormal, famRamp;
      uniform vec2 res;
      uniform float near, far, exposure, raw, dither, colour;
      uniform vec3 ramp[6];
      varying vec2 vUv;

      float bayer2(vec2 a) { a = floor(a); return fract(dot(a, vec2(0.5, a.y * 0.75))); }
      float bayer4(vec2 a) { return bayer2(0.5 * a) * 0.25 + bayer2(a); }
      float bayer8(vec2 a) { return bayer4(0.5 * a) * 0.25 + bayer2(a); }

      float linDepth(vec2 uv) {
        float z = texture2D(tDepth, uv).x * 2.0 - 1.0;
        return (2.0 * near * far) / (far + near - z * (far - near));
      }
      float lum(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
      vec3 rampAt(int i) {
        if (i <= 0) return ramp[0];
        if (i == 1) return ramp[1];
        if (i == 2) return ramp[2];
        if (i == 3) return ramp[3];
        if (i == 4) return ramp[4];
        return ramp[5];
      }

      void main() {
        vec2 px = 1.0 / res;
        vec4 c4 = texture2D(tColor, vUv);
        if (c4.a < 0.5) { gl_FragColor = vec4(c4.rgb, 1.0); return; } // pixel sprite
        vec3 col = c4.rgb * exposure;
        float l = lum(col);

        // Glow: bright HDR pixels spill a stepped halo.
        float glow = 0.0;
        for (int i = 0; i < 16; i++) {
          float a = float(i) * 2.39996;
          float r = 2.0 + float(i) * 0.6;
          vec2 o = vec2(cos(a), sin(a)) * r * px;
          glow += max(lum(texture2D(tColor, vUv + o).rgb * exposure) - 1.3, 0.0) / (1.0 + r * 0.35);
        }
        glow *= 0.035;

        float t = l / (1.0 + l * 0.55);
        t = pow(t, 0.85) * 1.15 - 0.06 + glow;

        // Edges: depth silhouettes get the darkest tone, upward creases one tone up.
        float d = linDepth(vUv);
        float dl = linDepth(vUv - vec2(px.x, 0.0)), dr = linDepth(vUv + vec2(px.x, 0.0));
        float du = linDepth(vUv + vec2(0.0, px.y)), dd = linDepth(vUv - vec2(0.0, px.y));
        float dEdge = max(max(dl, dr), max(du, dd)) - d;
        bool sil = dEdge > d * 0.012 && d < far * 0.9;
        vec3 n = texture2D(tNormal, vUv).xyz * 2.0 - 1.0;
        vec3 nu = texture2D(tNormal, vUv + vec2(0.0, px.y)).xyz * 2.0 - 1.0;
        vec3 nl = texture2D(tNormal, vUv - vec2(px.x, 0.0)).xyz * 2.0 - 1.0;
        float crease = max(1.0 - dot(n, nu), 1.0 - dot(n, nl));
        bool rim = crease > 0.35 && !sil && n.y > -0.2;
        // Contact shadow: pixels hemmed in by nearer geometry (wall bases, corners).
        float occ = 0.0;
        for (int i = 0; i < 8; i++) {
          float a = float(i) * 0.7854;
          float dn = linDepth(vUv + vec2(cos(a), sin(a)) * px * 2.0);
          occ += step(d * 0.004, d - dn);
        }

        vec3 outc;
        if (dither > 0.5) {
          if (rim) t += 0.28;
          outc = t > bayer8(gl_FragCoord.xy) ? ramp[4] : ramp[0];
        } else {
          int level = int(clamp(t, 0.0, 0.999) * 6.0);
          if (rim) level = max(level + 1, 2);
          else if (occ >= 3.0) level = max(level - 1, 0);
          outc = rampAt(level);
        }
        if (sil) outc = ramp[0];
        if (colour > 0.5 && dither < 0.5) {
          // The normal pass carries the material family in alpha (main.js famMat).
          float fam = floor(texture2D(tNormal, vUv).a * 31.0 + 0.5);
          int level = sil ? 0 : int(clamp(t, 0.0, 0.999) * 6.0);
          if (!sil) { if (rim) level = max(level + 1, 2); else if (occ >= 3.0) level = max(level - 1, 0); }
          outc = texture2D(famRamp, vec2((float(level) + 0.5) / 6.0, (fam + 0.5) / 32.0)).rgb;
        }
        if (raw > 0.5) outc = vec3(clamp(t, 0.0, 1.0)) * (sil ? 0.3 : 1.0);
        gl_FragColor = vec4(outc, 1.0);
      }
    `,
    depthTest: false,
    depthWrite: false,
  });
  const quad = new THREE.Mesh(new THREE.PlaneGeometry(2, 2), mat);
  quad.frustumCulled = false;
  const scene = new THREE.Scene();
  scene.add(quad);
  const cam = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1);
  return {
    mat,
    setPalette(p) {
      p.ramp.forEach((hex, i) => mat.uniforms.ramp.value[i].setStyle(hex, THREE.LinearSRGBColorSpace));
      mat.uniforms.dither.value = p.mode === 'dither' ? 1 : 0;
      mat.uniforms.colour.value = p.mode === 'colour' ? 1 : 0;
    },
    render(renderer) {
      renderer.setRenderTarget(null);
      renderer.render(scene, cam);
    },
  };
}

#include "render.h"
#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <cstdlib>
#include <map>
#include <tuple>
#include <algorithm>

// Lit geometry, specialised per material kind with #defines (MAP, EMAP, FLAT, ENV,
// UNLIT, DOUBLE); material values arrive as uniforms, one draw per material.
static const char *VS_MAIN = R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec2 aUv;
uniform mat4 uModel, uView, uProj, uShadowM;
uniform mat3 uNormalM;
uniform vec4 uMapM, uEmM;
uniform vec4 uMapT; // map offset xy, emissive map offset zw
out vec3 vViewPos;
out vec3 vNormal;
out vec4 vUv; // map uv, emissive map uv
out vec4 vShadow;
void main() {
  vec4 wp = uModel * vec4(aPos, 1.0);
  vec4 vp = uView * wp;
  vViewPos = vp.xyz;
  vNormal = uNormalM * aNrm;
  vUv = vec4(uMapM.x * aUv.x + uMapM.z * aUv.y + uMapT.x, uMapM.y * aUv.x + uMapM.w * aUv.y + uMapT.y,
             uEmM.x * aUv.x + uEmM.z * aUv.y + uMapT.z, uEmM.y * aUv.x + uEmM.w * aUv.y + uMapT.w);
  vShadow = uShadowM * wp;
  gl_Position = uProj * vp;
}
)";

static const char *FS_MAIN = R"(
#ifdef LOWP
precision mediump float;
#endif
in highp vec3 vViewPos;
in vec3 vNormal;
in highp vec4 vUv;
in highp vec4 vShadow;
uniform sampler2D uMap, uEmap, uEnvR, uEnvI;
uniform highp sampler2DShadow uShadow, uShadowDyn;
uniform highp vec4 uShadowTexel; // static map texel xy, moving map texel zw
uniform highp float uShadowBias;
uniform float uRecv, uEnvIntensity;
uniform mat3 uViewInv;
uniform vec3 uColor, uEmissive;
uniform float uRough, uMetal;
uniform vec3 uHemiSky, uHemiGround, uHemiUp;
uniform vec3 uDirDir[2];
uniform vec3 uDirColor[2];
uniform highp vec3 uPtPos[16];
uniform vec3 uPtColor[16];
uniform vec2 uPtParam[16];
uniform int uNumPt;
uniform float uEncode;
uniform int uKnob;
uniform float uSpecK;
layout(location=0) out vec4 oColor;
layout(location=1) out vec4 oNormal;
const float PI = 3.141592653589793;
float pow2(float x) { return x * x; }
float taps(highp sampler2DShadow m, highp vec3 c, highp vec2 t) {
  return (texture(m, c) + texture(m, vec3(c.xy + vec2(-t.x, -t.y), c.z)) + texture(m, vec3(c.xy + vec2(t.x, -t.y), c.z))
        + texture(m, vec3(c.xy + vec2(-t.x, t.y), c.z)) + texture(m, vec3(c.xy + vec2(t.x, t.y), c.z))) / 5.0;
}
float shadowAt() {
  highp vec3 c = vShadow.xyz / vShadow.w;
  c.z += uShadowBias;
  if (c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0 || c.z > 1.0) return 1.0;
#ifdef DYN5
  return taps(uShadow, c, uShadowTexel.xy) * taps(uShadowDyn, c, uShadowTexel.zw);
#else
  return taps(uShadow, c, uShadowTexel.xy) * texture(uShadowDyn, c);
#endif
}
vec3 envAt(sampler2D e, vec3 d) {
  vec2 uv = vec2(atan(d.x, d.z) / (2.0 * PI) + 0.5, asin(clamp(d.y, -1.0, 1.0)) / PI + 0.5);
  return textureLod(e, uv, 0.0).rgb;
}
vec3 F_Schlick(vec3 f0, float f90, float dotVH) {
  float fr = exp2((-5.55473 * dotVH - 6.98316) * dotVH);
  return f0 * (1.0 - fr) + f90 * fr;
}
float V_GGX(float a, float nl, float nv) {
  float a2 = pow2(a);
  float gv = nl * sqrt(a2 + (1.0 - a2) * pow2(nv));
  float gl = nv * sqrt(a2 + (1.0 - a2) * pow2(nl));
  return 0.5 / max(gv + gl, 1e-6);
}
float D_GGX(float a, float nh) {
  float d = pow2(nh) * (pow2(a) - 1.0) + 1.0;
  return (1.0 / PI) * pow2(a / d); // a^2 / d^2, kept in range for half floats
}
vec3 BRDF_GGX(vec3 L, vec3 V, vec3 N, vec3 f0, float rough) {
  float alpha = pow2(rough);
  vec3 H = normalize(L + V);
  float nl = clamp(dot(N, L), 0.0, 1.0), nv = clamp(dot(N, V), 0.0, 1.0);
  float nh = clamp(dot(N, H), 0.0, 1.0), vh = clamp(dot(V, H), 0.0, 1.0);
  return F_Schlick(f0, 1.0, vh) * (V_GGX(alpha, nl, nv) * D_GGX(alpha, nh));
}
vec2 DFGApprox(vec3 N, vec3 V, float rough) {
  float nv = clamp(dot(N, V), 0.0, 1.0);
  const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
  const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
  vec4 r = rough * c0 + c1;
  float a004 = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
  return vec2(-1.04, 1.04) * a004 + r.zw;
}
void main() {
  vec3 albedo = uColor;
#ifdef MAP
  albedo *= texture(uMap, vUv.xy).rgb;
#endif
  vec3 emissive = uEmissive;
#ifdef EMAP
  emissive *= texture(uEmap, vUv.zw).rgb;
#endif
  vec3 smoothN = normalize(vNormal);
#ifdef DOUBLE
  if (!gl_FrontFacing) smoothN = -smoothN;
#endif
  oNormal = vec4(smoothN * 0.5 + 0.5, 0.0);
#ifdef FLAT
  vec3 N = normalize(cross(dFdx(vViewPos), dFdy(vViewPos)) * 64.0);
#else
  vec3 N = smoothN;
#endif
#ifdef UNLIT
  vec3 col = albedo;
#else
  vec3 col;
  if ((uKnob & 8) != 0) col = albedo + emissive;
  else {
    vec3 V = normalize(-vViewPos);
    vec3 dxy = max(abs(dFdx(N)), abs(dFdy(N)));
    float geoR = max(max(dxy.x, dxy.y), dxy.z);
    float rough = min(max(uRough, 0.0525) + geoR, 1.0);
    vec3 diff = albedo * (1.0 - uMetal);
    vec3 f0 = mix(vec3(0.04), albedo, uMetal);
    vec3 dd = vec3(0.0), ds = vec3(0.0), id = vec3(0.0), is = vec3(0.0);
    for (int i = 0; i < 2; i++) {
      vec3 L = uDirDir[i];
      float nl = dot(N, L);
      if (nl <= 0.0) continue; // lit from behind: no light, no shadow lookup
      vec3 c = uDirColor[i];
      if (i == 0 && uRecv > 0.5 && (uKnob & 2) == 0) c *= shadowAt();
      vec3 irr = min(nl, 1.0) * c;
#if defined(NOSPEC) && defined(NODIRSPEC)
      ds += irr * uSpecK;
#else
      ds += irr * BRDF_GGX(L, V, N, f0, rough);
#endif
      dd += irr * diff / PI;
    }
    for (int i = 0; i < 16; i++) {
      if (i >= uNumPt) break;
      highp vec3 lv = uPtPos[i] - vViewPos;
      highp float d2 = dot(lv, lv);
      highp float c2 = uPtParam[i].x; // cutoff distance squared
      if (d2 >= c2) continue;
      vec3 L = lv * inversesqrt(d2);
      float nl = dot(N, L);
      if (nl <= 0.0) continue;
      float att = 1.0 / max(d2, 0.01) * pow2(clamp(1.0 - pow2(d2 / c2), 0.0, 1.0)); // three's decay 2
      vec3 irr = min(nl, 1.0) * uPtColor[i] * att;
#ifdef NOSPEC
      ds += irr * uSpecK; // rough surfaces: GGX's broad lobe averaged to a constant
#else
      ds += irr * BRDF_GGX(L, V, N, f0, rough);
#endif
      dd += irr * diff / PI;
    }
    id += mix(uHemiGround, uHemiSky, 0.5 * dot(N, uHemiUp) + 0.5) * diff / PI;
#ifdef ENV
    vec3 R = reflect(-V, N);
    R = normalize(mix(R, N, pow2(pow2(rough))));
    vec3 rad = envAt(uEnvR, uViewInv * R) * uEnvIntensity;
    vec3 ibl = PI * envAt(uEnvI, uViewInv * N) * uEnvIntensity;
    vec2 fab = DFGApprox(N, V, rough);
    vec3 FssEss = f0 * fab.x + fab.y;
    float Ems = 1.0 - (fab.x + fab.y);
    vec3 Favg = f0 + (1.0 - f0) * 0.047619;
    vec3 Fms = FssEss * Favg / (1.0 - Ems * Favg);
    vec3 multi = Fms * Ems;
    vec3 cosIrr = ibl / PI;
    vec3 tot = FssEss + multi;
    is += rad * FssEss + multi * cosIrr;
    id += diff * (1.0 - max(max(tot.r, tot.g), tot.b)) * cosIrr;
#endif
    col = dd + id + ds + is + emissive;
  }
#endif
  oColor = vec4(uEncode > 0.5 ? sqrt(max(col, vec3(0.0)) / 8.0) : col, 1.0);
  oNormal.a = glowSource(col);
}
)";

static const char *VS_DEPTH = R"(
layout(location=0) in vec3 aPos;
uniform mat4 uMVP;
void main() { gl_Position = uMVP * vec4(aPos, 1.0); }
)";
static const char *FS_DEPTH = R"(
void main() {}
)";

static const char *VS_STARS = R"(
layout(location=0) in vec3 aPos;
uniform mat4 uVP;
uniform float uSize;
void main() { gl_Position = uVP * vec4(aPos, 1.0); gl_PointSize = uSize; }
)";
static const char *FS_STARS = R"(
uniform vec3 uColor;
uniform float uEncode;
layout(location=0) out vec4 oColor;
layout(location=1) out vec4 oNormal;
void main() { oColor = vec4(uEncode > 0.5 ? sqrt(uColor / 8.0) : uColor, 1.0); oNormal = vec4(0.5, 0.5, 0.5, glowSource(uColor)); }
)";

static const char *VS_QUAD = R"(
layout(location=0) in vec2 aPos;
uniform vec4 uRect;
uniform float uZ;
uniform float uFlip;
out vec2 vUv;
void main() {
  vUv = vec2(aPos.x, uFlip > 0.5 ? 1.0 - aPos.y : aPos.y);
  gl_Position = vec4(mix(uRect.xy, uRect.zw, aPos), uZ, 1.0);
}
)";
static const char *FS_SPRITE = R"(
in vec2 vUv;
uniform sampler2D uTex;
layout(location=0) out vec4 oColor;
layout(location=1) out vec4 oNormal; // only its alpha (glow source) is written
void main() {
  vec4 t = texture(uTex, vUv);
  if (t.a < 0.5) discard;
  oColor = vec4(t.rgb, 0.0);
  oNormal = vec4(0.0, 0.0, 0.0, glowSource(t.rgb));
}
)";
static const char *FS_BLIT = R"(
in vec2 vUv;
uniform sampler2D uTex;
layout(location=0) out vec4 oColor;
void main() { oColor = vec4(texture(uTex, vUv).rgb, 1.0); }
)";

// Glow halo from the bright pixels (glow source in the normal target's alpha), at
// half resolution; the post pass reads it back filtered. Stored /4 in RGBA8.
static const char *FS_GLOW = R"(
in vec2 vUv;
uniform sampler2D tNormal;
uniform vec2 res; // full resolution
layout(location=0) out vec4 oColor;
void main() {
  vec2 px = 1.0 / res;
  float glow = 0.0;
  for (int i = 0; i < 16; i++) {
    float a = float(i) * 2.39996;
    float r = 2.0 + float(i) * 0.6;
    vec2 o = vec2(cos(a), sin(a)) * r * px;
    glow += texture(tNormal, vUv + o).a * GLOW_RANGE / (1.0 + r * 0.35);
  }
  oColor = vec4(glow * 0.035 / 4.0, 0.0, 0.0, 1.0);
}
)";

// The dot-matrix display: 128x32 brightness levels as round dots in a thin frame.
static const char *FS_DMD = R"(
uniform sampler2D uTex;
uniform vec4 uRectPx; // x, y (bottom-left), w, h in framebuffer pixels
uniform float uPitch, uBorder;
uniform vec3 uColor;
layout(location=0) out vec4 oColor;
void main() {
  vec2 p = gl_FragCoord.xy - uRectPx.xy;
  vec2 q = vec2(p.x, uRectPx.w - p.y); // from the top-left
  float lw = uBorder / 3.0;
  vec2 e = min(q, uRectPx.zw - q);
  float edge = min(e.x, e.y);
  if (edge < uBorder) {
    oColor = vec4(edge >= lw * 0.5 && edge < lw * 1.5 ? uColor * 0.6 : vec3(0.0), 1.0);
    return;
  }
  vec2 d = (q - uBorder) / uPitch;
  vec2 cell = floor(d);
  float lv = texelFetch(uTex, ivec2(cell), 0).r * 255.0;
  float k = lv > 2.5 ? 1.0 : lv > 1.5 ? 0.65 : lv > 0.5 ? 0.35 : 0.07;
  float r = length(fract(d) - 0.5) * uPitch;
  float cover = clamp(uPitch * 0.4 - r + 0.5, 0.0, 1.0);
  oColor = vec4(uColor * k * cover, 1.0);
}
)";

// src/post.js, with the colour target optionally sqrt-encoded (RGBA8 fallback).
static const char *FS_POST = R"(
in vec2 vUv;
uniform sampler2D tColor, tDepth, tNormal, tGlow;
uniform vec2 res;
uniform float near, far, exposure, raw, dither, uEncode;
uniform vec3 ramp[6];
layout(location=0) out vec4 oColor;
float bayer2(vec2 a) { a = floor(a); return fract(dot(a, vec2(0.5, a.y * 0.75))); }
float bayer4(vec2 a) { return bayer2(0.5 * a) * 0.25 + bayer2(a); }
float bayer8(vec2 a) { return bayer4(0.5 * a) * 0.25 + bayer2(a); }
float linDepth(vec2 uv) {
  float z = texture(tDepth, uv).x * 2.0 - 1.0;
  return (2.0 * near * far) / (far + near - z * (far - near));
}
float lum(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec4 colorAt(vec2 uv) {
  vec4 c = texture(tColor, uv);
  if (uEncode > 0.5 && c.a >= 0.5) c.rgb = c.rgb * c.rgb * 8.0;
  return c;
}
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
  vec4 c4 = colorAt(vUv);
  if (c4.a < 0.5) { oColor = vec4(c4.rgb, 1.0); return; }
  vec3 col = c4.rgb * exposure;
  float l = lum(col);
#ifdef HALF_GLOW
  float glow = texture(tGlow, vUv).r * 4.0;
#else
  float glow = 0.0;
  for (int i = 0; i < 16; i++) {
    float a = float(i) * 2.39996;
    float r = 2.0 + float(i) * 0.6;
    vec2 o = vec2(cos(a), sin(a)) * r * px;
    glow += texture(tNormal, vUv + o).a * GLOW_RANGE / (1.0 + r * 0.35);
  }
  glow *= 0.035;
#endif
  float t = l / (1.0 + l * 0.55);
  t = pow(t, 0.85) * 1.15 - 0.06 + glow;
  float d = linDepth(vUv);
  float dl = linDepth(vUv - vec2(px.x, 0.0)), dr = linDepth(vUv + vec2(px.x, 0.0));
  float du = linDepth(vUv + vec2(0.0, px.y)), dd = linDepth(vUv - vec2(0.0, px.y));
  float dEdge = max(max(dl, dr), max(du, dd)) - d;
  bool sil = dEdge > d * 0.012 && d < far * 0.9;
  vec3 n = texture(tNormal, vUv).xyz * 2.0 - 1.0;
  vec3 nu = texture(tNormal, vUv + vec2(0.0, px.y)).xyz * 2.0 - 1.0;
  vec3 nl = texture(tNormal, vUv - vec2(px.x, 0.0)).xyz * 2.0 - 1.0;
  float crease = max(1.0 - dot(n, nu), 1.0 - dot(n, nl));
  bool rim = crease > 0.35 && !sil && n.y > -0.2;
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
  if (raw > 0.5) outc = vec3(clamp(t, 0.0, 1.0)) * (sil ? 0.3 : 1.0);
  oColor = vec4(outc, 1.0);
}
)";

GLuint Renderer::compile(const char *vs, const char *fs, const char *name, const std::string &defines) {
  std::string head = (gles ? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2DShadow;\n"
                           : "#version 330 core\n") + defines +
                     "#define GLOW_RANGE 16.0\n"
                     "float glowSource(vec3 c) { return clamp((dot(c, vec3(0.2126, 0.7152, 0.0722)) * 2.3 - 1.3) / GLOW_RANGE, 0.0, 1.0); }\n";
  auto one = [&](GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    std::string full = head + src;
    const char *p = full.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[4096];
      glGetShaderInfoLog(s, sizeof log, nullptr, log);
      fprintf(stderr, "shader %s (%s): %s\n", name, type == GL_VERTEX_SHADER ? "vs" : "fs", log);
    }
    return s;
  };
  GLuint p = glCreateProgram();
  glAttachShader(p, one(GL_VERTEX_SHADER, vs));
  glAttachShader(p, one(GL_FRAGMENT_SHADER, fs));
  glLinkProgram(p);
  GLint ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[4096];
    glGetProgramInfoLog(p, sizeof log, nullptr, log);
    fprintf(stderr, "link %s: %s\n", name, log);
    return 0;
  }
  return p;
}

static GLuint makeTex(GLenum internal, int w, int h, GLenum fmt, GLenum type, const void *data, GLenum filter, GLenum wrap) {
  GLuint t;
  glGenTextures(1, &t);
  glBindTexture(GL_TEXTURE_2D, t);
  glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, fmt, type, data);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
  return t;
}

struct Vtx { float p[3], n[3], uv[2], mat[2]; };

bool Renderer::init(Scene &scene, int w, int h, int sw, int sh, bool isGles) {
  gles = isGles;
  iw = w; ih = h; shadowW = sw; shadowH = sh;
  fprintf(stderr, "GL: %s | %s | %s\n", glGetString(GL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION));
  progDepth = compile(VS_DEPTH, FS_DEPTH, "depth");
  progStars = compile(VS_STARS, FS_STARS, "stars");
  progSprite = compile(VS_QUAD, FS_SPRITE, "sprite");
  progPost = compile(VS_QUAD, FS_POST, "post", halfGlow ? "#define HALF_GLOW\n" : "");
  progGlow = compile(VS_QUAD, FS_GLOW, "glow");
  progBlit = compile(VS_QUAD, FS_BLIT, "blit");
  progDmd = compile(VS_QUAD, FS_DMD, "dmd");
  if (!progDepth || !progStars || !progSprite || !progPost || !progBlit || !progDmd) return false;
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);

  // Geometry: statics pre-transformed to world space, animated meshes in their node's space.
  std::vector<Vtx> verts;
  std::vector<uint32_t> castSingle, castDouble;
  std::vector<std::vector<uint32_t>> nCast(scene.nodes.size());
  std::map<std::tuple<int, int, int>, std::vector<uint32_t>> groups; // node, material, receive
  for (auto &m : scene.meshes) {
    uint32_t base = (uint32_t)verts.size();
    float nm[9];
    m.m.normal3(nm);
    size_t n = m.P.size() / 3;
    for (size_t i = 0; i < n; i++) {
      V3 p = m.m.point(V3(m.P[i * 3], m.P[i * 3 + 1], m.P[i * 3 + 2]));
      V3 q(m.N[i * 3], m.N[i * 3 + 1], m.N[i * 3 + 2]);
      V3 nn = V3(nm[0] * q.x + nm[3] * q.y + nm[6] * q.z, nm[1] * q.x + nm[4] * q.y + nm[7] * q.z, nm[2] * q.x + nm[5] * q.y + nm[8] * q.z).norm();
      Vtx v = {{(float)p.x, (float)p.y, (float)p.z}, {(float)nn.x, (float)nn.y, (float)nn.z}, {m.U[i * 2], m.U[i * 2 + 1]}, {(float)m.mat, (m.flags & 2) ? 1.f : 0.f}};
      verts.push_back(v);
    }
    bool cast = m.flags & 1, twoSided = scene.mats[m.mat].flags & 2;
    auto &g = groups[std::make_tuple(m.node, m.mat, (m.flags & 2) ? 1 : 0)];
    for (uint32_t ix : m.idx) {
      uint32_t k = base + ix;
      g.push_back(k);
      if (m.node < 0) { if (cast) (twoSided ? castDouble : castSingle).push_back(k); }
      else if (cast) nCast[m.node].push_back(k);
    }
  }
  std::vector<uint32_t> idx;
  auto addRange = [&](const std::vector<uint32_t> &v) { Range r; r.offset = idx.size() * 4; r.count = (GLsizei)v.size(); idx.insert(idx.end(), v.begin(), v.end()); return r; };
  stCastSingle = addRange(castSingle); stCastDouble = addRange(castDouble);
  for (size_t i = 0; i < scene.nodes.size(); i++) nodeCast.push_back(addRange(nCast[i]));
  for (auto &kv : groups) {
    Draw d;
    d.node = std::get<0>(kv.first); d.mat = std::get<1>(kv.first); d.recv = std::get<2>(kv.first);
    d.r = addRange(kv.second);
    const Material &m = scene.mats[d.mat];
    int key = (m.map >= 0 ? 1 : 0) | (m.emap >= 0 ? 2 : 0) | ((m.flags & 1) ? 4 : 0) | (m.envIntensity > 0 ? 8 : 0) | ((m.flags & 4) ? 16 : 0) | ((m.flags & 2) ? 32 : 0) |
              (m.roughness >= roughNoSpec ? 64 : 0);
    if (!variants.count(key)) {
      static const char *NAMES[] = {"MAP", "EMAP", "FLAT", "ENV", "UNLIT", "DOUBLE", "NOSPEC"};
      std::string defs = std::string(lowp ? "#define LOWP\n" : "") + (dyn5 ? "#define DYN5\n" : "") + (noDirSpec ? "#define NODIRSPEC\n" : "");
      for (int b = 0; b < 7; b++) if (key & (1 << b)) defs += std::string("#define ") + NAMES[b] + "\n";
      GLuint pr = compile(VS_MAIN, FS_MAIN, ("main " + defs).c_str(), defs);
      if (!pr) return false;
      variants[key] = pr;
    }
    d.prog = variants[key];
    draws.push_back(d);
  }
  std::stable_sort(draws.begin(), draws.end(), [](const Draw &a, const Draw &b) { return a.prog < b.prog; });
  fprintf(stderr, "draws: %zu in %zu shader variants\n", draws.size(), variants.size());
  fprintf(stderr, "geometry: %zu vertices, %zu indices\n", verts.size(), idx.size());

  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vtx), verts.data(), GL_STATIC_DRAW);
  glGenBuffers(1, &ibo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW);
  for (int a = 0; a < 3; a++) glEnableVertexAttribArray(a);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)offsetof(Vtx, p));
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)offsetof(Vtx, n));
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)offsetof(Vtx, uv));

  // Ball shadow casters: SphereGeometry(BALL_R, 20, 14) in world units.
  {
    std::vector<float> p;
    std::vector<uint32_t> ix;
    const int ws = 20, hs = 14;
    double r = BALL_R * 0.01;
    for (int y = 0; y <= hs; y++)
      for (int x = 0; x <= ws; x++) {
        double u = (double)x / ws * 2 * M_PI, v = (double)y / hs * M_PI;
        p.push_back((float)(-r * std::cos(u) * std::sin(v)));
        p.push_back((float)(r * std::cos(v)));
        p.push_back((float)(r * std::sin(u) * std::sin(v)));
      }
    for (int y = 0; y < hs; y++)
      for (int x = 0; x < ws; x++) {
        uint32_t a = y * (ws + 1) + x + 1, b = y * (ws + 1) + x, c = (y + 1) * (ws + 1) + x, d = (y + 1) * (ws + 1) + x + 1;
        ix.insert(ix.end(), {a, b, d, b, c, d});
      }
    ballCount = (int)ix.size();
    glGenVertexArrays(1, &ballVao);
    glBindVertexArray(ballVao);
    glGenBuffers(1, &ballVbo);
    glBindBuffer(GL_ARRAY_BUFFER, ballVbo);
    glBufferData(GL_ARRAY_BUFFER, p.size() * 4, p.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &ballIbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ballIbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, ix.size() * 4, ix.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
  }
  {
    starCount = (int)scene.stars.size() / 3;
    glGenVertexArrays(1, &starVao);
    glBindVertexArray(starVao);
    glGenBuffers(1, &starVbo);
    glBindBuffer(GL_ARRAY_BUFFER, starVbo);
    glBufferData(GL_ARRAY_BUFFER, scene.stars.size() * 4, scene.stars.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
  }
  {
    float q[] = {0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 0, 1};
    glGenVertexArrays(1, &quadVao);
    glBindVertexArray(quadVao);
    glGenBuffers(1, &quadVbo);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
  }
  glBindVertexArray(0);

  // Material textures (three's CanvasTexture flips rows: row 0 is the bottom).
  for (size_t i = 0; i < scene.textures.size() && i < 4; i++) {
    const Texture &t = scene.textures[i];
    std::vector<uint8_t> flip(t.rgba.size());
    for (int y = 0; y < t.h; y++) memcpy(&flip[(size_t)y * t.w * 4], &t.rgba[(size_t)(t.h - 1 - y) * t.w * 4], (size_t)t.w * 4);
    texs[i] = makeTex(GL_SRGB8_ALPHA8, t.w, t.h, GL_RGBA, GL_UNSIGNED_BYTE, flip.data(), GL_NEAREST, t.repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
  }
  // Environment lookups; the roughness-1 level is the irradiance.
  for (size_t i = 0; i < scene.env.size() && i < 3; i++) {
    std::vector<float> rgba((size_t)scene.envW * scene.envH * 4);
    for (int k = 0; k < scene.envW * scene.envH; k++) {
      for (int c = 0; c < 3; c++) rgba[k * 4 + c] = scene.env[i].rgb[k * 3 + c];
      rgba[k * 4 + 3] = 1;
    }
    envTex[i] = makeTex(GL_RGBA16F, scene.envW, scene.envH, GL_RGBA, GL_FLOAT, rgba.data(), GL_LINEAR, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    if (scene.env[i].rough >= 0.999f) irrLevel = (int)i;
  }
  for (size_t m = 0; m < scene.mats.size() && m < 64; m++) {
    envLevelOf[m] = -1;
    if (scene.mats[m].envIntensity <= 0) continue;
    float best = 1e9f;
    for (size_t i = 0; i < scene.env.size(); i++) {
      float d = std::fabs(scene.env[i].rough - scene.mats[m].roughness);
      if ((int)i != irrLevel && d < best) { best = d; envLevelOf[m] = (int)i; }
    }
  }

  // Shadow map.
  shadowTex = makeTex(GL_DEPTH_COMPONENT24, shadowW, shadowH, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  dynW = std::max(64, shadowW / dynDiv); dynH = std::max(64, shadowH / dynDiv);
  shadowDynTex = makeTex(GL_DEPTH_COMPONENT24, dynW, dynH, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  GLenum none = GL_NONE;
  for (int k = 0; k < 2; k++) {
    GLuint &fbo = k ? shadowDynFbo : shadowFbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, k ? shadowDynTex : shadowTex, 0);
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "shadow fbo incomplete\n");
  }

  // Scene targets: HDR colour when the driver can render half floats, else sqrt-encoded RGBA8.
  depthTex = makeTex(GL_DEPTH_COMPONENT24, iw, ih, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr, GL_NEAREST, GL_CLAMP_TO_EDGE);
  normalTex = makeTex(GL_RGBA8, iw, ih, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_NEAREST, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &sceneFbo);
  bool tryHdr = !gles || glHasExtension("GL_EXT_color_buffer_half_float") || glHasExtension("GL_EXT_color_buffer_float");
  if (getenv("PIN_NO_HDR")) tryHdr = false;
  for (int attempt = 0; attempt < 2; attempt++) {
    hdr = tryHdr && attempt == 0;
    if (colorTex) glDeleteTextures(1, &colorTex);
    colorTex = hdr ? makeTex(GL_RGBA16F, iw, ih, GL_RGBA, GL_HALF_FLOAT, nullptr, GL_NEAREST, GL_CLAMP_TO_EDGE)
                   : makeTex(GL_RGBA8, iw, ih, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_NEAREST, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, normalTex, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTex, 0);
    GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, bufs);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) break;
    if (!hdr) { fprintf(stderr, "scene fbo incomplete\n"); return false; }
  }
  fprintf(stderr, "scene target: %s %dx%d, shadow %dx%d\n", hdr ? "RGBA16F" : "RGBA8 (encoded)", iw, ih, shadowW, shadowH);
  glowTex = makeTex(GL_RGBA8, iw / 2, ih / 2, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &glowFbo);
  glBindFramebuffer(GL_FRAMEBUFFER, glowFbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, glowTex, 0);
  postTex = makeTex(GL_RGBA8, iw, ih, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_NEAREST, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &postFbo);
  glBindFramebuffer(GL_FRAMEBUFFER, postFbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, postTex, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  GLenum err = glGetError();
  if (err != GL_NO_ERROR) fprintf(stderr, "GL error after init: 0x%x\n", err);
  return true;
}

GLuint Renderer::spriteTexture(Scene &scene, const std::string &key) {
  if (spriteVersion != scene.imageVersion) {
    for (auto &kv : spriteTex) glDeleteTextures(1, &kv.second);
    spriteTex.clear();
    spriteVersion = scene.imageVersion;
  }
  auto it = spriteTex.find(key);
  if (it != spriteTex.end()) return it->second;
  const Img &img = scene.image(key);
  GLuint t = makeTex(GL_RGBA8, img.w, img.h, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data(), GL_NEAREST, GL_CLAMP_TO_EDGE);
  return spriteTex[key] = t;
}

static void hexf(const char *h, float out[3]) {
  unsigned n = (unsigned)strtoul(h + 1, nullptr, 16);
  out[0] = ((n >> 16) & 255) / 255.f; out[1] = ((n >> 8) & 255) / 255.f; out[2] = (n & 255) / 255.f;
}

void Renderer::render(Scene &scene, const Camera &cam, int paletteIx, bool raw) {
  M4 view = cam.view(), proj = cam.proj(), vp = proj * view;
  float f16[16], f9[9];

  // Key light shadow camera.
  const LightDef *key = nullptr;
  for (auto &l : scene.lights) if (l.type == 1 && l.cast) key = &l;
  M4 shadowVP, shadowM;
  if (key) {
    V3 p(key->pos[0], key->pos[1], key->pos[2]), tg(key->target[0], key->target[1], key->target[2]);
    M4 w = M4::lookRot(p, tg, V3(0, 1, 0));
    w.e[12] = p.x; w.e[13] = p.y; w.e[14] = p.z;
    shadowVP = M4::ortho(key->cam[0], key->cam[1], key->cam[2], key->cam[3], key->cam[4], key->cam[5]) * w.inverse();
    M4 bias = M4::translate(V3(0.5, 0.5, 0.5)) * M4::scale(V3(0.5, 0.5, 0.5));
    shadowM = bias * shadowVP;
  }

  Uint64 t0 = timing ? stamp() : 0;
  // Shadow maps: back faces of single-sided casters, as three's shadowSide. The static
  // casters go into their own map once; the moving ones are redrawn every frame.
  glBindVertexArray(vao);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glDepthMask(GL_TRUE);
  glClearDepthf(1);
  glUseProgram(progDepth);
  GLint uMVP = glGetUniformLocation(progDepth, "uMVP");
  auto drawRange = [](const Range &r) { if (r.count) glDrawElements(GL_TRIANGLES, r.count, GL_UNSIGNED_INT, (void *)r.offset); };
  glViewport(0, 0, shadowW, shadowH);
  if (!staticShadow) {
    staticShadow = true;
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glClear(GL_DEPTH_BUFFER_BIT);
    if (key) {
      shadowVP.toFloats(f16);
      glUniformMatrix4fv(uMVP, 1, GL_FALSE, f16);
      glEnable(GL_CULL_FACE);
      glCullFace(GL_FRONT);
      drawRange(stCastSingle);
      glDisable(GL_CULL_FACE);
      drawRange(stCastDouble);
    }
  }
  glBindFramebuffer(GL_FRAMEBUFFER, shadowDynFbo);
  glViewport(0, 0, dynW, dynH);
  glClear(GL_DEPTH_BUFFER_BIT);
  if (key) {
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);
    for (size_t i = 0; i < scene.nodes.size(); i++) {
      if (!nodeCast[i].count) continue;
      (shadowVP * scene.nodes[i].world).toFloats(f16);
      glUniformMatrix4fv(uMVP, 1, GL_FALSE, f16);
      drawRange(nodeCast[i]);
    }
    glBindVertexArray(ballVao);
    glEnable(GL_CULL_FACE);
    for (size_t i = 0; i < scene.ballPos.size(); i++) {
      if (!scene.ballVisible[i]) continue;
      (shadowVP * M4::translate(scene.ballPos[i])).toFloats(f16);
      glUniformMatrix4fv(uMVP, 1, GL_FALSE, f16);
      glDrawElements(GL_TRIANGLES, ballCount, GL_UNSIGNED_INT, nullptr);
    }
    glDisable(GL_CULL_FACE);
  }

  Uint64 t1 = timing ? stamp() : 0;
  // Geometry pass: one draw per (node, material), shader specialised per material kind.
  glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
  GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
  glDrawBuffers(2, bufs);
  glViewport(0, 0, iw, ih);
  {
    const float c0[4] = {0, 0, 0, 1}, c1[4] = {0, 0, 0, 0};
    glClearBufferfv(GL_COLOR, 0, c0);
    glClearBufferfv(GL_COLOR, 1, c1);
    glClear(GL_DEPTH_BUFFER_BIT);
  }
  // Lights in view space (three's physically based intensities, no pi factors). Point
  // lights too dim to move a tone band (idle bumpers and stations) are left out.
  float dirDir[6] = {0}, dirCol[6] = {0}, ptPos[48] = {0}, ptCol[48] = {0}, ptPar[32] = {0}, hemi[9] = {0};
  int nDir = 1, nPt = 0;
  for (auto &l : scene.lights) {
    if (l.type == 0) {
      V3 up = view.dir(V3(l.pos[0], l.pos[1], l.pos[2]).norm()).norm();
      for (int c = 0; c < 3; c++) { hemi[c] = l.color[c] * l.cur; hemi[3 + c] = l.ground[c] * l.cur; }
      hemi[6] = (float)up.x; hemi[7] = (float)up.y; hemi[8] = (float)up.z;
    } else if (l.type == 1) {
      int slot = (&l == key) ? 0 : nDir < 2 ? nDir++ : -1;
      if (slot < 0) continue;
      V3 d = view.dir(V3(l.pos[0] - l.target[0], l.pos[1] - l.target[1], l.pos[2] - l.target[2])).norm();
      dirDir[slot * 3] = (float)d.x; dirDir[slot * 3 + 1] = (float)d.y; dirDir[slot * 3 + 2] = (float)d.z;
      for (int c = 0; c < 3; c++) dirCol[slot * 3 + c] = l.color[c] * l.cur;
    } else if (nPt < 16 && l.cur * std::max(l.color[0], std::max(l.color[1], l.color[2])) >= darkLight) {
      V3 p = view.point(V3(l.pos[0], l.pos[1], l.pos[2]));
      ptPos[nPt * 3] = (float)p.x; ptPos[nPt * 3 + 1] = (float)p.y; ptPos[nPt * 3 + 2] = (float)p.z;
      for (int c = 0; c < 3; c++) ptCol[nPt * 3 + c] = l.color[c] * l.cur;
      if (std::fabs(l.decay - 2) > 1e-3) fprintf(stderr, "point light decay %g treated as 2\n", l.decay);
      float cut = l.distance > 0 ? l.distance : 1e3f;
      ptPar[nPt * 2] = cut * cut; ptPar[nPt * 2 + 1] = l.decay;
      nPt++;
    }
  }
  M4 cw = cam.world();
  float viewInv[9] = {(float)cw.e[0], (float)cw.e[1], (float)cw.e[2], (float)cw.e[4], (float)cw.e[5], (float)cw.e[6], (float)cw.e[8], (float)cw.e[9], (float)cw.e[10]};
  float viewF[16], projF[16], shadowF[16];
  view.toFloats(viewF); proj.toFloats(projF); shadowM.toFloats(shadowF);
  // Fixed texture units: 0 map, 1 emissive map, 2 env radiance, 3 env irradiance, 4/5 shadow maps.
  glActiveTexture(GL_TEXTURE0 + 4); glBindTexture(GL_TEXTURE_2D, shadowTex);
  glActiveTexture(GL_TEXTURE0 + 5); glBindTexture(GL_TEXTURE_2D, shadowDynTex);
  glActiveTexture(GL_TEXTURE0 + 3); glBindTexture(GL_TEXTURE_2D, envTex[irrLevel]);
  glBindVertexArray(vao);
  GLuint cur = 0;
  int lastNode = -2, cull = -1;
  auto L = [&](const char *n) { return glGetUniformLocation(cur, n); };
  GLint uModel = -1, uNormalM = -1, uMapM = -1, uEmM = -1, uMapT = -1, uColor = -1, uEmissive = -1, uRough = -1, uMetal = -1, uRecv = -1, uEnvI = -1;
  for (const Draw &d : draws) {
    if (d.prog != cur) {
      cur = d.prog;
      glUseProgram(cur);
      glUniformMatrix4fv(L("uView"), 1, GL_FALSE, viewF);
      glUniformMatrix4fv(L("uProj"), 1, GL_FALSE, projF);
      glUniformMatrix4fv(L("uShadowM"), 1, GL_FALSE, shadowF);
      glUniformMatrix3fv(L("uViewInv"), 1, GL_FALSE, viewInv);
      glUniform1f(L("uEncode"), hdr ? 0.f : 1.f);
      glUniform4f(L("uShadowTexel"), 1.f / shadowW, 1.f / shadowH, 1.f / dynW, 1.f / dynH);
      glUniform1f(L("uShadowBias"), key ? key->bias : 0.f);
      glUniform1i(L("uMap"), 0); glUniform1i(L("uEmap"), 1); glUniform1i(L("uEnvR"), 2); glUniform1i(L("uEnvI"), 3);
      glUniform1i(L("uShadow"), 4); glUniform1i(L("uShadowDyn"), 5);
      glUniform3f(L("uHemiSky"), hemi[0], hemi[1], hemi[2]);
      glUniform3f(L("uHemiGround"), hemi[3], hemi[4], hemi[5]);
      glUniform3f(L("uHemiUp"), hemi[6], hemi[7], hemi[8]);
      glUniform3fv(L("uDirDir"), 2, dirDir);
      glUniform3fv(L("uDirColor"), 2, dirCol);
      glUniform3fv(L("uPtPos"), 16, ptPos);
      glUniform3fv(L("uPtColor"), 16, ptCol);
      glUniform2fv(L("uPtParam"), 16, ptPar);
      glUniform1i(L("uNumPt"), (knob & 1) ? 0 : nPt);
      glUniform1i(L("uKnob"), knob);
      glUniform1f(L("uSpecK"), specK);
      uModel = L("uModel"); uNormalM = L("uNormalM"); uMapM = L("uMapM"); uEmM = L("uEmM"); uMapT = L("uMapT");
      uColor = L("uColor"); uEmissive = L("uEmissive"); uRough = L("uRough"); uMetal = L("uMetal"); uRecv = L("uRecv"); uEnvI = L("uEnvIntensity");
      lastNode = -2;
    }
    if (d.node != lastNode) {
      lastNode = d.node;
      M4 m = d.node >= 0 ? scene.nodes[d.node].world : M4();
      m.toFloats(f16);
      glUniformMatrix4fv(uModel, 1, GL_FALSE, f16);
      (view * m).normal3(f9);
      glUniformMatrix3fv(uNormalM, 1, GL_FALSE, f9);
    }
    const Material &m = scene.mats[d.mat];
    int wantCull = (m.flags & 2) ? 0 : 1;
    if (wantCull != cull) { cull = wantCull; if (cull) { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); } else glDisable(GL_CULL_FACE); }
    glUniform3f(uColor, m.color[0], m.color[1], m.color[2]);
    glUniform3f(uEmissive, m.emissive[0] * m.ei, m.emissive[1] * m.ei, m.emissive[2] * m.ei);
    glUniform1f(uRough, m.roughness);
    glUniform1f(uMetal, m.metalness);
    glUniform1f(uRecv, (float)d.recv);
    glUniform4f(uMapM, m.mapM[0], m.mapM[1], m.mapM[2], m.mapM[3]);
    glUniform4f(uEmM, m.emM[0], m.emM[1], m.emM[2], m.emM[3]);
    glUniform4f(uMapT, m.mapM[4], m.mapM[5], m.emM[4], m.emM[5]);
    if (m.map >= 0) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texs[m.map]); }
    if (m.emap >= 0) { glActiveTexture(GL_TEXTURE0 + 1); glBindTexture(GL_TEXTURE_2D, texs[m.emap]); }
    if (m.envIntensity > 0) {
      glUniform1f(uEnvI, m.envIntensity);
      int lv = d.mat < 64 && envLevelOf[d.mat] >= 0 ? envLevelOf[d.mat] : irrLevel;
      glActiveTexture(GL_TEXTURE0 + 2); glBindTexture(GL_TEXTURE_2D, envTex[lv]);
    }
    drawRange(d.r);
  }
  glDisable(GL_CULL_FACE);
  glActiveTexture(GL_TEXTURE0);

  // Stars.
  if (starCount) {
    if (!gles) glEnable(GL_PROGRAM_POINT_SIZE);
    glUseProgram(progStars);
    vp.toFloats(f16);
    glUniformMatrix4fv(glGetUniformLocation(progStars, "uVP"), 1, GL_FALSE, f16);
    glUniform1f(glGetUniformLocation(progStars, "uSize"), scene.starSize);
    glUniform3f(glGetUniformLocation(progStars, "uColor"), scene.starColor[0], scene.starColor[1], scene.starColor[2]);
    glUniform1f(glGetUniformLocation(progStars, "uEncode"), hdr ? 0.f : 1.f);
    glBindVertexArray(starVao);
    glDrawArrays(GL_POINTS, 0, starCount);
  }

  Uint64 t2 = timing ? stamp() : 0;
  // Pixel sprites: one texel per screen pixel, snapped to the grid, colour target only.
  glColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
  glUseProgram(progSprite);
  glBindVertexArray(quadVao);
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(glGetUniformLocation(progSprite, "uTex"), 0);
  glUniform1f(glGetUniformLocation(progSprite, "uFlip"), 1);
  GLint uRect = glGetUniformLocation(progSprite, "uRect"), uZ = glGetUniformLocation(progSprite, "uZ");
  double tanH = std::tan(cam.fov * M_PI / 360);
  for (auto &sp : scene.sprites) {
    if (!sp.visible) continue;
    V3 v = view.point(sp.pos);
    double perPx = (2 * -v.z * tanH) / ih;
    std::string k = sp.ball ? scene.ballKey(perPx) : sp.key;
    const Img &img = scene.image(k);
    GLuint t = spriteTexture(scene, k);
    V3 p = vp.point(sp.pos);
    double sx = (p.x * 0.5 + 0.5) * iw, sy = (p.y * 0.5 + 0.5) * ih;
    double halfX = img.w % 2 ? 0.5 : 0;
    sx = std::floor(sx - halfX + 0.5) + halfX;
    double y0, y1;
    if (sp.bottom) { sy = std::floor(sy + 0.5); y0 = sy; y1 = sy + img.h; }
    else { double halfY = img.h % 2 ? 0.5 : 0; sy = std::floor(sy - halfY + 0.5) + halfY; y0 = sy - img.h / 2.0; y1 = sy + img.h / 2.0; }
    double x0 = sx - img.w / 2.0, x1 = sx + img.w / 2.0;
    glUniform4f(uRect, (float)(x0 / iw * 2 - 1), (float)(y0 / ih * 2 - 1), (float)(x1 / iw * 2 - 1), (float)(y1 / ih * 2 - 1));
    glUniform1f(uZ, (float)p.z);
    glBindTexture(GL_TEXTURE_2D, t);
    glDrawArrays(GL_TRIANGLES, 0, 6);
  }

  glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  Uint64 t3 = timing ? stamp() : 0;
  glDisable(GL_DEPTH_TEST);
  glBindVertexArray(quadVao);
  if (halfGlow) {
    glBindFramebuffer(GL_FRAMEBUFFER, glowFbo);
    GLenum g0 = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &g0);
    glViewport(0, 0, iw / 2, ih / 2);
    glUseProgram(progGlow);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, normalTex);
    glUniform1i(glGetUniformLocation(progGlow, "tNormal"), 0);
    glUniform2f(glGetUniformLocation(progGlow, "res"), (float)iw, (float)ih);
    glUniform4f(glGetUniformLocation(progGlow, "uRect"), -1, -1, 1, 1);
    glUniform1f(glGetUniformLocation(progGlow, "uZ"), 0);
    glUniform1f(glGetUniformLocation(progGlow, "uFlip"), 0);
    glDrawArrays(GL_TRIANGLES, 0, 6);
  }
  // Post pass.
  glBindFramebuffer(GL_FRAMEBUFFER, postFbo);
  GLenum b0 = GL_COLOR_ATTACHMENT0;
  glDrawBuffers(1, &b0);
  glViewport(0, 0, iw, ih);
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glUseProgram(progPost);
  auto P = [&](const char *n) { return glGetUniformLocation(progPost, n); };
  glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, colorTex); glUniform1i(P("tColor"), 0);
  glActiveTexture(GL_TEXTURE0 + 1); glBindTexture(GL_TEXTURE_2D, depthTex); glUniform1i(P("tDepth"), 1);
  glActiveTexture(GL_TEXTURE0 + 2); glBindTexture(GL_TEXTURE_2D, normalTex); glUniform1i(P("tNormal"), 2);
  glActiveTexture(GL_TEXTURE0 + 3); glBindTexture(GL_TEXTURE_2D, glowTex); glUniform1i(P("tGlow"), 3);
  glUniform2f(P("res"), (float)iw, (float)ih);
  glUniform1f(P("near"), (float)cam.near);
  glUniform1f(P("far"), (float)cam.far);
  glUniform1f(P("exposure"), 2.3f);
  glUniform1f(P("raw"), raw ? 1.f : 0.f);
  glUniform1f(P("uEncode"), hdr ? 0.f : 1.f);
  const Palette &pal = PALETTES[paletteIx];
  glUniform1f(P("dither"), pal.dither ? 1.f : 0.f);
  float ramp[18];
  for (int i = 0; i < 6; i++) hexf(pal.ramp[i], &ramp[i * 3]);
  glUniform3fv(P("ramp"), 6, ramp);
  glUniform4f(P("uRect"), -1, -1, 1, 1);
  glUniform1f(P("uZ"), 0);
  glUniform1f(P("uFlip"), 0);
  glBindVertexArray(quadVao);
  if (!(knob & 4)) glDrawArrays(GL_TRIANGLES, 0, 6);
  glDepthMask(GL_TRUE);
  glActiveTexture(GL_TEXTURE0);
  if (timing) {
    Uint64 t4 = stamp();
    double f = 1000.0 / SDL_GetPerformanceFrequency();
    ms[0] += (t1 - t0) * f; ms[1] += (t2 - t1) * f; ms[2] += (t3 - t2) * f; ms[3] += (t4 - t3) * f;
    timed++;
  }
}

Uint64 Renderer::stamp() {
  glFinish();
  return SDL_GetPerformanceCounter();
}

void Renderer::present(int drawW, int drawH, const int view[4], const uint8_t *dmdLevels, const float dmdColor[3], float pitch, float border, const int dmdRect[4],
                       const Img *plates[2], bool platesChanged, const int plateRects[2][4]) {
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, drawW, drawH);
  glDisable(GL_DEPTH_TEST);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  glUseProgram(progBlit);
  glBindVertexArray(quadVao);
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(glGetUniformLocation(progBlit, "uTex"), 0);
  glUniform1f(glGetUniformLocation(progBlit, "uZ"), 0);
  GLint uRect = glGetUniformLocation(progBlit, "uRect"), uFlip = glGetUniformLocation(progBlit, "uFlip");
  // Rects are in pixels from the top-left.
  auto quad = [&](const int r[4], GLuint tex, bool flip) {
    float x0 = r[0] / (float)drawW * 2 - 1, x1 = (r[0] + r[2]) / (float)drawW * 2 - 1;
    float y1 = 1 - r[1] / (float)drawH * 2, y0 = 1 - (r[1] + r[3]) / (float)drawH * 2;
    glUniform4f(uRect, x0, y0, x1, y1);
    glUniform1f(uFlip, flip ? 1.f : 0.f);
    glBindTexture(GL_TEXTURE_2D, tex);
    glDrawArrays(GL_TRIANGLES, 0, 6);
  };
  auto upload = [&](GLuint &tex, int &tw, int &th, const std::vector<uint8_t> &img, int w, int h) {
    if (!tex || tw != w || th != h) {
      if (tex) glDeleteTextures(1, &tex);
      tex = makeTex(GL_RGBA8, w, h, GL_RGBA, GL_UNSIGNED_BYTE, img.data(), GL_NEAREST, GL_CLAMP_TO_EDGE);
      tw = w; th = h;
    } else {
      glBindTexture(GL_TEXTURE_2D, tex);
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, img.data());
    }
  };
  (void)upload;
  quad(view, postTex, false);
  if (plates)
    for (int i = 0; i < 2; i++) {
      const Img &im = *plates[i];
      if (!plateTex[i]) plateTex[i] = makeTex(GL_RGBA8, im.w, im.h, GL_RGBA, GL_UNSIGNED_BYTE, im.rgba.data(), GL_NEAREST, GL_CLAMP_TO_EDGE);
      else if (platesChanged) {
        glBindTexture(GL_TEXTURE_2D, plateTex[i]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, im.w, im.h, GL_RGBA, GL_UNSIGNED_BYTE, im.rgba.data());
      }
      quad(plateRects[i], plateTex[i], true);
    }
  if (dmdRect[3] > 0) {
    if (!dmdTex) dmdTex = makeTex(GL_RGBA8, 128, 32, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_NEAREST, GL_CLAMP_TO_EDGE);
    static uint8_t rgba[128 * 32 * 4];
    for (int i = 0; i < 128 * 32; i++) rgba[i * 4] = dmdLevels[i];
    glBindTexture(GL_TEXTURE_2D, dmdTex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 128, 32, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glUseProgram(progDmd);
    auto D = [&](const char *n) { return glGetUniformLocation(progDmd, n); };
    glUniform1i(D("uTex"), 0);
    glUniform1f(D("uZ"), 0);
    glUniform1f(D("uFlip"), 0);
    glUniform4f(D("uRectPx"), (float)dmdRect[0], (float)(drawH - dmdRect[1] - dmdRect[3]), (float)dmdRect[2], (float)dmdRect[3]);
    glUniform1f(D("uPitch"), pitch);
    glUniform1f(D("uBorder"), border);
    glUniform3f(D("uColor"), dmdColor[0], dmdColor[1], dmdColor[2]);
    float x0 = dmdRect[0] / (float)drawW * 2 - 1, x1 = (dmdRect[0] + dmdRect[2]) / (float)drawW * 2 - 1;
    float y1 = 1 - dmdRect[1] / (float)drawH * 2, y0 = 1 - (dmdRect[1] + dmdRect[3]) / (float)drawH * 2;
    glUniform4f(D("uRect"), x0, y0, x1, y1);
    glDrawArrays(GL_TRIANGLES, 0, 6);
  }
}

void Renderer::readPixels(int w, int h, std::vector<uint8_t> &out) {
  out.resize((size_t)w * h * 4);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
}

void Renderer::readPost(std::vector<uint8_t> &out) {
  out.resize((size_t)iw * ih * 4);
  glBindFramebuffer(GL_FRAMEBUFFER, postFbo);
  glReadPixels(0, 0, iw, ih, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

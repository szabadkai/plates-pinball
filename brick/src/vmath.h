// Small vector/matrix helpers with three.js conventions (column-major mat4).
#pragma once
#include <cmath>

struct V3 {
  double x = 0, y = 0, z = 0;
  V3() {}
  V3(double x, double y, double z) : x(x), y(y), z(z) {}
  V3 operator+(const V3 &o) const { return {x + o.x, y + o.y, z + o.z}; }
  V3 operator-(const V3 &o) const { return {x - o.x, y - o.y, z - o.z}; }
  V3 operator*(double s) const { return {x * s, y * s, z * s}; }
  double dot(const V3 &o) const { return x * o.x + y * o.y + z * o.z; }
  V3 cross(const V3 &o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
  double len() const { return std::sqrt(x * x + y * y + z * z); }
  V3 norm() const { double l = len(); return l > 0 ? V3(x / l, y / l, z / l) : V3(); }
};

struct M4 {
  double e[16];
  M4() { for (int i = 0; i < 16; i++) e[i] = (i % 5 == 0) ? 1 : 0; }
  static M4 fromFloats(const float *f) { M4 m; for (int i = 0; i < 16; i++) m.e[i] = f[i]; return m; }
  M4 operator*(const M4 &b) const {
    M4 r;
    for (int c = 0; c < 4; c++)
      for (int rr = 0; rr < 4; rr++) {
        double s = 0;
        for (int k = 0; k < 4; k++) s += e[k * 4 + rr] * b.e[c * 4 + k];
        r.e[c * 4 + rr] = s;
      }
    return r;
  }
  V3 point(const V3 &v) const {
    double w = e[3] * v.x + e[7] * v.y + e[11] * v.z + e[15];
    return {(e[0] * v.x + e[4] * v.y + e[8] * v.z + e[12]) / w, (e[1] * v.x + e[5] * v.y + e[9] * v.z + e[13]) / w,
            (e[2] * v.x + e[6] * v.y + e[10] * v.z + e[14]) / w};
  }
  V3 dir(const V3 &v) const {
    return {e[0] * v.x + e[4] * v.y + e[8] * v.z, e[1] * v.x + e[5] * v.y + e[9] * v.z, e[2] * v.x + e[6] * v.y + e[10] * v.z};
  }
  M4 inverse() const {
    const double *m = e;
    double inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    double det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    M4 r;
    for (int i = 0; i < 16; i++) r.e[i] = inv[i] / det;
    return r;
  }
  // Inverse-transpose of the upper 3x3, for normals, as a column-major 3x3.
  void normal3(float out[9]) const {
    M4 i = inverse();
    for (int c = 0; c < 3; c++)
      for (int r = 0; r < 3; r++) out[c * 3 + r] = (float)i.e[r * 4 + c];
  }
  void toFloats(float *f) const { for (int i = 0; i < 16; i++) f[i] = (float)e[i]; }
  static M4 translate(const V3 &t) { M4 m; m.e[12] = t.x; m.e[13] = t.y; m.e[14] = t.z; return m; }
  static M4 scale(const V3 &s) { M4 m; m.e[0] = s.x; m.e[5] = s.y; m.e[10] = s.z; return m; }
  // three.js Euler order 'XYZ'.
  static M4 eulerXYZ(const V3 &r) {
    double a = std::cos(r.x), b = std::sin(r.x), c = std::cos(r.y), d = std::sin(r.y), e2 = std::cos(r.z), f = std::sin(r.z);
    M4 m;
    double ae = a * e2, af = a * f, be = b * e2, bf = b * f;
    m.e[0] = c * e2; m.e[4] = -c * f; m.e[8] = d;
    m.e[1] = af + be * d; m.e[5] = ae - bf * d; m.e[9] = -b * c;
    m.e[2] = bf - ae * d; m.e[6] = be + af * d; m.e[10] = a * c;
    return m;
  }
  static M4 trs(const V3 &t, const V3 &r, const V3 &s) { return translate(t) * eulerXYZ(r) * scale(s); }
  // Camera-style lookAt rotation (the -Z axis points at the target), as three's Object3D.lookAt for cameras.
  static M4 lookRot(const V3 &eye, const V3 &target, const V3 &up) {
    V3 z = (eye - target).norm();
    V3 x = up.cross(z);
    if (x.len() < 1e-9) x = V3(1, 0, 0);
    x = x.norm();
    V3 y = z.cross(x);
    M4 m;
    m.e[0] = x.x; m.e[1] = x.y; m.e[2] = x.z;
    m.e[4] = y.x; m.e[5] = y.y; m.e[6] = y.z;
    m.e[8] = z.x; m.e[9] = z.y; m.e[10] = z.z;
    return m;
  }
  static M4 perspective(double fovDeg, double aspect, double n, double f) {
    double top = n * std::tan(fovDeg * M_PI / 360.0), h = 2 * top, w = aspect * h;
    M4 m;
    m.e[0] = 2 * n / w; m.e[5] = 2 * n / h;
    m.e[10] = -(f + n) / (f - n); m.e[11] = -1;
    m.e[14] = -2 * f * n / (f - n); m.e[15] = 0;
    return m;
  }
  static M4 ortho(double l, double r, double t, double b, double n, double f) {
    M4 m;
    m.e[0] = 2 / (r - l); m.e[5] = 2 / (t - b); m.e[10] = -2 / (f - n);
    m.e[12] = -(r + l) / (r - l); m.e[13] = -(t + b) / (t - b); m.e[14] = -(f + n) / (f - n);
    return m;
  }
};

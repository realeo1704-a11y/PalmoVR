// PALMO - matematica minima: vettori, quaternioni, matrici column-major.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

constexpr float PI = 3.14159265358979f;

inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float sat(float x) { return clampf(x, 0.f, 1.f); }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float a, float b, float x) { float t = sat((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }
// Avvicinamento esponenziale indipendente dal frame rate.
inline float damp(float rate, float dt) { return 1.f - std::exp(-rate * dt); }

struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator-(V3 a) { return {-a.x, -a.y, -a.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline V3 operator*(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline V3& operator+=(V3& a, V3 b) { a = a + b; return a; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 norm(V3 a) { float l = len(a); return l > 1e-8f ? a * (1.f / l) : V3{0, 1, 0}; }
inline V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
// Un vettore qualsiasi perpendicolare a n.
inline V3 perp(V3 n) { return norm(cross(std::fabs(n.y) < 0.9f ? V3{0, 1, 0} : V3{1, 0, 0}, n)); }

struct Q { float x = 0, y = 0, z = 0, w = 1; };
inline Q operator*(Q a, Q b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Q conj(Q q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Q normq(Q q) {
  float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (l < 1e-8f) return {};
  return {q.x / l, q.y / l, q.z / l, q.w / l};
}
inline V3 rot(Q q, V3 v) {
  V3 u{q.x, q.y, q.z};
  V3 t = cross(u, v) * 2.f;
  return v + t * q.w + cross(u, t);
}
inline Q axisAngle(V3 axis, float a) {
  V3 n = norm(axis);
  float s = std::sin(a * .5f);
  return {n.x * s, n.y * s, n.z * s, std::cos(a * .5f)};
}
// Rotazione minima che porta la direzione a sulla direzione b.
inline Q fromTo(V3 a, V3 b) {
  a = norm(a); b = norm(b);
  float d = dot(a, b);
  if (d < -0.9999f) return axisAngle(perp(a), PI);
  V3 c = cross(a, b);
  return normq({c.x, c.y, c.z, 1.f + d});
}

struct M4 { float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; };
inline M4 operator*(const M4& a, const M4& b) {
  M4 r;
  for (int c = 0; c < 4; c++)
    for (int i = 0; i < 4; i++) {
      float s = 0;
      for (int k = 0; k < 4; k++) s += a.m[k * 4 + i] * b.m[c * 4 + k];
      r.m[c * 4 + i] = s;
    }
  return r;
}
inline M4 trs(V3 t, Q q, float s) {
  V3 x = rot(q, {s, 0, 0}), y = rot(q, {0, s, 0}), z = rot(q, {0, 0, s});
  M4 r;
  float v[16] = {x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, t.x, t.y, t.z, 1};
  std::copy(v, v + 16, r.m);
  return r;
}
inline M4 viewFromPose(V3 p, Q q) {
  Q c = conj(q);
  return trs(rot(c, -p), c, 1.f);
}
// Frustum asimmetrico da tangenti (come i FOV di OpenXR).
inline M4 projTan(float l, float r, float u, float d, float n, float f) {
  M4 m;
  float v[16] = {2 / (r - l), 0, 0, 0, 0, 2 / (u - d), 0, 0, (r + l) / (r - l), (u + d) / (u - d), -(f + n) / (f - n), -1,
                 0, 0, -2 * f * n / (f - n), 0};
  std::copy(v, v + 16, m.m);
  return m;
}

// Generatore casuale piccolo e deterministico (xorshift).
struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed = 1) : s(seed * 2654435761u ^ 0x9E3779B9u) { if (!s) s = 1; for (int i = 0; i < 4; i++) next(); }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float f() { return (next() >> 8) * (1.f / 16777216.f); }
  float f(float a, float b) { return a + (b - a) * f(); }
  int i(int n) { return n > 0 ? (int)(next() % (uint32_t)n) : 0; }
  V3 dir() {
    float z = f(-1, 1), a = f(0, 2 * PI), r = std::sqrt(std::max(0.f, 1 - z * z));
    return {r * std::cos(a), z, r * std::sin(a)};
  }
};

inline float toLin(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
inline V3 lin(float r, float g, float b) { return {toLin(r), toLin(g), toLin(b)}; }

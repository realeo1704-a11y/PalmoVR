// PALMO - colori e piccoli aiuti condivisi tra i file del gioco.
#pragma once
#include "render.h"
#include "vmath.h"

const V3 WARM{1.f, .78f, .42f}, ICE{.55f, .80f, 1.f}, STAR{1.f, .92f, .70f}, RAINC{.50f, .72f, 1.f}, EMBER{1.f, .42f, .12f}, PINK{1.f, .45f, .62f}, MINT{.45f, 1.f, .72f}, VIOLET{.66f, .42f, 1.f};

extern const V3 INK[6];  // colori delle costellazioni (choices.cpp)
inline float hash1(uint32_t x) { x = (x ^ 61u) ^ (x >> 16); x *= 9u; x ^= x >> 4; x *= 0x27d4eb2du; x ^= x >> 15; return (float)(x & 0xFFFFFF) / 16777216.f; }
inline V3 flatten(V3 v, V3 n) { return v - n * dot(v, n); }  // toglie la parte lungo n
inline float angleBetween(V3 a, V3 b) { return std::acos(clampf(dot(norm(a), norm(b)), -1, 1)); }
inline V3 hue(float h) { return {.5f + .5f * std::cos(6.2832f * h), .5f + .5f * std::cos(6.2832f * (h + .67f)), .5f + .5f * std::cos(6.2832f * (h + .33f))}; }
// Distanza di p dal segmento ab; t = posizione lungo il segmento.
inline float segDist(V3 p, V3 a, V3 b, float* t = nullptr) { const V3 d = b - a; const float k = sat(dot(p - a, d) / std::max(1e-9f, dot(d, d))); if (t) *t = k; return len(p - (a + d * k)); }
// Rotazione con y = asse e z = verso (una base destra).
inline Q basisQ(V3 x, V3 y, V3 z) {
  const float tr = x.x + y.y + z.z; Q q;
  if (tr > 0) { float k = std::sqrt(tr + 1) * 2; q = {(y.z - z.y) / k, (z.x - x.z) / k, (x.y - y.x) / k, k / 4}; }
  else if (x.x > y.y && x.x > z.z) { float k = std::sqrt(1 + x.x - y.y - z.z) * 2; q = {k / 4, (y.x + x.y) / k, (z.x + x.z) / k, (y.z - z.y) / k}; }
  else if (y.y > z.z) { float k = std::sqrt(1 + y.y - x.x - z.z) * 2; q = {(y.x + x.y) / k, k / 4, (z.y + y.z) / k, (z.x - x.z) / k}; }
  else { float k = std::sqrt(1 + z.z - x.x - y.y) * 2; q = {(z.x + x.z) / k, (z.y + y.z) / k, k / 4, (x.y - y.x) / k}; }
  return normq(q);
}
// Mano sintetica dalla posa del controller (game.cpp).
void synthHand(int side, V3 pos, Q q, float trig, float sqz, V3* joints);
// Gira la tinta di un colore (h in giri) lasciando la luminosita' quasi uguale.
inline V3 turnHue(V3 c, float h) {
  if (std::fabs(h) < 1e-3f) return c;
  const float a = h * 6.2832f, s = std::sin(a), k = std::cos(a), y = .299f * c.x + .587f * c.y + .114f * c.z, i = .596f * c.x - .274f * c.y - .322f * c.z, q = .211f * c.x - .523f * c.y + .312f * c.z;
  const float I = i * k - q * s, Q2 = i * s + q * k;
  return {std::max(.004f, y + .956f * I + .621f * Q2), std::max(.004f, y - .272f * I - .647f * Q2), std::max(.004f, y - 1.106f * I + 1.703f * Q2)};
}
float vnoise(V3 p, uint32_t seed);  // game.cpp
float fbm(V3 p, uint32_t seed, int octaves);
Palette palette(int id);

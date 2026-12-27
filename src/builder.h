// PALMO - costruttore di mesh low-poly a facce piatte. Ogni mesh e' alta circa 1 e poggia su y = 0.
#pragma once
#include <cstdint>
#include <vector>

#include "render.h"

struct MV { V3 p, n; uint8_t c[4]; };

struct Builder {
  std::vector<MV> v;
  M4 xf;          // trasformazione corrente
  V3 col{1, 1, 1};
  float mask = 0; // 0 colorabile, .5 fisso, 1 finestra
  V3 T(V3 p) const { return {xf.m[0] * p.x + xf.m[4] * p.y + xf.m[8] * p.z + xf.m[12], xf.m[1] * p.x + xf.m[5] * p.y + xf.m[9] * p.z + xf.m[13], xf.m[2] * p.x + xf.m[6] * p.y + xf.m[10] * p.z + xf.m[14]}; }
  void put(V3 p, V3 n) {
    MV m{p, n, {}};
    float c[4] = {col.x, col.y, col.z, mask};
    for (int i = 0; i < 4; i++) m.c[i] = (uint8_t)(sat(c[i]) * 255.f + .5f);
    v.push_back(m);
  }
  void tri(V3 a, V3 b, V3 c) { a = T(a); b = T(b); c = T(c); V3 n = norm(cross(b - a, c - a)); put(a, n); put(b, n); put(c, n); }
  void quad(V3 a, V3 b, V3 c, V3 d) { tri(a, b, c); tri(a, c, d); }
  void color(float r, float g, float b, float m = .5f) { col = lin(r, g, b); mask = m; }
  // Tronco di cono lungo y; r1 = 0 -> cono.
  void frustum(float r0, float r1, float y0, float y1, int n, bool cap = true) {
    for (int i = 0; i < n; i++) {
      float a = 2 * PI * i / n, b = 2 * PI * (i + 1) / n;
      V3 p0{std::cos(a) * r0, y0, -std::sin(a) * r0}, p1{std::cos(b) * r0, y0, -std::sin(b) * r0};
      V3 q0{std::cos(a) * r1, y1, -std::sin(a) * r1}, q1{std::cos(b) * r1, y1, -std::sin(b) * r1};
      if (r1 > 0) quad(p0, p1, q1, q0); else tri(p0, p1, {0, y1, 0});
      if (cap) { tri({0, y0, 0}, p1, p0); if (r1 > 0) tri({0, y1, 0}, q0, q1); }
    }
  }
  void box(V3 a, V3 b) {
    V3 p[8];
    for (int i = 0; i < 8; i++) p[i] = {i & 1 ? b.x : a.x, i & 2 ? b.y : a.y, i & 4 ? b.z : a.z};
    quad(p[4], p[5], p[7], p[6]); quad(p[1], p[0], p[2], p[3]); quad(p[5], p[1], p[3], p[7]);
    quad(p[0], p[4], p[6], p[2]); quad(p[6], p[7], p[3], p[2]); quad(p[0], p[1], p[5], p[4]);
  }
  // Tronco di cono tra due punti qualsiasi: zampe, corna, dita, petali.
  void limb(V3 a, V3 b, float ra, float rb, int n = 5, bool cap = true) {
    M4 keep = xf;
    xf = xf * trs(a, fromTo({0, 1, 0}, b - a), 1);
    frustum(ra, rb, 0, len(b - a), n, cap);
    xf = keep;
  }
  void leaf(V3 a, V3 b, V3 c) { tri(a, b, c); tri(a, c, b); }  // triangolo visibile dai due lati
  void ball(int sub, V3 c, V3 r, float jitter = 0, bool smoothN = false, uint32_t seed = 3) {
    IcoMesh m = makeIco(sub);
    Rng g(seed);
    std::vector<float> k(m.v.size());
    for (float& x : k) x = 1 + g.f(-jitter, jitter);
    auto P = [&](uint32_t i) { return c + m.v[i] * r * k[i]; };
    for (size_t i = 0; i < m.idx.size(); i += 3) {
      uint32_t a = m.idx[i], b = m.idx[i + 1], d = m.idx[i + 2];
      if (smoothN) { put(T(P(a)), m.v[a]); put(T(P(b)), m.v[b]); put(T(P(d)), m.v[d]); }
      else tri(P(a), P(b), P(d));
    }
  }
};

// Riempie MESH_COUNT costruttori, uno per MeshId.
void buildMeshList(Builder* b);

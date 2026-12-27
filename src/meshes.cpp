// PALMO - tutti i modelli, costruiti da codice: nessun file di grafica.
#include "builder.h"

void buildMeshList(Builder* b) {
  { Builder& m = b[M_CONIFER]; m.color(.42f, .30f, .22f); m.frustum(.09f, .07f, 0, .3f, 5, false);
    m.color(.95f, .95f, .95f, 0); m.frustum(.42f, .10f, .22f, .62f, 7); m.color(1, 1, 1, 0); m.frustum(.33f, 0, .50f, 1.15f, 7); }
  { Builder& m = b[M_ROUND]; m.color(.45f, .32f, .24f); m.frustum(.09f, .07f, 0, .45f, 5, false);
    m.color(1, 1, 1, 0); m.ball(1, {0, .70f, 0}, {.40f, .36f, .40f}, .10f); }
  { Builder& m = b[M_PALM]; m.color(.60f, .46f, .32f); m.frustum(.07f, .045f, 0, .85f, 5, false); m.color(1, 1, 1, 0);
    for (int i = 0; i < 6; i++) { float a = 2 * PI * i / 6; V3 d{std::cos(a), 0, std::sin(a)}, s{-std::sin(a), 0, std::cos(a)}; V3 o{0, .85f, 0}, k = d * .32f + V3{0, .98f, 0}, t = d * .58f + V3{0, .74f, 0};
      m.tri(o, k + s * .10f, k - s * .10f); m.tri(o, k - s * .10f, k + s * .10f); m.tri(k - s * .10f, k + s * .10f, t); m.tri(k + s * .10f, k - s * .10f, t); } }
  { Builder& m = b[M_HOUSE]; m.color(.96f, .92f, .84f); m.box({-.34f, -.2f, -.28f}, {.34f, .42f, .28f});
    m.color(1, 1, 1, 0);
    V3 A{-.42f, .40f, -.36f}, B{.42f, .40f, -.36f}, C{.42f, .40f, .36f}, D{-.42f, .40f, .36f}, E{-.42f, .78f, 0}, F{.42f, .78f, 0};
    m.quad(D, C, F, E); m.quad(B, A, E, F); m.tri(A, D, E); m.tri(C, B, F); m.quad(A, B, C, D);
    m.color(1, .8f, .4f, 1);
    for (float s : {-1.f, 1.f}) for (float x : {-.17f, .17f}) { float z = s * .285f; V3 p{x - .07f, .10f, z}, q{x + .07f, .10f, z}, r{x + .07f, .28f, z}, t{x - .07f, .28f, z}; if (s > 0) m.quad(p, q, r, t); else m.quad(q, p, t, r); }
    for (float s : {-1.f, 1.f}) { float x = s * .345f; V3 p{x, .10f, .08f}, q{x, .10f, -.08f}, r{x, .28f, -.08f}, t{x, .28f, .08f}; if (s > 0) m.quad(p, q, r, t); else m.quad(q, p, t, r); } }
  { Builder& m = b[M_LIGHTHOUSE]; for (int i = 0; i < 4; i++) { if (i & 1) m.color(.86f, .22f, .20f); else m.color(.96f, .95f, .92f); m.frustum(.24f - .03f * i, .21f - .03f * i, i * .36f, (i + 1) * .36f, 8, false); }
    m.color(1, .85f, .5f, 1); m.frustum(.10f, .10f, 1.44f, 1.62f, 8); m.color(.30f, .28f, .32f); m.frustum(.17f, 0, 1.62f, 1.82f, 8); }
  { Builder& m = b[M_BOAT]; m.color(.55f, .33f, .22f); V3 f{0, .10f, .55f}, k{0, .10f, -.40f};
    V3 l{.17f, .12f, -.05f}, r{-.17f, .12f, -.05f}, d{0, -.10f, .02f};
    m.tri(f, l, r); m.tri(k, r, l); m.tri(f, d, l); m.tri(f, r, d); m.tri(k, l, d); m.tri(k, d, r);
    m.color(1, 1, 1, 0); V3 t{0, .92f, .02f}, s0{0, .18f, .02f}, s1{.10f, .20f, -.36f}, j{-.04f, .20f, .42f};
    m.tri(t, s0, s1); m.tri(t, s1, s0); m.tri(t, j, s0); m.tri(t, s0, j); }
  { Builder& m = b[M_WHALE];
    const int NR = 9, NS = 8; const float zs[NR] = {.50f, .44f, .30f, .12f, -.06f, -.22f, -.34f, -.44f, -.50f}, rs[NR] = {.02f, .11f, .17f, .185f, .165f, .12f, .075f, .040f, .02f};
    auto P = [&](int i, int j) { float a = 2 * PI * j / NS; return V3{std::cos(a) * rs[i], std::sin(a) * rs[i] * .92f + (zs[i] < 0 ? zs[i] * zs[i] * .25f : 0), zs[i]}; };
    for (int i = 0; i + 1 < NR; i++) for (int j = 0; j < NS; j++) { if (j >= NS / 2 && zs[i] > -.3f) m.color(.90f, .94f, .97f); else m.color(.22f, .36f, .54f); m.quad(P(i, j), P(i, j + 1), P(i + 1, j + 1), P(i + 1, j)); }
    m.color(.18f, .30f, .47f);
    for (float s : {-1.f, 1.f}) { V3 a{0, .06f, -.46f}, c{s * .24f, .09f, -.62f}, e{0, .07f, -.56f}; m.tri(a, c, e); m.tri(a, e, c); V3 p{s * .14f, -.05f, .20f}, q{s * .36f, -.14f, .02f}, r{s * .13f, -.05f, .06f}; m.tri(p, q, r); m.tri(p, r, q); } }
  { Builder& m = b[M_BALLOON]; m.color(1, 1, 1, 0); m.ball(1, {0, .75f, 0}, {.36f, .40f, .36f}); m.frustum(.09f, .26f, .28f, .50f, 7, false); m.color(.55f, .38f, .24f); m.box({-.08f, 0, -.08f}, {.08f, .13f, .08f});
    m.color(1, .7f, .3f, 1); m.frustum(.045f, 0, .15f, .30f, 5); }
  { Builder& m = b[M_ROCKET]; m.color(.95f, .95f, .97f); m.frustum(.14f, .20f, .12f, .40f, 10); m.frustum(.20f, .17f, .40f, .80f, 10, false); m.color(.90f, .26f, .24f); m.frustum(.17f, 0, .80f, 1.15f, 10, false);
    for (int i = 0; i < 3; i++) { float a = 2 * PI * i / 3; V3 d{std::cos(a), 0, std::sin(a)}; V3 p = d * .15f + V3{0, .42f, 0}, q = d * .36f, r = d * .14f + V3{0, .14f, 0}; m.tri(p, q, r); m.tri(p, r, q); }
    m.color(.6f, .9f, 1, 1); for (float s : {-1.f, 1.f}) { float z = s * .205f; V3 p{-.06f, .54f, z}, q{.06f, .54f, z}, r{.06f, .66f, z}, t{-.06f, .66f, z}; if (s > 0) m.quad(p, q, r, t); else m.quad(q, p, t, r); } }
  { Builder& m = b[M_BALL]; m.color(1, 1, 1, 0); m.ball(3, {0, 0, 0}, {1, 1, 1}, 0, true); }
  { Builder& m = b[M_ROCK]; m.color(.55f, .42f, .40f); m.ball(1, {0, 0, 0}, {1, .86f, .92f}, .20f, false, 11); }
  // ---- altre piante: alte circa 1, radici in y = 0. L'alfa 0 prende il colore del mondo.
  { Builder& m = b[M_CACTUS]; m.color(.92f, 1, .86f, 0); m.frustum(.13f, .12f, 0, .78f, 7); m.ball(1, {0, .78f, 0}, {.12f, .11f, .12f}); m.limb({.10f, .34f, 0}, {.32f, .38f, 0}, .070f, .070f, 6); m.limb({.32f, .36f, 0}, {.33f, .66f, 0}, .070f, .055f, 6); m.limb({-.10f, .46f, 0}, {-.27f, .50f, 0}, .060f, .060f, 6); m.limb({-.27f, .48f, 0}, {-.28f, .70f, 0}, .060f, .045f, 6); m.color(1, .52f, .62f); m.ball(0, {0, .92f, 0}, {.055f, .055f, .055f}); }
  { Builder& m = b[M_MUSH]; m.color(.96f, .92f, .84f); m.frustum(.10f, .075f, 0, .58f, 7, false); m.color(1, 1, 1, 0); m.frustum(.44f, .30f, .50f, .70f, 9); m.frustum(.30f, .06f, .70f, .86f, 9); m.color(1, .97f, .88f); for (int i = 0; i < 5; i++) { const float a = i * 1.26f; m.ball(0, {std::cos(a) * .27f, .70f, std::sin(a) * .27f}, {.055f, .045f, .055f}); } m.color(1, 1, 1, 0); m.frustum(.045f, .035f, 0, .26f, 5, false); }
  { Builder& m = b[M_CRYST]; m.color(1, 1, 1, 0); m.limb({0, 0, 0}, {0, .62f, 0}, .12f, .16f, 6, false); m.limb({0, .62f, 0}, {0, 1.02f, 0}, .16f, 0, 6, false); const float k[5][4] = {{.30f, .52f, .10f, .085f}, {-.30f, .44f, .06f, .080f}, {.10f, .40f, -.30f, .075f}, {-.12f, .36f, .30f, .070f}, {.24f, .30f, -.18f, .055f}}; for (auto& q : k) m.limb({0, .02f, 0}, {q[0], q[1], q[2]}, q[3], 0, 5); }
  { Builder& m = b[M_SPIRA]; m.color(1, 1, 1, 0); V3 p{0, 0, 0}; float w = .085f; for (int i = 1; i <= 16; i++) { const float t = i / 16.f, a = t * 7.2f, q = .30f * std::sin(t * PI * .92f) * (1 - .45f * t); const V3 n{std::cos(a) * q, .98f * std::sin(t * 1.45f), std::sin(a) * q}; const float v = .085f * (1 - t * .82f); m.limb(p, n, w, v, 5, false); p = n; w = v; } m.ball(1, p, {.085f, .085f, .085f}); }
  { Builder& m = b[M_GIANT];  // l'albero piu' grande del suo mondo: tronco che si apre in rami, chioma a fronde
    m.color(.46f, .32f, .22f); m.limb({0, -.06f, 0}, {.02f, .26f, .01f}, .075f, .044f, 9, false); m.limb({.02f, .26f, .01f}, {-.01f, .50f, .02f}, .044f, .030f, 8, false);
    for (int i = 0; i < 6; i++) { const float a = i * 1.05f; m.limb({std::cos(a) * .035f, .03f, std::sin(a) * .035f}, {std::cos(a) * .15f, -.05f, std::sin(a) * .15f}, .026f, .006f, 5, false); }
    const int N = 21; for (int i = 0; i < N; i++) {
      const float y = 1 - (i + .5f) / N * 1.35f, q = std::sqrt(std::max(0.f, 1 - y * y)), a = i * 2.4f; const V3 c{std::cos(a) * q * .255f, .72f + y * .225f, std::sin(a) * q * .255f};
      if (i % 3 == 0) { m.color(.46f, .32f, .22f); m.limb({-.01f, .40f + .10f * (i % 4) / 3.f, .02f}, c, .020f, .008f, 5, false); }
      const float k = .80f + .10f * (i % 4) + .12f * y, r = .088f + .022f * ((i * 7) % 5) / 4.f; m.color(k, k, k, 0); m.ball(1, c, {r, r * .80f, r}, .10f, false, 5u + (uint32_t)i);
    }
    m.color(.92f, .92f, .92f, 0); m.ball(1, {0, .74f, 0}, {.20f, .17f, .20f}, .06f, false, 77); }
  { Builder& m = b[M_BLOOM];  // il fiore gigante
    m.color(.34f, .62f, .30f); V3 p{0, -.10f, 0}; for (int i = 1; i <= 6; i++) { const float t = i / 6.f; const V3 n{.09f * std::sin(t * 2.6f), t * .80f, .03f * std::sin(t * 4)}; m.limb(p, n, .040f - .012f * t, .038f - .012f * t, 7, false); p = n; }
    for (float s : {-1.f, 1.f}) { m.leaf({.05f, .22f, 0}, {s * .22f, .34f, .07f}, {s * .34f, .26f, 0}); m.leaf({.05f, .22f, 0}, {s * .34f, .26f, 0}, {s * .20f, .24f, -.08f}); }
    for (int l = 0; l < 2; l++) for (int i = 0; i < 8; i++) { const float a = (i + l * .5f) * PI / 4, w = .105f, r = l ? .27f : .42f, up = l ? .20f : .06f; const V3 d{std::cos(a), 0, std::sin(a)}, s{-d.z, 0, d.x}, c = p + V3{0, .02f, 0}, k = c + d * (r * .55f) + V3{0, up, 0}, e = c + d * r + V3{0, up * 1.35f, 0}; m.color(1 - .10f * l, 1 - .16f * l, 1 - .10f * l, 0); m.leaf(c, k + s * w, k - s * w); m.leaf(k + s * w, e, k - s * w); }
    m.color(1, .84f, .34f, 1); m.ball(1, p + V3{0, .06f, 0}, {.10f, .075f, .10f}); }
  { Builder& m = b[M_PUFF]; m.color(1, 1, 1, 0); m.ball(1, {0, 0, 0}, {1, 1, 1}, 0, true); }
  { Builder& m = b[M_STICK]; m.color(1, 1, 1, 0); m.frustum(1, .82f, 0, 1, 6); }
  // ---- piccole cose: si vedono solo da vicino
  { Builder& m = b[M_FLOWER]; m.color(.36f, .66f, .34f); m.limb({0, 0, 0}, {.03f, .60f, 0}, .045f, .035f, 3, false);
    for (int i = 0; i < 5; i++) { const float a = i * 2 * PI / 5; const V3 d{std::cos(a), 0, std::sin(a)}, s{-d.z, 0, d.x}, c{.03f, .60f, 0}, k = c + d * .30f + V3{0, .13f, 0}, e = c + d * .52f + V3{0, .08f, 0}; m.color(1, 1, 1, 0); m.leaf(c, k + s * .19f, k - s * .19f); m.color(.90f, .90f, .94f, 0); m.leaf(k + s * .19f, e, k - s * .19f); }
    m.color(1, .84f, .34f); m.frustum(.13f, .05f, .60f, .74f, 5); }
  { Builder& m = b[M_LILY]; m.color(.30f, .60f, .36f);  // ninfea: una foglia con lo spacco e il fiore sopra
    for (int i = 0; i < 8; i++) { const float a = .35f + i * .70f, e = a + .70f; m.leaf({0, .02f, 0}, {std::cos(e) * .62f, .03f, std::sin(e) * .62f}, {std::cos(a) * .62f, .03f, std::sin(a) * .62f}); }
    for (int l = 0; l < 2; l++) for (int i = 0; i < 6; i++) { const float a = (i + l * .5f) * PI / 3, r = l ? .24f : .40f, up = l ? .42f : .24f; const V3 d{std::cos(a), 0, std::sin(a)}, s{-d.z, 0, d.x}, c{0, .06f, 0}, k = c + d * (r * .6f) + V3{0, up * .55f, 0}, e = c + d * r + V3{0, up, 0}; m.color(1 - .08f * l, 1 - .08f * l, 1, 0); m.leaf(c, k + s * .11f, k - s * .11f); m.leaf(k + s * .11f, e, k - s * .11f); }
    m.color(1, .84f, .34f); m.frustum(.08f, .05f, .08f, .22f, 5); }
  { Builder& m = b[M_FERN]; for (int i = 0; i < 6; i++) { const float a = i * 1.05f; const V3 d{std::cos(a), 0, std::sin(a)}, s{-d.z, 0, d.x}; V3 p{0, 0, 0}; const float hs[4] = {.42f, .66f, .62f, .40f}, rs[4] = {.16f, .36f, .58f, .76f}, ws[4] = {.10f, .13f, .09f, 0};
      float w = .02f; for (int k = 0; k < 4; k++) { const V3 q = d * rs[k] + V3{0, hs[k] * (1 - .12f * (i & 1)), 0}; const float c = .78f + .07f * k; m.color(c, c, c, 0); m.leaf(p + s * w, q + s * ws[k], p - s * w); if (ws[k] > 0) m.leaf(q + s * ws[k], q - s * ws[k], p - s * w); p = q; w = ws[k]; } } }
  { Builder& m = b[M_GRASS]; for (int i = 0; i < 6; i++) { const float a = i * 1.1f, r = .10f + .05f * (i % 3), h = .55f + .15f * ((i * 7) % 4); const V3 o{std::cos(a) * r, 0, std::sin(a) * r}, s{-std::sin(a) * .05f, 0, std::cos(a) * .05f}; const float c = .80f + .06f * (i % 4); m.color(c, c, c, 0); m.leaf(o + s, o * 2.6f + V3{0, h, 0}, o - s); } }
  { Builder& m = b[M_CORAL]; m.color(1, 1, 1, 0); m.limb({0, -.05f, 0}, {0, .34f, 0}, .11f, .085f, 5, false); const float k[6][7] = {{0, .28f, 0, .26f, .66f, .08f, .07f}, {0, .30f, 0, -.24f, .70f, -.04f, .07f}, {0, .32f, 0, .02f, .78f, -.22f, .065f}, {.16f, .52f, .05f, .40f, .86f, -.06f, .05f}, {-.15f, .55f, -.02f, -.36f, .94f, .12f, .05f}, {-.02f, .36f, .02f, -.04f, .72f, .26f, .06f}};
    for (auto& q : k) { m.color(1, 1, 1, 0); m.limb({q[0], q[1], q[2]}, {q[3], q[4], q[5]}, q[6], q[6] * .72f, 5, true); } }
  { Builder& m = b[M_ALGA]; for (int i = 0; i < 4; i++) { const float a = i * 1.7f; const V3 o{std::cos(a) * .12f, 0, std::sin(a) * .12f}, s{-std::sin(a), 0, std::cos(a)}; V3 p = o; float w = .05f; const int N = 5; for (int k = 1; k <= N; k++) { const float t = (float)k / N; const V3 q = o + V3{std::cos(a) * .16f * std::sin(t * 5 + i), t * (.78f + .12f * i), std::sin(a) * .16f * std::sin(t * 5 + i)}; const float v = .075f * (1 - t) + (k == N ? 0.f : .012f), c = .70f + .30f * t; m.color(c, c, c, 0); m.leaf(p + s * w, q + s * v, p - s * w); if (v > 0) m.leaf(q + s * v, q - s * v, p - s * w); p = q; w = v; } } }
  { Builder& m = b[M_WING]; m.color(1, 1, 1, 0); m.leaf({0, 0, .20f}, {.46f, .06f, .10f}, {0, 0, -.16f}); m.color(.82f, .82f, .86f, 0); m.leaf({.46f, .06f, .10f}, {.98f, 0, -.14f}, {0, 0, -.16f}); m.color(.90f, .90f, .92f, 0); m.leaf({0, .03f, .42f}, {.075f, .02f, .02f}, {0, 0, -.44f}); m.leaf({0, 0, -.30f}, {.10f, 0, -.60f}, {0, 0, -.52f}); }
  { Builder& m = b[M_FISH]; const V3 f{0, .06f, .52f}, k{0, .06f, -.34f}, u{0, .17f, .06f}; for (float s : {-1.f, 1.f}) { const V3 l{s * .16f, .05f, .10f}; m.color(1, 1, 1, 0); m.leaf(f, l, u); m.color(.98f, .96f, .92f); m.leaf(u, l, k); m.color(1, 1, 1, 0); m.leaf(k, {s * .20f, .08f, -.62f}, {0, .06f, -.48f}); m.leaf({s * .13f, .05f, .16f}, {s * .30f, .04f, -.02f}, {s * .11f, .05f, .02f}); } }
}

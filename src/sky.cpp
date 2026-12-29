// PALMO - il cielo: nebulose da mescolare con le mani, costellazioni disegnate, e le galassie viste da fuori.
#include "audio.h"
#include "font.h"
#include "game.h"
#include "game_util.h"

namespace {
constexpr int GX = 14, GY = 8, GZ = 12, GASN = 470; constexpr float CELL = .145f;
}

V3 Game::lightCol() const {
  if (cur < (int)gals.size()) for (const Body& b : gals[cur].bodies) if (b.type == B_STAR) { const float m = std::max(b.col.x, std::max(b.col.y, b.col.z)); const V3 c = b.col * (1 / std::max(.05f, m)); return (c.x > .95f && c.y > .6f && c.z > .25f && c.z < .45f) ? V3{1, 1, 1} : mix({1, 1, 1}, c, .55f); }
  return {1, 1, 1};
}

// ================================================================ nebulosa

// Il gas segue una griglia di velocita' che le mani spingono: per questo fa scie e mulinelli invece di teletrasportarsi.
void Game::updateGas(float dt) {
  if (!gasOn || level != GALAXY) { for (Gas& g : gas) g.s -= dt * .6f; gas.erase(std::remove_if(gas.begin(), gas.end(), [](const Gas& g) { return g.s <= 0; }), gas.end()); if (gas.empty()) gasVel.clear(); return; }
  if (gasVel.empty()) gasVel.assign(GX * GY * GZ, V3{});
  const V3 lo = galC - V3{GX * CELL * .5f, GY * CELL * .5f, GZ * CELL * .5f};
  for (int k = 0; k < 9 && gas.size() < (size_t)GASN; k++) {
    const V3 l{rng.f(-.92f, .92f), rng.f(-.48f, .48f), rng.f(-.78f, .78f)}; const float z = std::atan2(l.z, l.x) / (2 * PI) + .5f + rng.f(-.05f, .05f); const V3 hs = hue(std::floor(z * 5) / 5.f + .06f);
    gas.push_back({galC + rot(frame, l), {}, hs * .9f + V3{.06f, .06f, .06f}, 0, rng.f(0, 9)});
  }
  auto cell = [&](V3 p, int& x, int& y, int& z) { const V3 l = (p - lo) * (1 / CELL); x = (int)std::floor(l.x); y = (int)std::floor(l.y); z = (int)std::floor(l.z); return x >= 0 && y >= 0 && z >= 0 && x < GX - 1 && y < GY - 1 && z < GZ - 1; };
  auto at = [&](int x, int y, int z) -> V3& { return gasVel[(size_t)((z * GY + y) * GX + x)]; };
  std::vector<V3> old = gasVel;  // la spinta si allarga alle celle vicine e si spegne
  for (int z = 1; z < GZ - 1; z++) for (int y = 1; y < GY - 1; y++) for (int x = 1; x < GX - 1; x++) { auto o = [&](int a, int b, int c) { return old[(size_t)((c * GY + b) * GX + a)]; }; const V3 m = (o(x - 1, y, z) + o(x + 1, y, z) + o(x, y - 1, z) + o(x, y + 1, z) + o(x, y, z - 1) + o(x, y, z + 1)) * (1 / 6.f); at(x, y, z) = mix(o(x, y, z), m, damp(2.2f, dt)) * std::exp(-dt * .75f); }
  for (int s = 0; s < 2; s++) {
    Hand& h = hand[s]; if (!h.active) continue; const bool grab = h.held && h.kind == K_GAS; const V3 c = in.flat ? h.p : grab ? h.p : h.palm;
    for (int z = 0; z < GZ; z++) for (int y = 0; y < GY; y++) for (int x = 0; x < GX; x++) {
      const V3 p = lo + V3{x * CELL, y * CELL, z * CELL}, o = c - p; const float l = len(o); if (l > .55f) continue;
      const float f = std::exp(-l * l / .028f); if (f > .01f) at(x, y, z) = mix(at(x, y, z), h.v * .85f, damp(11 * f, dt));
      if (grab && l > .02f) at(x, y, z) += (o * (1 / l) * 1.5f + cross(o * (1 / l), {0, 1, 0}) * .9f) * (dt * smooth(.55f, .10f, l) * 2.2f);
    }
  }
  for (Gas& g : gas) {
    g.s = std::min(1.f, g.s + dt * .7f); int x, y, z; V3 v{};
    if (cell(g.p, x, y, z)) { const V3 l = (g.p - lo) * (1 / CELL); const float fx = l.x - x, fy = l.y - y, fz = l.z - z; v = mix(mix(mix(at(x, y, z), at(x + 1, y, z), fx), mix(at(x, y + 1, z), at(x + 1, y + 1, z), fx), fy), mix(mix(at(x, y, z + 1), at(x + 1, y, z + 1), fx), mix(at(x, y + 1, z + 1), at(x + 1, y + 1, z + 1), fx), fy), fz); }
    v += V3{std::sin(g.p.y * 5 + time * .3f + g.ph), std::sin(g.p.z * 4 - time * .25f + g.ph), std::sin(g.p.x * 5 + time * .2f)} * .016f;
    const V3 o = g.p - galC; const float d = len(o); if (d > 1.0f) v += o * (-(d - 1.f) / d * .6f);
    const V3 e = g.p - head; const float de = len(e); if (de < .32f) v += e * ((.32f - de) / de * 2);
    g.v = mix(g.v, v, damp(5, dt)); g.p += g.v * dt;
    for (int s = 0; s < 2; s++) { Hand& h = hand[s]; if (h.active && h.held && h.kind == K_GAS && len(g.p - h.p) < .048f && g.s > .3f) { gasC[s] += g.c; gasN[s] += 1; g.s = -1; h.buzz(.10f + .5f * sat(gasN[s] / 200), .02f); if ((squeak -= .02f) < 0) { squeak = .16f; audioEvent(SFX_POP, 180 + 2.2f * gasN[s], .07f, pan(h.p)); } break; } }
  }
  gas.erase(std::remove_if(gas.begin(), gas.end(), [](const Gas& g) { return g.s < 0; }), gas.end());
  for (int s = 0; s < 2; s++) if (hand[s].held && hand[s].kind == K_GAS && gasN[s] >= 40 && gasN[s] < 42) { popup(hand[s].p + V3{0, .07f, 0}, "PRONTA", STAR); hand[s].buzz(.9f, .1f); gasN[s] += 2; gasC[s] = gasC[s] * ((gasN[s]) / (gasN[s] - 2)); }
}

// ================================================================ costellazioni

// Si disegna nello spazio della galassia, nel punto esatto in cui sta la mano. Le stelle disegnate non hanno massa ne' corpo:
// i pianeti ci passano in mezzo e non se ne accorgono.
V3 Game::penAt(const Hand& h) const {
  if (!in.flat) return h.p;
  const V3 n = rot(frame, {0, 0, -1}); const float k = dot(in.rayD, n);  // col puntatore: sul piano che taglia la galassia a meta'
  return in.rayO + in.rayD * (k > .2f ? clampf(dot(galC - in.rayO, n) / k, .3f, 3.f) : .95f);
}

int Game::starAt(V3 p) const {
  int b = -1; float best = .034f; const Constel& c = ink();
  for (int i = 0; i < (int)c.stars.size(); i++) { const float d = len(inkPos(c.stars[i]) - p); if (d < best) { best = d; b = i; } }
  return b;
}

void Game::updatePen(float) {
  if (!drawing || level != GALAXY) { penOn = false; return; }
  Constel& c = ink();
  if (penStar >= (int)c.stars.size()) { penStar = -1; penOn = false; }  // annullato mentre si disegnava: la stella di partenza non c'e' piu'
  auto star = [&](V3 p) {
    int i = starAt(p);
    if (i < 0 && c.stars.size() < 400) { c.scol.resize(c.stars.size(), 0); c.stars.push_back(rot(conj(frame), p - galC)); c.scol.push_back((uint8_t)penCol); i = (int)c.stars.size() - 1; audioEvent(SFX_CHIME, audioNote(4 + i % 11), .22f, pan(p)); boom(p, STAR, 10, .10f, .6f, .006f); }
    return i;
  };
  auto link1 = [&](int a, int b) { if (a < 0 || b < 0 || a == b) return; for (auto& l : c.links) if ((l.first == a && l.second == b) || (l.second == a && l.first == b)) return; c.col.resize(c.links.size(), 0); c.links.push_back({a, b}); c.col.push_back((uint8_t)penCol); };
  // Lo specchio: ogni stella ha la sua gemella dall'altra parte della galassia.
  auto twin = [&](int a) { if (a < 0) return -1; V3 q = c.stars[(size_t)a]; if (std::fabs(q.x) < .017f) return a; q.x = -q.x; for (int i = 0; i < (int)c.stars.size(); i++) if (len(c.stars[(size_t)i] - q) < .020f) return i; if (c.stars.size() >= 400) return -1; c.scol.resize(c.stars.size(), 0); c.stars.push_back(q); c.scol.push_back((uint8_t)penCol); boom(inkPos(q), STAR, 10, .10f, .6f, .006f); return (int)c.stars.size() - 1; };
  auto link = [&](int a, int b) { link1(a, b); if (mirror && a >= 0 && b >= 0) { const int x = twin(a), y = twin(b); link1(x, y); } };
  for (Hand& h : hand) {
    if (!h.active || !h.held || h.kind != K_PEN) continue;
    const V3 p = penAt(h);
    if (!penOn) { penOn = true; penStar = star(p); h.buzz(.5f, .04f); }
    penNow = p;
    // Fermandosi un attimo su un punto si posa una stella e il tratto continua da li'.
    h.far = len(h.v) < .10f ? h.far + in.dt : 0;
    if (h.far > .55f && penStar >= 0 && len(inkPos(c.stars[penStar]) - p) > .042f) { const int k = star(p); link(penStar, k); if (k >= 0) penStar = k; h.far = 0; h.buzz(.5f, .04f); }
    return;
  }
  if (penOn) {  // lasciato: l'ultima stella chiude il tratto
    penOn = false; if (penStar >= 0 && penStar < (int)c.stars.size() && len(inkPos(c.stars[penStar]) - penNow) > .036f) link(penStar, star(penNow));
    penStar = -1; save();
  }
}

// L'ultimo tratto, con le stelle rimaste senza legami.
void Game::undoInk() {
  Constel& c = ink(); if (c.links.empty()) { if (!c.stars.empty()) c.stars.pop_back(); if (c.scol.size() > c.stars.size()) c.scol.resize(c.stars.size()); return; }
  const std::pair<int, int> e = c.links.back(); c.links.pop_back(); if (c.col.size() > c.links.size()) c.col.resize(c.links.size());
  while (!c.stars.empty()) { const int k = (int)c.stars.size() - 1; bool used = k != e.first && k != e.second; for (auto& l : c.links) used |= l.first == k || l.second == k; if (used) break; c.stars.pop_back(); }
  if (c.scol.size() > c.stars.size()) c.scol.resize(c.stars.size());
}

void Game::drawInk() {
  const float k = smooth(0, 1, gal) * (1 - smooth(0, .9f, uni)); if (k < .02f) return;
  const Constel& c = ink(); const float al = drawing ? 1.f : .80f, z = galView().z;
  auto P = [&](V3 q) { return galView().at(inkPos(q)); }; auto near = [&](V3 p) { return smooth(.10f, .22f, len(p - head)); };  // niente luci addosso agli occhi
  for (size_t i = 0; i < c.stars.size(); i++) { const V3 p = P(c.stars[i]); const float tw = (.78f + .22f * std::sin(time * 2.1f + i * 1.7f)) * al * k * near(p); const int sc = c.starCol(i); const float lit = i < songGlow.size() ? songGlow[i] : 0.f; point(p, .0150f * z * (1 + 1.6f * lit), mix(sc ? INK[sc] : V3{1, .93f, .78f}, {1, 1, 1}, .35f + .4f * lit), tw + lit); point(p, .042f * z * (1 + 1.4f * lit), INK[sc], (.20f + .7f * lit) * tw); }
  for (size_t i = 0; i < c.links.size(); i++) {
    const auto& l = c.links[i]; if (l.first >= (int)c.stars.size() || l.second >= (int)c.stars.size()) continue; const V3 a = P(c.stars[l.first]), b = P(c.stars[l.second]), e = norm(b - a) * std::min(.011f * z, len(b - a) * .3f); const float ga = (size_t)l.first < songGlow.size() ? songGlow[(size_t)l.first] : 0.f, gb = (size_t)l.second < songGlow.size() ? songGlow[(size_t)l.second] : 0.f, lit = std::max(ga, gb);
    line(a + e, b - e, .0024f * z * (1 + .9f * lit), INK[c.linkCol(i)], std::min(1.f, .75f + .5f * lit) * al * k * std::min(near(a), near(b))); if (songLive && std::fabs(ga - gb) > .05f) { const V3 q = mix(ga > gb ? a : b, ga > gb ? b : a, sat((1 - lit) * 1.6f)); point(q, .016f * z, {1, 1, 1}, .9f * k); point(q, .040f * z, INK[c.linkCol(i)], .6f * k); }
  }
  if (!drawing) return;
  if (penOn && penStar >= 0 && penStar < (int)c.stars.size()) { const V3 s0 = c.stars[(size_t)penStar]; line(P(s0), penNow, .0020f, INK[penCol], .95f); point(penNow, .020f, INK[penCol], .9f); if (mirror) { V3 m = rot(conj(frame), penNow - galC); m.x = -m.x; const V3 a = P(V3{-s0.x, s0.y, s0.z}), b = P(m); line(a, b, .0020f, INK[penCol], .7f); point(b, .018f, INK[penCol], .7f); } }
  for (const Hand& h : hand) if (h.active && !(h.held && h.kind == K_PEN) && (!in.flat || &h == &hand[1])) { const V3 p = penAt(h); const int s = starAt(p); const V3 q = s >= 0 ? P(c.stars[s]) : p; ring(q, norm(head - q), s >= 0 ? .017f : .009f, .0011f, s >= 0 ? WARM : ICE, s >= 0 ? .95f : .55f, 22); }
}

// ================================================================ le galassie da fuori

V3 Game::galaxySlot(int i) const { const float a = (i - (gals.size() - 1) * .5f) * .40f; return seatPos({std::sin(a) * .66f, -.13f + .03f * (i & 1), -std::cos(a) * .66f}); }

void Game::leaveGalaxy() {
  if (level != GALAXY) return;
  level = UNIVERSE; gasOn = drawing = false; timeK = 1; twoVoid = twoBody = false; for (Hand& h : hand) h.kind = K_NONE;
  Galaxy& g = gals[cur]; g.show = 1.6f; audioEvent(SFX_WHOOSH, 0, .9f, 0); audioEvent(SFX_HUM, 110, .3f, 0); boom(g.p, hue(g.hue), 120, .7f, 1.2f, .010f);
  for (Hand& h : hand) h.buzz(1, .25f);
  if (teachOnce(L_UNIVERSE)) say(g.name.c_str(), "UN PIZZICO NEL VUOTO NE CREA UN'ALTRA, DUE MANI LA RIAPRONO", 10, 85);
  save();
}

void Game::enterGalaxy(int i) {
  if (level != UNIVERSE || i < 0 || i >= (int)gals.size()) return;
  if (i != cur) for (Galaxy& g : gals) for (Body& b : g.bodies) if (b.w) freeSlot(*b.w);
  cur = i; level = GALAXY; galScale = .35f; seeds.clear();
  if (!body(homeId)) { homeId = 0; float best = -1; for (Body& b : bodies()) if (b.w && b.w->life > best) { best = b.w->life; homeId = b.id; home = b.w; } }
  for (Hand& h : hand) h.kind = K_NONE;
  audioEvent(SFX_WHOOSH, 0, .9f, 0); for (int k = 0; k < 5; k++) audioEvent(SFX_CHIME, audioNote(5 + k * 2), .10f, .3f * std::sin(k * 2.f));
  say(gals[cur].name.c_str(), "", 3.5f, 87 + (i & 1)); save();
}

void Game::updateUniverse(float dt) {
  uni += ((level == UNIVERSE ? 1.f : 0.f) - uni) * damp(3.2f, dt); if (uni < .004f && level != UNIVERSE) uni = 0;
  if (uni <= 0) return;
  for (int i = 0; i < (int)gals.size(); i++) {
    Galaxy& g = gals[i]; bool grab = false; for (const Hand& h : hand) grab |= h.active && h.held && h.kind == K_GALAXY && h.idx == i;
    if (!grab) { g.v += ((galaxySlot(i) - g.p) * 14.f - g.v * 6.f) * std::min(dt, .03f); g.p += g.v * dt; g.show += (1 - g.show) * damp(4, dt); }
    g.spin += dt * .35f;
  }
}

// ================================================================ disegno

void Game::drawSky() {
  DrawList& d = draw;
  // Gas
  for (const Gas& g : gas) { point(g.p, -(.082f + .024f * std::sin(g.ph * 3)), g.c, .150f * sat(g.s) * (1 + .8f * sat(len(g.v) * 1.6f))); if (g.ph > 7.2f) point(g.p, .007f, mix(g.c, {1, 1, 1}, .5f), .8f * sat(g.s)); }  // sbuffi larghi, e qualche granello che luccica
  for (int s = 0; s < 2; s++) if (hand[s].held && hand[s].kind == K_GAS) { const V3 c = gasN[s] > 0 ? gasC[s] * (1 / gasN[s]) : ICE; const float k = .012f + .030f * sat(gasN[s] / 200); point(hand[s].p, k * 3, c, .9f); point(hand[s].p, k * 1.2f, {1, 1, 1}, sat(gasN[s] / 60)); if (gasN[s] >= 40) ring(hand[s].p, norm(head - hand[s].p), k * 2.2f, .0014f, STAR, .8f, 26); }
  // Galassie
  if (uni > .01f) for (int i = 0; i < (int)gals.size(); i++) {
    const Galaxy& g = gals[i]; const float k = smooth(0, 1, uni) * g.show, r = .082f * k; const V3 up = rot(frame, norm({.25f * std::sin(g.id * 1.7f), .82f, .52f})), x = perp(up), y = cross(up, x); const V3 c1 = hue(g.hue), c2 = hue(g.hue + .22f);
    for (int j = 0; j < 230; j++) { const float t = hash1(j * 3u + g.id * 977u), q = std::sqrt(t), a = q * 5.2f + (j & 1 ? PI : 0) + (hash1(j * 3u + 1) - .5f) * .85f - g.spin; const V3 p = g.p + (x * std::cos(a) + y * std::sin(a)) * (r * q) + up * (r * .10f * (hash1(j * 3u + 2) - .5f) * (1.3f - q)); point(p, r * (.030f + .055f * hash1(j * 7u)), mix(mix(mix(STAR, c1, sat(q * 2)), c2, sat(q * 2 - 1)), {1, 1, 1}, .30f), .75f * uni); }
    for (int j = 0; j < 14; j++) { const float a = j * 2.4f - g.spin * .8f, q = .15f + .75f * j / 14; point(g.p + (x * std::cos(a) + y * std::sin(a)) * (r * q), -r * .34f, mix(c1, c2, q), .22f * uni); }
    point(g.p, r * .75f, mix(STAR, c1, .3f), .55f * uni); point(g.p, r * .22f, {1, 1, 1}, .8f * uni);
    for (const auto& l : g.ink.links) if (l.first < (int)g.ink.stars.size() && l.second < (int)g.ink.stars.size()) line(g.p + rot(frame, g.ink.stars[l.first]) * (r * 1.15f), g.p + rot(frame, g.ink.stars[l.second]) * (r * 1.15f), r * .010f, ICE, .55f * uni);  // anche da fuori si vedono i disegni
    int n = 0; for (const Body& b : g.bodies) if (b.w) { const float a = n * 2.4f - g.spin * 1.4f, q = .45f + .11f * (n % 5); point(g.p + (x * std::cos(a) + y * std::sin(a)) * (r * q), r * .15f, mix({.8f, .6f, .45f}, hue(b.w->g.glow), sat(b.w->life * 2)), uni); n++; }
    bool hot = false; for (const Hand& h : hand) hot |= h.active && ((h.hover == K_GALAXY && !h.held && h.hidx == i) || (h.held && h.kind == K_GALAXY && h.idx == i));
    label(g.name, g.p - V3{0, r + .022f, 0}, .013f, hot ? STAR : ICE, (hot ? 1.f : .75f) * uni); label(n == 1 ? "1 MONDO" : std::to_string(n) + " MONDI", g.p - V3{0, r + .040f, 0}, .0080f, MINT, .75f * uni); if (hot) ring(g.p, norm(head - g.p), r * 1.18f, .0014f, WARM, .8f, 34);
  }
  (void)d;
}

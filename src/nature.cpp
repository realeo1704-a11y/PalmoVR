// PALMO - la natura che risponde alle mani, senza afferrare niente: basta sfiorarla.
//   dita nel mare        : l'acqua si apre, e alla luce crescono i coralli
//   dito su una montagna : nasce una sorgente, e il fiume segue il dito fino al mare
//   mano che accarezza   : il bosco si piega e dietro si aprono i fiori
//   mano posata e ferma  : resta la sua impronta, fatta di fiori
//   palmo destro in su   : ci cresce un albero, da piantare dove si vuole
//   punta del dito       : la seguono uccelli e pesci, anche da un mondo all'altro
//   viso vicinissimo     : si vedono le cose piccole
//   mondo all'orecchio   : si sente da dentro, come una conchiglia
#include "audio.h"
#include "font.h"
#include "game.h"
#include "game_util.h"

#include <functional>
#include <queue>

namespace {
constexpr float STEP = .012f;                                  // passo del fiume, in radianti
constexpr int TIPS[4] = {J_INDEX + 4, J_MIDDLE + 4, J_RING + 4, J_LITTLE + 4};
const V3 BLOSSOM[5] = {{1.f, .50f, .66f}, {1.f, .78f, .34f}, {.96f, .94f, .98f}, {.72f, .52f, 1.f}, {1.f, .46f, .36f}};
const V3 PETAL[6] = {{1.f, .42f, .60f}, {1.f, .80f, .30f}, {.97f, .96f, 1.f}, {.60f, .56f, 1.f}, {1.f, .56f, .34f}, {.95f, .46f, .92f}};

inline int nearestOn(const std::vector<V3>& v, const std::vector<int>& nb, V3 n, int c) {
  float best = dot(v[(size_t)c], n);
  for (;;) { int b = c; for (int k = 0; k < 6; k++) { const int i = nb[(size_t)(c * 6 + k)]; if (i < 0) continue; const float d = dot(v[(size_t)i], n); if (d > best) { best = d; b = i; } } if (b == c) return c; c = b; }
}
// Raggio esatto della superficie disegnata in una direzione: il punto sta su uno dei triangoli attorno alla cella piu' vicina.
template <class H> float surfaceOn(const std::vector<V3>& v, const std::vector<int>& nb, V3 n, int c, H h) {
  auto P = [&](int i) { return v[(size_t)i] * (1 + terrainDisp(h(i))); };
  const V3 a = P(c);
  for (int i = 0; i < 6; i++) {
    const int p = nb[(size_t)(c * 6 + i)]; if (p < 0) continue;
    for (int k = i + 1; k < 6; k++) {
      const int q = nb[(size_t)(c * 6 + k)]; if (q < 0) continue;
      bool side = false; for (int j = 0; j < 6; j++) side |= nb[(size_t)(p * 6 + j)] == q;
      if (!side) continue;
      const V3 b = P(p), d = P(q); const float s1 = dot(cross(a, b), n), s2 = dot(cross(b, d), n), s3 = dot(cross(d, a), n), e = 1e-7f;
      if (!((s1 >= -e && s2 >= -e && s3 >= -e) || (s1 <= e && s2 <= e && s3 <= e))) continue;
      const V3 m = cross(b - a, d - a); const float den = dot(m, n); if (std::fabs(den) > 1e-9f) return dot(m, a) / den;
    }
  }
  return 1 + terrainDisp(h(c));
}
}  // namespace

float Game::surf(V3 n, int c) const { return surfaceOn(ico.v, nb, n, c, [&](int i) { return cells[(size_t)i].h; }); }
int Game::nearestMini(V3 n, int c) const { return nearestOn(ico.v, nbM, n, c); }

// ================================================================ dita che sfiorano

void Game::updateTouch(float dt) {
  for (int s = 0; s < 2; s++) {
    Touch& t = touch[s]; const Hand& h = hand[s]; const bool was = t.on; const V3 old = t.n;
    t.on = false; t.alt = 9;
    if (level != WORLD || gal > .05f || introT >= 0 || two || pressT > 0 || !h.active || (h.held && h.kind != K_NONE)) { t.speed = 0; continue; }
    V3 p; bool any = false;
    if (in.flat) {  // il puntatore, quando non trascina, e' un dito posato sul mondo
      const V3 o = planetPos - in.rayO; const float b = dot(o, in.rayD), q = b * b - dot(o, o) + R() * R() * 1.02f;
      if (in.press || h.hover != K_PLANET || q <= 0) { t.speed = 0; continue; }
      p = in.rayO + in.rayD * (b - std::sqrt(q)); any = true;
    } else {
      if (h.held) { t.speed = 0; continue; }
      float best = 9; for (int k : TIPS) { const float d = len(h.j[k] - planetPos); if (d < best) { best = d; p = h.j[k]; any = true; } }
    }
    if (!any) continue;
    const V3 o = p - planetPos; const float d = len(o); if (d > R() + .30f || d < R() * .35f) { t.speed = 0; continue; }
    t.p = p; t.n = rot(conj(pq), norm(o)); t.cell = nearest(t.n, t.cell); t.alt = in.flat ? 0.f : d - surf(t.n, t.cell) * R();
    t.on = t.alt < .05f;
    const float v = was && dt > 0 ? angleBetween(old, t.n) * R() / dt : 0.f; t.speed += (std::min(v, 2.f) - t.speed) * damp(14, dt);
  }
  for (int s = 0; s < 2; s++) {  // la carezza si fa con tutta la mano: vale il punto piu' vicino, dita o palmo
    Touch& t = rub[s]; const Hand& h = hand[s];
    t.on = false; if (in.flat) { t = touch[s]; continue; }
    if (level != WORLD || gal > .05f || introT >= 0 || two || pressT > 0 || !h.active || h.held) { t.speed = 0; continue; }
    float best = 9; for (int f = 0; f < 4; f++) for (int k = 1; k < 4; k++) { const V3 q = h.j[TIPS[f] - 3 + k]; const float d = len(q - planetPos); if (d < best) { best = d; t.p = q; } }
    if (const float d = len(h.palm - planetPos) - .010f; d < best) { best = d; t.p = h.palm; }
    if (best > R() + .10f || best < R() * .35f) { t.speed = 0; continue; }
    t.n = rot(conj(pq), norm(t.p - planetPos)); t.cell = nearest(t.n, t.cell); t.alt = best - surf(t.n, t.cell) * R(); t.on = t.alt < .040f;
    const float v = t.on ? len(flatten(h.v - planetVel, norm(t.p - planetPos))) : 0.f; t.speed += (std::min(v, 2.f) - t.speed) * damp(14, dt);  // la velocita' e' quella della mano: il punto di contatto puo' saltare da un dito all'altro
  }
}

// ================================================================ il mare che si apre

void Game::updateSea(float dt) {
  for (int s = 0; s < 2; s++) {
    const Touch& t = touch[s]; const float want = t.on && cells[t.cell].h < -.015f ? smooth(.014f, -.004f, t.alt) : 0.f, k0 = dipK[s];
    if (want > 0) dipN[s] = dipK[s] < .05f ? t.n : norm(mix(dipN[s], t.n, damp(11, dt)));
    dipK[s] += (want - dipK[s]) * damp(want > dipK[s] ? 5.f : 1.2f, dt); if (dipK[s] < .004f) dipK[s] = 0;
    if (dipK[s] > .30f && k0 <= .30f && want > 0) { audioEvent(SFX_SPLASH, 0, .28f, pan(t.p)); audioEvent(SFX_BLUB, 210, .30f, pan(t.p)); hand[s].buzz(.35f, .06f); }
    if (dipK[s] > .7f && lifeAvg > .10f && teachOnce(L_SEA)) say("SOTTO IL MARE", "ALLA LUCE CRESCONO I CORALLI", 7, 90);
    if (dipK[s] > .3f && rng.f() < dt * 16) { const V3 n = norm(dipN[s] + rng.dir() * .12f); spawn(rot(pq, n) * .97f, rot(pq, n) * rng.f(.10f, .25f), {.70f, .92f, 1.f}, .9f, rng.f(.010f, .022f), 0); }
  }
  // La barriera si allarga come il bosco, ma solo dove l'acqua non e' ne' gelata ne' bollente; la luce delle dita la sveglia.
  if ((reefT += dt * std::min(timeK, 6.f)) < .25f) return;
  const float step = std::min(reefT, .5f); reefT = 0;
  for (int i = 0; i < NV; i++) {
    Cell& c = cells[i]; if (c.h > -.012f || c.h < -.92f) continue;
    float nl = 0; int k = 0; for (int q = 0; q < 6; q++) { const int o = nb[i * 6 + q]; if (o >= 0 && cells[o].h <= 0) { nl += cells[o].life; k++; } } if (k) nl /= k;
    const float t = localTemp(home->temp, c.n.y, 0), cap = smooth(-.50f, -.18f, t) * (1 - smooth(.85f, 1.1f, t)) * (1 - .45f * smooth(.3f, .9f, -c.h));
    float light = 0; for (int s = 0; s < 2; s++) if (dipK[s] > .2f) light = std::max(light, dipK[s] * smooth(.23f, .10f, len(c.n - dipN[s])));
    c.life = clampf(c.life + step * (c.life < cap ? (.0010f + .055f * nl) * lifeAvg * (cap - c.life) + .30f * light * (cap - c.life) : (cap - c.life) * .06f), 0, 1);
  }
}

// ================================================================ fiumi

void Game::seaDistance() {  // quante celle mancano al mare, da ogni punto: un fiume non resta mai bloccato in una conca
  toSea.assign(NV, -1); std::vector<int> q; q.reserve(NV);
  for (int i = 0; i < NV; i++) if (cells[i].h <= 0) { toSea[i] = 0; q.push_back(i); }
  for (size_t k = 0; k < q.size(); k++) for (int j = 0; j < 6; j++) { const int o = nb[q[k] * 6 + j]; if (o >= 0 && toSea[o] < 0) { toSea[o] = toSea[q[k]] + 1; q.push_back(o); } }
}

// La strada che un fiume farebbe da solo: non la piu' corta, ma una lunga, per le valli, con poche salite e lontana dalla costa finche' puo'.
void Game::planRoute(int from) {
  std::vector<float> cost(NV, 1e9f); std::vector<int> prev(NV, -1), steps(NV, 0); std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<std::pair<float, int>>> q;
  route.clear(); routeAt = 0; cost[from] = 0; q.push({0, from}); int best = -1; float bs = -1e9f;
  while (!q.empty()) {
    const std::pair<float, int> e = q.top(); q.pop(); const int a = e.second; if (e.first > cost[a]) continue;
    if (toSea[a] == 1) { const float s = std::min(steps[a], 24) - (e.first - steps[a]) * 1.1f - std::max(0, steps[a] - 24) * 1.5f + .8f * hash1((uint32_t)a + seed); if (s > bs) { bs = s; best = a; } }
    if (steps[a] > 34) continue;
    for (int k = 0; k < 6; k++) { const int b = nb[a * 6 + k]; if (b < 0 || cells[b].h <= 0) continue; const float c = e.first + 1 + 26 * std::max(0.f, cells[b].h - cells[a].h) + (toSea[b] <= 1 ? .9f : toSea[b] == 2 ? .35f : 0.f); if (c < cost[b]) { cost[b] = c; prev[b] = a; steps[b] = steps[a] + 1; q.push({c, b}); } }
  }
  if (best < 0) return;
  for (int k = 0; k < 6; k++) { const int o = nb[best * 6 + k]; if (o >= 0 && cells[o].h <= 0) { route.push_back(o); break; } }
  for (int a = best; a >= 0; a = prev[a]) route.push_back(a);
  std::reverse(route.begin(), route.end());
}

// Lungo le rive l'acqua non manca mai, e gli alberi si fanno piu' fitti.
void Game::bankOf(const River& r) {
  for (int i = 0; i < NV; i++) {
    if (cells[i].h <= 0) continue; float d = 9; for (const V3& p : r.p) d = std::min(d, len(p - cells[i].n));
    if (d < .080f) bank.push_back(i);
  }
  for (Site& s : sites) { float d = 9; for (const V3& p : r.p) d = std::min(d, len(p - s.n)); if (d < .024f) s.blocked = true; else if (d < .095f) s.thr = std::min(s.thr, .30f); }
}

void Game::updateRivers(float dt) {
  World& w = *home; const bool busy = !w.rivers.empty() && !w.rivers.back().done;
  for (int s = 0; s < 2; s++) {
    const Touch& t = touch[s]; bool ok = !busy && w.rivers.size() < 6 && t.on && t.alt < .016f && t.speed < .045f && cells[t.cell].h > .34f;
    if (ok) for (const River& r : w.rivers) ok = ok && len(r.p[0] - t.n) > .20f;
    if (!ok) { springT[s] = std::max(0.f, springT[s] - dt * 2); continue; }
    springT[s] += dt; hand[s].buzz(.10f + .25f * springT[s], .02f);
    if (rng.f() < dt * 30) spawn(rot(pq, t.n) * (surf(t.n, t.cell) + .01f), rot(pq, t.n) * .25f + rng.dir() * .15f, RAINC, .6f, .016f, 1);
    if (springT[s] < (in.flat ? 1.1f : .55f)) continue;
    springT[s] = 0; w.rivers.push_back({{t.n}, false}); streamN = t.n; streamCell = t.cell; streamHand = s; streamWait = streamLen = 0; streamGo = .02f; route.clear(); streamDir = perp(t.n); w.newRib = ribNew = true;
    audioEvent(SFX_BLUB, 240, .5f, pan(t.p)); audioEvent(SFX_SPLASH, 0, .22f, pan(t.p)); for (int k = 0; k < 3; k++) audioEvent(SFX_CHIME, audioNote(8 + k * 2), .10f, pan(t.p)); hand[s].buzz(.8f, .10f);
    popup(toWorld(rot(pq, t.n) * 1.25f), "UNA SORGENTE", ICE);
    return;
  }
  if (busy) {
    River& r = w.rivers.back(); const Touch& t = touch[streamHand]; const float a = angleBetween(t.n, streamN); const bool lead = t.on && t.alt < .035f && a < 1.1f;
    // Il fiume insegue il dito; se il dito si ferma lo aspetta un poco, poi continua da solo verso il mare.
    float go = .50f * dt; streamWait = lead && a < .045f ? streamWait + dt : 0; if (lead && a < .045f && streamWait < 1.2f) go = 0; else if (lead && a >= .045f) go = clampf(a * 3.2f, .35f, 2.6f) * dt;
    for (streamGo += go; streamGo >= STEP && !r.done; streamGo -= STEP) {
      streamCell = nearest(streamN, streamCell);
      if (cells[streamCell].h <= 0) { r.p.push_back(norm(streamN + streamDir * .030f)); r.done = true; break; }
      V3 want; if (lead && a >= .045f) { want = flatten(t.n - streamN, streamN); route.clear(); }
      else {
        if (route.empty()) planRoute(streamCell);
        while (routeAt + 1 < (int)route.size() && len(cells[route[routeAt]].n - streamN) < .045f) routeAt++;
        if (route.empty()) { r.done = true; break; }
        want = norm(flatten(cells[route[routeAt]].n - streamN, streamN)); want += cross(streamN, want) * (.55f * std::sin(streamLen * 38) * smooth(0, .06f, streamLen));  // con le sue anse
      }
      streamDir = norm(flatten(mix(streamDir, norm(want), lead ? .45f : .30f), streamN)); streamN = norm(streamN + streamDir * STEP); streamLen += STEP;
      if (len(r.p.back() - streamN) > .024f) { r.p.push_back(streamN); w.newRib = ribNew = true; if (r.p.size() % 4 == 0) audioEvent(SFX_BLUB, rng.f(260, 420), .10f, pan(toWorld(rot(pq, streamN)))); if (lead) hand[streamHand].buzz(.18f, .02f); }
      for (size_t o = 0; o + 1 < w.rivers.size() && !r.done; o++) for (const V3& k : w.rivers[o].p) if (len(k - streamN) < .020f && r.p.size() > 3) { r.p.push_back(k); r.done = true; break; }  // due fiumi che si incontrano diventano uno
      if (r.p.size() > 130) r.done = true;
    }
    if (rng.f() < dt * 50) spawn(rot(pq, streamN) * (surf(streamN, streamCell) + .012f), rot(pq, streamN) * .22f + rng.dir() * .18f, RAINC, .5f, .014f, 1);
    if (r.done) {
      for (int k = 0; k < 2; k++) for (size_t i = 1; i + 1 < r.p.size(); i++) r.p[i] = norm(r.p[i] * 2 + r.p[i - 1] + r.p[i + 1]);  // anse morbide
      bankOf(r); w.newRib = ribNew = true; draw.planetDirty = true;
      const V3 e = toWorld(rot(pq, r.p.back())); audioEvent(SFX_SPLASH, 0, .4f, pan(e)); for (int k = 0; k < 4; k++) audioEvent(SFX_MARIMBA, audioNote(4 + k * 2), .14f, pan(e)); hand[streamHand].buzz(.6f, .12f);
      for (int k = 0; k < 24; k++) spawn(rot(pq, r.p.back()), rot(pq, r.p.back()) * rng.f(.3f, .8f) + rng.dir() * .35f, {.75f, .9f, 1}, .9f, .018f, 1);
      if (teachOnce(L_RIVER)) say("IL TUO FIUME", "LUNGO LE RIVE IL BOSCO CRESCE PI" U_GRAVE " FITTO", 7, 91);
    }
  }
  if ((bankT += dt * std::min(timeK, 8.f)) > .4f) {
    const float k = std::min(bankT, .8f); bankT = 0;
    for (int i : bank) { Cell& c = cells[i]; c.m = std::max(c.m, .85f); const float cap = (1 - smooth(.45f, .80f, c.h) * .85f) * lifeCap(localTemp(home->temp, c.n.y, c.h) + bias[i]); if (c.life < cap && c.scorch < .3f) c.life += k * .045f * (cap - c.life); }
  }
}

// Un nastro d'acqua posato sulle terre. fine = mondo in mano, altrimenti la griglia dei mondi piccoli.
void Game::buildRibbon(const World& w, bool fine, std::vector<WaterV>& out) const {
  out.clear(); const V3 col = mix(paletteOf(w.g).shallow, V3{.55f, .85f, 1.f}, .38f); int c = 0;
  auto top = [&](V3 n) {
    if (fine) { c = nearest(n, c); const float r = surf(n, c); return r > 1.0005f ? r + .0035f : 1.0020f; }
    c = nearestMini(n, c); const float r = surfaceOn(ico.v, nbM, n, c, [&](int i) { return w.c[(size_t)i].h; }); return r > 1.0005f ? r + .006f : 1.004f;
  };
  for (const River& r : w.rivers) {
    const int m = (int)r.p.size(); if (m < 2) continue; c = 0; float u = 0; WaterV a[2], b[2]; std::vector<float> drop((size_t)m); int cliff = 0;
    for (int i = 0; i < m; i++) { const V3 q = r.p[(size_t)std::max(0, i - 1)], e = r.p[(size_t)std::min(m - 1, i + 1)]; drop[(size_t)i] = (top(q) - top(e)) / std::max(.01f, len(e - q)); if (drop[(size_t)i] > drop[(size_t)cliff]) cliff = i; }
    c = 0;  // ogni fiume ha almeno una cascata: il suo salto piu' ripido
    for (int i = 0; i < m; i++) {
      const V3 n = r.p[(size_t)i], q = r.p[(size_t)std::max(0, i - 1)], e = r.p[(size_t)std::min(m - 1, i + 1)], t = cross(n, norm(e - q)); if (i) u += len(n - q);
      const float wide = (.0048f + .0072f * smooth(0, 22, (float)i) + (i + 3 > m && r.done ? .006f * (i + 3 - m) : 0.f)) * (fine ? 1.f : 1.7f);
      const float fall = std::max(smooth(.40f, .95f, drop[(size_t)i]), std::abs(i - cliff) < 2 && drop[(size_t)cliff] > .05f ? .85f : 0.f);
      for (int s = 0; s < 2; s++) { const V3 k = norm(n + t * (s ? wide : -wide)); b[s] = {k * std::max(top(k), top(n) - .004f), n, u, s ? 1.f : -1.f, fall, 1, col}; }
      if (i) { out.push_back(a[0]); out.push_back(b[0]); out.push_back(a[1]); out.push_back(a[1]); out.push_back(b[0]); out.push_back(b[1]); }
      a[0] = b[0]; a[1] = b[1];
    }
  }
  for (const Lake& l : w.lakes) {  // un lago: un disco d'acqua ferma, dal bordo irregolare
    const V3 x = perp(l.n), z = cross(l.n, x); const float hi = 1 + terrainDisp(std::max(.012f, l.h)) + (fine ? .0030f : .006f); V3 q; const int N1 = 30;
    for (int i = 0; i <= N1; i++) { const float an = 2 * PI * (i % N1) / N1, rr = l.r * (.90f + .07f * std::sin(an * 3 + l.n.x * 20) + .05f * std::sin(an * 5 + l.n.z * 30)); const V3 p = norm(l.n + (x * std::cos(an) + z * std::sin(an)) * rr) * hi; if (i) { out.push_back({l.n * hi, l.n, 0, 0, 0, 2, col}); out.push_back({p, l.n, 0, 1, 0, 2, col}); out.push_back({q, l.n, 0, 1, 0, 2, col}); } q = p; }
  }
}
void Game::pourRibbon(const std::vector<WaterV>& rib, V3 C, Q q, float r) { for (WaterV v : rib) { v.p = C + rot(q, v.p) * r; v.n = rot(q, v.n); draw.water.push_back(v); } }

// ================================================================ carezze, impronte

void Game::updateCaress(float dt) {
  for (float& b : bloom) if (b > 0) b = std::max(0.f, b - dt / 95);
  float rustle = 0, side = 0; int n = 0;
  for (int i = 0; i < 4; i++) draw.touchK[i] = std::max(0.f, draw.touchK[i] - dt * 5);
  if (level != WORLD) { audioRustle(0, 0); return; }
  for (int s = 0; s < 2; s++) {
    const Touch& t = rub[s]; const Hand& h = hand[s]; if (!t.on || t.alt > .034f || cells[t.cell].h <= 0) continue;
    if (in.flat) { draw.touch[n] = t.p; draw.touchK[n++] = 1; }
    else for (int k = 0; k < 2; k++) { const V3 e = mix(h.j[TIPS[k * 2]], h.j[TIPS[k * 2 + 1]], .5f), m = mix(h.j[TIPS[k * 2] - 2], h.j[TIPS[k * 2 + 1] - 2], .5f), n1 = len(e - planetPos) < len(m - planetPos) ? e : m, p = len(h.palm - planetPos) < len(n1 - planetPos) ? h.palm : n1; const float a = len(p - planetPos) - R() * (1 + terrainDisp(cells[t.cell].h)); if (a < .034f) { draw.touch[n] = p; draw.touchK[n++] = smooth(.034f, .012f, a); } }
    if (t.speed < .035f || t.alt > .026f) continue;
    float l = 0; int k = 0;
    for (int i = 0; i < NV; i++) { const Cell& c = cells[i]; if (c.h <= 0) continue; const float d = len(c.n - t.n); if (d > .125f) continue; l += c.life; k++; if (c.life > .20f && c.h < .56f && hash1((uint32_t)i * 11u + seed) > d * 5.f) bloom[i] = bloom[i] > .02f ? std::max(bloom[i], .975f) : 1.f; }
    if (k) l /= k; if (l < .12f) continue;
    const float v = smooth(.03f, .45f, t.speed) * smooth(.12f, .45f, l); rustle = std::max(rustle, v); side = pan(t.p);
    const Palette& P = draw.skin.pal; for (int q = 0; q < 2; q++) if (rng.f() < dt * 55 * v) spawn(rot(pq, norm(t.n + rng.dir() * .09f)) * (1.05f + terrainDisp(cells[t.cell].h)), toSys(planetPos + h.v) * rng.f(.10f, .35f) + rot(pq, t.n) * rng.f(.05f, .25f) + rng.dir() * .12f, mix(P.lush, P.grass, rng.f()) * 1.6f, rng.f(1.f, 2.2f), rng.f(.012f, .026f), 0);
    if (rng.f() < dt * 9 * v) hand[s].buzz(.10f + .15f * v, .015f);
    if (rng.f() < dt * 5 * v) audioEvent(SFX_CHIME, audioNote(8 + rng.i(8)), .035f, side);
    if ((caressT += dt * v) > .5f && teachOnce(L_CARESS)) say("IL BOSCO TI SENTE", "DIETRO LA MANO SI APRONO I FIORI", 6, 92);
  }
  audioRustle(rustle, side);
}

// La mano posata sul mondo, ferma: resta il suo disegno.
void Game::updatePrints(float dt) {
  if (home) for (Print& p : home->prints) p.g = std::min(1.f, p.g + dt / 3.5f);
  for (int s = 0; s < 2; s++) {
    const Hand& h = hand[s]; const Touch& t = touch[s]; bool ok = t.on && !in.flat && len(h.v) < .055f && t.speed < .05f;
    if (ok) {
      const float a = len(h.palm - planetPos) - R(); int down = 0; for (int k : TIPS) down += len(h.j[k] - planetPos) - R() * (1 + terrainDisp(cells[t.cell].h)) < .028f;
      ok = a < .052f && a > -.03f && down >= 3 && dot(h.palmN, norm(planetPos - h.palm)) > .55f;
    }
    if (!ok) { printT[s] = std::max(0.f, printT[s] - dt * 2); continue; }
    printT[s] += dt; hand[s].buzz(.06f + .20f * printT[s], .02f);
    if (rng.f() < dt * 40) { const V3 p = h.j[TIPS[rng.i(4)]]; spark(p, rng.dir() * .03f, MINT, .5f, .005f); }
    if (printT[s] < 1.0f) continue;
    printT[s] = -2.5f; Print pr; pr.hue = rng.f();
    auto dab = [&](V3 p) { const V3 o = p - planetPos; if (len(o) > R() + .075f || len(o) < R() * .4f) return; const V3 n = rot(conj(pq), norm(o)); for (const V3& q : pr.p) if (len(q - n) < .029f) return; if (pr.p.size() < 72) pr.p.push_back(n); };
    const int root[5] = {J_THUMB, J_INDEX, J_MIDDLE, J_RING, J_LITTLE}, m[5] = {4, 5, 5, 5, 5};
    for (int f = 0; f < 5; f++) for (int k = f ? 1 : 0; k + 1 < m[f]; k++) for (int q = 0; q < 3; q++) dab(mix(h.j[root[f] + k], h.j[root[f] + k + 1], q / 3.f));
    for (int f = 0; f < 5; f++) dab(h.j[root[f] + m[f] - 1]);
    for (int f = 1; f < 5; f++) for (float q : {.25f, .5f, .75f}) dab(mix(h.j[J_WRIST], h.j[root[f] + 1], q));
    if (pr.p.size() < 8) continue;
    World& w = *home; if (w.prints.size() >= 5) w.prints.erase(w.prints.begin());
    for (Cell& c : cells) if (c.h > 0) { float d = 9; for (const V3& q : pr.p) d = std::min(d, len(q - c.n)); if (d < .06f) { c.m = std::max(c.m, .75f); c.life = std::max(c.life, std::min(.55f, lifeCap(localTemp(w.temp, c.n.y, c.h)))); } }
    w.prints.push_back(pr); hand[s].buzz(1, .15f); for (int k = 0; k < 6; k++) audioEvent(SFX_MARIMBA, audioNote(4 + k * 2), .13f, pan(h.palm)); boom(h.palm, PETAL[(int)(pr.hue * 5.99f)], 40, .25f, 1.1f, .006f);
    if (teachOnce(L_PRINT)) say("LA TUA MANO", "TOGLILA PIANO, E GUARDA", 7, 93);
  }
}

// ================================================================ l'albero nel palmo

V3 Game::saplingTop() const { const Hand& h = hand[treeHand()]; return h.palm + norm(h.palmN + V3{0, .6f, 0}) * (.012f + .062f * sprout); }

bool Game::plantTree(WRef r, V3 n, float grown, float hu) {
  if (!r.w) return false;
  World& w = *r.w; const V3 k = norm(rot(conj(r.q), n)); const float h = r.b ? w.c[(size_t)nearestMini(k)].h : cells[(size_t)nearest(k)].h;
  if (h <= .003f) { popup(r.C + n * (r.R + .06f), "CI VUOLE TERRA", ICE); return false; }
  const float t = localTemp(w.temp, k.y, h) + oasisAt(w, k); Plant p; p.n = k; p.type = t < -.20f ? M_CONIFER : t > .46f ? M_PALM : w.g.flora && rng.f() < .4f ? floraFor(w.g, t, h, .1f, M_ROUND) : M_GIANT;
  p.rot = rng.f(0, 6.28f); p.size = .75f + .35f * grown; p.g = .25f; p.hue = hu; if (w.plants.size() >= 14) w.plants.erase(w.plants.begin()); w.plants.push_back(p);
  if (!r.b) for (Site& s : sites) if (len(s.n - k) < .060f) s.blocked = true;
  Genes g = w.g; sow(r, n, g, r.b ? .50f : .24f); draw.planetDirty = true;
  for (int i = 0; i < 5; i++) audioEvent(SFX_MARIMBA, audioNote(3 + i * 2), .16f, pan(r.C));
  if (teachOnce(L_SAPLING)) say("IL TUO ALBERO", "LO RICONOSCERAI ANCHE DA LONTANO", 7, 94);
  return true;
}

void Game::updateSapling(float dt) {
  Hand& h = hand[treeHand()]; const WRef r = level == UNIVERSE ? WRef{} : worldNear(h.palm, 9); const float d = r.w ? len(h.palm - r.C) - r.R : 9;
  const bool open = h.active && !in.flat && introT < 0 && !(h.held && h.kind != K_NONE) && h.grab < .5f && !drawing && !gasOn && level != UNIVERSE;
  if (sprout <= 0) {
    if (!open || h.palmN.y < .80f || len(h.v) > .07f || d < .07f || pressT > 0 || angleBetween(h.palm - head, rot(headQ, {0, 0, -1})) > 1.05f) {  // solo se la guardi: non con le mani in grembo
      palmT = std::max(0.f, palmT - dt * 2); return; }
    palmT += dt; if (palmT > .5f && rng.f() < dt * 24) spark(h.palm + rng.dir() * .02f, V3{0, .05f, 0}, MINT, .7f, .0045f);
    if (palmT > 1.1f) { palmT = 0; sprout = .02f; sproutHue = rng.f(); audioEvent(SFX_POP, 340, .35f, pan(h.palm)); h.buzz(.4f, .05f); }
    return;
  }
  if (!open || h.palmN.y < .10f) {  // mano chiusa o girata: le foglie se ne vanno
    if ((sproutLost += dt) > .35f) { boom(saplingTop(), MINT, 24, .18f, 1.3f, .006f); audioEvent(SFX_WHOOSH, 0, .2f, pan(h.palm)); sprout = sproutLost = 0; }
    return;
  }
  sproutLost = 0; const float g0 = sprout;
  if (len(h.v) < .45f) sprout = std::min(1.f, sprout + dt / 5.5f);
  if ((int)(g0 * 6) != (int)(sprout * 6)) { audioEvent(SFX_POP, audioNote(3 + (int)(sprout * 6)), .20f, pan(h.palm)); h.buzz(.25f, .03f); }
  if (sprout > .45f && g0 <= .45f && !(learned >> L_SAPLING & 1)) say("TI CRESCE UN ALBERO NEL PALMO", "ACCOSTALO A UN MONDO PER PIANTARLO", 8, 95);
  if (sprout > .45f && r.w) {
    const V3 top = saplingTop(); const float a = std::min(len(top - r.C), len(mix(h.palm, top, .4f) - r.C)) - r.R;
    if (a < (r.b ? .018f : .028f)) { if (plantTree(r, norm(top - r.C), sprout, sproutHue)) { sprout = 0; h.buzz(1, .12f); } else { sprout = .44f; } }
  }
}

// ================================================================ stormi

void Game::updateFlocks(float dt) {
  // Uccelli del mondo in mano
  if (level != WORLD || !home) { birds.clear(); fish.clear(); } else {
    const size_t nb1 = lifeAvg > .16f ? 7 + (size_t)(25 * sat((lifeAvg - .16f) / .45f)) : 0, nf = lifeAvg > .10f ? 6 + (size_t)(14 * sat(lifeAvg / .5f)) : 0;
    if (birds.size() > nb1) birds.pop_back();
    if (birds.size() < nb1 && rng.f() < dt * 3) { const int i = rng.i(NV); if (cells[i].h > 0 && cells[i].life > .25f) birds.push_back({rot(pq, cells[i].n) * 1.08f, rng.dir() * .3f, rng.f(0, 9)}); }
    if (fish.size() > nf) fish.pop_back();
    if (fish.size() < nf && rng.f() < dt * 3) { const int i = rng.i(NV); if (cells[i].h < -.12f) fish.push_back({cells[i].n, perp(cells[i].n), 0, rng.f(0, 9)}); }
    const Touch* lead = nullptr; int who = 0; V3 goal; float near = .24f, wide = .17f;
    for (int s = 0; s < 2; s++) {  // basta la punta di un dito nei dintorni
      const Hand& h = hand[s]; if (!h.active || (h.held && h.kind != K_NONE) || pressT > 0 || gal > .05f || introT >= 0) continue;
      if (in.flat) { if (touch[s].on) { goal = toSys(touch[s].p) * 1.16f; lead = &touch[s]; who = s; } continue; }
      const V3 p = h.j[J_INDEX + 4]; const float a = len(p - planetPos) - R(); if (a > -.02f && a < near) { near = a; goal = toSys(p); lead = &touch[s]; who = s; }
    }
    if (lead && lead->on) wide = .46f;  // mentre tocchi il mondo volano larghi, per lasciarti vedere
    if (lead && len(goal) < 1.20f) goal = norm(goal) * (lead->on ? 1.34f : 1.20f);
    if (lead && birds.size() > 8) { if ((leadT += dt) > 2.5f && teachOnce(L_FLOCK)) say("GLI STORMI TI SEGUONO", "GUIDALI CON LA PUNTA DEL DITO", 6, 96); } else leadT = 0;
    const V3 ax = rot(frame, norm({.35f, .9f, .25f})), idle = rot(axisAngle(ax, time * .35f), perp(ax)) * 1.34f;
    for (size_t i = 0; i < birds.size(); i++) {
      Bird& b = birds[i];
      if ((perch[0] || perch[1]) && i < 6) {  // posati sul dito fermo
        const Hand& h = hand[perch[0] ? 0 : 1]; const V3 to = toSys(mix(h.j[J_INDEX + 2], h.j[J_INDEX + 4], (i + .5f) / 6) + V3{0, .0045f, 0}); const float l = len(b.p - to); b.v = (to - b.p) * 3.f; b.p = mix(b.p, to, damp(3.4f, dt)); b.sit = l < .045f ? std::min(1.f, b.sit + dt * 3) : b.sit; if (i == 3 && b.sit > .9f) mark(F_PERCH); continue;
      }
      b.sit = std::max(0.f, b.sit - dt * 4); const V3 a = norm(V3{std::sin(b.ph * 7), std::cos(b.ph * 5), std::sin(b.ph * 3 + 1)}), off = rot(axisAngle(a, time * (lead ? 2.6f : 1.1f) + b.ph), perp(a)) * (lead ? wide : .34f);
      V3 f = ((lead ? goal : idle) + off - b.p) * (lead ? 7.f : 1.6f) - b.v * (lead ? 2.6f : 1.3f);
      for (size_t k = i % 3; k < birds.size(); k += 3) if (k != i) { const V3 o = b.p - birds[k].p; const float l = len(o); if (l < .09f) f += o * ((.09f - l) * 60 / std::max(.01f, l)); }
      const float d = len(b.p); if (d < 1.17f) f += b.p * ((1.17f - d) * 45 / std::max(.2f, d));
      b.v += f * dt; const float v = len(b.v), hi = lead ? 2.6f : .8f; if (v > hi) b.v = b.v * (hi / v); b.p += b.v * dt; if (len(b.p) < 1.03f) b.p = norm(b.p) * 1.03f;
      b.ph += dt * .02f;
    }
    const bool wet = lead && touch[who].on && cells[touch[who].cell].h < 0;
    for (Fish& f : fish) {
      int c = nearest(f.n), ahead = nearest(norm(f.n + f.dir * .10f), c); const V3 right = cross(f.dir, f.n); float want = .5f * std::sin(time * .7f + f.ph * 3), sp = .07f;
      if (wet) { V3 to = flatten(touch[who].n - f.n, f.n); const float l = len(to); if (l < .95f) { if (l < .27f) to = to * -1.f + cross(f.n, to) * 3.f; to = norm(to); want = clampf(-std::atan2(dot(to, right), dot(to, f.dir)), -1, 1) * 4; sp = .16f + .30f * smooth(.1f, .6f, l); } }
      if (cells[ahead].h > -.03f) want = 3.4f;
      f.turn += (want - f.turn) * damp(5, dt); f.dir = norm(flatten(rot(axisAngle(f.n, f.turn * dt), f.dir), f.n)); if (cells[ahead].h < -.012f) f.n = norm(f.n + f.dir * (sp * dt)); f.dir = norm(flatten(f.dir, f.n));
    }
  }
  // Nella galassia: uno stormo lascia un mondo vivo, segue il dito e va a stare in un altro
  if (level != GALAXY) { guests.clear(); guestT = 0; return; }
  if (guests.empty()) {
    guestWait = std::max(0.f, guestWait - dt); Body* from = nullptr; int who = -1;
    if (guestWait <= 0 && !drawing && !gasOn && !in.flat) for (int s = 0; s < 2; s++) { const Hand& h = hand[s]; if (!h.active || h.held) continue; for (Body& b : bodies()) if (b.w && !b.birth && b.w->life > .34f && len(h.j[J_INDEX + 4] - b.p) - b.r < .024f) { from = &b; who = s; } }
    guestT = from ? guestT + dt : 0; if (guestT < .45f) return;
    guestT = 0; guestHand = who; guestFrom = from->id; guestG = from->w->g; guestAge = 0; for (int i = 0; i < 16; i++) { const V3 d = rng.dir(); guests.push_back({from->p + d * (from->r * 1.1f), d * .15f, rng.f(0, 9)}); }
    audioEvent(SFX_WHOOSH, 0, .25f, pan(from->p)); for (int k = 0; k < 3; k++) audioEvent(SFX_CHIME, audioNote(11 + k), .06f, pan(from->p)); hand[who].buzz(.3f, .05f); return;
  }
  guestAge += dt; const Hand& h = hand[guestHand]; V3 goal = h.active ? h.j[J_INDEX + 4] : guests[0].p; Body* to = nullptr; const bool back = !h.active || guestAge > 40; float best = back ? 9.f : .05f;  // senza guida tornano dal mondo piu' vicino
  for (Body& b : bodies()) if (b.w && !b.birth && (b.id != guestFrom || back) && len(goal - b.p) - b.r < best) { best = len(goal - b.p) - b.r; to = &b; }
  if (to) goal = to->p;
  int home1 = 0;
  for (Bird& b : guests) {
    const V3 a = norm(V3{std::sin(b.ph * 7), std::cos(b.ph * 5), std::sin(b.ph * 3 + 1)}), off = rot(axisAngle(a, time * 3 + b.ph), perp(a)) * (to ? to->r * .8f : .026f);
    b.v += ((goal + off - b.p) * 30.f - b.v * 6.f) * std::min(dt, .03f); const float v = len(b.v); if (v > .9f) b.v = b.v * (.9f / v); b.p += b.v * dt; if (to) home1 += len(b.p - to->p) < to->r * 1.35f;
  }
  if (to && home1 > (int)guests.size() * 2 / 3) {
    const bool fresh = to->id != guestFrom; if (fresh) { sow(refOf(*to), norm(guests[0].p - to->p), guestG, .45f); for (int k = 0; k < 4; k++) audioEvent(SFX_MARIMBA, audioNote(5 + k * 2), .15f, pan(to->p)); popup(to->p + V3{0, to->r + .05f, 0}, "HANNO TROVATO CASA", MINT); hand[guestHand].buzz(.6f, .1f); learned |= 1u << L_FLOCK; }
    guests.clear(); guestWait = 5;
  }
}

// ================================================================ vicinissimo, e all'orecchio

void Game::updateShell(float dt) {
  float want = 0; const Hand* by = nullptr; WRef r;
  if (!in.flat && introT < 0) {
    if (level == WORLD && gal < .1f) r = homeRef();
    else if (level == GALAXY) for (const Hand& h : hand) if (h.active && h.held && h.kind == K_BODY) if (Body* b = body(h.body)) if (b->w) { r = refOf(*b); by = &h; }
    if (level == WORLD) for (const Hand& h : hand) if (h.active && h.held && (h.kind == K_PLANET || h.kind == K_SPIN)) by = &h;
    if (r.w && by) for (float s : {-1.f, 1.f}) { const V3 ear = head + rot(headQ, {s * .078f, -.02f, .025f}); const V3 o = r.C - ear; const float k = smooth(.095f, .035f, len(o) - r.R) * smooth(.35f, .70f, dot(norm(o), rot(headQ, {s, 0, 0}))); if (k > want) { want = k; shellSide = s; } }
  }
  if (closeK > .7f && closeT > 1.5f) mark(F_NEARSOUND, true);
  shellK += (want - shellK) * damp(want > shellK ? 4.f : 3.f, dt); if (shellK < .003f) shellK = 0;
  ShellSound v{}; v.k = std::max(shellK, level == WORLD ? closeK * .26f : 0.f);  // anche solo avvicinando il viso si sente il bosco
  v.side = shellSide;
  if (r.w) {
    const World& w = *r.w; int sea = 0; for (const MCell& c : w.c) sea += c.h <= 0; const float cold = smooth(-.25f, -.60f, w.temp), hot = smooth(.70f, 1.05f, w.temp);
    shellV.sea = (float)sea / NM * (1 - cold * .8f) * (1 - hot); shellV.wind = std::max(cold, 1 - smooth(0, .4f, w.life)) * .9f; shellV.life = w.life * (1 - hot); shellV.warm = smooth(.05f, .45f, w.temp); shellV.lava = hot;
    shellV.ice = std::max(cold * .8f, w.g.flora == 2 ? .7f : 0.f); shellV.root = 110.f * std::pow(2.f, (float)((w.seed >> 3) % 12) / 12.f); shellV.mode = (float)(w.seed % 4);
  }
  v.sea = shellV.sea; v.wind = shellV.wind; v.life = shellV.life; v.warm = shellV.warm; v.lava = shellV.lava; v.ice = shellV.ice; v.root = shellV.root; v.mode = shellV.mode; audioShell(v);
  if (shellK > .25f && by) {  // il cuore del mondo, nell'orecchio e nella mano
    if ((heartT -= dt) <= 0) { heartT = 1.25f - .35f * r.w->life; audioEvent(SFX_HEART, 46, .55f * shellK, shellSide * .7f); hand[by - hand].buzz(.55f * shellK, .06f); heart2 = .24f; }
    if (heart2 > 0 && (heart2 -= dt) <= 0) hand[by - hand].buzz(.30f * shellK, .05f);
    if (shellK > .6f && (shellT += dt) > 3.5f && teachOnce(L_SHELL)) say(("IL CUORE DI " + r.w->name).c_str(), "OGNI MONDO HA IL SUO", 8, 97);
  } else shellT = 0;
}

void Game::updateNature(float dt) {
  updateTouch(dt);
  if (level == WORLD && home) {
    updateSea(dt); updateRivers(dt);
    for (Plant& p : home->plants) if (p.g < 1) { p.g = std::min(1.f, p.g + dt / 9); draw.planetDirty = true; }
    closeK += (smooth(.33f, .19f, len(head - planetPos) - R()) * (in.flat ? 0.f : 1.f) - closeK) * damp(4, dt);
    if (closeK > .8f && lifeAvg > .15f && (closeT += dt) > 2 && teachOnce(L_NEAR)) say("GUARDA DA VICINO", "", 4, 98);
  } else { dipK[0] = dipK[1] = 0; closeK = std::max(0.f, closeK - dt * 3); }
  updateCaress(dt); updatePrints(dt); updateSapling(dt); updateFlocks(dt); updateShell(dt);
}

// Cio' che dipende dalla forma delle terre, quando un mondo torna tra le mani.
void Game::loadNature() {
  bloom.assign(NV, 0); bank.clear(); seaDistance(); birds.clear(); fish.clear(); dipK[0] = dipK[1] = 0; springT[0] = springT[1] = 0; ribNew = true;
  if (!home->rivers.empty() && !home->rivers.back().done) home->rivers.back().done = true;
  for (const River& r : home->rivers) bankOf(r);
  for (const Plant& p : home->plants) for (Site& s : sites) if (len(s.n - p.n) < .060f) s.blocked = true;
  loadWonders();
}

// ================================================================ disegno

V3 Game::plantTint(const World& w, const Plant& p) const { return mix(BLOSSOM[(int)(sat(p.hue) * 4.99f)], paletteOf(w.g).grass, .08f) * 1.40f; }  // chiari: si devono riconoscere tra gli altri

void Game::drawNature() {
  DrawList& d = draw; const float r = R();
  d.dipR[0] = .215f * smooth(0, 1, dipK[0]); d.dipR[1] = .215f * smooth(0, 1, dipK[1]); d.dip[0] = dipN[0]; d.dip[1] = dipN[1];
  if (level == WORLD && home) {
    if (ribNew) { buildRibbon(*home, true, rib); ribNew = false; }
    pourRibbon(rib, planetPos, pq, r);
    const World& w = *home; const V3 look = rot(conj(pq), toHead);
    auto put = [&](MeshId m, V3 n, float rad, float turn, float size, V3 tint, float emis = 0, float lean = 0) {
      const V3 y = rot(pq, n), x0 = rot(axisAngle(y, turn), perp(y)), z = cross(x0, y); const float k = size * r; const V3 up = norm(y + x0 * lean);
      d.world[m].push_back(makeInst(planetPos + y * (rad * r), x0 * k, up * k, z * k, tint, emis));
    };
    auto dark = [&](V3 n) { const V3 y = rot(pq, n); float c = 0; for (int i = 0; i < 2; i++) c = std::max(c, w.cov[i] * smooth(.05f, .7f, dot(y, w.covN[i]))); return std::max(c, .5f * (1 - smooth(-.12f, .16f, dot(y, norm(sunP))))); };
    // fiori aperti dalla mano
    int shown = 0;
    for (int i = 0; i < NV && shown < 460; i++) if (bloom[i] > 0) {
      const float b = bloom[i], k = smooth(1.f, .986f, b) * smooth(0, .06f, b), life = smooth(.12f, .3f, cells[i].life); if (k * life < .03f) continue;
      const V3 c = cells[i].n, t = perp(c), u = cross(c, t); const float e = 1 + .35f * std::sin(smooth(1.f, .986f, b) * PI);
      for (int q = 0; q < 1 + (i & 1); q++) { const uint32_t z = (uint32_t)i * 5u + (uint32_t)q * 77u + seed; const V3 n = norm(c + t * ((hash1(z) - .5f) * .030f) + u * ((hash1(z + 1) - .5f) * .030f)); put(M_FLOWER, n, 1 + terrainDisp(cells[i].h) - .002f, hash1(z + 2) * 6.28f, .040f * (.75f + .5f * hash1(z + 3)) * k * e * life, PETAL[(int)(hash1(z + 4) * 5.99f)], .30f * dark(n), .12f * std::sin(time * 1.4f + i)); shown++; }
    }
    // impronte
    int at = 0;
    for (const Print& p : w.prints) for (size_t i = 0; i < p.p.size(); i++) {
      const float g = smooth(0, 1, sat(p.g * 2.2f - 1.2f * i / p.p.size())); if (g < .03f) continue; const V3 n = p.p[i]; at = nearest(n, at); const float h = cells[at].h, e = g * (1 + .3f * std::sin(g * PI)); const V3 c = PETAL[((int)(p.hue * 5.99f) + (i % 5 == 0 ? 2 : 0)) % 6];
      if (h > 0) put(M_FLOWER, n, 1 + terrainDisp(h) - .002f, i * 2.4f, .052f * e, c, .45f * dark(n), .10f * std::sin(time * 1.3f + i)); else put(M_LILY, n, 1.003f + .002f * std::sin(time * 1.5f + i), i * 2.4f, .036f * e, c, .45f * dark(n));
    }
    for (const Plant& p : w.plants) if (p.g > .5f) { const float k = dark(p.n); if (k < .05f) continue; for (int i = 0; i < 6; i++) { const float a = i * 1.05f + p.rot; const V3 t = perp(p.n), u = cross(p.n, t); point(toWorld(rot(pq, p.n * (1.03f + .13f * p.size * (.6f + .1f * (i % 3))) + (t * std::cos(a) + u * std::sin(a)) * (.045f * p.size))), r * .020f, BLOSSOM[(int)(sat(p.hue) * 4.99f)], k * (.5f + .4f * std::sin(time * 2 + i * 2))); } }
    // il fondo del mare, dove le dita l'hanno aperto
    if (dipK[0] > .05f || dipK[1] > .05f) for (int i = 0; i < NV; i++) {
      const Cell& c = cells[i]; if (c.h > -.012f) continue; float op = 0; for (int s = 0; s < 2; s++) if (d.dipR[s] > .01f) op = std::max(op, smooth(d.dipR[s] * .92f, d.dipR[s] * .62f, len(c.n - d.dip[s]))); if (op < .03f) continue;
      const V3 t = perp(c.n), u = cross(c.n, t); const float t0 = localTemp(w.temp, c.n.y, 0);
      for (int q = 0; q < 2; q++) {
        const uint32_t z = (uint32_t)i * 7u + (uint32_t)q * 131u + seed; const float thr = .08f + .55f * hash1(z), g = smooth(thr, thr + .22f, c.life); if (g < .03f) continue;
        const V3 n = norm(c.n + t * ((hash1(z + 1) - .5f) * .034f) + u * ((hash1(z + 2) - .5f) * .034f)); const float rad = 1 - (.022f + .10f * std::pow(-c.h, .8f)) * smooth(0, .6f, op) - .003f, k = hash1(z + 3); const V3 tint = hue(hash1(z + 4) * .55f + w.g.glow) * .75f + V3{.30f, .22f, .26f};
        const MeshId m = t0 < -.30f ? M_CRYST : k < .46f ? M_CORAL : k < .84f ? M_ALGA : M_MUSH;
        put(m, n, rad, k * 40, (m == M_ALGA ? .085f : m == M_MUSH ? .040f : .060f) * (.7f + .6f * hash1(z + 5)) * g * op, m == M_ALGA ? mix(w.g.glow > 0 ? hue(w.g.glow) : MINT, MINT, .4f) : tint, (m == M_ALGA ? .22f : .06f) + .6f * dark(n), m == M_ALGA ? .22f * std::sin(time * 1.5f + i) : 0.f);
        if (m == M_ALGA && q == 0) point(toWorld(rot(pq, n) * (rad + .07f * g)), r * .022f, hue(w.g.glow), .5f * op * g * (.6f + .4f * std::sin(time * 2.3f + i)));
      }
    }
    // schizzi dove i fiumi cadono
    for (size_t i = 0; i + 5 < rib.size(); i += 6) if (rib[i].fall > .45f) { const float k = hash1((uint32_t)i + 9u), a = time * (1.1f + k) + k * 9; const V3 n = rot(pq, norm(rib[i].n)); point(planetPos + rot(pq, (rib[i].p + rib[i + 5].p) * .5f) * r + n * (r * .020f * std::fabs(std::sin(a))), -r * (.030f + .014f * k), {.80f, .92f, 1.f}, .20f * rib[i].fall * (.12f + .88f * smooth(-.1f, .3f, dot(n, norm(sunP))))); }
    // cose piccole, solo per chi si avvicina
    if (closeK > .03f) for (int i = 0; i < NV; i++) {
      const Cell& c = cells[i]; const float a = dot(c.n, look); if (a < .925f || c.h <= .004f || c.h > .62f) continue;
      const float k = closeK * smooth(.925f, .955f, a), t0 = localTemp(w.temp, c.n.y, c.h); const V3 t = perp(c.n), u = cross(c.n, t); const Palette& P = d.skin.pal;
      for (int q = 0; q < 2; q++) {
        const uint32_t z = (uint32_t)i * 13u + (uint32_t)q * 59u + seed; const float v = hash1(z), l = q ? smooth(.40f, .6f, c.life) : smooth(.12f, .35f, c.life); const V3 n = norm(c.n + t * ((hash1(z + 1) - .5f) * .036f) + u * ((hash1(z + 2) - .5f) * .036f)); const float rad = surf(n, i) - .001f, g = k * (.7f + .6f * hash1(z + 3)); if (g < .04f) continue;
        if (l < .1f) { if (!q && v < .5f) put(t0 < -.35f ? M_CRYST : M_ROCK, n, rad, v * 20, .010f * g, t0 < -.35f ? V3{.7f, .9f, 1.1f} : P.rock * 1.5f); continue; }
        if (v < .40f) put(M_GRASS, n, rad, v * 40, .026f * g * l, mix(P.grass, P.lush, hash1(z + 4)) * 1.15f, 0, .14f * std::sin(time * 1.7f + i * .7f)); else if (v < .66f) put(M_FERN, n, rad, v * 40, .026f * g * l, mix(P.lush, P.grass, .3f) * 1.2f); else if (v < .84f) put(M_MUSH, n, rad, v * 40, .015f * g * l, v < .75f ? V3{.95f, .26f, .20f} : V3{.98f, .72f, .40f}, .25f * dark(n)); else put(M_FLOWER, n, rad, v * 40, .022f * g * l, PETAL[(int)(hash1(z + 4) * 5.99f)]);
        if (v < .22f) { const float tw = std::pow(.5f + .5f * std::sin(time * 1.9f + v * 90), 6.f); point(toWorld(rot(pq, n) * (rad + .020f * g)), r * (.0035f + .005f * tw), {.85f, .96f, 1.f}, k * (.35f + .65f * tw)); }  // rugiada
      }
    }
    if (closeK > .05f) for (int i = 0; i < 26; i++) {  // lucciole
      const float p = i * 1.7f; const V3 t = perp(look), u = cross(look, t), n = norm(look + t * (.34f * std::sin(time * .21f + p * 3)) + u * (.34f * std::cos(time * .17f + p * 2))); at = nearest(n, at); const Cell& c = cells[at]; if (c.h <= 0 || c.life < .25f) continue;
      point(toWorld(rot(pq, n) * (1.03f + terrainDisp(c.h) + .022f * std::sin(time * .9f + p))), r * .014f, mix(hue(w.g.glow), {1, .95f, .5f}, .5f), closeK * (.25f + .9f * dark(n)) * sat(.3f + std::sin(time * 2.4f + p * 5)));
    }
    // uccelli e pesci
    auto bird = [&](V3 p, V3 v, V3 up, float size, float ph, V3 c, float sit) { const V3 z = len(v) > 1e-4f ? norm(v) : perp(up); V3 x = cross(up, z); x = len(x) > .05f ? norm(x) : perp(z); const V3 y = cross(z, x); const float f = mixf(.55f * std::sin(time * (9 + std::fmod(ph, 3.f)) + ph * 5) + .12f, 1.02f + .05f * std::sin(time * 3 + ph), sit); for (float s : {-1.f, 1.f}) { const V3 a = (x * (s * std::cos(f)) + y * std::sin(f)) * size; d.world[M_WING].push_back(makeInst(p, a, y * size, z * size, c)); } if (sit > .5f) { const float b = size * .42f; d.world[M_PUFF].push_back(makeInst(p + y * (b * .25f), x * b, y * b, z * (b * 1.5f), c)); d.world[M_PUFF].push_back(makeInst(p + y * (b * 1.05f) + z * (b * 1.1f), x * (b * .62f), y * (b * .62f), z * (b * .62f), c)); } };
    for (const Bird& b : birds) bird(toWorld(b.p), b.sit > .5f ? rot(axisAngle({0, 1, 0}, .9f * std::sin(b.ph * 3 + .3f * std::sin(time * .8f + b.ph))), flatten(head - toWorld(b.p), {0, 1, 0})) : b.v, b.sit > .5f ? V3{0, 1, 0} : norm(b.p), r * (.046f + .020f * b.sit), b.ph, std::fmod(b.ph, 1.f) < .5f ? V3{.98f, .97f, .94f} : V3{.60f, .74f, .95f}, b.sit);
    for (const Fish& f : fish) { float op = 0; for (int s = 0; s < 2; s++) if (d.dipR[s] > .01f) op = std::max(op, smooth(d.dipR[s] * 1.05f, d.dipR[s] * .8f, len(f.n - d.dip[s]))); const V3 y = rot(pq, f.n), z = rot(pq, norm(f.dir + cross(f.dir, f.n) * (.22f * std::sin(time * 7 + f.ph * 4)))), x = norm(cross(y, z)); const float k = r * .050f; const V3 c = std::fmod(f.ph, 1.f) < .55f ? V3{1.f, .46f, .16f} : V3{.96f, .93f, .88f}; d.world[M_FISH].push_back(makeInst(toWorld(y * (1.0015f - .03f * op)), x * k, y * (k * .55f), z * k, c, .10f + .25f * dark(f.n))); }
  }
  if (!guests.empty()) for (const Bird& b : guests) {
    const V3 z = len(b.v) > 1e-4f ? norm(b.v) : V3{0, 0, 1}, x = perp(z), y = cross(z, x); const float f = .55f * std::sin(time * 11 + b.ph * 5), k = .0062f; for (float s : {-1.f, 1.f}) prop(M_WING, b.p, (x * (s * std::cos(f)) + y * std::sin(f)) * k, y * k, z * k, mix({1, 1, 1}, hue(guestG.glow), .25f)); point(b.p, .008f, hue(guestG.glow), .30f);
  }
  if (const Hand& t = hand[treeHand()]; sprout > 0 && t.active) drawSapling(t.palm, norm(t.palmN + V3{0, .6f, 0}), sprout, sproutHue);
  for (const Hand& h : hand) if (h.active && h.held && h.kind == K_SAPLING) drawSapling(h.p - V3{0, .012f, 0}, norm(V3{0, 1, 0} + h.fwd * .15f), h.far, h.g.leaf);
}

void Game::drawSapling(V3 p, V3 up, float g, float hu) {
  const V3 x = perp(up), z = cross(x, up); const V3 c = BLOSSOM[(int)(sat(hu) * 4.99f)]; const float s = .010f + .070f * smooth(0, 1, g), sway = .10f * std::sin(time * 1.6f); const V3 y = norm(up + x * sway);
  prop(M_PUFF, p + up * .002f, x * .013f, up * .0045f, z * .013f, {.42f, .30f, .22f}); prop(M_GRASS, p + up * .004f, x * .012f, up * .010f, z * .012f, {.42f, .72f, .34f});
  prop(M_GIANT, p + up * .003f, x * (s * 1.05f), y * s, z * (s * 1.05f), mix({.52f, .80f, .38f}, c, smooth(.25f, .75f, g)));
  for (int i = 0; i < 4; i++) { const float a = time * .8f + i * 1.57f; point(p + y * (s * .72f) + (x * std::cos(a) + z * std::sin(a)) * (s * .52f), .005f, mix(MINT, c, .5f), .5f * g); }
}

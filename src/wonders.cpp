// PALMO - le meraviglie della 0.1.5 nel mondo in mano: onde, laghi, delfini, balene chiamate, meduse, cervi, cerchi di funghi,
// petali al vento, oasi, aurore, arcobaleni. Come in nature.cpp, basta sfiorare: niente da afferrare.
#include "audio.h"
#include "font.h"
#include "game.h"
#include "game_util.h"

namespace {
const V3 TINT[6] = {{1.f, .42f, .60f}, {1.f, .80f, .30f}, {.97f, .96f, 1.f}, {.60f, .56f, 1.f}, {1.f, .56f, .34f}, {.95f, .46f, .92f}};
constexpr int TIP = J_INDEX + 4;
}  // namespace

bool Game::mark(int f, bool quiet) {
  const uint64_t b = 1ull << f; if (found & b) return false; found |= b;
  if (!quiet) { popup(head + rot(headQ, {0, .13f, -.70f}), "SCOPERTA!", STAR, .020f); audioEvent(SFX_CHIME, audioNote(12), .10f, 0); audioEvent(SFX_CHIME, audioNote(14), .08f, 0); }
  return true;
}

float Game::darkAt(V3 n) const {  // 0 giorno, .5 notte, 1 sotto una mano
  const V3 y = rot(pq, n); float c = 0; for (int i = 0; i < 2; i++) c = std::max(c, home->cov[i] * smooth(.05f, .7f, dot(y, home->covN[i])));
  return std::max(c, .5f * (1 - smooth(-.12f, .16f, dot(y, norm(sunP)))));
}
float Game::oasisAt(const World& w, V3 n) { float t = 0; for (const Oasis& o : w.oases) t += o.k * smooth(.34f, .12f, len(n - o.n)); return t; }
void Game::refreshBias() { bias.assign(NV, 0.f); if (home && !home->oases.empty()) for (int i = 0; i < NV; i++) bias[i] = oasisAt(*home, cells[i].n); }

// Una manciata di semi: piccola, senza fuochi d'artificio.
void Game::sowSpot(V3 n, float radius, float most) { for (int i = 0; i < NV; i++) { Cell& c = cells[i]; if (c.h <= 0) continue; const float d = len(c.n - n); if (d > radius) continue; const float f = 1 - smooth(radius * .4f, radius, d), cap = lifeCap(localTemp(home->temp, c.n.y, c.h) + bias[i]); c.m = std::max(c.m, .75f * f); c.life = std::max(c.life, std::min(cap + .1f, most) * f); } }

// ================================================================ onde e colpetti

void Game::ripple(V3 n, float k) { Ripple* r = nullptr; if (ripples.size() < 4) { ripples.push_back({}); r = &ripples.back(); } else { r = &ripples[0]; for (Ripple& o : ripples) if (o.t > r->t) r = &o; } *r = {n, 0, k}; }

// Un colpetto da solo non fa nulla; due di seguito, nello stesso posto, chiamano.
void Game::tapAt(V3 n, int s) {
  Tap& p = tap[s]; if (p.gap > 1.1f || len(p.last - n) > .20f) { p.gap = 0; p.last = n; return; }
  p.gap = 9; const int c = nearest(n); const V3 at = toWorld(rot(pq, n)); hand[s].buzz(.7f, .08f);
  if (cells[c].h < -.01f) {  // sull'acqua: arriva una balena
    int b = -1; float bs = -9; for (int i = 0; i < NV; i++) if (cells[i].h < -.20f) { const float d = dot(cells[i].n, n); if (d > bs) { bs = d; b = i; } } if (b < 0) return;
    Whale* w = !whale[0].on ? &whale[0] : &whale[1]; *w = Whale{}; w->on = true; w->n = cells[b].n; w->dir = norm(flatten(rot(conj(pq), norm(cross(toHead, V3{0, 1, 0}))), w->n)); ripple(n, 1.1f);
    audioEvent(SFX_WHALE, 190, .30f, pan(at)); audioEvent(SFX_WHALE, 285, .12f, pan(at)); audioEvent(SFX_SPLASH, 0, .3f, pan(at)); for (int i = 0; i < 30; i++) spawn(rot(pq, w->n), rot(pq, w->n * rng.f(.4f, .9f) + rng.dir() * .35f), {.75f, .9f, 1}, .9f, .022f, 1); mark(F_WHALE);
  } else {  // sulla terra: un'onda di luce attraversa il bosco
    ripple(n, -1.f); for (int i = 0; i < 6; i++) audioEvent(SFX_MARIMBA, audioNote(3 + i * 2), .13f - .012f * i, pan(at)); audioEvent(SFX_HUM, 220, .14f, pan(at)); mark(F_WAVE);
  }
}

void Game::updateRipples(float dt) {
  for (Ripple& r : ripples) {
    r.t += dt; const float f = r.t * (r.k > 0 ? .26f : .62f);
    if (r.k > 0) for (Boat& b : boats) {  // l'onda spinge le barche che incontra
      const V3 o = b.n - r.n; const float a = len(o); if (std::fabs(a - f) > .06f || a < 1e-3f) continue; const V3 d = norm(flatten(o, b.n)), to = norm(b.n + d * (dt * .30f * r.k * std::exp(-r.t * .8f))); if (cells[nearest(to)].h < -.015f) b.n = to; b.dir = norm(flatten(mix(b.dir, d, damp(3, dt)), b.n)); b.rock = std::max(b.rock, r.k); mark(F_BOATS, true);
    } else if (r.k < 0) for (int i = 0; i < NV; i++) { Cell& c = cells[i]; if (c.h > 0 && c.life > .05f && std::fabs(len(c.n - r.n) - f) < .06f) { const float cap = lifeCap(localTemp(home->temp, c.n.y, c.h) + bias[i]); c.m = std::min(1.f, c.m + dt * .5f); if (c.life < cap) c.life += dt * .30f * (cap - c.life); } }
  }
  ripples.erase(std::remove_if(ripples.begin(), ripples.end(), [](const Ripple& r) { return r.t > (r.k > 0 ? 4.5f : 4.f); }), ripples.end());
  for (Boat& b : boats) b.rock = std::max(0.f, b.rock - dt * .5f);
  for (int s = 0; s < 2; s++) {
    Tap& p = tap[s]; const Touch& t = touch[s]; const Hand& h = hand[s]; p.gap += dt; p.t += dt; p.cool = std::max(0.f, p.cool - dt);
    const bool sea = t.on && cells[t.cell].h < -.005f, in1 = t.on && t.alt < .007f && !in.flat;
    if (t.on && (in1 || in.flat) && !p.down) {
      p.down = true; p.t = 0; p.n = t.n;
      if (sea && p.cool <= 0) {
        const float hit = in.flat ? 0.f : dot(h.v, norm(planetPos - t.p)); p.cool = .25f;
        if (hit > .75f) {  // uno schiaffo: l'acqua arriva fino alle coste
          ripple(t.n, 2.2f); rainAt(t.n, .45f, .60f); for (int i = 0; i < 90; i++) spawn(rot(pq, t.n) * 1.01f, rot(pq, t.n) * rng.f(.5f, 1.5f) + rng.dir() * rng.f(.2f, .8f), {.75f, .92f, 1}, 1.4f, rng.f(.014f, .030f), 1);
          audioEvent(SFX_SPLASH, 0, .9f, pan(t.p)); audioEvent(SFX_BOOM, 80, .25f, pan(t.p)); hand[s].buzz(1, .12f); mark(F_SPLASH);
        } else { ripple(t.n, .9f); audioEvent(SFX_BLUB, 330, .22f, pan(t.p)); mark(F_RIPPLE); }
      }
    } else if (p.down && (!t.on || (t.alt > .014f && !in.flat))) { p.down = false; if (!in.flat && p.t < .32f) tapAt(p.n, s); }
  }
}

// ================================================================ delfini, meduse, plancton

void Game::updateSeaLife(float dt) {
  for (int s = 0; s < 2; s++) {
    const Touch& t = touch[s]; const bool drag = t.on && t.alt < .014f && cells[t.cell].h < -.03f;
    if (!drag) { dragT[s] = std::max(0.f, dragT[s] - dt); dragN[s] = t.n; continue; }
    const V3 mv = flatten(t.n - dragN[s], t.n); const bool moved = len(mv) > .016f; if (moved) dragDir[s] = norm(mv);
    if (moved && darkAt(t.n) > .22f) { if (plank.size() > 150) plank.erase(plank.begin()); for (int i = 0; i < 2; i++) plank.push_back({norm(t.n + rng.dir() * .022f), 0, rng.f(.6f, 1.2f)}); mark(F_PLANKTON); }
    if (moved) { dragN[s] = t.n; if (rng.f() < .25f) ripple(t.n, .45f); }
    if (t.speed > .06f) dragT[s] += dt;
    if (dragT[s] > .55f && leaps.empty() && lifeAvg > .06f) {  // chi corre sull'acqua trova compagnia
      dragT[s] = -1.5f; const V3 d = dragDir[s], side = cross(t.n, d); for (int i = 0; i < 4; i++) leaps.push_back({norm(t.n + side * (.06f * (i - 1.5f)) - d * (.02f + .03f * (i & 1))), d, -.16f * i}); audioEvent(SFX_CHIME, audioNote(11), .07f, pan(t.p)); audioEvent(SFX_POP, 900, .18f, pan(t.p)); audioEvent(SFX_POP, 1250, .14f, pan(t.p)); mark(F_DOLPHIN);
    }
  }
  for (Leap& l : leaps) { const float t0 = l.t; l.t += dt / 1.15f; for (float k : {.02f, .95f}) if (t0 < k && l.t >= k) { const V3 n = rot(pq, rot(axisAngle(cross(l.n, l.dir), .34f * k), l.n)); for (int i = 0; i < 12; i++) spawn(n, n * rng.f(.2f, .55f) + rng.dir() * .25f, {.75f, .92f, 1}, .7f, .014f, 1); audioEvent(SFX_SPLASH, 0, .10f, pan(toWorld(n))); } }
  leaps.erase(std::remove_if(leaps.begin(), leaps.end(), [](const Leap& l) { return l.t >= 1; }), leaps.end());
  for (Glow& g : plank) g.t += dt; plank.erase(std::remove_if(plank.begin(), plank.end(), [](const Glow& g) { return g.t > 7; }), plank.end());
}

// ================================================================ laghi

namespace {
template <class C> void digLake(C& c, const std::vector<V3>& n, std::vector<float>& geo, const Lake& l) {
  for (size_t i = 0; i < c.size(); i++) { if (c[i].h <= 0) continue; const float d = len(n[i] - l.n); if (d > l.r * 1.45f) continue; c[i].h = mixf(c[i].h, std::max(.012f, l.h), smooth(l.r * 1.45f, l.r * .95f, d)); geo[i * 4 + 3] = c[i].h; }
}
}  // namespace
void Game::digMini(World& w, const Lake& l) { digLake(w.c, ico.v, w.geo, l); w.newGeo = true; w.newRib = true; for (MTree& t : w.trees) if (len(ico.v[t.cell] - l.n) < l.r * 1.05f) t.thr = 9; }
void Game::digHome(const Lake& l) {
  digLake(cells, ico.v, geo, l); draw.geoDirty = true; ribNew = true; draw.planetDirty = true;
  for (Site& s : sites) { const float d = len(s.n - l.n); if (d < l.r * 1.6f) s.r = 1 + terrainDisp(cells[s.cell].h) - .003f; if (d < l.r * 1.04f) s.blocked = true; }
}
void Game::settleLake(const Lake& l) { for (int i = 0; i < NV; i++) if (cells[i].h > 0 && len(cells[i].n - l.n) < l.r + .10f) bank.push_back(i); }
bool Game::inLake(const World& w, V3 n, float more) { for (const Lake& l : w.lakes) if (len(n - l.n) < l.r + more) return true; return false; }

void Game::updateLakes(float dt) {
  World& w = *home;
  for (int s = 0; s < 2; s++) {
    const Touch& t = touch[s]; const Hand& h = hand[s]; const bool still1 = t.on && t.alt < .015f && t.speed < .045f && (in.flat || len(h.palm - planetPos) - R() > .055f);
    if (lakeHand == s) {  // finche' il dito resta, il lago si allarga
      Lake& l = w.lakes.back(); const float r0 = l.r, most = std::min(.135f, lakeRoom / 1.5f); if (still1 && len(t.n - l.n) < .12f && l.r < most) { l.r += dt * .030f; lakeStep += l.r - r0; hand[s].buzz(.18f, .02f); if (rng.f() < dt * 22) spawn(rot(pq, norm(l.n + rng.dir() * l.r)) * (1.01f + terrainDisp(l.h)), rot(pq, l.n) * .2f, RAINC, .5f, .013f, 1); }
      const bool end = !still1 || l.r >= most; if (lakeStep > .006f || end) { lakeStep = 0; digHome(l); }
      if (end) { lakeHand = -1; lakeT[s] = -1; digMini(w, l); settleLake(l); willows(); fields(); const V3 at = toWorld(rot(pq, l.n)); for (int k = 0; k < 5; k++) audioEvent(SFX_MARIMBA, audioNote(3 + k * 2), .14f, pan(at)); audioEvent(SFX_SPLASH, 0, .25f, pan(at)); if (mark(F_LAKE)) say("UN LAGO TUTTO TUO", "LE SUE RIVE SARANNO SEMPRE VERDI", 6, 310); }
      continue;
    }
    bool ok = still1 && lakeHand < 0 && w.lakes.size() < 5 && cells[t.cell].h > .012f && cells[t.cell].h < .30f && (w.rivers.empty() || w.rivers.back().done);
    if (ok && lakeT[s] >= 0) { lakeRoom = 9; for (const Cell& c : cells) if (c.h <= 0) lakeRoom = std::min(lakeRoom, len(c.n - t.n)); ok = lakeRoom > .125f; }  // non a ridosso del mare: ci finirebbe dentro
    if (ok) { for (const Lake& l : w.lakes) ok = ok && len(l.n - t.n) > l.r + .16f; for (const Village& v : villages) ok = ok && len(v.n - t.n) > .22f; if (w.giantCell >= 0 && w.giant > 0) ok = ok && len(ico.v[w.giantCell] - t.n) > .20f; for (const Plant& p : w.plants) ok = ok && len(p.n - t.n) > .15f; }
    if (!ok) { lakeT[s] = lakeT[s] < 0 ? std::min(0.f, lakeT[s] + dt) : std::max(0.f, lakeT[s] - dt * 2); continue; }
    lakeT[s] += dt; if (lakeT[s] > .3f) hand[s].buzz(.08f + .2f * lakeT[s], .02f);
    if (lakeT[s] < (in.flat ? 1.8f : 1.0f)) continue;
    Lake l; l.n = t.n; l.r = .050f; l.h = 1; for (const Cell& c : cells) if (c.h > 0 && len(c.n - l.n) < .11f) l.h = std::min(l.h, c.h); l.h = std::max(.014f, l.h); w.lakes.push_back(l); lakeHand = s; lakeStep = 0; digHome(l); audioEvent(SFX_BLUB, 180, .5f, pan(t.p));
  }
  lilyT = std::max(0.f, lilyT - dt * .4f);
  for (int s = 0; s < 2; s++) if (touch[s].on && touch[s].alt < .02f && lakeHand < 0 && inLake(w, touch[s].n, -.01f)) { if (lilyT < .1f) { audioEvent(SFX_CHIME, audioNote(9), .12f, pan(touch[s].p)); audioEvent(SFX_CHIME, audioNote(13), .08f, pan(touch[s].p)); } lilyT = 1; mark(F_LILY); }
}

// ================================================================ piante nuove

// I salici cercano l'acqua dolce: laghi e fiumi.
void Game::willows() {
  const World& w = *home; bool any = false;
  for (Site& s : sites) {
    float d = 9; for (const Lake& l : w.lakes) d = std::min(d, len(s.n - l.n) - l.r); for (const River& r : w.rivers) if (d > .02f) for (const V3& p : r.p) d = std::min(d, len(s.n - p) - .012f);
    if (d < .060f && std::fmod(s.rot * 1.7f, 1.f) < .55f) { if (s.base != M_WILLOW) { s.base = M_WILLOW; s.thr = std::min(s.thr, .35f); } any = true; }
  }
  if (any) mark(F_WILLOW, true);
}

// Girasoli e lavanda: campi nei posti giusti, sempre gli stessi per ogni mondo.
void Game::fields() {
  field.clear(); Rng r(seed ^ 0x51E1Du);
  for (int k = 0; k < 420 && field.size() < 7; k++) {
    const int i = r.i(NV); const Cell& c = cells[i]; const int type = field.size() & 1 ? M_LAVENDER : M_SUNFLOWER; if (c.h < .03f || c.h > .24f) continue; const float t = localTemp(0, c.n.y, c.h); if (type == M_SUNFLOWER ? t < -.10f || t > .30f : t < -.24f || t > .16f) continue;
    bool ok = !inLake(*home, c.n, .02f); for (const Field& f : field) ok = ok && len(f.n - c.n) > .24f; if (!ok) continue;
    Field f; f.n = c.n; f.type = type; const V3 a = perp(c.n), b = cross(c.n, a);
    for (int q = 0; q < 40; q++) { const float an = q * 2.4f, d = .016f * std::sqrt((float)q); const V3 n = norm(c.n + (a * std::cos(an) + b * std::sin(an)) * d); const Cell& e = cells[nearest(n, i)]; bool free = e.h > .015f && e.h < .34f && !inLake(*home, n, .012f); for (const River& v : home->rivers) if (free) for (const V3& p : v.p) free = free && len(p - n) > .018f; for (const VillageSeed& v : home->vill) free = free && len(cells[v.cell].n - n) > .13f; if (free) f.p.push_back(n); }
    if (f.p.size() > 12) field.push_back(std::move(f));
  }
}

// ================================================================ cerchi, petali, figli

void Game::updateRings(float dt) {
  World& w = *home; for (Ring& r : w.rings) r.g = std::min(1.f, r.g + dt / 3);
  for (int s = 0; s < 2; s++) {  // il dito che si richiude sul proprio cammino
    const Touch& t = touch[s]; std::vector<V3>& p = path1[s];
    if (!t.on || t.alt > .032f || cells[t.cell].h <= 0) { if ((pathOff[s] += dt) > .25f) p.clear(); continue; }
    pathOff[s] = 0; if (!p.empty() && len(p.back() - t.n) < .020f) continue; p.push_back(t.n); if (p.size() > 110) p.erase(p.begin());
    float l = 0; int from = -1; for (int i = (int)p.size() - 2; i >= 0; i--) { l += len(p[(size_t)i] - p[(size_t)i + 1]); if (l > .40f && len(p[(size_t)i] - t.n) < .050f) { from = i; break; } } if (from < 0) continue;
    V3 c{}; const int m = (int)p.size() - from; for (int i = from; i < (int)p.size(); i++) c += p[(size_t)i]; c = norm(c); float mean = 0, lo = 9, hi = 0; for (int i = from; i < (int)p.size(); i++) { const float d = len(p[(size_t)i] - c); mean += d / m; lo = std::min(lo, d); hi = std::max(hi, d); }
    if (mean < .055f || mean > .36f || hi > lo * 2.1f) continue;
    Ring r; const int n = (int)clampf(6.2832f * mean / .042f, 9, 30); const float part = l / n; float go = 0; r.p.push_back(p[(size_t)from]); for (int i = from + 1; i < (int)p.size() && (int)r.p.size() < n; i++) { go += len(p[(size_t)i] - p[(size_t)i - 1]); if (go >= part) { go -= part; r.p.push_back(p[(size_t)i]); } }
    if (w.rings.size() >= 5) w.rings.erase(w.rings.begin()); w.rings.push_back(r); for (int i = 0; i < NV; i++) if (cells[i].h > 0 && len(cells[i].n - c) < lo * .92f && hash1((uint32_t)i + seed) < .6f) { bloom[i] = 1; cells[i].m = std::max(cells[i].m, .6f); cells[i].life = std::max(cells[i].life, .4f); }
    p.clear(); const V3 at = toWorld(rot(pq, c)); for (int k = 0; k < 7; k++) audioEvent(SFX_CHIME, audioNote(5 + k), .10f, pan(at)); boom(at, MINT, 50, .25f, 1.4f, .006f); hand[s].buzz(.9f, .12f); if (mark(F_RING)) say("IL CERCHIO DELLE FATE", "DI NOTTE SI ILLUMINA", 6, 311);
  }
}

void Game::updatePetals(float dt) {
  for (int s = 0; s < 2; s++) {  // una mano veloce sui fiori li manda in volo
    const Touch& t = rub[s]; const Hand& h = hand[s]; if (!t.on || t.alt > .032f || (in.flat ? t.speed < .30f : len(h.v) < .55f)) continue; int n = 0; const V3 v = in.flat ? rot(pq, dragDir[s]) * .8f : toSys(planetPos + h.v) * .22f;
    for (int i = 0; i < NV && petals.size() < 90; i++) if (bloom[i] > .05f && bloom[i] < .985f && len(cells[i].n - t.n) < .12f) { bloom[i] = 0; n++; for (int k = 0; k < 2; k++) petals.push_back({rot(pq, cells[i].n) * (1.03f + terrainDisp(cells[i].h)), v + rot(pq, cells[i].n) * rng.f(.35f, .8f) + rng.dir() * .22f, TINT[(int)(hash1((uint32_t)i * 5u + (uint32_t)k * 77u + seed + 4) * 5.99f)], 0, rng.f(0, 9)}); }
    if (n) { audioEvent(SFX_WHOOSH, 0, .22f, pan(t.p)); if (petals.size() > 8) mark(F_PETALS); }
  }
  size_t k = 0;
  for (Petal p : petals) {  // dove cadono nasce un fiore nuovo
    p.t += dt; const float d = len(p.p); p.v += p.p * (-.55f * dt / d) + cross(norm(p.p), V3{std::sin(p.ph), 1, std::cos(p.ph)}) * (dt * .35f * std::sin(p.t * 3 + p.ph)); p.v = p.v * std::exp(-dt * .9f); p.p += p.v * dt;
    const V3 n = rot(conj(pq), norm(p.p)); const int c = nearest(n); if (len(p.p) < 1.008f + terrainDisp(cells[c].h) || p.t > 7) { if (cells[c].h > 0 && cells[c].h < .5f) { bloom[c] = 1; cells[c].life = std::max(cells[c].life, .34f); cells[c].m = std::max(cells[c].m, .4f); } continue; }
    petals[k++] = p;
  }
  petals.resize(k);
}

V3 Game::kidN(const Plant& p, int i) const { const float a = p.rot + i * 2.4f, d = .070f + .012f * i; const V3 t = perp(p.n), u = cross(p.n, t); return norm(p.n + (t * std::cos(a) + u * std::sin(a)) * d); }

// ================================================================ cervi

void Game::updateDeer(float dt) {
  const size_t want = lifeAvg > .24f ? 6 + (size_t)(8 * sat((lifeAvg - .24f) / .3f)) : 0; if (deer.size() > want) deer.pop_back();
  if (deer.size() < want && rng.f() < dt * 2) { const int from = deer.empty() ? -1 : nearest(norm(deer[0].n + rng.dir() * .12f)); const int i = from >= 0 ? from : rng.i(NV); const Cell& c = cells[i]; if (c.h > .02f && c.h < .26f && c.life > .30f && !inLake(*home, c.n, .02f)) deer.push_back({c.n, perp(c.n), 0, rng.f(0, 9), 0}); }
  const Touch* lead = nullptr; for (const Touch& t : touch) if (t.on && t.alt < .045f && cells[t.cell].h > 0) lead = &t;
  V3 mid{}; for (const Deer& d : deer) mid += d.n; if (!deer.empty()) mid = norm(mid); int near = 0;
  for (size_t i = 0; i < deer.size(); i++) {
    Deer& d = deer[i]; const V3 right = cross(d.dir, d.n); V3 to{}; float sp = .035f * sat(std::sin(time * .45f + d.ph * 2) * 2), want1 = .7f * std::sin(time * .5f + d.ph * 3);
    if (lead) { to = flatten(lead->n - d.n, d.n); const float l = len(to); if (l < 1.1f) { sp = l > .09f ? .16f + .26f * smooth(.1f, .5f, l) : 0.f; near += l < .20f; } else to = {}; }
    if (len(to) < 1e-3f && len(mid - d.n) > .16f) { to = flatten(mid - d.n, d.n); sp = std::max(sp, .06f); }
    for (size_t k = 0; k < deer.size(); k++) if (k != i) { const V3 o = d.n - deer[k].n; const float l = len(o); if (l < .045f && l > 1e-4f) to += o * (.05f / l); }
    if (len(to) > 1e-3f) { to = norm(to); want1 = clampf(-std::atan2(dot(to, right), dot(to, d.dir)), -1.2f, 1.2f) * 5; }
    auto free = [&](V3 n) { const float h = cells[nearest(n)].h; return h > .010f && h < .40f && !inLake(*home, n, .006f); };
    if (!free(norm(d.n + d.dir * .045f))) { want1 = free(norm(d.n + rot(axisAngle(d.n, 1.1f), d.dir) * .05f)) ? 6.f : -6.f; sp *= .4f; }
    d.turn += (want1 - d.turn) * damp(7, dt); d.dir = norm(flatten(rot(axisAngle(d.n, d.turn * dt), d.dir), d.n)); const V3 nn = norm(d.n + d.dir * (sp * dt)); if (free(nn)) d.n = nn; d.dir = norm(flatten(d.dir, d.n)); d.run += (sp - d.run) * damp(6, dt); d.ph += dt * d.run * 8;
  }
  if (lead && near >= 3) mark(F_DEER);
}

// ================================================================ abbraccio, oasi

void Game::updateHug(float dt) {
  bool ok = !in.flat && level == WORLD && gal < .05f; V3 o[2];
  for (int s = 0; s < 2 && ok; s++) { const Hand& h = hand[s]; if (!h.active || (h.held && h.kind != K_NONE)) { ok = false; break; } o[s] = h.palm - planetPos; const float a = len(o[s]) - R(); ok = a > .012f && a < .135f && dot(h.palmN, norm(-o[s])) > .45f && still[s] > .35f; }
  ok = ok && dot(norm(o[0]), norm(o[1])) < -.25f; hug += ((ok ? 1.f : 0.f) - hug) * damp(ok ? 1.6f : 3.f, dt); if (hug < .004f) hug = 0;
  if (hug < .35f) return;
  for (int i = 0; i < NV; i++) { Cell& c = cells[i]; if (c.h <= 0) continue; const float cap = (1 - smooth(.45f, .80f, c.h) * .85f) * lifeCap(localTemp(home->temp, c.n.y, c.h) + bias[i]); c.m = std::min(1.f, c.m + dt * .06f * hug); if (c.life < cap && c.scorch < .4f) c.life += dt * (.010f + .16f * c.life) * hug * (cap - c.life); c.scorch = std::max(0.f, c.scorch - dt * .1f); }
  if ((hugBeat -= dt) <= 0) { hugBeat = 1.1f; audioEvent(SFX_HEART, 50, .40f * hug, 0); for (Hand& h : hand) h.buzz(.45f * hug, .06f); }
  for (int k = 0; k < 2; k++) if (rng.f() < dt * 45 * hug) { const V3 n = rng.dir(); spark(planetPos + n * (R() * 1.05f), n * .05f, mix(STAR, MINT, rng.f()), 1.3f, .005f); }
  mark(F_HUG);
}

// La mano ferma scalda il ghiaccio e fa ombra al deserto: resta un'oasi.
void Game::oasisUnder(World& w, V3 n, float t, float dt, bool here) {
  if (t > -.26f && t < .48f) return;
  Oasis* o = nullptr; for (Oasis& k : w.oases) if (len(k.n - n) < .30f) o = &k;
  if (!o) { if (w.oases.size() >= 4) w.oases.erase(w.oases.begin()); w.oases.push_back({n, 0}); o = &w.oases.back(); }
  const float t0 = t < 0 ? 1.f : -1.f, k0 = o->k; o->k = clampf(o->k + t0 * dt * .22f, -1.3f, 1.3f);
  if (here && (int)(k0 * 12) != (int)(o->k * 12)) { refreshBias(); sowSpot(o->n, .26f, .30f + .35f * sat(std::fabs(o->k))); draw.planetDirty = true; }
  if (!here) for (int i = 0; i < NM; i++) if (w.c[i].h > 0 && len(ico.v[i] - o->n) < .24f) { w.c[i].m = std::max(w.c[i].m, .5f); w.c[i].life = std::max(w.c[i].life, .28f * sat(std::fabs(o->k))); }
  if (std::fabs(o->k) > .35f && std::fabs(k0) <= .35f) { audioEvent(SFX_HUM, t0 > 0 ? 330.f : 247.f, .16f, 0); if (mark(t0 > 0 ? F_THAW : F_SHADE)) say(t0 > 0 ? "IL GHIACCIO SI SCIOGLIE" : "L'OMBRA FA FIORIRE IL DESERTO", "RESTER" A_GRAVE " UN'OASI", 6, 312); }
}

// ================================================================ togliere l'ultima cosa lasciata

bool Game::takeBack() {
  if (level != WORLD || !home) return false; World& w = *home; const int k = w.order.empty() ? -1 : w.order.back(); if (!w.order.empty()) w.order.pop_back();
  auto pop = [&](int what) { switch (what) { case 0: if (w.rivers.empty()) return false; w.rivers.pop_back(); return true; case 1: if (w.prints.empty()) return false; w.prints.pop_back(); return true; case 2: if (w.plants.empty()) return false; w.plants.pop_back(); return true; case 3: if (w.lakes.empty()) return false; w.lakes.pop_back(); lakeHand = -1; return true; case 4: if (w.rings.empty()) return false; w.rings.pop_back(); return true; case 5: if (w.oases.empty()) return false; w.oases.pop_back(); return true; default: return false; } };
  static const char* const NAME[6] = {"IL FIUME", "L'IMPRONTA", "L'ALBERO", "IL LAGO", "IL CERCHIO", "L'OASI"};
  int did = -1; if (k >= 0 && pop(k)) did = k; else for (int q : {4, 3, 2, 1, 0, 5}) if (did < 0 && pop(q)) did = q;
  if (did < 0) { say("NIENTE DA TOGLIERE", "", 3, 403); return false; }
  if (did == 0 || did == 3 || did == 2) rebuildLand(); if (did == 5) refreshBias(); draw.planetDirty = ribNew = w.newRib = true; audioEvent(SFX_WHOOSH, 0, .4f, 0); say((std::string("TOLTO: ") + NAME[did]).c_str(), "", 3, 403); mark(F_UNDO); return true;
}

// Le terre tornano quelle del seme, e poi si riscavano i laghi rimasti.
void Game::rebuildLand() {
  World& w = *home; std::vector<float> h; heights(w.seed, h);
  for (int i = 0; i < NV; i++) { cells[i].h = h[i]; geo[i * 4 + 3] = h[i]; } for (int i = 0; i < NM; i++) { w.c[i].h = h[i]; w.geo[i * 4 + 3] = h[i]; } w.newGeo = true; draw.geoDirty = true;
  for (Site& s : sites) { s.blocked = false; s.r = 1 + terrainDisp(cells[s.cell].h) - .003f; if (s.base == M_WILLOW) s.base = M_ROUND; } for (MTree& t : w.trees) if (t.thr > 5) t.thr = .5f;
  for (const Village& v : villages) for (Site& s : sites) if (dot(s.n, v.n) > std::cos(.15f)) s.blocked = true;
  for (const Lake& l : w.lakes) { digHome(l); digMini(w, l); } loadNature();
}

// ================================================================ giro

void Game::noteOrder() {  // in che ordine le mani hanno lasciato le cose
  World& w = *home; const size_t n[6] = {w.rivers.size(), w.prints.size(), w.plants.size(), w.lakes.size(), w.rings.size(), w.oases.size()};
  if (orderW != &w) { orderW = &w; for (int i = 0; i < 6; i++) orderN[i] = n[i]; return; }
  for (int i = 0; i < 6; i++) { if (n[i] > orderN[i]) { w.order.push_back((uint8_t)i); if (w.order.size() > 40) w.order.erase(w.order.begin()); } orderN[i] = n[i]; }
}

void Game::updateWonders(float dt) {
  updateHug(dt);
  if (level != WORLD || !home) { ripples.clear(); leaps.clear(); plank.clear(); petals.clear(); deer.clear(); lakeHand = -1; perch[0] = perch[1] = false; return; }
  updateRipples(dt); updateSeaLife(dt); updateLakes(dt); updateRings(dt); updatePetals(dt); updateDeer(dt); noteOrder();
  for (Plant& p : home->plants) if (p.g >= 1 && p.kids < 6) { const float k = p.kids; p.kids = std::min(6.f, p.kids + dt * std::min(timeK, 12.f) / 13); if (k < 1 && p.kids >= 1) { audioEvent(SFX_POP, audioNote(8), .2f, pan(toWorld(rot(pq, p.n)))); mark(F_KIDS); } }
  for (int s = 0; s < 2; s++) {  // dito fermo e sospeso: gli uccelli ci si posano
    const Hand& h = hand[s]; const float a = h.active ? len(h.j[TIP] - planetPos) - R() : 9; const bool calm = !in.flat && h.active && !(h.held && h.kind != K_NONE) && pressT <= 0 && gal < .05f && introT < 0 && a > .032f && a < .23f && birds.size() > 6 && !(s == treeHand() && sprout > 0) && hug < .1f;
    if (!calm || len(h.v) > .32f) { if (perch[s]) { perch[s] = false; for (Bird& b : birds) b.v += rng.dir() * .6f; audioEvent(SFX_WHOOSH, 0, .2f, pan(h.p)); } perchT[s] = 0; continue; }
    if (perch[s]) continue; perchT[s] = still[s] > .2f ? perchT[s] + dt : 0; if (perchT[s] > 1.7f && !perch[1 - s]) { perch[s] = true; audioEvent(SFX_CHIME, audioNote(12), .06f, pan(h.p)); }
  }
}

void Game::loadWonders() {
  refreshBias(); ripples.clear(); leaps.clear(); plank.clear(); petals.clear(); deer.clear(); lakeHand = -1; orderW = nullptr; for (int s = 0; s < 2; s++) { tap[s] = {}; path1[s].clear(); lakeT[s] = 0; perch[s] = false; }
  for (const Lake& l : home->lakes) settleLake(l);
  willows(); fields(); for (const Ring& r : home->rings) for (Site& s : sites) for (const V3& p : r.p) if (len(p - s.n) < .016f) s.blocked = true;
}

// ================================================================ disegno

void Game::drawWonders() {
  DrawList& d = draw; const float r = R();
  for (int i = 0; i < 4; i++) { const bool on = i < (int)ripples.size() && level == WORLD; d.rip[i] = on ? ripples[(size_t)i].n : V3{0, 1, 0}; d.ripT[i] = on ? ripples[(size_t)i].t : 0; d.ripK[i] = on ? ripples[(size_t)i].k : 0; }
  if (level != WORLD || !home) return;
  const World& w = *home; const V3 sun = norm(sunP);
  auto put = [&](MeshId m, V3 n, float rad, V3 x0, float size, V3 tint, float emis = 0, float lean = 0) { const V3 y = rot(pq, n), z = cross(x0, y); const float k = size * r; const V3 up = norm(y + x0 * lean); d.world[m].push_back(makeInst(planetPos + y * (rad * r), x0 * k, up * k, z * k, tint, emis)); };
  auto spin = [&](V3 n, float a) { const V3 y = rot(pq, n); return rot(axisAngle(y, a), perp(y)); };
  auto facing = [&](V3 n) { return dot(rot(pq, n), toHead); };
  // campi: i girasoli guardano il sole, di notte abbassano la testa
  int at = 0; bool seenS = false, seenL = false, seenB = false, seenV = false;
  for (const Field& f : field) {
    if (facing(f.n) < -.35f) continue; const float t = localTemp(w.temp, f.n.y, .08f) + oasisAt(w, f.n), ok = f.type == M_SUNFLOWER ? smooth(-.22f, -.08f, t) * smooth(.42f, .30f, t) : smooth(-.34f, -.22f, t) * smooth(.30f, .18f, t); if (ok < .05f) continue;
    for (size_t i = 0; i < f.p.size(); i++) {
      const V3 n = f.p[i]; at = nearest(n, at); const Cell& c = cells[at]; const float g = ok * smooth(.30f, .58f, c.life - .06f * hash1((uint32_t)i)) * (c.scorch > .3f ? 0.f : 1.f); if (g < .05f) continue; const float rad = 1 + terrainDisp(c.h) - .002f;
      if (f.type == M_LAVENDER) { put(M_LAVENDER, n, rad, spin(n, i * 1.9f), .046f * g, {1, 1, 1}, .16f * darkAt(n), .16f * std::sin(time * 1.3f + n.x * 30)); seenL |= g > .5f && facing(n) > .2f; }
      else { const V3 y = rot(pq, n); V3 z = flatten(sun, y); const float up = dot(sun, y); z = len(z) > .05f ? norm(z) : perp(y); const V3 x = cross(y, z), top = norm(y + z * mixf(-.10f, .28f, smooth(-.1f, .5f, up))); const float k = .074f * r * g * (.85f + .3f * hash1((uint32_t)i * 3u)); d.world[M_SUNFLOWER].push_back(makeInst(planetPos + y * (rad * r), x * k, top * k, z * k, {1, 1, 1})); seenS |= g > .5f && facing(n) > .2f; }
    }
  }
  if (seenS) mark(F_SUNFLOWER, true); if (seenL) mark(F_LAVENDER, true);
  for (const Site& s : sites) if (s.g > .5f) { seenB |= s.type == M_BAOBAB; seenV |= s.type == M_BAMBOO; } if (seenB) mark(F_BAOBAB, true); if (seenV) mark(F_BAMBOO, true);
  // ninfee sui laghi
  for (const Lake& l : w.lakes) { const float rad = 1 + terrainDisp(l.h) + .0045f; const V3 a = perp(l.n), b = cross(l.n, a); const int m = 3 + (int)(l.r * 62); for (int i = 0; i < m; i++) { const float an = i * 2.4f + .05f * std::sin(time * .4f + i) + lilyT * .8f * (i & 1 ? 1.f : -1.f), q = l.r * (.25f + .52f * std::sqrt((i + .5f) / m)); const V3 n = norm(l.n + (a * std::cos(an) + b * std::sin(an)) * q); put(M_LILY, n, rad + .0015f * std::sin(time * 1.4f + i), spin(n, i * 2.1f + lilyT * 2), (.026f + .007f * (i % 3)) * (1 + .25f * lilyT), TINT[(i + (int)(l.n.x * 9 + 9)) % 6], .4f * darkAt(n) + .25f * lilyT); } }
  // cerchi di funghi
  for (const Ring& g : w.rings) for (size_t i = 0; i < g.p.size(); i++) { const V3 n = g.p[i]; at = nearest(n, at); const float k = smooth(0, 1, sat(g.g * 2.4f - 1.4f * i / g.p.size())), dk = darkAt(n); if (k < .03f || cells[at].h <= 0) continue; const V3 c = i % 3 == 0 ? V3{.98f, .34f, .30f} : i % 3 == 1 ? V3{.98f, .70f, .36f} : V3{.72f, .50f, .98f}; put(M_MUSH, n, 1 + terrainDisp(cells[at].h) - .002f, spin(n, i * 2.f), (.046f + .012f * (i % 2)) * k * (1 + .25f * std::sin(k * PI)), c, .10f + .75f * dk); if (dk > .15f) point(toWorld(rot(pq, n) * (1.036f + terrainDisp(cells[at].h))), r * .045f, mix(c, MINT, .4f), dk * k * (.45f + .25f * std::sin(time * 2 + i))); }
  for (const Petal& p : petals) { const V3 y = norm(V3{std::sin(p.t * 5 + p.ph), std::cos(p.t * 4 + p.ph * 2), std::sin(p.t * 3 + p.ph * 3)}), x = perp(y); const float k = r * .026f; d.world[M_PETAL].push_back(makeInst(toWorld(p.p), x * k, y * k, cross(x, y) * k, p.c, .12f)); }
  // i figli degli alberi piantati
  for (const Plant& p : w.plants) for (int i = 0; i < (int)std::ceil(p.kids); i++) { const float g = smooth(0, 1, std::min(1.f, p.kids - i)); const V3 n = kidN(p, i); at = nearest(n, at); if (cells[at].h <= .006f || g < .03f || inLake(w, n, .006f)) continue; put(M_ROUND, n, 1 + terrainDisp(cells[at].h) - .002f, spin(n, i * 1.3f), .062f * g * (.85f + .1f * (i % 4)), plantTint(w, p)); }
  // cervi
  for (const Deer& q : deer) { if (facing(q.n) < -.3f) continue; at = nearest(q.n, at); const V3 y = rot(pq, q.n), z = rot(pq, q.dir), x = cross(y, z); const float run = smooth(.05f, .25f, q.run), hop = run * std::fabs(std::sin(q.ph * 5)) * .014f, k = r * .070f, pit = run * .25f * std::cos(q.ph * 10); const V3 f = norm(z * std::cos(pit) + y * std::sin(pit)), u = cross(f, x); d.world[M_DEER].push_back(makeInst(planetPos + y * ((surf(q.n, at) + hop - .001f) * r), x * k, u * k, f * k, std::fmod(q.ph, 1.f) < .3f ? V3{.86f, .62f, .42f} : V3{.74f, .50f, .34f}, .10f * darkAt(q.n))); }
  // delfini
  for (const Leap& l : leaps) if (l.t > 0) { const V3 ax = cross(l.n, l.dir), n = rot(axisAngle(ax, l.t * .34f), l.n), f = rot(axisAngle(ax, l.t * .34f), l.dir); const float alt = .985f + .125f * std::sin(PI * l.t), pit = std::cos(PI * l.t) * .95f; const V3 fw = norm(f * std::cos(pit) + n * std::sin(pit)), y = rot(pq, norm(cross(fw, ax))), z = rot(pq, fw), x = cross(y, z); const float k = r * .125f; d.world[M_DOLPHIN].push_back(makeInst(toWorld(rot(pq, n) * alt), x * k, y * k, z * k)); }
  // notte sul mare: scia di plancton, meduse
  for (const Glow& g : plank) { const float k = smooth(0, .15f, g.t) * smooth(7.f, 2.f, g.t); point(toWorld(rot(pq, g.n) * 1.004f), r * (.030f + .012f * std::sin(time * 4 + g.k * 30)) * g.k, mix(hue(w.g.glow), {.35f, .95f, 1.f}, .5f), .75f * k * smooth(.15f, .35f, darkAt(g.n))); }
  if (lifeAvg > .08f) { Rng q(seed ^ 0x9E11u); int shown = 0; for (int i = 0; i < 110 && shown < 34; i++) { const int c = q.i(NV); if (cells[c].h > -.09f) continue; const V3 n = norm(cells[c].n + perp(cells[c].n) * (.05f * std::sin(time * .13f + i)) + cross(cells[c].n, perp(cells[c].n)) * (.05f * std::cos(time * .11f + i * 2))); const float dk = smooth(.20f, .46f, darkAt(n)); shown++; if (dk < .05f || facing(n) < -.1f) continue; const float pu = .5f + .5f * std::sin(time * 1.7f + i * 1.3f); const V3 c1 = hue(hash1((uint32_t)i * 31u + seed)) * .75f + V3{.22f, .25f, .35f}; put(M_JELLY, n, 1.002f + .016f * pu, spin(n, i * 1.f), (.070f + .030f * hash1((uint32_t)i * 9u + seed)) * dk * (1 - .14f * pu), c1, .9f); point(toWorld(rot(pq, n) * (1.045f + .016f * pu)), r * .17f, c1, .36f * dk * (.6f + .4f * pu)); if (facing(n) > .25f && dk > .6f) mark(F_JELLY, true); } }
  // aurore ai poli, dove e' notte
  for (int p = -1; p <= 1; p += 2) for (int i = 0; i < 64; i++) { const float a = i * 2 * PI / 64, rd = .40f + .06f * std::sin(a * 3 + time * .31f) + .04f * std::sin(a * 7 - time * .5f); const V3 n{std::sin(rd) * std::cos(a), p * std::cos(rd), std::sin(rd) * std::sin(a)}; const float dk = smooth(.12f, .45f, darkAt(n)); if (dk < .03f) continue; float hi = .17f + .09f * std::sin(a * 5 + time * .7f + p), al = dk * (.52f + .40f * std::sin(a * 4 - time * .9f)); for (const Hand& h : hand) if (h.active && !in.flat) al *= 1 + 1.4f * smooth(.10f, .03f, len(h.palm - toWorld(rot(pq, n) * 1.12f))); const V3 y = rot(pq, n), c = mix(V3{.25f, 1.f, .55f}, V3{.62f, .35f, 1.f}, .5f + .5f * std::sin(a * 2 + time * .2f)); d.lines.push_back({toWorld(y * 1.035f), r * .036f, toWorld(y * (1.10f + hi)), r * .012f, c.x, c.y, c.z, al}); if (al > .2f && facing(n) > 0) mark(F_AURORA, true); }
  // arcobaleni: dove i fiumi cadono, e dove piove col sole
  int bows = 0; for (size_t i = 0; i + 5 < rib.size() && bows < 3; i += 6) if (rib[i].fall > .55f && rib[i].a < 1.5f) { const V3 n = rot(pq, norm(rib[i].n)); const float day = smooth(.05f, .35f, dot(n, sun)); if (day < .1f || dot(n, toHead) < 0) { i += 30; continue; } const V3 p = planetPos + rot(pq, (rib[i].p + rib[i + 5].p) * .5f) * r; V3 f = norm(flatten(head - p, n)); d.discs.push_back({p, r * .20f, f, D_RAINBOW, {1, 1, 1}, .95f * day, {1, 1, 1}, 0}); bows++; mark(F_FALLBOW, true); i += 60; }
  for (const Cloud& c : cloud) if (c.rain > .25f) { const V3 n = norm(c.p); const float day = smooth(.0f, .3f, dot(n, sun)); if (day < .1f) continue; const V3 p = planetPos + n * (r * 1.0f), f = norm(flatten(head - p, n)); d.discs.push_back({p, r * .56f, f, D_RAINBOW, {1, 1, 1}, .55f * day * c.rain, {1, 1, 1}, 0}); if (dot(n, toHead) > -.2f) mark(F_RAINBOW, true); }
  // nebbia all'alba: sbuffi morbidi sulle terre basse, dove il sole e' appena sopra l'orizzonte
  if (lifeAvg > .15f) for (int i = (int)(seed % 7); i < NV; i += 5) { const Cell& c = cells[i]; if (c.h < .008f || c.h > .125f) continue; const V3 n = rot(pq, c.n); if (dot(n, toHead) < -.15f) continue; const float q = (dot(n, sun) - .10f) / .13f, k = std::exp(-q * q); if (k < .06f) continue; const V3 drift = (perp(c.n) * std::sin(time * .16f + i) + cross(c.n, perp(c.n)) * std::cos(time * .13f + i * 2.f)) * .03f; point(planetPos + rot(pq, norm(c.n + drift)) * (r * (1.024f + terrainDisp(c.h))), -r * (.125f + .030f * std::sin(i * 1.7f)), {1.f, .86f, .80f}, .46f * k); }
  if (lifeAvg > .2f && closeK < 2) mark(F_MIST, true);
  if (hug > .02f) { const float pu = .75f + .25f * std::sin(time * 5.6f); ring(planetPos, toHead, r * (1.16f + .02f * pu), .0024f, STAR, hug * pu * .8f, 60); point(planetPos, r * 3.0f, {1.f, .82f, .45f}, .16f * hug * pu); }
}

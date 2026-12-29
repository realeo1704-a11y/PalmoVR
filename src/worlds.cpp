// PALMO - i mondi: ognuno ha terre, clima, geni e memoria propri, che sia tra le mani o piccolo nella galassia.
//
// I due formati condividono i primi 2562 punti dell'icosfera: entrare in un mondo o uscirne non inventa nulla,
// aggiunge o toglie dettaglio. La vita cresce con le stesse regole: acqua, vicini vivi, e il clima che la stella concede.
#include "audio.h"
#include "font.h"
#include "game.h"
#include "game_util.h"

namespace {
template <class C> void sowCells(C& c, const std::vector<V3>& n, V3 at, float radius, float temp) {
  for (size_t i = 0; i < c.size(); i++) {
    const float d = angleBetween(n[i], at); if (c[i].h <= 0 || d > radius) continue;
    const float f = 1 - smooth(radius * .45f, radius, d), cap = Game::lifeCap(Game::localTemp(temp, n[i].y, c[i].h));
    c[i].m = std::max(c[i].m, .85f * f); c[i].life = std::max(c[i].life, std::min(cap + .15f, .85f) * f);
  }
}
}  // namespace

Palette Game::paletteOf(const Genes& g) {
  Palette p = palette(g.pal);
  p.grass = turnHue(p.grass, g.leaf); p.lush = turnHue(p.lush, g.leaf);
  p.deep = turnHue(p.deep, g.sea); p.shallow = turnHue(p.shallow, g.sea); p.atmo = turnHue(p.atmo, g.sea * .5f + g.leaf * .25f);
  return p;
}
const char* Game::climateName(float t) { return t < -.52f ? "GELO" : t < -.20f ? "TAIGA" : t < .22f ? "TEMPERATO" : t < .52f ? "GIUNGLA" : t < .92f ? "DESERTO" : "LAVA"; }
std::string Game::worldName(uint32_t sd) {
  static const char* const A[] = {"LU", "MA", "RI", "NO", "VE", "SO", "TI", "KA", "BE", "O", "E", "DU", "ZE", "FA", "MI", "A"};
  static const char* const B[] = {"LA", "RA", "NI", "VO", "MU", "RE", "LI", "TA", "NE", "SA", "DO", "RU"};
  static const char* const C[] = {"NA", "RIS", "LIA", "MA", "NE", "RA", "LUNA", "MI", "RO", "NIA"};
  Rng r(sd ^ 0xA17u);
  return std::string(A[r.i(16)]) + B[r.i(12)] + C[r.i(10)];
}
int Game::floraFor(const Genes& g, float t, float h, float rnd, int base) const {
  if (g.flora > 0 && rnd < .62f) return g.flora == 1 ? M_MUSH : g.flora == 2 ? M_CRYST : g.flora == 3 ? M_SPIRA : M_MUSH + (int)(rnd * 100) % 3;
  if (t < -.16f) return M_CONIFER;
  if (t > .32f && t < .60f && rnd > .70f) return M_BAOBAB;
  if (t > .46f) return M_CACTUS;
  if (t > .18f && t < .42f && rnd < .34f) return M_BAMBOO;
  if (base == M_WILLOW) return M_WILLOW;
  if (t > .27f) return rnd < .75f ? M_PALM : M_ROUND;
  return base >= 0 ? base : h > .26f ? M_CONIFER : M_ROUND;
}

// ================================================================ nascita

// Quote: continenti morbidi piu' creste; il livello del mare e' un percentile, cosi' ogni mondo ha abbastanza terra.
void Game::heights(uint32_t sd, std::vector<float>& h) const {
  Rng r(sd); const V3 off = r.dir() * 40.f;
  h.resize(NV);
  for (int i = 0; i < NV; i++) {
    const V3 n = ico.v[i]; const float c = fbm(n * 1.7f + off, sd, 5), q = 1 - std::fabs(2 * fbm(n * 3.1f + off * .7f, sd + 9, 4) - 1);
    h[i] = c + .22f * q * q * smooth(.42f, .60f, c);
  }
  std::vector<float> so = h; std::sort(so.begin(), so.end());
  const float sea = so[(size_t)(NV * .54f)], hi = so[(size_t)(NV * .999f)], lo = so[(size_t)(NV * .01f)];
  for (float& k : h) k = k >= sea ? std::max(.002f, std::min(1.f, (k - sea) / (hi - sea))) : -std::max(.002f, std::min(1.f, (sea - k) / (sea - lo)));
}

int Game::slotFor() { for (int i = 0; i < MINI_SLOTS; i++) if (!(slotUsed[i / 32] >> (i % 32) & 1)) { slotUsed[i / 32] |= 1u << (i % 32); return i; } return -1; }
void Game::freeSlot(World& w) { if (w.slot >= 0) slotUsed[w.slot / 32] &= ~(1u << (w.slot % 32)); w.slot = -1; w.newGeo = w.newDyn = true; }

WorldP Game::makeWorld(uint32_t sd, Genes g, float life) {
  WorldP w = std::make_shared<World>();
  w->seed = sd; w->g = g; w->name = worldName(sd); w->c.resize(NM); w->geo.resize(NM * 4); w->dyn.assign(NM * 4, 0);
  std::vector<float> h; heights(sd, h);
  Rng r(sd ^ 0x7E57u);
  for (int i = 0; i < NM; i++) {
    MCell& c = w->c[i]; const V3 n = ico.v[i];
    c.h = h[i]; if (c.h > 0) { c.m = life > 0 ? .6f : .10f + .05f * r.f(); c.life = c.h < .55f ? life * r.f(.75f, 1.f) : 0; }
    w->geo[i * 4] = n.x; w->geo[i * 4 + 1] = n.y; w->geo[i * 4 + 2] = n.z; w->geo[i * 4 + 3] = c.h;
  }
  for (int k = 0; k < 500 && w->trees.size() < 76; k++) {
    const int i = r.i(NM); if (w->c[i].h < .02f || w->c[i].h > .52f) continue;
    bool ok = true; for (const MTree& t : w->trees) if (dot(ico.v[t.cell], ico.v[i]) > .992f) ok = false;
    if (ok) w->trees.push_back({i, r.f(.75f, 1.25f), r.f(0, 6.28f), r.f(.30f, .70f), 0, 0});
  }
  float s = 0; int q = 0; for (const MCell& c : w->c) if (c.h > 0) { s += c.life; q++; }
  w->life = q ? s / q : 0;
  return w;
}

// ================================================================ crescere

void Game::miniStep(World& w, float dt) {
  const float temp = w.temp, wet = temp > -.75f && temp < .85f ? .32f : .12f;
  scratch.resize(NM);
  float s = 0; int land = 0;
  for (int i = 0; i < NM; i++) {
    MCell& c = w.c[i]; scratch[i] = c.life; if (c.h <= 0) continue;
    float nl = 0; int k = 0; bool coast = false;
    for (int q = 0; q < 6; q++) { const int o = nbM[i * 6 + q]; if (o < 0) continue; if (w.c[o].h <= 0) { coast = true; continue; } nl += w.c[o].life; k++; }
    if (k) nl /= k;
    c.m += ((coast ? wet + .16f : wet) - c.m) * dt * (c.m < wet ? .014f : .010f);
    if (nl > .10f && c.m < .5f) c.m += (.5f - c.m) * dt * .10f * std::min(1.f, nl * 2);  // il bosco si porta dietro la sua pioggia
    const float cap = (1 - smooth(.45f, .80f, c.h) * .85f) * lifeCap(localTemp(temp, ico.v[i].y, c.h) + (w.oases.empty() ? 0.f : oasisAt(w, ico.v[i])));
    float l = c.life;
    if (c.m > .20f && l < cap) l += dt * (.0055f + .24f * nl) * (cap - l) * std::min(1.f, c.m * 1.7f);
    else if (l > cap) l += (cap - l) * dt * .10f;
    scratch[i] = clampf(l, 0, 1); s += scratch[i]; land++;
  }
  for (int i = 0; i < NM; i++) w.c[i].life = scratch[i];
  w.life = land ? s / land : 0;
  if (w.life > .03f && rng.f() < dt * (.30f + 1.6f * w.life)) {  // il vento porta qualche seme anche sulle isole lontane
    const int i = rng.i(NM); MCell& c = w.c[i];
    if (c.h > 0 && c.h < .5f && c.life < .12f && lifeCap(localTemp(temp, ico.v[i].y, c.h)) > .3f) { c.life = .40f; c.m = std::max(c.m, .5f); for (int q = 0; q < 6; q++) { const int o = nbM[i * 6 + q]; if (o >= 0 && w.c[o].h > 0) { w.c[o].life = std::max(w.c[o].life, .22f); w.c[o].m = std::max(w.c[o].m, .42f); } } }
  }
}

void Game::updateMini(World& w, float dt) {
  w.age += dt; w.acc += dt;
  const float step = timeK > 4 ? .5f : .25f; int n = 0;
  for (; w.acc >= step && n < 3; n++) { miniStep(w, step); w.acc -= step; }
  if (w.acc > step) w.acc = 0;
  if (n) {
    for (int i = 0; i < NM; i++) { const MCell& c = w.c[i]; w.dyn[i * 4] = (uint8_t)(c.life * 255); w.dyn[i * 4 + 1] = (uint8_t)(c.m * 255); w.dyn[i * 4 + 2] = 0; w.dyn[i * 4 + 3] = 0; }
    for (const VillageSeed& v : w.vill) { const V3 a = ico.v[v.cell]; for (int i = 0; i < NM; i++) { const float d = dot(ico.v[i], a); if (d > .97f) w.dyn[i * 4 + 3] = (uint8_t)(255 * smooth(.97f, .995f, d)); } }
    w.newDyn = true;
  }
  for (Print& p : w.prints) p.g = std::min(1.f, p.g + dt / 3.5f);
  for (Plant& p : w.plants) p.g = std::min(1.f, p.g + dt / 9);
  if (n) for (const River& r : w.rivers) for (size_t i = 0; i < r.p.size(); i += 2) { MCell& c = w.c[(size_t)nearestMini(r.p[i], 0)]; if (c.h > 0) c.m = std::max(c.m, .7f); }  // le rive restano verdi
  w.sprouted = 0;
  for (MTree& t : w.trees) {
    const MCell& c = w.c[t.cell]; const float lt = localTemp(w.temp, ico.v[t.cell].y, c.h) + oasisAt(w, ico.v[t.cell]); const int want = floraFor(w.g, lt, c.h, t.thr * 1.6f - .4f, -1);
    if (t.g < .02f) t.type = (uint8_t)want;
    const float goal = c.life > t.thr * .8f && t.type == want ? sat(.6f + c.life * .6f) : 0.f;  // se il clima cambia, il bosco lascia il posto a un altro
    t.g += (goal - t.g) * damp(goal > t.g ? .9f : .6f, dt); w.sprouted += t.g > .3f;
  }
}

void Game::updateGiant(World& w, float dt) {
  if (w.giant <= 0 && w.life > .48f) {
    int best = -1; float bs = 0; Rng r(w.seed ^ 0x61A7u);
    for (int i = 0; i < NM; i++) { const MCell& c = w.c[i]; if (c.h < .04f || c.h > .34f) continue; const float s = c.life + .5f * smooth(-.2f, .7f, ico.v[i].y) + .25f * r.f(); if (s > bs) { bs = s; best = i; } }
    if (best < 0) return;
    w.giantCell = best; w.giantType = localTemp(w.temp, ico.v[best].y, w.c[best].h) > .16f || w.seed % 3 == 0 ? M_BLOOM : M_GIANT; w.giant = .01f;
    if (teachOnce(L_GIANT)) say(w.giantType == M_BLOOM ? "UN FIORE GIGANTE" : "UN ALBERO GIGANTE", "NASCE DOVE LA VITA " E_GRAVE " PIENA", 7, 60);
    for (int i = 0; i < 6; i++) audioEvent(SFX_CHIME, audioNote(2 + i * 2), .14f, 0);
  } else if (w.giant > 0) {
    if (w.life > .34f) w.giant = std::min(1.f, w.giant + dt / 24); else if ((w.giant -= dt / 14) <= 0) { w.giant = 0; w.giantCell = -1; }
  }
}

// ================================================================ clima e maree

void Game::updateClimate(float dt) {
  const float k = damp(.22f, dt * timeK);
  if (home) {
    home->temp += (heat(2.62f, len(sunP)) - home->temp) * k;
    home->life = level == WORLD ? lifeAvg : home->life;
    const float d = len(moonP); home->tideN = rot(conj(pq), norm(moonP)); home->tide = .066f * smooth(4.f, 1.35f, d);
  }
  if (gal > .01f || level != WORLD) for (Body& b : bodies()) {
    if (!b.w || (b.id == homeId && level == WORLD)) continue;
    b.w->temp += (tempAt(b.p) - b.w->temp) * k * .6f;  // le orbite ovali fanno media
    b.w->tide *= std::exp(-dt);
    for (const Body& m : bodies()) if (m.type == B_MOON && m.parent == b.id) { b.w->tideN = rot(conj(b.q), norm(m.p - b.p)); b.w->tide = std::max(b.w->tide, .075f); }
  }
}

void Game::sow(WRef r, V3 n, const Genes& g, float radius) {
  if (!r.w) return;
  World& w = *r.w; V3 k = norm(rot(conj(r.q), n));
  if (w.c[(size_t)nearestMini(k)].h <= .01f) { float best = -2; V3 to = k; for (int i = 0; i < NM; i++) if (w.c[i].h > .02f && w.c[i].h < .45f && dot(ico.v[i], k) > best) { best = dot(ico.v[i], k); to = ico.v[i]; } k = to; }  // caduti in mare, i semi arrivano alla riva piu' vicina
  if (r.b) { sowCells(w.c, ico.v, k, radius, w.temp); for (MCell& c : w.c) if (c.h > 0) c.m = std::max(c.m, .24f); }  // con le piante arriva anche un po' d'acqua: da li' si allargano
  else sowCells(cells, ico.v, k, radius, w.temp);
  if (w.life < .06f) { w.g.leaf = g.leaf; w.g.flora = g.flora; w.g.glow = g.glow; }
  else { float d = g.leaf - w.g.leaf; d -= std::round(d); w.g.leaf += d * .22f; if (g.flora && (!w.g.flora || rng.f() < .3f)) w.g.flora = g.flora; }
  if (!r.b) { draw.planetDirty = true; draw.skin.pal = paletteOf(w.g); }
  boom(r.C + n * (r.R * 1.05f), MINT, 36, r.R * 1.6f + .08f, 1.2f, r.R * .03f + .004f);
}

// ================================================================ entrare e uscire

// Dal mondo piccolo a quello in mano: i punti nuovi stanno a meta' tra due vecchi.
void Game::loadHome() {
  World& w = *home;
  for (int i = 0; i < NV; i++) {
    float l, m;
    if (i < NM) { l = w.c[i].life; m = w.c[i].m; }
    else { const MCell &a = w.c[mid[(i - NM) * 2]], &b = w.c[mid[(i - NM) * 2 + 1]]; const bool la = a.h > 0, lb = b.h > 0; l = la && lb ? (a.life + b.life) * .5f : la ? a.life : lb ? b.life : 0; m = la && lb ? (a.m + b.m) * .5f : la ? a.m : lb ? b.m : .1f; }
    if (cells[i].h > 0) { cells[i].life = l; cells[i].m = m; }
    else if (i < NM) cells[i].life = w.c[i].life; else { const MCell &a = w.c[mid[(i - NM) * 2]], &b = w.c[mid[(i - NM) * 2 + 1]]; cells[i].life = a.h <= 0 && b.h <= 0 ? (a.life + b.life) * .5f : a.h <= 0 ? a.life : b.h <= 0 ? b.life : 0; }  // la barriera corallina
    cells[i].sun = .4f;
  }
  villages.clear();
  for (const VillageSeed& s : w.vill) {
    Village v{}; v.cell = s.cell; v.n = cells[s.cell].n; v.target = s.target; v.lighthouse = s.light != 0; v.timer = .3f; villages.push_back(v);
    for (Site& t : sites) if (dot(t.n, v.n) > std::cos(.15f)) t.blocked = true;
  }
  milestones = w.milestones; complete = w.complete;
  if (complete) { rocketPhase = villages.empty() ? 0 : 6; rocketVillage = 0; }
  loadNature();
}
void Game::storeHome() {
  if (!home) return;
  World& w = *home;
  float s = 0; int q = 0;
  for (int i = 0; i < NM; i++) {
    MCell& c = w.c[i]; if (cells[i].h <= 0) { c.life = cells[i].life; continue; }
    float l = cells[i].life * 2, m = cells[i].m * 2; int k = 2;
    for (int j = 0; j < 6; j++) { const int o = nb[i * 6 + j]; if (o >= 0 && cells[o].h > 0) { l += cells[o].life; m += cells[o].m; k++; } }
    c.life = l / k; c.m = m / k; s += c.life; q++;
  }
  w.life = q ? s / q : 0; w.vill.clear(); w.met = true;
  for (const Village& v : villages) w.vill.push_back({v.cell, v.target, v.lighthouse});
  w.milestones = milestones; w.complete = complete;
  for (MTree& t : w.trees) t.g = w.c[t.cell].life > t.thr * .8f ? .8f : 0;
  w.acc = 1;
}

// ================================================================ disegno

PlanetSkin Game::skinOf(const World& w, V3 C) const {
  PlanetSkin k; k.pal = paletteOf(w.g); k.temp = w.temp; k.life = sat(w.life * 1.6f);
  k.glow = hue(w.g.glow) * .85f; k.tide = w.tideN; k.tideAmp = w.tide;
  for (int i = 0; i < 2; i++) { k.cov[i] = w.covN[i]; k.covK[i] = w.cov[i]; }
  for (int i = 0; i < 4 && i < (int)w.oases.size(); i++) { k.oasis[i] = w.oases[(size_t)i].n; k.oasisK[i] = w.oases[(size_t)i].k; }
  (void)C; return k;
}

void Game::drawMini(const Body& b, V3 p, float r) {
  DrawList& d = draw; World& w = *b.w;
  if (r < .0015f) return;
  if (w.slot < 0) { w.slot = slotFor(); w.newGeo = w.newDyn = true; if (w.slot < 0) return; }
  Mini m; m.slot = w.slot; m.C = p; m.R = r; m.model = trs(p, b.q, r); m.skin = skinOf(w, p); m.geo = w.geo.data(); m.dyn = w.dyn.data(); m.newGeo = &w.newGeo; m.newDyn = &w.newDyn;
  d.minis.push_back(m);
  const Palette& P = m.skin.pal; const V3 L = norm(d.sun - p);
  auto lit = [&](V3 n, float& dark) { float c = 0; for (int i = 0; i < 2; i++) c = std::max(c, w.cov[i] * smooth(.05f, .7f, dot(n, w.covN[i]))); const float s = smooth(-.12f, .20f, dot(n, L)) * (1 - .95f * c); dark = std::max(c, (1 - smooth(-.12f, .16f, dot(n, L))) * .08f); return .12f + .88f * s; };
  auto plant = [&](MeshId mesh, V3 n, float h, float size, float turn, V3 col) {
    const V3 y = rot(b.q, n); float dark; const float s = lit(y, dark); const V3 t = rot(axisAngle(y, turn), perp(y)), z = cross(t, y);
    const float white = smooth(-.30f, -.46f, localTemp(w.temp, n.y, .1f) + oasisAt(w, n)) * .6f;
    V3 c = mix(col, V3{.86f, .92f, 1}, white) * s; const float glow = dark * .55f; c = mix(c, m.skin.glow * .8f + col * .2f, glow);
    d.world[mesh].push_back(makeInst(p + y * (r * (1 + terrainDisp(h) - .004f)), t * (size * r), y * (size * r), z * (size * r), c, glow > .05f ? glow : 0));
  };
  for (const MTree& t : w.trees) if (t.g > .04f) { const V3 n = ico.v[t.cell]; const int f = t.type; plant((MeshId)f, n, w.c[t.cell].h, .092f * t.size * t.g * (f == M_BAOBAB ? 1.6f : f == M_WILLOW || f == M_BAMBOO ? 1.3f : 1.f), t.rot, mix(P.lush, P.grass, f == M_PALM || f == M_CACTUS ? .7f : f == M_ROUND ? .45f : f >= M_MUSH ? .85f : .08f) * (f >= M_MUSH && f <= M_SPIRA ? 1.35f : 1.f)); }
  if (w.giant > .01f && w.giantCell >= 0) { const float g = smooth(0, 1, w.giant); plant((MeshId)w.giantType, ico.v[w.giantCell], w.c[w.giantCell].h, 1.40f * g * (1 + .015f * std::sin(time * 1.3f + w.seed)), (float)(w.seed % 6), w.giantType == M_BLOOM ? hue(w.g.leaf + .92f) * .8f + V3{.25f, .2f, .22f} : mix(P.lush, P.grass, .4f) * 1.1f); }
  for (const Plant& k : w.plants) if (k.g > .02f) plant((MeshId)k.type, k.n, w.c[(size_t)nearestMini(k.n)].h, (k.type == M_GIANT ? .40f : .26f) * k.size * smooth(0, 1, k.g), k.rot, plantTint(w, k));
  for (const Plant& k : w.plants) for (int i = 0; i < (int)k.kids; i++) { const V3 n = kidN(k, i); const float h = w.c[(size_t)nearestMini(n)].h; if (h > .005f) plant(M_ROUND, n, h, .11f, i * 1.3f, plantTint(w, k)); }
  for (const Ring& k : w.rings) for (size_t i = 0; i < k.p.size(); i++) { const float h = w.c[(size_t)nearestMini(k.p[i])].h; if (h > .003f) plant(M_MUSH, k.p[i], h, .085f * k.g, i * 2.f, i & 1 ? V3{.98f, .36f, .32f} : V3{.80f, .60f, .98f}); }
  int at = 0; for (const Print& k : w.prints) for (size_t i = 0; i < k.p.size(); i += 2) { at = nearestMini(k.p[i], at); plant(M_FLOWER, k.p[i], std::max(0.f, w.c[(size_t)at].h), .085f * smooth(0, 1, k.g), i * 2.4f, hue(k.hue * .5f + .85f) * .7f + V3{.35f, .30f, .32f}); }
  if (!w.rivers.empty()) { if (w.newRib) { buildRibbon(w, false, w.rib); w.newRib = false; } pourRibbon(w.rib, p, b.q, r); }
  // Qualche nuvoletta: piu' il mondo e' vivo, piu' ne ha
  const int nc = w.life > .10f ? 2 + (w.life > .4f) : 0;
  for (int i = 0; i < nc; i++) {
    const float a = time * (.10f + .02f * i) + i * 2.2f + w.seed % 7, e = .55f * std::sin(i * 1.9f + w.seed % 5); const V3 n = rot(frame, V3{std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e)}), t = perp(n), u = cross(n, t); float dk; const float s = lit(n, dk);
    const V3 col = V3{1, 1, 1.03f} * s;
    for (int k = 0; k < 3; k++) { const float q = r * (.115f - .025f * k); d.world[M_PUFF].push_back(makeInst(p + n * (r * 1.30f) + t * ((k - 1) * r * .13f) + u * (r * .03f * (k & 1)), t * q, n * (q * .72f), u * q, col, 0, 1.f)); }
  }
  if (w.g.ring) d.discs.push_back({p, r * 2.2f, rot(frame, norm({.30f * std::sin((float)(w.seed % 9)), .88f, .34f})), D_RINGS, mix(P.atmo, {.8f, .7f, .6f}, .5f), .85f, P.soil * .8f, (float)(w.seed % 40)});
}

// Un pizzico di bosco: una zolla con le piante di quel mondo.
void Game::drawTuft(V3 p, Q q, const Genes& g, float size, float temp) {
  const Palette P = paletteOf(g);
  auto put = [&](MeshId m, V3 o, float k, V3 c, float flat) { prop(m, p + rot(q, o) * size, rot(q, {k * size, 0, 0}), rot(q, {0, k * flat * size, 0}), rot(q, {0, 0, k * size}), c); };
  put(M_PUFF, {0, -.10f, 0}, .62f, P.soil, .45f); put(M_PUFF, {0, .02f, 0}, .56f, P.grass, .34f);
  const float k[6][3] = {{0, 0, 1.15f}, {.30f, .08f, .80f}, {-.28f, .14f, .86f}, {.10f, -.30f, .74f}, {-.16f, -.26f, .66f}, {.16f, .30f, .70f}};
  for (int i = 0; i < 6; i++) { const int f = floraFor(g, localTemp(temp, .3f, .1f), .1f, .1f + .15f * i, i & 1 ? M_ROUND : M_CONIFER); put((MeshId)f, {k[i][0], .14f, k[i][1]}, k[i][2] * .72f, mix(P.lush, P.grass, .2f + .1f * i) * (f >= M_MUSH && f <= M_SPIRA ? 1.35f : 1.f), 1); }
  point(p, size * 1.5f, hue(g.glow), .25f);
}

// PALMO - la galassia: mondi vivi in orbita, con la gravita' che fa il resto.
// Tutto e' in metri attorno a galC. Una stella pesa 1; GM e' scelta perche' un giro largo quanto un braccio duri pochi secondi.
#include "audio.h"
#include "font.h"
#include "game.h"
#include "game_util.h"

namespace {
constexpr float GM = .046f, SOFT = .035f;
inline bool heavy(const Body& b) { return b.type == B_STAR || b.type == B_HOLE || b.type == B_PULSAR; }
V3 starColor(const Body& b) { return b.type == B_HOLE ? V3{1.f, .55f, .22f} : b.type == B_PULSAR ? V3{.60f, .82f, 1.f} : mix(b.col, V3{1.f, .22f, .08f}, sat(b.food / 6)); }
}  // namespace

uint32_t Game::addBody(Body b) { b.id = nextId++; bodies().push_back(std::move(b)); return bodies().back().id; }

void Game::initGalaxy(Galaxy& g, bool withStar) {
  if (!g.id) g.id = nextId++;
  if (g.name.empty()) g.name = worldName(g.id * 7919u + 13u);
  g.v = {};
  if (withStar) { Body s; s.id = nextId++; s.type = B_STAR; s.p = galC; s.m = 1; s.r = .050f; const V3 c[4] = {{1.f, .70f, .30f}, {.62f, .80f, 1.f}, {1.f, .46f, .26f}, {1.f, .92f, .74f}}; s.col = c[gals.size() <= 1 ? 0 : g.id % 4]; g.bodies.push_back(s); }
}

// Chi viene lasciato con poca grazia trova comunque un'orbita: la velocita' si avvicina a quella giusta.
void Game::circularize(Body& b, float amount) {
  const Body* s = nullptr; float best = 0;
  for (const Body& o : bodies()) if (o.id != b.id && !o.gone && heavy(o)) { const float d = len(o.p - b.p), f = o.m / (d * d + .01f); if (f > best) { best = f; s = &o; } }
  if (!s) return;
  if (b.type == B_PLANET && b.orbA <= 0) b.orbR = clampf(len(b.p - s->p), .20f, .95f);  // dove lo si lascia, li' resta: e' la distanza a decidere il clima
  const V3 r = b.p - s->p; const float d = std::max(.10f, len(r)), vc = std::sqrt(GM * s->m * d * d / std::pow(d * d + SOFT * SOFT, 1.5f)), sp = len(b.v);
  if (sp > vc * 2.8f && !(b.w && b.w->life > .1f)) return;  // lancio deciso: che scappi pure (ma un mondo vivo no)
  const V3 n = norm(r); V3 t = flatten(b.v, n);
  if (len(t) < .05f) t = cross(rot(frame, norm({.10f, 1, .28f})), n);
  if (len(t) < 1e-3f) t = perp(n);
  b.v = mix(b.v, norm(t) * vc, sp < .12f || sp > vc * 1.7f ? 1.f : amount) + s->v * .5f;
}

void Game::enterWorld(uint32_t id, bool hands) {
  Body* b = body(id); if (!b || !b->w || level == WORLD) return;
  WorldP w = b->w; const V3 p = b->p; const float r = b->r * b->show; const Q q = b->q;
  b->show = 1; b->trail.clear();
  home = w; homeId = id; level = WORLD; gasOn = drawing = false; galScale = 1;
  loadHome0();
  pq = q; planetPos = p; planetVel = planetAng = {}; scale = clampf(hands ? r / BASE_R : 1.f, .55f, 1.4f); viewScale = r / BASE_R; homing = 3.5f; crush = 0; two = false;
  sunP = norm(sunP) * clampf(orbitFor(2.62f, w->temp), 1.62f, 4.3f);
  if (hands) for (int s = 0; s < 2; s++) { Hand& h = hand[s]; h.kind = K_PLANET; h.body = 0; h.offP = rot(conj(h.q), planetPos - h.p); h.offQ = conj(h.q) * pq; }
  audioEvent(SFX_WHOOSH, 0, .8f, 0); for (int i = 0; i < 6; i++) audioEvent(SFX_CHIME, audioNote(4 + i * 2), .10f, .4f * std::sin(i * 2.f));
  say(w->name.c_str(), climateName(w->temp), 4, 70 + (int)(id % 17)); learned |= 1u << L_ENTER;
}

void Game::leaveWorld() {
  if (level != WORLD || introT >= 0) return;
  storeHome();
  level = GALAXY; gasOn = false; galScale = 1; timeK = 1;
  for (Meteor& m : meteor) m.state = 0;
  for (Hand& h : hand) if (h.kind != K_TUFT) h.kind = K_NONE;
  Body* b = body(homeId);
  if (!b) { Body n; n.w = home; n.r = .042f; n.m = .030f; homeId = addBody(n); b = body(homeId); }
  b->p = planetPos; b->q = pq; b->v = {}; b->show = std::max(1.f, R() / b->r); b->trail.clear(); b->type = B_PLANET;
  // Prende l'orbita che gli da' lo stesso clima che aveva tra le mani.
  const Body* s = nullptr; for (const Body& k : bodies()) if (heavy(k) && (!s || k.m > s->m)) s = &k;
  if (s) { b->orbR = clampf(orbitFor(.50f, home->temp), .22f, .85f); b->orbA = 1.6f; b->parent = 0; }
  audioEvent(SFX_WHOOSH, 0, .9f, 0); audioEvent(SFX_BOOM, 70, .5f, pan(planetPos)); boom(planetPos, STAR, 90, .9f, 1.1f, .012f);
  for (int i = 0; i < 6; i++) audioEvent(SFX_CHIME, audioNote(14 - i * 2), .10f, .4f * std::sin(i * 2.f));
  for (Hand& h : hand) h.buzz(1, .25f);
  if (teachOnce(L_CRUSH)) say(gals[cur].name.c_str(), "IL TUO MONDO " E_GRAVE " QUI: ALLARGALO CON DUE MANI PER TORNARCI", 9, 67);
  else if (teachOnce(L_GALAXY)) say("TIENI UN PIZZICO NEL VUOTO", "E NASCE UN MONDO NUOVO", 8, 68);
  save();
}

// Due mondi premuti insieme: terre nuove, e piante che nessuno dei due aveva.
uint32_t Game::crossWorlds(uint32_t ia, uint32_t ib) {
  Body *a = body(ia), *b = body(ib); if (!a || !b || !a->w || !b->w) return 0;
  const World &x = *a->w, &y = *b->w; Genes g; const float k = x.life / std::max(.01f, x.life + y.life);
  float d = y.g.leaf - x.g.leaf; d -= std::round(d); if (std::fabs(d) < .10f) d = rng.f() < .5f ? .36f : -.36f;  // due mondi simili fanno un figlio diverso
  g.leaf = x.g.leaf + d * .5f + rng.f(-.08f, .08f); g.sea = (x.g.sea + y.g.sea) * .5f + rng.f(-.14f, .14f); g.pal = rng.f() < .5f ? x.g.pal : y.g.pal; g.glow = x.g.glow + rng.f(.2f, .8f);
  g.flora = x.g.flora == y.g.flora ? 1 + (int)((x.seed ^ y.seed) % 4u) : x.g.flora && y.g.flora ? 4 : std::max(x.g.flora, y.g.flora); g.ring = x.g.ring || y.g.ring || rng.f() < .25f;
  const float life = clampf(std::max(x.life, y.life) * .9f + .08f, .12f, .8f), temp = x.temp * k + y.temp * (1 - k);
  Body c; c.type = B_PLANET; c.p = mix(a->p, b->p, .5f); c.v = (a->v + b->v) * .3f; c.q = a->q; c.r = std::min(.056f, std::cbrt(a->r * a->r * a->r + b->r * b->r * b->r)); c.m = c.r * .8f;
  c.w = makeWorld(x.seed * 31u + y.seed * 17u + 5u, g, life); c.w->temp = temp; c.show = .3f;
  for (Body* o : {a, b}) { o->gone = true; for (Body& m : bodies()) if (m.parent == o->id) m.parent = 0; if (o->id == homeId) homeId = 0; }
  const V3 at = c.p; const uint32_t id = addBody(c);
  for (Body& m : bodies()) if (m.type == B_MOON && !m.parent && len(m.p - at) < .25f) { m.parent = id; m.orbR = c.r * 2.1f; }
  if (!homeId) { homeId = id; home = body(id)->w; }
  boom(at, hue(g.leaf + .33f), 130, .7f, 1.6f, .010f); boom(at, STAR, 60, 1.f, 1.f, .010f); draw.flash = std::max(draw.flash, .25f);
  for (int i = 0; i < 7; i++) audioEvent(SFX_MARIMBA, audioNote(2 + i * 2), .20f, pan(at)); audioEvent(SFX_BOOM, 80, .5f, pan(at));
  static const char* const FL[5] = {"PIANTE MAI VISTE", "FUNGHI ALTI COME ALBERI", "BOSCHI DI CRISTALLO", "ALBERI A SPIRALE", "OGNI PIANTA " E_GRAVE " DIVERSA"};
  say(body(id)->w->name.c_str(), FL[g.flora], 7, 90 + (int)(id % 9)); learned |= 1u << L_CROSS; save();
  return id;
}

void Game::supernova(size_t i) {
  Body& s = bodies()[i]; const V3 p = s.p; const bool pulsar = rng.f() < .4f;
  audioEvent(SFX_BIGBANG, 0, .8f, pan(p)); audioEvent(SFX_BOOM, 40, 1, pan(p)); draw.flash = .7f; trauma = 1;
  for (int k = 0; k < 400; k++) spark(p, rng.dir() * rng.f(.15f, 1.9f), mix(mix(s.col, STAR, rng.f()), VIOLET, rng.f() * rng.f()), rng.f(1.2f, 4.5f), rng.f(.006f, .022f));
  for (Body& b : bodies()) if (&b != &s && b.type != B_MOON) { const V3 o = b.p - p; b.v += norm(o) * (.05f / (.35f + len(o))); }
  for (Hand& h : hand) h.buzz(1, .4f);
  s.type = pulsar ? B_PULSAR : B_HOLE; s.r = pulsar ? .018f : .034f; s.m = pulsar ? 1.f : 1.3f; s.food = 0; s.t = 0;
  say("SUPERNOVA!", pulsar ? "RESTA UNA STELLA CHE PULSA" : "RESTA UN BUCO NERO", 6, 121);
}

void Game::stepGalaxy(float dt) {
  std::vector<Body>& B = bodies(); const size_t n = B.size();
  auto held = [&](uint32_t id) { for (const Hand& h : hand) if (h.active && h.held && h.body == id && (h.kind == K_BODY || h.kind == K_SPIN || h.kind == K_DUST)) return true; return false; };
  auto hand2 = [&](uint32_t x, uint32_t y) { for (const Vine& v : gals[cur].vines) if ((v.a == x && v.b == y) || (v.a == y && v.b == x)) return true; return false; };
  bool grip[80]; for (size_t i = 0; i < n && i < 80; i++) grip[i] = held(B[i].id);
  for (size_t i = 0; i < n && i < 80; i++) {
    Body& b = B[i];
    if (b.gone || b.birth || grip[i] || (b.type == B_MOON && b.parent)) continue;
    V3 a{};
    for (size_t k = 0; k < n; k++) { const Body& o = B[k]; if (k == i || o.gone || o.m <= 0) continue; const V3 d = o.p - b.p; const float r2 = dot(d, d) + SOFT * SOFT; a += d * (GM * o.m / (r2 * std::sqrt(r2))); }
    if (heavy(b)) {  // le stelle tornano piano verso il centro della scena, girandosi attorno senza toccarsi
      a = a * .35f + (galC - b.p) * .9f - b.v * .5f;
      for (size_t k = 0; k < n; k++) if (k != i && heavy(B[k]) && !B[k].gone) { const V3 e = b.p - B[k].p; const float l = len(e); if (l < .36f && l > 1e-4f) a += e * ((.36f - l) / l * 9.f) + cross(e, rot(frame, {0, 1, 0})) * .35f; }
    }
    else {
      const V3 h = b.p - head; const float d = len(h); if (d < .34f) a += norm(h) * ((.34f - d) * 14);  // mai in faccia
      const V3 o = b.p - galC; if (len(o) > 1.05f) a += norm(o) * (-(len(o) - 1.05f) * .5f);
      if (b.w && b.w->life > .1f) for (size_t k = 0; k < n; k++) {  // i mondi vivi si schivano: niente disastri per sbaglio
        const Body& q = B[k]; if (k == i || q.gone || (!q.w && !heavy(q))) continue; const V3 e = b.p - q.p; const float l = len(e), safe = heavy(q) ? q.r + b.r + .11f : q.r + b.r + (hand2(b.id, q.id) ? .045f : .13f); if (l < safe && l > 1e-4f) a += e * ((safe - l) / l * (heavy(q) ? 40.f : 9.f));
      }
    }
    b.v += a * dt;
    if (b.type == B_PLANET && b.w && b.orbA <= 0) {  // ogni mondo tiene la sua orbita: gli urti la scuotono, poi ci torna
      const Body* s = nullptr; float f = 0; for (size_t k = 0; k < n; k++) if (heavy(B[k]) && !B[k].gone) { const V3 e = B[k].p - b.p; const float q = B[k].m / (dot(e, e) + .01f); if (q > f) { f = q; s = &B[k]; } }
      if (s) {
        if (b.orbR <= 0) b.orbR = clampf(len(b.p - s->p), .20f, .95f);
        const V3 e = b.p - s->p, u = norm(e), up = rot(frame, norm({.10f, 1, .28f})), rel = b.v - s->v; const float d = std::max(.12f, len(e)), vc = std::sqrt(GM * s->m * d * d / std::pow(d * d + SOFT * SOFT, 1.5f));
        V3 t = flatten(rel, u); if (len(t) < .02f) t = cross(up, u);
        b.v += (u * (-(d - b.orbR) * 3.2f - dot(rel, u) * 1.4f) + up * (-dot(e, up) * 1.6f - dot(rel, up) * .8f) + (norm(t) * vc - flatten(rel, u)) * .7f) * dt;
      }
    }
    b.p += b.v * dt;
  }
}

// Ogni mondo ha la sua voce: il clima sceglie lo strumento, la vita quante note, l'orbita quanto acute.
void Game::sing(Body& b) {
  const World& w = *b.w; const float d = len(b.p - galC), t = w.temp; const int n = (int)clampf(13 - d * 15, 0, 13);
  const Sfx in1 = w.g.flora == 2 ? SFX_CHIME : t < -.35f ? SFX_CHIME : t < .20f ? SFX_PLUCK : t < .55f ? SFX_MARIMBA : SFX_WOOD;
  const float amp = .05f + .11f * w.life;
  audioEvent(in1, in1 == SFX_WOOD ? audioNote(n) * .75f : audioNote(n), in1 == SFX_CHIME ? amp * .8f : amp, pan(b.p)); notes++;
  if (w.life > .45f) audioEvent(in1, audioNote(std::max(0, n - 2)), amp * .5f, pan(b.p));
  if (w.giant > .8f) audioEvent(SFX_HUM, audioNote(n % 5) * .5f, .05f, pan(b.p));
  b.cool = std::max(b.cool, .35f);
}

void Game::updateGalaxy(float dt) {
  gal += ((level != WORLD ? 1.f : 0.f) - gal) * damp(3.4f, dt); if (gal < .003f && level == WORLD) gal = 0;
  std::vector<Body>& B = bodies();
  if (level == WORLD) { for (Body& b : B) if (b.w && b.id != homeId && gal > .02f) updateMini(*b.w, dt); return; }  // gli altri mondi aspettano, fermi e al sicuro
  const float T = dt * timeK;
  for (Body& b : B) {
    b.t += b.birth ? dt : 0; b.cool = std::max(0.f, b.cool - dt);
    if (!(twoBody && (hand[0].body == b.id))) b.show += (1 - b.show) * damp(b.show > 2 ? 2.6f : 3.4f, dt);
    if (b.orbA > 0) {  // appena tornato: scivola dalla mano alla sua orbita
      b.orbA -= dt; const Body* s = nullptr; for (const Body& k : B) if (heavy(k) && (!s || k.m > s->m)) s = &k;
      bool grab = false; for (const Hand& h : hand) grab |= h.held && h.body == b.id;
      if (!s || grab) b.orbA = 0;
      else { V3 o = flatten(b.p - s->p, rot(frame, norm({.10f, 1, .28f}))); if (len(o) < .02f) o = rot(frame, {.3f, 0, .1f}); const V3 goal = s->p + norm(o) * b.orbR; b.v = (goal - b.p) * 2.6f; b.p += b.v * dt; if (b.orbA <= 0 || len(goal - b.p) < .03f) { b.orbA = 0; b.v = {}; circularize(b, 1); } }
    }
  }
  if (level == GALAXY && !twoVoid && parade <= 0) { galAcc = std::min(.006f * 26, galAcc + T); while (galAcc > .006f) { stepGalaxy(.006f); galAcc -= .006f; } }

  for (size_t i = 0; i < B.size(); i++) {
    Body& b = B[i]; if (b.gone || b.birth) continue;
    bool grab = false; for (const Hand& h : hand) grab |= h.held && h.body == b.id;
    if (b.type == B_MOON && b.parent && !grab) {
      Body* p = body(b.parent); if (!p || p->gone) { b.parent = 0; circularize(b, 1); }
      else { b.ang += T * 1.5f; const V3 up = rot(frame, norm({.25f, 1, .1f})), x = perp(up), y = cross(up, x), g = p->p + (x * std::cos(b.ang) + y * std::sin(b.ang)) * b.orbR; b.p += (g - b.p) * damp(14, dt); }
    }
    if (!b.w && b.type == B_PLANET) { b.gone = true; continue; }
    if (b.w) {
      if (!grab) b.q = normq(axisAngle(rot(frame, {.12f, 1, 0}), T * .32f) * b.q);
      updateMini(*b.w, T); updateGiant(*b.w, T);
      // Orchestra: una nota ogni volta che passa un quarto di giro, ma solo quanti ne merita la sua vita.
      if (!grab && b.cool <= 0) { const V3 l = rot(conj(frame), b.p - galC); const float a = std::atan2(l.x, l.z) / (2 * PI) + .5f; const int parts = b.w->life < .05f ? 1 : b.w->life < .3f ? 2 : b.w->life < .55f ? 3 : 4, q0 = (int)(b.ang * parts), q1 = (int)(a * parts); if (q0 != q1 && level == GALAXY) sing(b); b.ang = a; }
      if (b.trail.empty() || len(b.trail.back() - b.p) > .016f) { b.trail.push_back(b.p); if (b.trail.size() > 26) b.trail.erase(b.trail.begin()); }
    }
    if (heavy(b)) for (size_t k = 0; k < B.size(); k++) {
      Body& o = B[k]; if (k == i || o.gone || o.birth) continue;
      if (len(o.p - b.p) > (b.r + o.r) * .95f) continue;
      if (heavy(o)) { if (i < k) { o.gone = true; b.food = 6; supernova(i); } continue; }
      if (o.w && o.w->life > .06f) { const V3 nn = norm(o.p - b.p); o.p = b.p + nn * (b.r + o.r) * 1.02f; o.v = nn * .5f + rng.dir() * .1f; if (o.cool <= 0) { o.cool = 1; audioEvent(SFX_BLUB, 300, .4f, pan(o.p)); } continue; }
      o.gone = true; b.food += o.type == B_DUST ? .1f : 1.f; boom(o.p, starColor(b), 50, .7f, 1.1f, .010f); audioEvent(SFX_BOOM, 110, .4f, pan(b.p));
      if (b.type == B_STAR && b.food >= 6) supernova(i);
      else if (b.type == B_HOLE && b.food >= 7) { audioEvent(SFX_BIGBANG, 0, .9f, 0); draw.flash = .8f; boom(b.p, STAR, 300, 2, 3, .018f); b.type = B_STAR; b.r = .05f; b.m = 1; b.food = 0; b.col = {.7f, .85f, 1}; say("BUCO BIANCO", "TUTTO QUELLO CHE ENTRA, PRIMA O POI ESCE", 7, 123); }
    }
    if (b.type == B_PLANET && !grab) for (size_t k = i + 1; k < B.size(); k++) {  // due mondi spogli che si urtano si fondono
      Body& o = B[k]; if (o.type != B_PLANET || o.gone || o.birth || !b.w || !o.w || len(o.p - b.p) > (b.r + o.r) * .9f) continue;
      const V3 nn = norm(o.p - b.p); const float push = (b.r + o.r) * .95f - len(o.p - b.p); o.p += nn * push * .5f; b.p += nn * -push * .5f; const float c = dot(o.v - b.v, nn); if (c < 0) { o.v += nn * -c; b.v += nn * c; }
      if (b.cool <= 0) { b.cool = .5f; audioEvent(SFX_POP, 260, .4f, pan(b.p)); }
    }
    if (!heavy(b) && len(b.p - galC) > 2.4f) { if (b.type == B_PLANET) { b.p = galC + norm(b.p - galC) * .7f; b.v = {}; circularize(b, 1); } else b.gone = true; }
  }
  updateVines(T); updateSeeds(dt);
  int planets = 0; for (const Body& b : B) planets += b.type == B_PLANET;
  if (planets > 16) { Body* m = nullptr; for (Body& b : B) if (b.type == B_PLANET && b.id != homeId && b.w && b.w->life < .02f && (!m || b.w->age > m->w->age)) m = &b; if (m) { m->gone = true; boom(m->p, ICE, 20, .3f, .8f, .01f); } }
  for (Body& b : B) if (b.gone && b.w) freeSlot(*b.w);
  B.erase(std::remove_if(B.begin(), B.end(), [](const Body& b) { return b.gone; }), B.end());
}

// ================================================================ semi e rampicanti

void Game::updateSeeds(float dt) {
  for (Body& b : bodies()) {
    if (!b.w || b.w->life < .42f || (b.w->seedT -= dt * std::min(timeK, 6.f)) > 0) continue;
    b.w->seedT = rng.f(14, 26); Body* to = nullptr; float best = .75f;
    for (Body& o : bodies()) if (o.w && o.id != b.id && !o.birth && o.w->life < .30f && lifeCap(localTemp(o.w->temp, 0, .05f)) > .25f && len(o.p - b.p) < best) { best = len(o.p - b.p); to = &o; }
    if (!to) continue;
    for (int i = 0; i < 4; i++) seeds.push_back({b.p + rng.dir() * b.r * 1.1f, norm(b.p - galC + rng.dir() * .1f) * .10f + rng.dir() * .06f, to->id, b.w->g, -.15f * i});
    audioEvent(SFX_CHIME, audioNote(12), .06f, pan(b.p));
  }
  for (Seed& s : seeds) {
    s.t += dt; Body* b = body(s.to); if (!b || !b->w) { s.t = 99; continue; }
    const V3 d = b->p - s.p; s.v += (norm(d) * (.12f + .22f * std::max(0.f, s.t)) - s.v) * damp(1.8f, dt); s.p += s.v * dt;
    if (rng.f() < dt * 30) spark(s.p, rng.dir() * .01f, hue(s.g.glow), .8f, .004f);
    if (len(d) < b->r * 1.15f) { sow(refOf(*b), norm(s.p - b->p), s.g, .45f); audioEvent(SFX_MARIMBA, audioNote(6 + rng.i(5)), .10f, pan(s.p)); s.t = 99; if (teachOnce(L_SOW)) say("I SEMI VIAGGIANO DA SOLI", "DAI MONDI VIVI AI VICINI", 6, 69); }
  }
  seeds.erase(std::remove_if(seeds.begin(), seeds.end(), [](const Seed& s) { return s.t > 14; }), seeds.end());
}

void Game::updateVines(float dt) {
  std::vector<Vine>& V = gals[cur].vines; std::vector<Body>& B = bodies();
  for (size_t i = 0; i < B.size(); i++) for (size_t k = i + 1; k < B.size(); k++) {
    Body &a = B[i], &b = B[k]; if (!a.w || !b.w || a.birth || b.birth || a.w->giant < .55f || b.w->life < .30f) { if (!(a.w && b.w && b.w->giant > .55f && a.w->life > .30f)) continue; }
    if (len(a.p - b.p) - a.r - b.r > .16f || V.size() > 5) continue;
    bool have = false; for (const Vine& v : V) have |= v.a == a.id || v.b == a.id || v.a == b.id || v.b == b.id; if (have) continue;  // ci si tiene per mano in due
    V.push_back({a.id, b.id, .01f}); a.orbR = b.orbR = (a.orbR + b.orbR) * .5f;  // stesso giro, uno accanto all'altro
    audioEvent(SFX_HUM, 220, .12f, pan(a.p)); if (teachOnce(L_VINE)) say("SI TENGONO PER MANO", "UN PONTE DI RAMI TRA DUE MONDI", 7, 72);
  }
  for (Vine& v : V) {
    Body *a = body(v.a), *b = body(v.b); if (!a || !b || !a->w || !b->w) { v.g = -1; continue; }
    v.g = std::min(1.f, v.g + dt / 6); const V3 d = b->p - a->p; const float l = len(d), rest = a->r + b->r + .07f;
    if (l > .46f) { v.g = -1; for (int i = 0; i < 24; i++) spark(mix(a->p, b->p, i / 24.f), rng.dir() * .1f, PINK, 1.6f, .006f, 1); audioEvent(SFX_POP, 200, .3f, pan(a->p)); continue; }
    if (v.g > .5f) { const V3 n = norm(d); const float h = std::min(dt, .05f), c = dot(b->v - a->v, n); const V3 f = n * ((l - rest) * 2.2f * h + c * .5f * damp(2.f, h)); a->v += f; b->v += f * -1.f; }  // un elastico morbido: smorza solo l'allontanarsi, non toglie giro all'orbita
    if (v.g >= 1) for (int s = 0; s < 2; s++) { World &x = s ? *a->w : *b->w, &y = s ? *b->w : *a->w; if (y.life > x.life + .04f) for (int k = 0; k < 6; k++) { MCell& c = x.c[rng.i(NM)]; if (c.h > 0 && c.life < y.life) { c.life += (y.life - c.life) * .25f * std::min(1.f, dt * 20); c.m = std::max(c.m, .4f); } } }
  }
  V.erase(std::remove_if(V.begin(), V.end(), [](const Vine& v) { return v.g < 0; }), V.end());
}

// ================================================================ disegno

// Stringendo tutta la galassia, quello che contiene si raccoglie tra i pugni: pianeti e disegni insieme.
GalView Game::galView() const {
  const V3 mid = twoVoid ? mix(hand[0].p, hand[1].p, .5f) : gals[cur].p;
  return {galC, galScale < .98f || uni > .01f ? mix(galC, mid, smooth(1, .4f, galScale)) : galC, galScale * (1 - .8f * uni)};
}

void Game::drawGalaxy() {
  if (gal < .01f) return;
  DrawList& d = draw; const float k = smooth(0, 1, gal) * (1 - smooth(0, .9f, uni));
  if (k < .02f) return;
  const GalView g = galView(); const float z = g.z; auto P = [&](V3 p) { return g.at(p); };
  for (const Body& b : bodies()) {
    if (b.id == homeId && level == WORLD) continue;
    const V3 p = P(b.p); const float r = b.r * b.show * k * z;
    if (b.type == B_STAR) {
      const V3 c = starColor(b); const float s = r * (1 + .09f * b.food) * (1 + .015f * std::sin(time * 5));
      d.world[M_BALL].push_back(makeInst(p, {s, 0, 0}, {0, s, 0}, {0, 0, s}, mix(c, {1, .8f, .4f}, .2f), 2.2f));
      point(p, s * 5.5f, c, .55f); point(p, s * 2.4f, mix(c, {1, 1, 1}, .3f), .5f);
      const V3 f = norm(head - p), t = perp(f), q = cross(f, t);
      for (int i = 0; i < 11; i++) { const float a = i * 2.4f + time * .15f, l = 1.4f + .4f * std::sin(time * 1.7f + i * 1.9f); const V3 e = t * std::cos(a) + q * std::sin(a); d.lines.push_back({p + e * (s * .95f), s * .17f, p + e * (s * l), s * .02f, c.x, c.y * .9f, c.z, .5f}); }
    } else if (b.type == B_HOLE) {
      const float s = r * (1 + .05f * b.food); d.world[M_BALL].push_back(makeInst(p, {s, 0, 0}, {0, s, 0}, {0, 0, s}, {0, 0, 0}, .001f));
      d.discs.push_back({p, s * 4.6f, rot(frame, norm({.16f, .94f, .34f})), D_VORTEX, {1.f, .62f, .26f}, 1, {.70f, .16f, .50f}, 0});
      const V3 f = norm(head - p); ring(p, f, s * 1.10f, s * .10f, {1, .86f, .62f}, .95f, 40); ring(p, f, s * 1.32f, s * .05f, {1, .5f, .24f}, .5f, 40);
    } else if (b.type == B_PULSAR) {
      d.world[M_BALL].push_back(makeInst(p, {r, 0, 0}, {0, r, 0}, {0, 0, r}, {.7f, .9f, 1.3f}, 2.2f)); const float pu = .6f + .4f * std::sin(time * 18); point(p, r * 9, ICE, .55f * pu);
      const V3 a = rot(axisAngle({0, 1, 0}, time * 3.2f), norm({.55f, .83f, 0})); for (float s : {-1.f, 1.f}) d.lines.push_back({p, r * .5f, p + a * (s * .62f), r * 3.2f, .5f, .8f, 1.f, .55f * pu});
    } else if (b.type == B_MOON || (b.birth && !b.w)) {
      const float s = std::max(r, .002f); if (b.type == B_MOON && b.food > 0) drawGreenMoon(p, s, b.food, b.col); else d.world[M_PUFF].push_back(makeInst(p, {s, 0, 0}, {0, s, 0}, {0, 0, s}, {.80f, .80f, .88f}, 0, .1f)); point(p, s * 2.6f, ICE, b.birth ? .7f : .14f);
    } else if (b.w) {
      if (b.birth && b.t > 5.2f) { d.world[M_BALL].push_back(makeInst(p, {r, 0, 0}, {0, r, 0}, {0, 0, r}, {1, .74f, .34f}, 2.2f)); point(p, r * 5, STAR, .8f); }
      else drawMini(b, p, r);
      if (b.trail.size() > 1 && k > .5f && !b.birth && b.show < 1.3f) { const V3 c = mix(ICE, hue(b.w->g.glow), .35f); for (size_t i = 0; i + 1 < b.trail.size(); i++) line(P(b.trail[i]), P(b.trail[i + 1]), .0014f, c, .38f * (float)i / b.trail.size() * k); line(P(b.trail.back()), p, .0014f, c, .38f * k); }
      bool near = false; for (const Hand& h : hand) near |= h.active && ((!h.held && h.hover == K_BODY && h.hidx < (int)bodies().size() && bodies()[h.hidx].id == b.id) || (h.held && h.body == b.id && h.kind == K_BODY && !twoBody));
      if (near && !b.birth) mark(F_CARD, true);
      if ((near || parade > 1) && !b.birth) { const V3 n = norm(head - p); ring(p, n, r * 1.28f + .003f, .0012f, WARM, .7f, 28); const float y = r * 1.4f + .020f; label(b.w->name, p + V3{0, -y, 0}, .012f, STAR, .95f); label(climateName(b.w->temp), p + V3{0, -y - .016f, 0}, .0080f, b.w->temp > .5f ? EMBER : b.w->temp < -.35f ? ICE : MINT, .9f); label("VITA " + std::to_string((int)(b.w->life * 100 + .5f)) + "  ALBERI " + std::to_string(b.w->sprouted), p + V3{0, -y - .030f, 0}, .0072f, WARM, .85f); const int mn = (int)(b.w->age / 60); label(mn < 1 ? "APPENA NATO" : "ETA' " + std::to_string(mn) + (mn == 1 ? " MINUTO" : " MINUTI"), p + V3{0, -y - .043f, 0}, .0066f, ICE, .8f); }
    }
  }
  for (const Seed& s : seeds) if (s.t > 0) { point(P(s.p), .011f, hue(s.g.glow), .9f); point(P(s.p), .004f, {1, 1, 1}, 1); }
  for (const Vine& v : gals[cur].vines) {
    const Body *a = nullptr, *b = nullptr; for (const Body& o : bodies()) { if (o.id == v.a) a = &o; if (o.id == v.b) b = &o; } if (!a || !b || k < .5f) continue;
    const V3 A = P(a->p), B2 = P(b->p), n = norm(B2 - A), t = perp(n), u = cross(n, t); const Palette pa = paletteOf(a->w->g), pb = paletteOf(b->w->g);
    for (int s = 0; s < 3; s++) {
      V3 q0; const int m = 14; for (int i = 0; i <= m; i++) {
        const float e = (float)i / m; if (e > v.g * 1.05f) break; const float an = s * 2.1f + e * 5.5f, w = std::sin(e * PI) * .016f; const V3 p = mix(A + n * (a->r * .9f), B2 - n * (b->r * .9f), e) + (t * std::cos(an) + u * std::sin(an)) * w + V3{0, -.02f * std::sin(e * PI), 0};
        if (i) { const V3 dd = p - q0, x = perp(norm(dd)); prop(M_STICK, q0, x * .0016f, dd, cross(x, norm(dd)) * .0016f, mix(pa.lush, pb.lush, e) * 1.3f); if ((i + s) % 2) { const float l = .0055f; prop(M_PUFF, p + V3{0, .002f, 0}, t * l, V3{0, l * .35f, 0}, u * l, mix(pa.grass, pb.grass, e) * 1.2f); } if ((i * 3 + s) % 7 == 0) { point(p, .006f, PINK, .8f); } }
        q0 = p;
      }
    }
  }
}

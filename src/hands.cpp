// PALMO - cosa fanno le mani. Una regola sola, ovunque:
//   le dita (pizzico, grilletto) toccano la vita: fanno girare un mondo, staccano un pizzico di bosco, creano;
//   la mano intera (pugno, impugnatura) porta: sposta i mondi, gira la manopola del tempo;
//   due mani allargano o schiacciano: si entra in un mondo, se ne esce, si stringe un'intera galassia.
#include "audio.h"
#include "font.h"
#include "game.h"
#include "game_util.h"

namespace {
inline float rayDist(const FrameInput& in, V3 c) { const V3 o = c - in.rayO; const float t = dot(o, in.rayD); return t < 0 ? 99.f : len(o - in.rayD * t); }
// Torsione di dq attorno a un asse (la manopola).
inline float twist(Q dq, V3 axis) { if (dq.w < 0) dq = {-dq.x, -dq.y, -dq.z, -dq.w}; return 2 * std::atan2(dot(V3{dq.x, dq.y, dq.z}, axis), dq.w); }
}  // namespace

Body* Game::body(uint32_t id) { if (id) for (Body& b : bodies()) if (b.id == id && !b.gone) return &b; return nullptr; }

WRef Game::worldNear(V3 p, float within) {
  if (level == WORLD) { if (home && len(p - planetPos) - R() < within) return homeRef(); return {}; }
  WRef r; float best = within;
  if (level == GALAXY) for (Body& b : bodies()) if (b.w && !b.gone && len(b.p - p) - b.r < best) { best = len(b.p - p) - b.r; r = refOf(b); }
  return r;
}

void Game::hover(Hand& h, int s) {
  float best = 1, sc;
  h.hover = K_NONE;
  if (introT >= 0) return;
  auto tryIt = [&](int k, int i) { if (reach(h, k, i, sc) && sc < best) { best = sc; h.hover = k; h.hidx = i; } };
  auto test = [&](V3 c, float r, int k, int i) { const float d = (in.flat ? rayDist(in, c) : len(h.p - c)) / r; if (d < best) { best = d; h.hover = k; h.hidx = i; if (in.flat) h.depth = std::max(.1f, dot(c - in.rayO, in.rayD)); } };
  if (level == WORLD && gal < .05f) {
    for (int i = 0; i < 4; i++) tryIt(K_METEOR, i);
    tryIt(K_SUN, 0); tryIt(K_MOON, 0);
    for (int i = 0; i < 3; i++) tryIt(K_CLOUD, i);
    tryIt(K_PLANET, 0);
    if (in.flat && h.hover != K_NONE) {
      const V3 c = h.hover == K_SUN ? toWorld(sunP) : h.hover == K_MOON ? toWorld(moonP) : h.hover == K_CLOUD ? toWorld(cloud[h.hidx].p) : h.hover == K_METEOR ? toWorld(meteor[h.hidx].p) : planetPos;
      h.depth = std::max(.1f, dot(c - in.rayO, in.rayD) - (h.hover == K_PLANET ? R() : 0));
    }
  } else if (level == GALAXY && gal > .6f) {
    for (int i = 0; i < (int)bodies().size(); i++) { const Body& b = bodies()[i]; if (b.type != B_DUST && !b.gone && !b.birth) test(b.p, b.r + (b.type == B_MOON ? .018f : .040f), K_BODY, i); }
  } else if (level == UNIVERSE) for (int i = 0; i < (int)gals.size(); i++) test(gals[i].p, .10f, K_GALAXY, i);
}

void Game::take(Hand& h, int s) {
  Hand& o = hand[1 - s];
  h.held = true; h.t = 0; h.start = h.p; h.q0 = h.q; h.far = 0; h.body = 0;
  h.whole = in.flat ? false : h.joints ? h.whole : in.hand[s].squeeze > in.hand[s].trigger;
  h.kind = h.hover; h.idx = h.hidx;
  const bool meant = in.flat || angleBetween(h.p - head, rot(headQ, {0, 0, -1})) < 1.05f;
  if (introT >= 0) { h.kind = K_NONE; return; }
  if (s == menuHand() && !in.flat && !h.whole && sprout > .45f && std::min(len(h.p - saplingTop()), len(h.p - hand[treeHand()].palm)) < .055f) { h.kind = K_SAPLING; h.far = sprout; h.g.leaf = sproutHue; sprout = 0; h.buzz(.6f, .06f); audioEvent(SFX_POP, 300, .4f, pan(h.p)); return; }
  if (drawing && h.whole) { const int k = starAt(h.p); h.kind = K_NONE; if (k >= 0) { h.kind = K_INK; h.idx = k; h.buzz(.5f, .05f); audioEvent(SFX_GRAB, 500, .2f, pan(h.p)); } return; }
  if (drawing) { h.kind = h.whole ? K_NONE : K_PEN; if (h.kind == K_PEN) { penOn = false; penNow = {}; } return; }
  if (h.kind == K_NONE) {
    if (gasOn && level == GALAXY && meant) { h.kind = K_GAS; gasN[s] = 0; gasC[s] = {}; }
    else if (h.whole && level != UNIVERSE && meant) {
      h.kind = K_TIME; dial = 0; dialA = 0;
      if (level == GALAXY && o.active && o.held && o.kind == K_TIME) { h.kind = o.kind = K_VOID; twoVoid = true; voidD = std::max(.08f, len(h.p - o.p)); voidA = std::atan2(hand[1].p.z - hand[0].p.z, hand[1].p.x - hand[0].p.x); voidTurn = 0; timeK = 1; }
    } else if (!h.whole && meant && level == GALAXY && gal > .7f && bodies().size() < 60 && !(o.held && o.kind == K_DUST) && (in.flat || !worldNear(h.p, .065f).w)) h.kind = K_DUST;  // non addosso a un mondo che c'e' gia'
    else if (!h.whole && meant && level == UNIVERSE && gals.size() < 7) h.kind = K_NEWGAL;
    if (h.kind == K_NONE) return;
  }
  h.buzz(.5f, .04f);
  switch (h.kind) {
    case K_PLANET:
      if (!h.whole) { h.kind = K_SPIN; h.body = 0; h.far = len(h.p - planetPos) - R(); }
      audioEvent(SFX_GRAB, 220, .22f, pan(h.p));
      h.offP = rot(conj(h.q), planetPos - h.p); h.offQ = conj(h.q) * pq; homing = 0;
      break;
    case K_SUN: case K_MOON: case K_CLOUD: {
      const V3 c = h.kind == K_SUN ? toWorld(sunP) : h.kind == K_MOON ? toWorld(moonP) : toWorld(cloud[h.idx].p);
      h.offP = rot(conj(h.q), c - h.p); h.offQ = conj(h.q) * pq; audioEvent(SFX_GRAB, h.kind == K_SUN ? 330.f : 440.f, .22f, pan(h.p)); break; }
    case K_METEOR: { Meteor& m = meteor[h.idx]; m.state = 2; m.t = 0; caught++; h.buzz(1, .16f); audioEvent(SFX_CHIME, audioNote(7), .5f, pan(h.p)); burst(m.p, STAR, 40, 1.6f, .9f, .05f); break; }
    case K_BODY: {
      Body& b = bodies()[h.idx]; h.body = b.id;
      const bool mate = o.active && o.held && o.body == b.id && (o.kind == K_BODY || o.kind == K_SPIN);
      if (!h.whole && !in.flat && !mate && b.w && b.w->life > .12f) { h.kind = K_SPIN; h.far = len(h.p - b.p) - b.r; }
      h.offP = rot(conj(h.q), b.p - h.p); h.offQ = conj(h.q) * b.q; b.trail.clear();
      audioEvent(SFX_GRAB, 260 + 5 / std::max(.01f, b.r), .25f, pan(h.p)); break; }
    case K_DUST: { Body b; b.type = B_DUST; b.birth = true; b.p = h.p; b.r = .002f; b.m = 0; h.body = addBody(b); break; }
    case K_GALAXY: h.offP = rot(conj(h.q), gals[h.idx].p - h.p); audioEvent(SFX_GRAB, 180, .3f, pan(h.p)); break;
    default: break;
  }
}

void Game::hold(Hand& h, int s, float dt) {
  h.t += dt;
  switch (h.kind) {
    case K_SPIN: {
      Body* b = body(h.body); const V3 C = h.body ? (b ? b->p : h.p) : planetPos; const float r = h.body ? (b ? b->r : .02f) : R();
      if (h.body && !b) { h.kind = K_NONE; break; }
      Q& q = h.body ? b->q : pq;
      if (in.flat) { const V3 ax = cross(norm(head - C), h.v * (dt / r)); const Q d = axisAngle(ax, len(ax)); q = normq(d * q); if (!h.body) planetAng = ax * (1 / std::max(dt, 1e-3f)); break; }
      const V3 p0 = h.p - h.v * dt - C, p1 = h.p - C;  // il dito trascina la superficie sotto di se'
      const Q d = fromTo(p0, p1); q = normq(d * q); if (!h.body && dt > 0) planetAng = mix(planetAng, V3{d.x, d.y, d.z} * (2 / dt), damp(14, dt));
      if (len(p1) - r > h.far + (h.body ? .022f : .026f)) {  // tirando via: resta tra le dita un pizzico di bosco
        World& w = h.body ? *b->w : *home; const V3 n = rot(conj(q), norm(p1)); float l = 0; int k = 0;
        for (int i = 0; i < NM; i++) if (dot(ico.v[i], n) > (h.body ? .86f : .965f)) { const float a = h.body ? w.c[i].life : cells[i].life; if (w.c[i].h > 0) { l += a; k++; } }
        if (k && l / k > .20f) { h.kind = K_TUFT; h.g = w.g; h.t = 0; h.far = 0; h.start = h.p; h.buzz(.9f, .08f); audioEvent(SFX_POP, 300, .5f, pan(h.p)); audioEvent(SFX_BLUB, 160, .4f, pan(h.p)); boom(h.p, MINT, 22, .25f, .8f, .006f); if (teachOnce(L_TUFT)) say("UN PIZZICO DI BOSCO", "POSALO SU UN ALTRO MONDO", 7, 61); }
        else { h.kind = K_NONE; if (h.body && teachOnce(L_FIST)) say("COL PUGNO SI PORTA", in.flat ? "" : "COL PIZZICO SI STACCA IL BOSCO", 6, 62); }
      }
      break; }
    case K_INK: { Constel& c = ink(); if (h.idx < (int)c.stars.size()) { c.stars[(size_t)h.idx] = rot(conj(frame), h.p - galC); if (len(h.p - h.start) > .03f) mark(F_INKMOVE); } else h.kind = K_NONE; break; }
    case K_TUFT: {
      // Passando sopra un mondo i semi cadono a poco a poco: si semina dove si passa.
      if (WRef r = worldNear(h.p, level == WORLD ? .125f : .060f); r.w && h.t > .35f && h.far < 16 && len(h.p - h.start) > (r.b ? .020f : .042f)) {
        h.start = h.p; h.far += 1; const V3 n = norm(h.p - r.C), k = rot(conj(r.q), n); h.buzz(.25f, .03f); audioEvent(SFX_POP, audioNote(6 + rng.i(6)), .12f, pan(h.p));
        if (!r.b) { sowSpot(k, .105f, .62f); for (int i = 0; i < 10; i++) spawn(toSys(h.p) + rng.dir() * .05f, n * -.5f + rng.dir() * .12f, mix(hue(h.g.glow), MINT, .5f), 1.6f, .016f, 1); draw.planetDirty = true; } else for (int i = 0; i < NM; i++) if (r.w->c[(size_t)i].h > 0 && len(ico.v[(size_t)i] - k) < .34f) { r.w->c[(size_t)i].life = std::max(r.w->c[(size_t)i].life, .34f); r.w->c[(size_t)i].m = std::max(r.w->c[(size_t)i].m, .45f); }
        if (h.far >= 4) mark(F_SPRINKLE);
      }
      if (rng.f() < dt * 9) spark(h.p, rng.dir() * .03f + V3{0, .02f, 0}, hue(h.g.glow), 1.2f, .004f); break; }
    case K_DUST: {
      Body* b = body(h.body); if (!b) { h.kind = K_NONE; break; }
      const float t = b->t; b->p = h.p; b->v = h.v;
      b->r = t < .25f ? .002f : t < .9f ? mixf(.006f, .011f, (t - .25f) / .65f) : t < 5.2f ? mixf(.024f, .046f, smooth(.9f, 4.f, t)) : .050f;
      if (t >= .55f && !b->w) { Genes g; g.pal = rng.i(4); g.leaf = rng.f() < .45f ? rng.f(-.5f, .5f) : rng.f(-.04f, .04f); g.sea = rng.f() < .3f ? rng.f(-.3f, .3f) : 0; g.glow = rng.f(); g.flora = rng.f() < .28f ? 1 + rng.i(3) : 0; g.ring = rng.f() < .22f; b->w = makeWorld(rng.next(), g, 0); b->q = axisAngle(rng.dir(), rng.f(0, 6)); }
      if (t > .9f && t - dt <= .9f) { h.buzz(.7f, .1f); popup(b->p + V3{0, .06f, 0}, "UN MONDO", MINT); audioEvent(SFX_CHIME, audioNote(6), .25f, pan(b->p)); }
      if (t > 5.2f && t - dt <= 5.2f) { b->col = {1.f, .70f, .30f}; h.buzz(1, .3f); popup(b->p + V3{0, .09f, 0}, "UNA STELLA!", STAR, .032f); boom(b->p, STAR, 90, .9f, 1.2f, .014f); for (int k = 0; k < 5; k++) audioEvent(SFX_CHIME, audioNote(5 + k * 2), .2f, pan(b->p)); }
      h.buzz(.05f + .20f * sat(t / 5.2f), .02f);
      if (t < 5.2f) for (int k = 0; k < 3; k++) if (rng.f() < dt * 70) { const V3 d = rng.dir(); spark(b->p + d * .12f, d * -.28f + cross(d, {0, 1, 0}) * .2f, mix(ICE, STAR, sat(t / 5)), .42f, .005f, 2); }
      if ((squeak -= dt) < 0) { squeak = .18f; audioEvent(SFX_POP, 200 + 90 * t, .05f, pan(b->p)); }
      break; }
    case K_BODY: {
      Body* b = body(h.body); if (!b) { h.kind = K_NONE; break; }
      if (twoBody) break;
      const Q nq = normq(h.q * h.offQ); b->v = h.v; b->p = h.p + rot(h.q, h.offP) * .5f + (b->p - h.p) * (.5f * std::exp(-dt * 12)); b->q = nq; h.offP = rot(conj(h.q), b->p - h.p); break; }
    case K_TIME: {  // la manopola: in senso orario accelera, all'indietro rallenta fino a fermarsi
      const float a = twist(normq(h.q * conj(h.q0)), h.fwd); dialA += (a - dialA) * damp(14, dt);
      const float x = dialA; const int was = (int)std::floor(dial * 8);
      dial = x > .18f ? std::min(1.f, (x - .18f) / 1.15f) : x < -.18f ? std::max(-1.f, (x + .18f) / .85f) : 0.f;
      timeK = dial >= 0 ? 1 + 23 * dial * dial : std::max(0.f, 1 + dial);
      if ((int)std::floor(dial * 8) != was) { h.buzz(.35f, .02f); audioEvent(SFX_WOOD, 700 + 500 * dial, .14f, pan(h.p)); }
      if (std::fabs(dial) > .3f && teachOnce(L_TIME)) say(dial > 0 ? "IL TEMPO CORRE" : "IL TEMPO RALLENTA", "FINCH" E_GRAVE " TIENI IL PUGNO CHIUSO", 5, 63);
      break; }
    case K_GALAXY: { if (h.idx < (int)gals.size() && !twoBody) { gals[h.idx].p = h.p + rot(h.q, h.offP); gals[h.idx].v = h.v; } break; }
    case K_NEWGAL: {
      if (rng.f() < dt * 160) { const V3 d = rng.dir(); spark(h.p + d * .16f, d * -.3f + cross(d, norm(V3{.2f, 1, .1f})) * .4f, hue(rng.f()), .5f, .006f, 2); }
      h.buzz(.05f + .2f * sat(h.t / 1.6f), .02f);
      if (h.t > 1.6f) { Galaxy g; g.id = nextId++; g.hue = rng.f(); g.p = h.p; gals.push_back(g); initGalaxy(gals.back(), true); h.kind = K_GALAXY; h.idx = (int)gals.size() - 1; h.offP = {}; h.buzz(1, .25f); popup(h.p + V3{0, .12f, 0}, gals.back().name, STAR, .034f); boom(h.p, VIOLET, 120, .8f, 1.6f, .012f); for (int k = 0; k < 6; k++) audioEvent(SFX_CHIME, audioNote(3 + k * 2), .16f, pan(h.p)); }
      break; }
    default: break;
  }
}

void Game::drop(Hand& h, int s) {
  switch (h.kind) {
    case K_METEOR: {
      Meteor& m = meteor[h.idx]; const V3 v = h.v * (1 / R());
      if (len(v) > 5.f && dot(v, m.p) > 0) { m.state = 3; m.v = v; m.t = 0; audioEvent(SFX_WHOOSH, 0, .6f, pan(h.p)); }
      else if (len(m.p) < 3.6f) {  // polvere di stelle: fertilizza e fa fiorire
        const V3 n = norm(m.p), k = rot(conj(pq), n);
        for (int i = 0; i < 150; i++) spawn(m.p + rng.dir() * rng.f(0, .22f), rng.dir() * .5f - n * .3f, mix(STAR, {1, .55f, .75f}, rng.f()), rng.f(1.6f, 3.2f), rng.f(.02f, .05f), 1);
        for (Cell& c : cells) { const float d = dot(c.n, k); if (c.h > 0 && d > .72f) { const float f = sat((d - .72f) * 5); c.m = std::max(c.m, .85f * f); c.life = std::max(c.life, std::min(.9f, c.life + .75f * f)); c.scorch *= 1 - f; } }
        for (Site& t : sites) if (dot(t.n, k) > .80f) t.blossom = true;
        for (int i = 0; i < 5; i++) audioEvent(SFX_CHIME, audioNote(5 + i * 2), .16f, pan(h.p));
        m.state = 0; draw.planetDirty = true; if (hintMeteor < 2) hintMeteor = 2;
      } else { burst(m.p, STAR, 60, 1.2f, 1.4f, .05f); m.state = 0; }
      break; }
    case K_SUN: sunV = h.v * (.35f / R()); break;
    case K_PLANET: if (!two) planetVel = h.v; break;
    case K_TUFT: {
      WRef r = worldNear(h.p, level == WORLD ? .055f : .060f); bool moon = false;
      if (level == GALAXY) { for (Body& b : bodies()) if (!moon && b.type == B_MOON && !b.birth && len(h.p - b.p) < b.r + .026f) { moon = true; b.food = std::max(b.food, .02f); b.col = paletteOf(h.g).lush; } }
      else if (level == WORLD && len(h.p - toWorld(moonP)) < R() * .13f + .035f) { moon = true; home->moonGreen = std::max(home->moonGreen, .02f); home->moonCol = paletteOf(h.g).lush; }
      if (moon) { h.buzz(.8f, .1f); popup(h.p + V3{0, .06f, 0}, "LA LUNA FIORISCE", MINT); for (int k = 0; k < 5; k++) audioEvent(SFX_CHIME, audioNote(7 + k), .12f, pan(h.p)); boom(h.p, MINT, 26, .2f, 1.2f, .005f); mark(F_MOONWOOD); }
      else if (r.w) {
        const V3 n = norm(h.p - r.C); sow(r, n, h.g, r.b ? .85f : .42f); h.buzz(.8f, .1f);
        for (int k = 0; k < 4; k++) audioEvent(SFX_MARIMBA, audioNote(5 + k * 2), .20f, pan(h.p));
        const float t = localTemp(r.w->temp, rot(conj(r.q), n).y, .08f), cap = lifeCap(t);
        popup(h.p + V3{0, .06f, 0}, cap > .35f ? "ATTECCHISCE" : t > 0 ? "TROPPO CALDO" : "TROPPO FREDDO", cap > .35f ? MINT : t > 0 ? EMBER : ICE);
        if (cap <= .35f && teachOnce(L_CLIMATE)) say("OGNI MONDO HA IL SUO CLIMA", level == WORLD ? "ALLONTANA O AVVICINA IL SOLE" : "SPOSTALO PI" U_GRAVE " VICINO O PI" U_GRAVE " LONTANO DALLA STELLA", 8, 64);
      } else {  // lasciato nel vuoto: i semi se ne vanno col vento, verso il mondo piu' vicino
        boom(h.p, MINT, 26, .2f, 1.2f, .006f); audioEvent(SFX_WHOOSH, 0, .2f, pan(h.p));
        if (level == GALAXY) if (WRef k = worldNear(h.p, 9); k.w && k.b) for (int i = 0; i < 3; i++) seeds.push_back({h.p, h.v * .4f + rng.dir() * .12f, k.b->id, h.g, 0});
      }
      break; }
    case K_BODY: {
      Body* b = body(h.body); if (!b) break;
      const Hand& o = hand[1 - s]; if (o.held && o.body == h.body) break;  // l'altra mano lo tiene ancora
      b->v = h.v * .6f; b->trail.clear();
      if (b->type == B_PLANET) circularize(*b, .55f);
      if (b->type == B_MOON) { b->parent = 0; for (Body& k : bodies()) if (k.type == B_PLANET && len(k.p - b->p) < .17f + k.r && (!b->parent || len(k.p - b->p) < b->orbR)) { b->parent = k.id; b->orbR = clampf(len(k.p - b->p), k.r * 1.7f, .13f); } if (!b->parent) circularize(*b, .55f); }
      if (len(h.v) > .5f) audioEvent(SFX_WHOOSH, 0, .35f, pan(b->p));
      break; }
    case K_DUST: {
      Body* b = body(h.body); if (!b) break;
      b->birth = false; b->v = h.v * .6f; h.buzz(.7f, .06f);
      if (b->t < .25f) { b->gone = true; break; }
      if (b->w && (b->t < .9f || b->t > 5.2f)) freeSlot(*b->w);
      if (b->t < .9f) {  // appena un sassolino: vicino a un mondo diventa la sua luna
        b->w.reset(); b->type = B_MOON; b->r = std::max(b->r, .0065f); b->m = 0;
        for (Body& k : bodies()) if (k.type == B_PLANET && len(k.p - b->p) < .17f + k.r && (!b->parent || len(k.p - b->p) < b->orbR)) { b->parent = k.id; b->orbR = clampf(len(k.p - b->p), k.r * 1.7f, .13f); }
        if (b->parent) { popup(b->p + V3{0, .05f, 0}, "UNA LUNA", ICE); if (teachOnce(L_MOON)) say("LA LUNA MUOVE IL MARE", "E DI NOTTE APRE FIORI CHE NON SI VEDONO MAI", 7, 65); } else circularize(*b, .8f);
      } else if (b->t > 5.2f) { b->type = B_STAR; b->w.reset(); b->m = 1; }
      else { b->type = B_PLANET; b->m = b->r * .8f; circularize(*b, .55f); if (teachOnce(L_DUST)) say(("ECCO " + b->w->name).c_str(), "FALLO CRESCERE: PIOGGIA, SEMI, TEMPO", 7, 66); }
      audioEvent(SFX_CHIME, audioNote(12 - (int)(b->r * 250)), .16f, pan(b->p));
      break; }
    case K_GAS: {
      if (gasN[s] < 40) { boom(h.p, gasN[s] > 0 ? gasC[s] * (1 / gasN[s]) : ICE, 20, .3f, .8f, .008f); break; }
      int stars = 0; for (const Body& k : bodies()) stars += k.type == B_STAR || k.type == B_HOLE || k.type == B_PULSAR; if (stars >= 4) { popup(h.p, "TROPPE STELLE", EMBER); break; }
      Body b; b.type = B_STAR; b.p = h.p; b.v = h.v * .3f; V3 c = gasC[s] * (1 / gasN[s]); const float hi = std::max(c.x, std::max(c.y, c.z)), lo = std::min(c.x, std::min(c.y, c.z)); c = (c - V3{lo, lo, lo} * .55f) * (1 / std::max(.05f, hi - lo * .55f)); b.col = c; b.r = .030f + .026f * sat((gasN[s] - 40) / 170); b.m = .5f + b.r * 9; addBody(b);
      boom(h.p, c, 140, 1.1f, 1.8f, .013f); draw.flash = std::max(draw.flash, .35f); h.buzz(1, .3f); popup(h.p + V3{0, .10f, 0}, "UNA STELLA!", c, .034f); for (int k = 0; k < 6; k++) audioEvent(SFX_CHIME, audioNote(4 + k * 2), .2f, pan(h.p)); audioEvent(SFX_BOOM, 60, .6f, pan(h.p)); learned |= 1u << L_STAR; gasN[s] = 0;
      break; }
    case K_SAPLING: { WRef r = worldNear(h.p, level == WORLD ? .050f : .045f); if (!r.w || !plantTree(r, norm(h.p - r.C), h.far, h.g.leaf)) { boom(h.p, MINT, 24, .2f, 1.2f, .006f); audioEvent(SFX_WHOOSH, 0, .2f, pan(h.p)); } else h.buzz(1, .12f); break; }
    case K_INK: save(); break;
    case K_SPIN: if (in.flat && h.t < .28f && len(h.p - h.start) < .02f && !h.body && level == WORLD) tapAt(rot(conj(pq), norm(h.start - planetPos)), s); break;
    case K_PEN: learned |= 1u << L_DRAW; break;  // l'ultima stella la posa updatePen()
    case K_TIME: timeK = 1; dial = dialA = 0; audioEvent(SFX_WOOD, 500, .2f, pan(h.p)); break;
    case K_GALAXY: if (in.flat && h.t < .35f && h.idx < (int)gals.size()) { enterGalaxy(h.idx); } break;
    default: break;
  }
  h.held = false; h.kind = K_NONE; h.body = 0;
}

// Due mani sulla stessa cosa.
void Game::twoHands(float dt) {
  Hand &a = hand[0], &b = hand[1];
  auto on = [](const Hand& h, int k1, int k2) { return h.active && h.held && (h.kind == k1 || h.kind == k2); };
  const float d = std::max(.03f, len(b.p - a.p)); const V3 mid = mix(a.p, b.p, .5f);

  // --- il mondo in mano: si ingrandisce, oppure si schiaccia e torna nella galassia ---
  if (level == WORLD && on(a, K_PLANET, K_SPIN) && on(b, K_PLANET, K_SPIN) && a.body == 0 && b.body == 0) {
    const V3 dir = b.p - a.p;
    if (!two) { two = true; twoDist = std::max(.06f, d); twoScale = scale; twoDir = dir; twoMid = mid; twoPos = planetPos; twoQ = pq; crush = 0; a.kind = b.kind = K_PLANET; }
    const float want = twoScale * d / twoDist;
    scale = clampf(want, .55f, 2.6f); pq = normq(fromTo(twoDir, dir) * twoQ); planetPos = mid + (twoPos - twoMid) * (scale / twoScale); planetVel = planetAng = {};
    if (want < .62f && worldTime > 1) {
      crush += dt; a.buzz(sat(.2f + crush), .03f); b.buzz(sat(.2f + crush), .03f); trauma = std::max(trauma, crush * .3f);
      if (crush > .7f) { crush = 0; two = false; leaveWorld(); a.held = b.held = true; a.kind = b.kind = K_NONE; }
    } else crush = 0;
    return;
  }
  if (two) {  // la mano rimasta riprende la presa da dove si trova
    two = false; crush = 0;
    for (Hand* h : {&a, &b}) if (h->held && h->kind == K_PLANET) { h->offP = rot(conj(h->q), planetPos - h->p); h->offQ = conj(h->q) * pq; }
  }

  // --- un mondo piccolo: allargandolo ci si entra ---
  const bool body2 = level == GALAXY && on(a, K_BODY, K_SPIN) && on(b, K_BODY, K_SPIN) && a.body && a.body == b.body;
  if (body2) {
    Body* k = body(a.body);
    if (k && k->w) {
      if (!twoBody) { twoBody = true; bodyD = std::max(.05f, d); a.kind = b.kind = K_BODY; }
      k->p = mix(k->p, mid, damp(18, dt)); k->v = {}; const float z = d / bodyD; k->show = clampf(z, .6f, 6.f);
      a.buzz(.10f * std::min(z, 4.f), .02f); b.buzz(.10f * std::min(z, 4.f), .02f);
      if (z > 1.9f && d > .15f) { twoBody = false; enterWorld(a.body, true); }
    }
    return;
  }
  // --- una galassia tra le mani: allargandola ci si entra ---
  if (level == UNIVERSE && on(a, K_GALAXY, K_GALAXY) && on(b, K_GALAXY, K_GALAXY) && a.idx == b.idx) {
    if (!twoBody) { twoBody = true; bodyD = std::max(.05f, d); }
    Galaxy& g = gals[a.idx]; g.p = mix(g.p, mid, damp(18, dt)); g.show = clampf(d / bodyD, .5f, 4.f);
    if (d / bodyD > 1.8f && d > .20f) { twoBody = false; const int i = a.idx; for (Hand* h : {&a, &b}) h->kind = K_NONE; enterGalaxy(i); }
    return;
  }
  if (twoBody) { twoBody = false; for (Hand* h : {&a, &b}) if (h->held && h->kind == K_BODY) if (Body* k = body(h->body)) { h->offP = rot(conj(h->q), k->p - h->p); h->offQ = conj(h->q) * k->q; } }

  // --- due pugni nel vuoto: si stringe tutta la galassia ---
  if (twoVoid) {
    if (!on(a, K_VOID, K_VOID) || !on(b, K_VOID, K_VOID)) { twoVoid = false; for (Hand* h : {&a, &b}) if (h->kind == K_VOID) h->kind = K_NONE; }
    else {
      const float an = std::atan2(b.p.z - a.p.z, b.p.x - a.p.x); float da = an - voidA; if (da > PI) da -= 2 * PI; if (da < -PI) da += 2 * PI; voidA = an; if (std::fabs(da) < .5f && d > .10f) { turnGalaxy(-da); if ((voidTurn += std::fabs(da)) > .5f) mark(F_TURNGAL); }  // come un volante
      const float z = clampf(d / voidD, .15f, 1.25f); galScale += (z - galScale) * damp(14, dt); a.buzz(.25f * (1 - z) + .03f, .02f); b.buzz(.25f * (1 - z) + .03f, .02f); if (galScale < .42f) { twoVoid = false; for (Hand* h : {&a, &b}) h->kind = K_NONE; gals[cur].p = mid; leaveGalaxy(); } }
  } else if (level == GALAXY) galScale += (1 - galScale) * damp(6, dt);

  // --- un mondo per mano, premuti piano uno contro l'altro: si incrociano ---
  if (level == GALAXY && on(a, K_BODY, K_BODY) && on(b, K_BODY, K_BODY) && a.body != b.body) {
    Body *x = body(a.body), *y = body(b.body);
    if (x && y && x->w && y->w && len(x->p - y->p) < (x->r + y->r) * 1.18f + .008f) {
      crossT += dt; a.buzz(.25f + .5f * crossT, .03f); b.buzz(.25f + .5f * crossT, .03f); const V3 m = mix(x->p, y->p, .5f);
      for (int k = 0; k < 4; k++) if (rng.f() < dt * 90) spark(m + rng.dir() * .02f, rng.dir() * .12f, k & 1 ? hue(x->w->g.glow) : hue(y->w->g.glow), .8f, .006f);
      if ((squeak -= dt) < 0) { squeak = .16f; audioEvent(SFX_MARIMBA, audioNote((int)(crossT * 9)), .16f, pan(m)); }
      if (crossT > 1.2f) { crossT = 0; const uint32_t id = crossWorlds(a.body, b.body); a.kind = K_NONE; b.body = id; if (Body* z = body(id)) { b.offP = rot(conj(b.q), z->p - b.p); b.offQ = conj(b.q) * z->q; } a.buzz(1, .3f); b.buzz(1, .3f); }
    } else crossT = 0;
  } else crossT = 0;
}

void Game::planetPhysics(float dt) {
  if (level != WORLD || two || introT >= 0) return;
  Hand* h = nullptr; for (Hand& k : hand) if (k.active && k.held && k.kind == K_PLANET) h = &k;
  bool spin = false; for (Hand& k : hand) spin |= k.active && k.held && k.kind == K_SPIN && !k.body;
  if (h) {
    const Q nq = normq(h->q * h->offQ); Q dq = nq * conj(pq); if (dq.w < 0) dq = {-dq.x, -dq.y, -dq.z, -dq.w};
    if (dt > 0) planetAng = mix(planetAng, V3{dq.x, dq.y, dq.z} * (2 / dt), damp(14, dt));
    pq = nq; planetPos = h->p + rot(h->q, h->offP); planetVel = {}; homing = 0;
    return;
  }
  if (!spin) {
    const float w = len(planetAng); if (w > 12) planetAng = planetAng * (12 / w);
    planetAng = planetAng * std::exp(-dt * .55f); if (w > 1e-4f) pq = normq(axisAngle(planetAng, w * dt) * pq);
    pq = normq(axisAngle({.12f, 1, 0}, dt * .055f * std::min(timeK, 14.f)) * pq);  // un giorno dura circa due minuti
  }
  planetPos += planetVel * dt; planetVel = planetVel * std::exp(-dt * 2.2f);
  if (homing > 0) { homing -= dt; planetPos += (calmPos - planetPos) * damp(3.2f, dt); }
  const V3 o = planetPos - head; const float d = len(o);  // non deve mai scappare fuori portata
  if (d > .85f) planetPos += o * ((.85f - d) / d * damp(1.5f, dt));
  if (d < .26f) planetPos += norm(o) * ((.26f - d) * damp(3, dt));
}

void Game::updateGrab(float dt) {
  for (int s = 0; s < 2; s++) {
    Hand& h = hand[s];
    if (!h.active) { if (h.held) drop(h, s); continue; }
    if (!h.held) hover(h, s);
    // Isteresi: si afferra sopra .7, si lascia sotto .4
    // Chiudendo il pugno pollice e indice si toccano per primi: se un attimo dopo la mano e' tutta chiusa, era un pugno.
    if (h.held && h.joints && h.fist && !h.whole && h.t < .22f && (h.kind == K_SPIN || h.kind == K_DUST || h.kind == K_NONE)) { if (h.kind == K_DUST) if (Body* b = body(h.body)) b->gone = true; h.held = false; h.kind = K_NONE; h.whole = true; hover(h, s); }
    if (!h.held && h.grab > .7f && pressT <= 0) take(h, s);
    else if (h.held && h.grab < .4f) drop(h, s);
    if (h.held) hold(h, s, dt);
  }
  twoHands(dt);
  planetPhysics(dt);
  if (in.flat && in.wheel != 0) {  // rotella: su e giu' tra i livelli
    const Hand& h = hand[1];
    if (level == WORLD) { scale = clampf(scale * std::pow(1.10f, in.wheel), .45f, 2.2f); if (scale <= .5f) { scale = 1; leaveWorld(); } }
    else if (level == GALAXY && gal > .8f) { if (in.wheel > 0 && h.hover == K_BODY && bodies()[h.hidx].w) enterWorld(bodies()[h.hidx].id, false); else if (in.wheel < 0 && (galScale -= .22f) < .45f) { gals[cur].p = seatPos({0, -.12f, -.8f}); leaveGalaxy(); } }
    else if (level == UNIVERSE && uni > .8f && in.wheel > 0 && h.hover == K_GALAXY) enterGalaxy(h.hidx);
  }
}

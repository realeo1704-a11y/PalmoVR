#include "game.h"

#include <cstdio>
#include <cstring>

#include "audio.h"
#include "font.h"

namespace {

const V3 WARM{1.f, .78f, .42f}, ICE{.55f, .80f, 1.f}, STAR{1.f, .92f, .70f}, RAINC{.50f, .72f, 1.f}, EMBER{1.f, .42f, .12f};

Palette palette(int id) {
  switch (id % 4) {
    case 1: return {lin(.80f, .56f, .50f), lin(.52f, .38f, .44f), lin(.96f, .66f, .66f), lin(.76f, .30f, .48f), lin(.13f, .18f, .46f), lin(.42f, .62f, .88f), lin(.90f, .58f, .86f)};
    case 2: return {lin(.80f, .68f, .46f), lin(.54f, .42f, .36f), lin(.93f, .76f, .28f), lin(.82f, .38f, .14f), lin(.03f, .30f, .36f), lin(.22f, .76f, .64f), lin(1.f, .72f, .44f)};
    case 3: return {lin(.62f, .60f, .70f), lin(.40f, .38f, .52f), lin(.46f, .86f, .72f), lin(.12f, .48f, .54f), lin(.20f, .14f, .42f), lin(.52f, .44f, .84f), lin(.52f, .95f, .86f)};
    default: return {lin(.76f, .56f, .42f), lin(.50f, .43f, .42f), lin(.55f, .76f, .32f), lin(.16f, .48f, .27f), lin(.03f, .20f, .42f), lin(.18f, .64f, .70f), lin(.40f, .66f, 1.f)};
  }
}

float hash3(int x, int y, int z, uint32_t s) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u + s * 3266489917u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.f;
}
float vnoise(V3 p, uint32_t s) {
  int x = (int)std::floor(p.x), y = (int)std::floor(p.y), z = (int)std::floor(p.z);
  V3 f{p.x - x, p.y - y, p.z - z};
  f = {f.x * f.x * (3 - 2 * f.x), f.y * f.y * (3 - 2 * f.y), f.z * f.z * (3 - 2 * f.z)};
  auto h = [&](int a, int b, int c) { return hash3(x + a, y + b, z + c, s); };
  return mixf(mixf(mixf(h(0, 0, 0), h(1, 0, 0), f.x), mixf(h(0, 1, 0), h(1, 1, 0), f.x), f.y),
              mixf(mixf(h(0, 0, 1), h(1, 0, 1), f.x), mixf(h(0, 1, 1), h(1, 1, 1), f.x), f.y), f.z);
}
float fbm(V3 p, uint32_t s, int oct) {
  float a = .5f, r = 0;
  for (int i = 0; i < oct; i++) { r += a * vnoise(p, s + i * 101u); p = p * 2.03f + V3{3.1f, 7.7f, 1.9f}; a *= .5f; }
  return r;
}

// Mano sintetica a partire dalla posa "grip": le dita si chiudono con grilletto e impugnatura.
void synthHand(int side, V3 pos, Q q, float trig, float sqz, V3* j) {
  const V3 air{side ? -1.f : 1.f, 0, 0}, f{0, -1, 0}, t{0, 0, -1};  // aria davanti al palmo, dita, lato pollice
  auto W = [&](V3 l) { return pos + rot(q, l); };
  V3 base = air * -.022f;
  j[J_PALM] = W(base);
  j[J_WRIST] = W(base - f * .070f);
  const int root[4] = {J_INDEX, J_MIDDLE, J_RING, J_LITTLE};
  const float sc[4] = {.95f, 1.05f, .98f, .80f};
  for (int i = 0; i < 4; i++) {
    float z = .030f - .020f * i, curl = i == 0 ? std::max(trig, sqz * .35f) : sqz;
    V3 p = base + f * (i == 1 ? .030f : i == 3 ? .020f : .026f) + t * z;
    j[root[i]] = W(base - f * .040f + t * (z * .5f));
    j[root[i] + 1] = W(p);
    const float L[3] = {.042f, .027f, .021f};
    float a = 0;
    for (int k = 0; k < 3; k++) {
      a += .20f + curl * (k == 0 ? .95f : 1.15f);
      p += (f * std::cos(a) + air * std::sin(a) + t * (z * .8f * (1 - curl))) * (L[k] * sc[i]);
      j[root[i] + 2 + k] = W(p);
    }
  }
  float c = std::max(trig, sqz);
  V3 p = base - f * .030f + t * .026f;
  j[J_THUMB] = W(p);
  p += norm(t * .75f + f * .55f + air * .30f) * .038f; j[J_THUMB + 1] = W(p);
  p += norm(t * mixf(.55f, .15f, c) + f * .75f + air * mixf(.25f, .75f, c)) * .030f; j[J_THUMB + 2] = W(p);
  p += norm(t * mixf(.40f, .0f, c) + f * .75f + air * mixf(.25f, .90f, c)) * .024f; j[J_THUMB + 3] = W(p);
}

}  // namespace

// ================================================================ mondo

int Game::nearest(V3 n, int start) const {
  int c = start;
  float best = dot(cells[c].n, n);
  for (;;) {
    int b = c;
    for (int k = 0; k < 6; k++) {
      int i = nb[c * 6 + k];
      if (i < 0) continue;
      float d = dot(cells[i].n, n);
      if (d > best) { best = d; b = i; }
    }
    if (b == c) return c;
    c = b;
  }
}

void Game::init(const char* saveFile) {
  if (saveFile) path = saveFile;
  ico = makeIco(PLANET_SUB);
  cells.resize(NV);
  nb.assign(NV * 6, -1);
  auto link = [&](uint32_t a, uint32_t b) {
    int* s = &nb[a * 6];
    for (int i = 0; i < 6; i++) { if (s[i] == (int)b) return; if (s[i] < 0) { s[i] = (int)b; return; } }
  };
  for (size_t i = 0; i < ico.idx.size(); i += 3)
    for (int k = 0; k < 3; k++) { uint32_t a = ico.idx[i + k], b = ico.idx[i + (k + 1) % 3]; link(a, b); link(b, a); }
  dyn.assign(NV * 4, 0);
  geo.assign(NV * 4, 0);
  parts.reserve(4096);
  if (!load()) newWorld(20261227u, 0);
}

void Game::newWorld(uint32_t sd, int pal) {
  seed = sd; palId = pal;
  rng = Rng(seed);
  // Quote: continenti morbidi piu' creste; il livello del mare e' un percentile, cosi' ogni mondo ha abbastanza terra.
  V3 off = rng.dir() * 40.f;
  std::vector<float> hs(NV);
  for (int i = 0; i < NV; i++) {
    V3 n = ico.v[i];
    float c = fbm(n * 1.7f + off, seed, 5);
    float r = 1 - std::fabs(2 * fbm(n * 3.1f + off * .7f, seed + 9, 4) - 1);
    hs[i] = c + .22f * r * r * smooth(.42f, .60f, c);
  }
  std::vector<float> so = hs;
  std::sort(so.begin(), so.end());
  float sea = so[(size_t)(NV * .54f)], hi = so[(size_t)(NV * .999f)], lo = so[(size_t)(NV * .01f)];
  landCells = 0;
  for (int i = 0; i < NV; i++) {
    Cell c;
    c.n = ico.v[i];
    c.h = hs[i] >= sea ? std::max(.002f, std::min(1.f, (hs[i] - sea) / (hi - sea))) : -std::max(.002f, std::min(1.f, (sea - hs[i]) / (sea - lo)));
    if (c.h > 0) landCells++;
    cells[i] = c;
    geo[i * 4] = c.n.x; geo[i * 4 + 1] = c.n.y; geo[i * 4 + 2] = c.n.z; geo[i * 4 + 3] = c.h;
  }
  // Posti in cui potra' crescere un albero.
  sites.clear();
  for (int i = 0; i < NV; i++) {
    const Cell& c = cells[i];
    if (c.h < .02f || c.h > .58f || rng.f() > .36f) continue;
    V3 t = perp(c.n), b = cross(c.n, t);
    Site s{};
    s.cell = i;
    s.n = norm(c.n + t * rng.f(-.014f, .014f) + b * rng.f(-.014f, .014f));
    s.r = 1 + terrainDisp(c.h) - .003f;
    float lat = std::fabs(c.n.y), grove = vnoise(c.n * 5.f + off, seed + 77);
    s.type = (c.h < .06f && lat < .45f && grove > .4f) ? M_PALM : (c.h > .26f || lat > .62f || grove > .58f) ? M_CONIFER : M_ROUND;
    s.thr = rng.f(.42f, .80f); s.rot = rng.f(0, 2 * PI); s.size = rng.f(.75f, 1.25f);
    s.tint = mix({.80f, .85f, .72f}, {1.25f, 1.15f, 1.f}, rng.f());
    sites.push_back(s);
  }
  villages.clear(); boats.clear(); balloons.clear(); parts.clear();
  for (Meteor& m : meteor) m = Meteor{};
  for (Whale& w : whale) { w = Whale{}; w.wait = 3; }
  const V3 cp[3] = {{1.35f, .95f, .75f}, {-.35f, 1.62f, .55f}, {-1.55f, -.35f, .95f}};
  for (int i = 0; i < 3; i++) { cloud[i] = Cloud{}; cloud[i].p = rot(frame, cp[i]); cloud[i].phase = i * 2.1f; }
  sunP = rot(frame, V3{-2.05f, 1.25f, 1.05f}); sunV = {};
  moonP = rot(frame, V3{2.6f, .3f, -1.2f});
  pq = normq(frame * axisAngle({1, 0, .35f}, .38f));
  planetAng = {};
  scale = 1; if (bangT < 0) viewScale = 1;
  lifeAvg = watered = worldTime = 0;
  trees = caught = impacts = 0;
  complete = false; rocketPhase = 0; rocketVillage = -1;
  villageT = 6; meteorT = 14; balloonT = 8; milestones = 0; tutorial = 0; tutorialT = 0; hintMeteor = 0;
  msg = Message{};
  draw.pal = palette(palId);
  draw.geo = geo.data(); draw.geoDirty = true;
  draw.dyn = dyn.data(); draw.dynDirty = true; draw.planetDirty = true;
}

void Game::rainAt(V3 n, float amount, float radius) {
  float c = std::cos(radius);
  for (Cell& k : cells) {
    float d = dot(k.n, n);
    if (d < c) continue;
    float f = sat((d - c) / (1 - c) * 2.2f);
    if (k.h > 0) { k.m = std::min(1.f, k.m + amount * f); watered += amount * f / landCells; }
    k.scorch = std::max(0.f, k.scorch - amount * f * .8f);
  }
}

void Game::impact(V3 n) {
  impacts++;
  for (Cell& k : cells) {
    float d = std::acos(clampf(dot(k.n, n), -1, 1));
    if (d > .62f) continue;
    float f = 1 - smooth(.18f, .62f, d);
    k.life *= 1 - f;
    if (k.h > 0) { k.scorch = std::max(k.scorch, f); k.m *= 1 - f * .8f; }
  }
  for (Village& v : villages) {
    size_t before = v.houses.size();
    v.houses.erase(std::remove_if(v.houses.begin(), v.houses.end(), [&](const House& h) { return dot(h.n, n) > std::cos(.24f); }), v.houses.end());
    if (v.houses.size() != before) { v.timer = 9; draw.planetDirty = true; }
  }
}

// Diffusione della vita: ogni cella vuole acqua, luce media e vicini vivi.
void Game::simulate(float dt) {
  const V3 sp = rot(conj(pq), sunP);
  float sum = 0;
  for (int i = 0; i < NV; i++) {
    Cell& c = cells[i];
    V3 l = sp - c.n;
    float d2 = dot(l, l), light = std::max(0.f, dot(c.n, l) / std::sqrt(d2)) * std::min(4.f, 3.61f / d2);
    c.sun += (std::min(light, 1.f) - c.sun) * (dt / 14.f);
    if (c.h <= 0) { c.glow *= .98f; continue; }
    float nl = 0, nm = 0; int k = 0; bool coast = false;
    for (int q = 0; q < 6; q++) {
      int o = nb[i * 6 + q];
      if (o < 0) continue;
      const Cell& e = cells[o];
      if (e.h <= 0) { coast = true; continue; }
      nl += e.life; nm += e.m; k++;
    }
    if (k) { nl /= k; nm /= k; } else nm = c.m;
    c.m += (nm - c.m) * .05f * dt;
    c.m -= dt * (.004f + .010f * std::min(light, 1.5f)) * (1 - .78f * c.life);
    if (coast && c.m < .20f) c.m += .01f * dt;
    if (light > 2.4f) { c.scorch += (light - 2.4f) * .22f * dt; c.m -= .20f * dt; }
    c.scorch = clampf(c.scorch - dt * .016f, 0, 1);
    c.m = clampf(c.m, 0, 1);
    float cap = 1 - smooth(.45f, .80f, c.h) * .85f;
    if (c.m > .22f && c.sun > .09f && c.scorch < .35f)
      c.life += dt * (.020f + .23f * nl) * std::max(0.f, cap - c.life) * std::min(1.f, c.m * 1.6f) * std::min(1.f, c.sun * 2.2f);
    else if (c.m < .10f && c.life > .28f) c.life -= dt * .010f;
    if (c.scorch > .4f) c.life -= dt * .25f * c.scorch;
    c.life = clampf(c.life, 0, 1);
    sum += c.life;
  }
  lifeAvg = sum / landCells;
  for (int i = 0; i < NV; i++) {
    const Cell& c = cells[i];
    dyn[i * 4] = (uint8_t)(c.life * 255); dyn[i * 4 + 1] = (uint8_t)(c.m * 255);
    dyn[i * 4 + 2] = (uint8_t)(c.scorch * 255); dyn[i * 4 + 3] = (uint8_t)(sat(c.glow) * 255);
  }
  draw.dynDirty = true;
}

// ================================================================ mani

float Game::pan(V3 w) const { V3 l = rot(conj(headQ), w - head); return clampf(l.x / (len(l) + .15f), -1, 1); }

void Game::anchorTo(V3 p, Q q) {
  V3 f = rot(q, {0, 0, -1});
  f.y = 0;
  f = norm(f);
  planetPos = p + f * .52f + V3{0, -.17f, 0};
  toHead = norm(p - planetPos);
  // Tutto il sistema gira insieme: sole, nuvole e anello devono stare davanti al giocatore, ovunque guardi.
  Q now = fromTo({0, 0, -1}, f), d = normq(now * conj(frame));
  frame = now;
  auto turn = [&](V3& v) { v = rot(d, v); };
  turn(sunP); turn(sunV); turn(moonP); turn(rocketP); turn(rocketV); turn(rocketUp);
  for (Cloud& c : cloud) turn(c.p);
  for (Meteor& m : meteor) { turn(m.p); turn(m.v); }
  for (Particle& k : parts) { turn(k.p); turn(k.v); }
  pq = normq(d * pq);
}

void Game::updateHands(float dt) {
  for (int s = 0; s < 2; s++) {
    Hand& h = hand[s];
    const HandInput& i = in.hand[s];
    bool was = h.active;
    h.hapAmp = 0;
    if (in.flat) {  // il puntatore diventa la mano destra, alla profondita' dell'oggetto
      h.active = s == 1;
      if (!h.active) continue;
      if (h.held && h.kind != K_NONE) h.depth = clampf(h.depth + in.wheel * .04f, .15f, 1.4f);
      h.p = in.rayO + in.rayD * h.depth;
      h.q = headQ;
      h.grab = in.press ? 1.f : 0.f;
      synthHand(1, h.p + V3{0, -.02f, .03f}, normq(headQ * axisAngle({1, 0, 0}, -1.2f)), h.grab, h.grab, h.j);
    } else {
      h.active = i.active;
      if (!h.active) { if (h.held) { h.held = false; h.kind = K_NONE; } continue; }
      h.joints = i.joints;
      if (i.joints) {
        for (int k = 0; k < J_COUNT; k++) h.j[k] = i.j[k];
        V3 tip = mix(h.j[J_THUMB + 3], h.j[J_INDEX + 4], .5f);
        float pinch = 1 - sat((len(h.j[J_THUMB + 3] - h.j[J_INDEX + 4]) - .016f) / .034f);
        float curl = (len(h.j[J_MIDDLE + 4] - h.j[J_PALM]) + len(h.j[J_RING + 4] - h.j[J_PALM])) * .5f;
        float fist = 1 - sat((curl - .045f) / .045f);
        h.grab = std::max(pinch, fist);
        h.p = tip;
        // Orientamento ricavato da tre punti stabili del palmo.
        V3 y = norm(h.j[J_MIDDLE + 1] - h.j[J_WRIST]), x = norm(h.j[J_INDEX + 1] - h.j[J_LITTLE + 1]);
        V3 z = norm(cross(x, y)); x = cross(y, z);
        float tr = x.x + y.y + z.z; Q q;
        if (tr > 0) { float k = std::sqrt(tr + 1) * 2; q = {(y.z - z.y) / k, (z.x - x.z) / k, (x.y - y.x) / k, k / 4}; }
        else if (x.x > y.y && x.x > z.z) { float k = std::sqrt(1 + x.x - y.y - z.z) * 2; q = {k / 4, (y.x + x.y) / k, (z.x + x.z) / k, (y.z - z.y) / k}; }
        else if (y.y > z.z) { float k = std::sqrt(1 + y.y - x.x - z.z) * 2; q = {(y.x + x.y) / k, k / 4, (z.y + y.z) / k, (z.x - x.z) / k}; }
        else { float k = std::sqrt(1 + z.z - x.x - y.y) * 2; q = {(z.x + x.z) / k, (z.y + y.z) / k, k / 4, (x.y - y.x) / k}; }
        h.q = normq(q);
      } else {
        synthHand(s, i.pos, i.rot, i.trigger, i.squeeze, h.j);
        h.q = i.rot;
        h.p = i.pos + rot(i.rot, V3{s ? -.018f : .018f, -.040f, -.012f});
        h.grab = std::max(i.trigger, i.squeeze);
      }
    }
    if (!was) { h.prev = h.p; h.v = {}; }
    if (dt > 0) h.v = mix(h.v, (h.p - h.prev) * (1 / dt), damp(22, dt));
    h.prev = h.p;
  }
}

// Distanza (in "quanto e' comodo prenderlo", < 1 = raggiungibile) tra la mano e un oggetto.
bool Game::reach(const Hand& h, int kind, int idx, float& score) const {
  V3 c; float r, tol = .045f;
  switch (kind) {
    case K_PLANET: c = planetPos; r = R() * 1.06f; tol = .035f; break;
    case K_SUN: c = toWorld(sunP); r = R() * .26f; break;
    case K_MOON: c = toWorld(moonP); r = R() * .20f; break;
    case K_CLOUD: c = toWorld(cloud[idx].p); r = R() * .42f; break;
    case K_METEOR: if (meteor[idx].state != 1) return false; c = toWorld(meteor[idx].p); r = .03f; tol = .085f; break;
    case K_RING: if (!in.canRoom) return false; c = ringWorld(); r = R() * .24f; break;
    default: return false;
  }
  float d;
  if (in.flat) {
    V3 o = c - in.rayO; float t = dot(o, in.rayD);
    if (t < 0) return false;
    d = len(o - in.rayD * t) / (r + (kind == K_METEOR ? .05f : .008f));
    if (kind == K_PLANET) d = d < 1 ? .95f : d;  // gli oggetti piccoli hanno la precedenza
  } else {
    d = len(h.p - c);
    d = kind == K_PLANET ? (d < r + tol ? .95f : 2.f) : d / (r + tol);
  }
  score = d;
  return d < 1;
}

void Game::updateGrab(float dt) {
  for (int s = 0; s < 2; s++) {
    Hand& h = hand[s];
    if (!h.active) continue;
    if (!h.held) {
      float best = 1, sc;
      h.hover = K_NONE;
      auto tryIt = [&](int k, int i) { if (reach(h, k, i, sc) && sc < best) { best = sc; h.hover = k; h.hidx = i; } };
      for (int i = 0; i < 4; i++) tryIt(K_METEOR, i);
      tryIt(K_SUN, 0); tryIt(K_MOON, 0); tryIt(K_RING, 0);
      for (int i = 0; i < 3; i++) tryIt(K_CLOUD, i);
      tryIt(K_PLANET, 0);
      if (in.flat && h.hover != K_NONE) {
        V3 c = h.hover == K_SUN ? toWorld(sunP) : h.hover == K_MOON ? toWorld(moonP) : h.hover == K_CLOUD ? toWorld(cloud[h.hidx].p) : h.hover == K_METEOR ? toWorld(meteor[h.hidx].p) : planetPos;
        h.depth = std::max(.1f, dot(c - in.rayO, in.rayD) - (h.hover == K_PLANET ? R() : 0));
      }
    }
    // Isteresi: si afferra sopra .7, si lascia sotto .4
    if (!h.held && h.grab > .7f) {
      h.held = true;
      h.kind = bangT >= 0 ? K_NONE : h.hover; h.idx = h.hidx;
      if (h.kind == K_NONE) continue;
      h.hapAmp = .5f; h.hapDur = .04f;
      audioEvent(SFX_GRAB, h.kind == K_PLANET ? 220.f : h.kind == K_SUN ? 330.f : 440.f, .22f, pan(h.p));
      if (h.kind == K_METEOR) {
        Meteor& m = meteor[h.idx];
        m.state = 2; m.t = 0; caught++;
        h.hapAmp = 1; h.hapDur = .16f;
        audioEvent(SFX_CHIME, audioNote(7), .5f, pan(h.p));
        burst(m.p, STAR, 40, 1.6f, .9f, .05f);
      } else if (h.kind == K_RING) {
        wantRoom = !wantRoom;
        audioEvent(SFX_WHOOSH, 0, .8f, pan(h.p));
        audioEvent(SFX_CHIME, audioNote(wantRoom ? 5 : 8), .3f, pan(h.p));
        h.kind = K_NONE;
      } else {
        V3 c = h.kind == K_PLANET ? planetPos : h.kind == K_SUN ? toWorld(sunP) : h.kind == K_MOON ? toWorld(moonP) : toWorld(cloud[h.idx].p);
        h.offP = rot(conj(h.q), c - h.p);
        h.offQ = conj(h.q) * pq;
      }
    } else if (h.held && h.grab < .4f) {
      if (h.kind == K_METEOR) {
        Meteor& m = meteor[h.idx];
        V3 v = h.v * (1 / R());
        if (len(v) > 5.f && dot(v, m.p) > 0) { m.state = 3; m.v = v; m.t = 0; audioEvent(SFX_WHOOSH, 0, .6f, pan(h.p)); }
        else if (len(m.p) < 3.6f) {  // polvere di stelle: fertilizza e fa fiorire
          V3 n = norm(m.p), k = rot(conj(pq), n);
          for (int i = 0; i < 150; i++) spawn(m.p + rng.dir() * rng.f(0, .22f), rng.dir() * .5f - n * .3f, mix(STAR, {1, .55f, .75f}, rng.f()), rng.f(1.6f, 3.2f), rng.f(.02f, .05f), 1);
          for (Cell& c : cells) { float d = dot(c.n, k); if (c.h > 0 && d > .72f) { float f = sat((d - .72f) * 5); c.m = std::max(c.m, .85f * f); c.life = std::max(c.life, std::min(.9f, c.life + .75f * f)); c.scorch *= 1 - f; } }
          for (Site& t : sites) if (dot(t.n, k) > .80f) t.blossom = true;
          for (int i = 0; i < 5; i++) audioEvent(SFX_CHIME, audioNote(5 + i * 2), .16f, pan(h.p));
          m.state = 0; draw.planetDirty = true;
          if (hintMeteor < 2) hintMeteor = 2;
        } else { burst(m.p, STAR, 60, 1.2f, 1.4f, .05f); m.state = 0; }
      } else if (h.kind == K_SUN) sunV = h.v * (.35f / R());
      else if (h.kind == K_PLANET && !two) { planetVel = h.v; }
      h.held = false; h.kind = K_NONE;
    }
  }

  // --- pianeta: una mano lo porta, due mani lo ingrandiscono o lo schiacciano ---
  Hand &a = hand[0], &b = hand[1];
  bool A = a.active && a.held && a.kind == K_PLANET, B = b.active && b.held && b.kind == K_PLANET;
  if (A && B) {
    V3 d = b.p - a.p, mid = mix(a.p, b.p, .5f);
    if (!two) { two = true; twoDist = std::max(.06f, len(d)); twoScale = scale; twoDir = d; twoMid = mid; twoPos = planetPos; twoQ = pq; bangCharge = 0; }
    float want = twoScale * len(d) / twoDist;
    scale = clampf(want, .55f, 2.6f);
    pq = normq(fromTo(twoDir, d) * twoQ);
    planetPos = mid + (twoPos - twoMid) * (scale / twoScale);
    planetVel = {}; planetAng = {};
    if (want < .60f && worldTime > 5) {
      bangCharge += dt;
      a.hapAmp = b.hapAmp = sat(.2f + bangCharge * .5f); a.hapDur = b.hapDur = .03f;
      trauma = std::max(trauma, bangCharge * .35f);
      if (bangCharge > 1.6f) startBigBang();
    } else bangCharge = 0;
  } else {
    if (two) {  // la mano rimasta riprende la presa da dove si trova
      two = false; bangCharge = 0;
      for (Hand* h : {&a, &b}) if (h->held && h->kind == K_PLANET) { h->offP = rot(conj(h->q), planetPos - h->p); h->offQ = conj(h->q) * pq; }
    }
    Hand* h = A ? &a : B ? &b : nullptr;
    if (h && in.flat) {
      V3 d = h->v * (dt / R());
      V3 ax = cross(toHead, d);
      planetAng = ax * (1 / std::max(dt, 1e-3f));
      pq = normq(axisAngle(ax, len(ax)) * pq);
    } else if (h) {
      Q nq = normq(h->q * h->offQ);
      Q dq = nq * conj(pq);
      if (dq.w < 0) dq = {-dq.x, -dq.y, -dq.z, -dq.w};
      if (dt > 0) planetAng = mix(planetAng, V3{dq.x, dq.y, dq.z} * (2 / dt), damp(14, dt));
      pq = nq;
      planetPos = h->p + rot(h->q, h->offP);
      planetVel = {};
    } else {
      float w = len(planetAng);
      if (w > 12) planetAng = planetAng * (12 / w);
      planetAng = planetAng * std::exp(-dt * .55f);
      if (w > 1e-4f) pq = normq(axisAngle(planetAng, w * dt) * pq);
      pq = normq(axisAngle({.12f, 1, 0}, dt * .055f) * pq);  // un giorno dura circa due minuti
      planetPos += planetVel * dt;
      planetVel = planetVel * std::exp(-dt * 2.2f);
      V3 o = planetPos - head;  // non deve mai scappare fuori portata
      float d = len(o);
      if (d > .85f) planetPos += o * ((.85f - d) / d * damp(1.5f, dt));
      if (d < .26f) planetPos += norm(o) * ((.26f - d) * damp(3, dt));
    }
  }
}

// ================================================================ cielo

void Game::updateSky(float dt) {
  bool sunHeld = false, moonHeld = false, cloudHeld[3] = {false, false, false};
  for (Hand& h : hand) {
    if (!h.active || !h.held) continue;
    V3 p = toSys(h.p + rot(h.q, h.offP));
    if (h.kind == K_SUN) { sunP = p; sunV = {}; sunHeld = true; if (tutorial == 2) tutorialT += dt * 2; }
    if (h.kind == K_MOON) { moonP = p; moonHeld = true; }
    if (h.kind == K_CLOUD) {
      Cloud& c = cloud[h.idx];
      c.p = p; cloudHeld[h.idx] = true;
      if (len(p) < 3.1f && c.water > .02f) {
        c.rain = std::min(1.f, c.rain + dt * 3);
        if (h.hapAmp == 0) { h.hapAmp = .10f * c.rain; h.hapDur = .02f; }
      }
    }
  }
  auto keepOut = [&](V3& p, float r) { float d = len(p); if (d < r) p = norm(p) * r; };
  if (!sunHeld) {
    sunP += sunV * dt; sunV = sunV * std::exp(-dt * 1.6f);
    float d = len(sunP);
    if (d > 4.2f) sunP = sunP * mixf(1, 4.2f / d, damp(1.2f, dt));
    if (d < 2.0f) sunP = norm(sunP) * mixf(d, 2.f, damp(1.5f, dt));
  }
  keepOut(sunP, 1.32f);
  if (!moonHeld) {
    // Orbita quasi frontale: gira attorno al pianeta senza mai passare vicino al viso.
    const V3 ax = norm({.2f, .55f, .81f});
    V3 o = rot(frame, rot(axisAngle(ax, time * .085f), perp(ax) * 2.75f));
    moonP = mix(moonP, o, damp(.8f, dt));
  }
  keepOut(moonP, 1.28f);
  for (int i = 0; i < 3; i++) {
    Cloud& c = cloud[i];
    V3 n = norm(c.p);
    int cell = nearest(rot(conj(pq), n));
    bool sea = cells[cell].h < 0;
    if (!cloudHeld[i]) {
      c.rain = std::max(0.f, c.rain - dt * 2.5f);
      // Un mondo vivo innaffia se stesso.
      if (c.water > .55f && lifeAvg > .25f && !sea) c.rain = std::max(c.rain, .22f);
      c.p = rot(axisAngle({.1f * std::sin(i * 2.f), 1, 0}, dt * (.030f + .008f * i)), c.p);
      float d = len(c.p), want = 1.62f + .10f * std::sin(time * .4f + c.phase);
      c.p = c.p * (1 + (want / d - 1) * damp(.9f, dt));
      for (int k = 0; k < 3; k++) if (k != i) { V3 o = c.p - cloud[k].p; float l = len(o); if (l < .95f) c.p += norm(o) * ((.95f - l) * damp(.7f, dt)); }
    }
    if (c.rain > .01f && c.water > 0) {
      c.water = std::max(0.f, c.water - dt * .065f * c.rain);
      if (c.water <= 0) c.rain = 0;
      V3 k = rot(conj(pq), n);
      rainAt(k, dt * .42f * c.rain, .46f);
      V3 t = perp(n), b = cross(n, t);
      int drops = (int)(c.rain * dt * 220 + rng.f());
      for (int d = 0; d < drops; d++) {
        float a = rng.f(0, 2 * PI), r = std::sqrt(rng.f()) * .36f;
        spawn(c.p + t * (std::cos(a) * r) + b * (std::sin(a) * r) - n * .06f, n * -2.2f, RAINC, 2.5f, .006f, 2);
      }
    } else c.water = std::min(1.f, c.water + dt * (sea ? .070f : .028f));
    keepOut(c.p, 1.22f);
    c.q = fromTo({0, 1, 0}, norm(c.p));
  }
}

void Game::updateMeteors(float dt) {
  if (rocketPhase == 0 && bangT < 0 && lifeAvg > .16f && villages.size() > 0) {
    meteorT -= dt;
    if (meteorT <= 0) {
      for (Meteor& m : meteor) {
        if (m.state) continue;
        // Arrivano da dietro e dai lati, mai dalle spalle del giocatore.
        V3 d;
        int guard = 0;
        do { d = rng.dir(); } while ((dot(d, toHead) > .25f || dot(d, toHead) < -.80f || d.y < -.35f) && ++guard < 200);
        m = Meteor{};
        m.state = 1; m.p = d * 12.f;
        m.v = norm(-d + rng.dir() * .03f) * 1.45f;
        m.axis = rng.dir();
        if (hintMeteor == 0) { hintMeteor = 1; say("UNA METEORA!", "PRENDILA AL VOLO", 7.5f, 20); }
        break;
      }
      meteorT = std::max(9.f, 24.f - worldTime * .03f) * rng.f(.8f, 1.2f);
    }
  }
  for (int i = 0; i < 4; i++) {
    Meteor& m = meteor[i];
    if (!m.state) continue;
    m.t += dt;
    m.q = normq(axisAngle(m.axis, dt * (m.state == 2 ? .8f : 3.f)) * m.q);
    if (m.state == 1) {
      m.v = m.v + norm(-m.p) * (dt * .10f);
      m.p += m.v * dt;
      for (int k = 0; k < 2; k++) if (rng.f() < dt * 60) spawn(m.p + rng.dir() * .05f, m.v * -.12f + rng.dir() * .12f, mix(EMBER, WARM, rng.f()), rng.f(.5f, 1.3f), rng.f(.03f, .08f), 0);
      // Uno schiaffo abbastanza deciso la devia.
      for (Hand& h : hand) if (h.active && !in.flat && !(h.held && h.kind != K_NONE) && len(toWorld(m.p) - h.p) < .085f && len(h.v) > 1.1f) {
        m.state = 3; m.v = h.v * (1.2f / R()); m.t = 0; h.hapAmp = 1; h.hapDur = .1f;
        burst(m.p, EMBER, 40, 2.f, .8f, .06f); audioEvent(SFX_BOOM, 90, .35f, pan(h.p));
        break;
      }
      if (m.state == 1 && len(m.p) < 1.06f) {
        V3 n = norm(m.p);
        impact(rot(conj(pq), n));
        m.state = 0; trauma = 1;
        burst(n * 1.05f, EMBER, 110, 1.7f, 1.6f, .07f);
        for (int k = 0; k < 60; k++) spawn(n * 1.05f, norm(n + rng.dir() * .8f) * rng.f(.4f, 1.3f), {.5f, .40f, .36f}, rng.f(1.f, 2.4f), .04f, 1);
        audioEvent(SFX_BOOM, 48, 1.f, pan(planetPos));
        for (Hand& h : hand) { h.hapAmp = .8f; h.hapDur = .25f; }
      }
    } else if (m.state == 2) {
      bool ok = false;
      for (Hand& h : hand) if (h.active && h.held && h.kind == K_METEOR && h.idx == i) { m.p = toSys(h.p); ok = true; }
      if (!ok) m.state = 0;
      if (rng.f() < dt * 40) spawn(m.p + rng.dir() * .08f, rng.dir() * .15f, mix(STAR, ICE, rng.f()), rng.f(.4f, .9f), .03f, 0);
      if (hintMeteor == 1 && m.t > .4f) say("POLVERE DI STELLE", "APRI LA MANO SUL MONDO", 6, 21);
    } else {
      m.p += m.v * dt;
      for (int k = 0; k < 2; k++) spawn(m.p, rng.dir() * .1f, mix(STAR, ICE, rng.f()), .8f, .05f, 0);
      if (m.t > 2.2f || len(m.p) > 30) m.state = 0;
    }
  }
}

// ================================================================ vita

void Game::updateTrees(float dt) {
  trees = 0;
  plinkT -= dt;
  bool moving = false;
  for (Site& s : sites) {
    const Cell& c = cells[s.cell];
    float want = !s.blocked && c.life > s.thr && c.scorch < .3f ? sat(.55f + (c.life - s.thr) * 1.8f) : 0.f;
    if (s.g < .02f && want > 0) {
      if (rng.f() > dt * .9f) continue;  // spuntano uno alla volta, non a ondate
      s.g = .03f; s.v = 2;
      if (plinkT <= 0) { plinkT = .11f; audioEvent(SFX_POP, audioNote(5 + rng.i(8)), .06f, pan(toWorld(rot(pq, s.n)))); }
    }
    float e = want - s.g;
    if (std::fabs(e) > .004f || std::fabs(s.v) > .01f) {
      s.v += (e * 26 - s.v * 5.5f) * dt; s.g = std::max(0.f, s.g + s.v * dt);
      moving = true;
    }
    if (want == 0 && s.g < .02f) { s.g = 0; s.v = 0; }
    if (s.g > .3f) trees++;
  }
  if (moving) draw.planetDirty = true;
}

void Game::updateVillages(float dt) {
  villageT -= dt;
  if (villageT <= 0 && villages.size() < 6 && lifeAvg > .13f + .075f * villages.size()) {
    int best = -1; float bs = -1;
    V3 look = rot(conj(pq), toHead);
    for (int k = 0; k < 160; k++) {
      int i = rng.i(NV);
      const Cell& c = cells[i];
      if (c.h < .02f || c.h > .26f || c.life < .55f) continue;
      bool ok = true;
      for (Village& v : villages) if (dot(v.n, c.n) > std::cos(.62f)) ok = false;
      if (!ok) continue;
      float s = dot(c.n, look) + (c.h < .08f ? .35f : 0) + rng.f(0, .3f);  // preferisci la costa e il lato che si vede
      if (s > bs) { bs = s; best = i; }
    }
    if (best >= 0) {
      Village v{};
      v.cell = best; v.n = cells[best].n; v.target = 5 + rng.i(5); v.timer = .2f;
      v.lighthouse = cells[best].h < .10f;
      villages.push_back(v);
      for (Site& s : sites) if (dot(s.n, v.n) > std::cos(.15f)) s.blocked = true;
      villageT = 15;
      if (once(1)) say("QUALCUNO ABITA QUI", "ASPETTA LA NOTTE", 7, 11);
      audioEvent(SFX_CHIME, audioNote(6), .3f, pan(toWorld(rot(pq, v.n))));
    } else villageT = 1.5f;
  }
  for (Village& v : villages) {
    v.timer -= dt;
    if (v.timer <= 0 && (int)v.houses.size() < v.target) {
      V3 t = perp(v.n), b = cross(v.n, t);
      for (int tr = 0; tr < 14; tr++) {
        float a = rng.f(0, 2 * PI), r = v.houses.empty() ? 0 : rng.f(.055f, .125f);
        V3 n = norm(v.n + t * (std::cos(a) * r) + b * (std::sin(a) * r));
        int c = nearest(n, v.cell);
        if (cells[c].h < .012f || cells[c].h > .34f) continue;
        bool ok = true;
        for (House& h : v.houses) if (len(h.n - n) < .048f) ok = false;
        if (!ok) continue;
        House h{};
        h.n = n; h.r = 1 + terrainDisp(cells[c].h); h.rot = rng.f(0, 2 * PI);
        h.type = v.lighthouse && v.houses.size() == 1 ? M_LIGHTHOUSE : M_HOUSE;
        h.size = h.type == M_HOUSE ? rng.f(.040f, .054f) : .072f;
        const V3 roofs[5] = {lin(.86f, .36f, .28f), lin(.93f, .62f, .30f), lin(.36f, .55f, .72f), lin(.74f, .32f, .42f), lin(.45f, .62f, .46f)};
        h.tint = roofs[rng.i(5)];
        v.houses.push_back(h);
        for (Cell& k : cells) { float d = len(k.n - n); if (d < .10f) k.glow = std::min(1.f, k.glow + (1 - d / .10f) * .6f); }
        audioEvent(SFX_POP, audioNote(3 + rng.i(5)), .16f, pan(toWorld(rot(pq, n))));
        break;
      }
      v.timer = rng.f(2.2f, 4.2f);
    }
    for (House& h : v.houses) if (h.g < 1) { h.g = std::min(1.f, h.g + dt * 1.8f); draw.planetDirty = true; }
  }
}

void Game::updateSeaAir(float dt) {
  // Barche
  if (villages.size() >= 2 && boats.size() < villages.size() + 1 && rng.f() < dt * .4f) {
    int i = rng.i(NV);
    if (cells[i].h < -.10f) { const V3 s[3] = {{1, .98f, .92f}, lin(.95f, .55f, .42f), lin(.98f, .85f, .5f)}; boats.push_back({cells[i].n, perp(cells[i].n), 0, s[rng.i(3)]}); }
  }
  for (Boat& b : boats) {
    V3 right = cross(b.dir, b.n);
    int ahead = nearest(norm(b.n + b.dir * .13f)), side = nearest(norm(b.n + b.dir * .09f + right * .09f));
    float want = cells[ahead].h > -.05f ? 1.6f : cells[side].h > -.05f ? .7f : .12f * std::sin(time * .3f + b.n.x * 9);
    b.turn += (want - b.turn) * damp(3, dt);
    b.dir = norm(rot(axisAngle(b.n, b.turn * dt), b.dir));
    if (cells[ahead].h < -.02f) b.n = norm(b.n + b.dir * (dt * .035f));
    b.dir = norm(b.dir - b.n * dot(b.dir, b.n));
  }
  // Balene. Segreto: seguono la luna.
  bool moonHeld = false;
  for (Hand& h : hand) if (h.active && h.held && h.kind == K_MOON) moonHeld = true;
  if (lifeAvg > .30f) {
    for (int k = 0; k < 2; k++) {
      Whale& w = whale[k];
      if (!w.on) {
        w.wait -= dt * (moonHeld ? 4.f : 1.f);
        if (w.wait > 0) continue;
        V3 target = rot(conj(pq), moonHeld ? norm(moonP) : norm(toHead + rng.dir() * .8f));
        float bs = -2; int bi = -1;
        for (int t = 0; t < 60; t++) { int i = rng.i(NV); if (cells[i].h > -.22f) continue; float s = dot(cells[i].n, target); if (s > bs) { bs = s; bi = i; } }
        if (bi < 0) { w.wait = 1; continue; }
        w.on = true; w.t = 0; w.splashed = false; w.n = cells[bi].n;
        w.dir = norm(rot(axisAngle(w.n, rng.f(0, 2 * PI)), perp(w.n)));
        audioEvent(SFX_WHALE, rng.f(170, 260), .22f, pan(toWorld(rot(pq, w.n))));
        audioEvent(SFX_SPLASH, 0, .25f, pan(toWorld(rot(pq, w.n))));
        for (int i = 0; i < 26; i++) spawn(rot(pq, w.n), rot(pq, w.n * rng.f(.4f, .9f) + rng.dir() * .35f), {.75f, .9f, 1}, .9f, .022f, 1);
        if (once(2)) say("LE BALENE!", "", 5, 12);
      } else {
        w.t += dt / 1.9f;
        if (w.t > .82f && !w.splashed) {
          w.splashed = true;
          V3 n = rot(pq, rot(axisAngle(cross(w.n, w.dir), .42f), w.n));
          for (int i = 0; i < 40; i++) spawn(n, n * rng.f(.4f, 1.1f) + rng.dir() * .5f, {.75f, .9f, 1}, 1.f, .024f, 1);
          audioEvent(SFX_SPLASH, 0, .4f, pan(toWorld(n)));
        }
        if (w.t >= 1) { w.on = false; w.wait = rng.f(5, 13); }
      }
    }
  }
  // Mongolfiere
  if (villages.size() >= 3 && balloons.size() < 5) {
    balloonT -= dt;
    if (balloonT <= 0) {
      const Village& v = villages[rng.i((int)villages.size())];
      if (v.houses.size() > 3) {
        const V3 cs[4] = {lin(.95f, .38f, .32f), lin(.98f, .74f, .28f), lin(.40f, .66f, .92f), lin(.82f, .48f, .82f)};
        balloons.push_back({v.n, rng.dir(), 0, 0, cs[balloons.size() % 4]});
        audioEvent(SFX_WHOOSH, 0, .2f, pan(toWorld(rot(pq, v.n))));
        if (once(3)) say("VOGLIONO VOLARE", "", 5, 13);
      }
      balloonT = 9;
    }
  }
  for (Balloon& b : balloons) {
    b.t += dt;
    b.alt += ((.24f + .05f * std::sin(b.t * .5f + b.drift.x * 5)) - b.alt) * damp(.35f, dt);
    b.drift = norm(b.drift + rng.dir() * (dt * .6f));
    V3 d = b.drift - b.n * dot(b.drift, b.n);
    b.n = norm(b.n + d * (dt * .022f * sat(b.t * .1f)));
  }
}

// ================================================================ finale

void Game::updateRocket(float dt) {
  if (rocketPhase == 0) {
    if (!complete && villages.size() >= 5 && balloons.size() >= 3 && lifeAvg > .55f && bangT < 0) {
      rocketVillage = 0; float bs = -2;
      for (int i = 0; i < (int)villages.size(); i++) { float s = dot(rot(pq, villages[i].n), toHead); if (s > bs && villages[i].houses.size() > 2) { bs = s; rocketVillage = i; } }
      rocketPhase = 1; rocketT = 0;
      say("STANNO COSTRUENDO", "QUALCOSA...", 8, 14);
    }
    return;
  }
  rocketT += dt;
  V3 pad = rot(pq, villages.empty() ? V3{0, 1, 0} : norm(villages[rocketVillage].n + perp(villages[rocketVillage].n) * .035f));
  float padR = 1 + terrainDisp(std::max(0.f, villages.empty() ? 0 : cells[villages[rocketVillage].cell].h));
  auto flame = [&](float n) { V3 t = rocketP - rocketUp * .02f; for (int i = 0; i < 4; i++) if (rng.f() < dt * 60 * n) spawn(t, rocketUp * rng.f(-.9f, -.3f) + rng.dir() * .12f, mix(EMBER, WARM, rng.f()), rng.f(.3f, 1.1f), rng.f(.02f, .05f), 0); };
  Hand* near = nullptr;
  for (Hand& h : hand) if (h.active && !in.flat && (!near || len(toSys(h.p) - rocketP) < len(toSys(near->p) - rocketP))) near = &h;
  switch (rocketPhase) {
    case 1:
      rocketP = pad * padR; rocketUp = pad; rocketV = {};
      if (rocketT > 11) { rocketPhase = 2; rocketT = 0; say("ARRIVANO DA TE", "", 6, 15); audioEvent(SFX_BOOM, 60, .5f, pan(toWorld(rocketP))); }
      break;
    case 2:  // decollo
      rocketV += rocketUp * (dt * .42f); rocketP += rocketV * dt; flame(1.6f);
      if (rocketT > 3.2f) { rocketPhase = 3; rocketT = 0; }
      break;
    case 3: case 4: {  // verso la mano (o davanti agli occhi)
      V3 goal = near ? toSys((near->joints ? near->j[J_PALM] : near->p) + V3{0, .055f, 0}) : toSys(mix(head, planetPos, .62f) + V3{0, .03f, 0});
      if (rocketPhase == 3) { float a = rocketT * 1.5f; V3 orb = (toHead * std::cos(a) + norm(cross({0, 1, 0}, toHead)) * std::sin(a)) * 2.0f + V3{0, .8f, 0}; goal = mix(orb, goal, smooth(2.5f, 5.5f, rocketT)); }
      V3 acc = (goal - rocketP) * 5.5f - rocketV * 3.6f;
      rocketV += acc * dt; rocketP += rocketV * dt;
      float o = len(rocketP); if (o < 1.3f) rocketP = norm(rocketP) * 1.3f;
      V3 up = rocketPhase == 3 ? norm(rocketV + V3{0, .4f, 0}) : norm(V3{0, 1, 0} + rocketV * .15f);
      rocketUp = norm(mix(rocketUp, up, damp(3, dt)));
      flame(rocketPhase == 3 ? 1 : .35f);
      if (rocketPhase == 3 && rocketT > 5 && len(goal - rocketP) < .35f) {
        rocketPhase = 4; rocketT = 0; complete = true; fireT = 0;
        say("CIAO GIGANTE!", "", 5, 16);
        for (int i = 0; i < 6; i++) audioEvent(SFX_CHIME, audioNote(4 + i * 2), .2f, 0);
        if (near) { near->hapAmp = .6f; near->hapDur = .3f; }
        burst(rocketP, STAR, 80, 1.4f, 1.6f, .05f);
        save();
      }
      if (rocketPhase == 4) {
        if (rocketT > 5.5f && once(6)) say("GRAZIE", "", 9, 17);
        fireT -= dt;
        if (fireT <= 0 && !villages.empty()) {
          fireT = rng.f(.25f, .8f);
          V3 n = rot(pq, norm(villages[rng.i((int)villages.size())].n + rng.dir() * .15f));
          const V3 cs[5] = {{1, .35f, .3f}, {1, .8f, .3f}, {.4f, .9f, .6f}, {.4f, .7f, 1}, {1, .5f, .9f}};
          burst(n * rng.f(1.45f, 1.75f), cs[rng.i(5)], 46, .75f, 1.5f, .045f);
          audioEvent(SFX_FIREWORK, 0, .20f, pan(toWorld(n)));
        }
        if (rocketT > 24) { rocketPhase = 5; rocketT = 0; }
      }
      break; }
    case 5: {  // si torna a casa
      V3 goal = pad * (padR + 1.2f * (1 - smooth(1, 6, rocketT)));
      V3 acc = (goal - rocketP) * 6.f - rocketV * 4.2f;
      rocketV += acc * dt; rocketP += rocketV * dt;
      float o = len(rocketP); if (o < padR) rocketP = norm(rocketP) * padR;
      rocketUp = norm(mix(rocketUp, pad, damp(2, dt)));
      if (rocketT < 6.5f) flame(.8f);
      if (rocketT > 7.5f) { rocketPhase = 6; rocketT = 0; say("QUESTO MONDO VIVE", in.flat ? "" : "SCHIACCIALO TRA LE MANI PER UN BIG BANG", 14, 18); }
      break; }
    default: rocketP = pad * padR; rocketUp = pad; rocketV = {};
  }
}

void Game::startBigBang() {
  if (bangT >= 0) return;
  bangT = 0;
  for (Hand& h : hand) { h.kind = K_NONE; h.hapAmp = 1; h.hapDur = .5f; }
  two = false; bangCharge = 0;
  audioEvent(SFX_BIGBANG, 0, 1.f, 0);
  if (complete) { gallery.push_back(palId); worlds++; }
}

// ================================================================ particelle

void Game::spawn(V3 p, V3 v, V3 c, float life, float size, int kind) {
  if (parts.size() < 3600) parts.push_back({p, v, c, life, life, size, kind});
}
void Game::burst(V3 p, V3 c, int n, float speed, float life, float size) {
  for (int i = 0; i < n; i++) spawn(p, rng.dir() * (speed * rng.f(.35f, 1.f)), mix(c, {1, 1, 1}, rng.f(0, .35f)), life * rng.f(.5f, 1.f), size * rng.f(.5f, 1.f), 0);
}
void Game::updateParticles(float dt) {
  size_t w = 0;
  for (size_t i = 0; i < parts.size(); i++) {
    Particle p = parts[i];
    p.life -= dt;
    if (p.life <= 0) continue;
    if (p.kind == 0) p.v = p.v * std::exp(-dt * 1.1f);
    else {
      float d = len(p.p);
      p.v += p.p * (-(p.kind == 1 ? 1.5f : 2.2f) * dt / d);
      if (d < 1.02f && dot(p.v, p.p) < 0) {
        if (p.kind == 2 && rng.f() < .35f) { V3 n = p.p * (1 / d); parts[i] = p; p = {n * 1.03f, n * .25f + rng.dir() * .15f, RAINC, .22f, .22f, .016f, 0}; }
        else continue;
      }
    }
    p.p += p.v * dt;
    parts[w++] = p;
  }
  parts.resize(w);
}

// ================================================================ racconto

void Game::say(const char* t, const char* s, float dur, int id) {
  if (msg.id == id && msg.t < msg.dur) return;
  msg.text = t; msg.sub = s; msg.t = 0; msg.dur = dur; msg.id = id;
}

void Game::updateStory(float dt) {
  msg.t += dt;
  tutorialT += dt;
  const bool idle = msg.t > msg.dur + .5f;
  const char* how = in.flat ? "CLICCA E TRASCINA" : (hand[0].joints || hand[1].joints) ? "PIZZICA CON LE DITA" : "GRILLETTO O IMPUGNATURA";
  bool holdCloud = false, holdSun = false;
  for (Hand& h : hand) if (h.active && h.held) { holdCloud |= h.kind == K_CLOUD; holdSun |= h.kind == K_SUN; }
  const bool busy = msg.id >= 10 && msg.t < msg.dur;
  auto teach = [&](const char* a, const char* b, int id) { if (!busy) say(a, b, 1e6f, id); };
  switch (tutorial) {
    case 0: if (worldTime > 2.5f && !holdCloud) teach("PRENDI UNA NUVOLA", how, 1); if (holdCloud) { tutorial = 1; tutorialT = 0; } break;
    case 1: teach("TIENILA SUL MONDO", "FALLO TORNARE VIVO", 2); if (watered > .10f) { tutorial = 2; tutorialT = 0; } break;
    case 2: teach("ORA PRENDI IL SOLE", "LA VITA CERCA ACQUA E LUCE", 3); if (holdSun || tutorialT > 22) { tutorial = 3; if (msg.id == 3) msg.dur = msg.t + 2.5f; } break;
    default: break;
  }
  if (tutorial >= 3 || lifeAvg > .1f) {
    if (trees > 25 && once(0)) say("IL PRIMO BOSCO", "", 5, 10);
    if (idle && impacts > 0 && once(4)) say("LA VITA RICRESCE", "SEMPRE", 6, 19);
    if (idle && moonP.z > 0 && villages.size() >= 2 && once(5)) say("ANCHE LA LUNA", "SI PU" O_GRAVE " PRENDERE", 6, 22);
  }
}

void Game::update(const FrameInput& fi) {
  in = fi;
  float dt = clampf(in.dt, 0, .05f);
  in.dt = dt;
  head = in.headPos; headQ = in.headRot;
  if (!anchored) { anchorTo(head, headQ); anchored = true; }
  toHead = norm(head - planetPos);
  time += dt; worldTime += dt;
  if (in.toggleRoom && in.canRoom) { wantRoom = !wantRoom; audioEvent(SFX_WHOOSH, 0, .8f, 0); }
  if (!in.canRoom) wantRoom = false;
  draw.room += ((wantRoom ? 1.f : 0.f) - draw.room) * damp(3.5f, dt);
  if (std::fabs(draw.room - (wantRoom ? 1.f : 0.f)) < .002f) draw.room = wantRoom ? 1.f : 0.f;

  updateHands(dt);
  updateGrab(dt);
  if (bangT >= 0) {  // implosione, lampo, mondo nuovo
    float was = bangT;
    bangT += dt;
    if (was < .7f && bangT >= .7f) {
      std::vector<int> g = gallery;
      newWorld(seed * 1664525u + 1013904223u, palId + 1);
      gallery = g;
      viewScale = .01f;
      for (int i = 0; i < 500; i++) { V3 d = rng.dir(); spawn(d * .5f, d * rng.f(1.f, 14.f), mix(STAR, i % 2 ? ICE : V3{1, .5f, .8f}, rng.f()), rng.f(1.f, 3.5f), rng.f(.04f, .14f), 0); }
      save();
    }
    draw.flash = bangT < .7f ? smooth(.3f, .7f, bangT) : std::exp(-(bangT - .7f) * 2.2f);
    if (bangT < .7f) viewScale = std::max(.02f, scale * (1 - smooth(0, .68f, bangT)));
    else { float t = bangT - .7f; viewScale = std::max(.02f, 1 - std::exp(-t * 2.2f) * std::cos(t * 4.5f)); }
    if (bangT > 3.6f) { bangT = -1; draw.flash = 0; viewScale = scale = 1; }
  } else viewScale += (scale - viewScale) * damp(18, dt);
  updateSky(dt);
  simAcc += dt;
  if (simAcc >= .1f) { simulate(simAcc); simAcc = 0; }
  updateTrees(dt);
  updateVillages(dt);
  updateSeaAir(dt);
  updateMeteors(dt);
  updateRocket(dt);
  updateParticles(dt);
  if (bangT < 0) updateStory(dt);
  trauma = std::max(0.f, trauma - dt * 1.3f);

  float rain = 0, rp = 0, met = 0, mp = 0;
  for (Cloud& c : cloud) if (c.rain > rain) { rain = c.rain; rp = pan(toWorld(c.p)); }
  for (Meteor& m : meteor) if (m.state == 1) { float l = 1 - smooth(1.2f, 11.f, len(m.p)); if (l > met) { met = l; mp = pan(toWorld(m.p)); } }
  float rum = rocketPhase == 2 ? 1.f : rocketPhase == 3 ? .45f : rocketPhase == 5 && rocketT < 6.5f ? .3f : 0.f;
  audioLevels(rain, rp, met, mp, std::max(rum, sat(bangCharge * .6f)), lifeAvg, (float)villages.size());

  saveT += dt;
  if (saveT > 45) { saveT = 0; save(); }
  buildDraw();
}

// ================================================================ disegno

void Game::ring(V3 c, V3 n, float r, float w, V3 col, float al, int seg) {
  V3 t = perp(n), b = cross(n, t), p = c + t * r;
  for (int i = 1; i <= seg; i++) { float a = 2 * PI * i / seg; V3 q = c + t * (std::cos(a) * r) + b * (std::sin(a) * r); line(p, q, w, col, al); p = q; }
}

void Game::drawText(const std::string& s, V3 center, V3 right, V3 up, float size, float reveal, float alpha, V3 col) {
  float u = size / 6, w = 0;
  for (char ch : s) w += glyphWidth((unsigned char)ch) + 1.9f;
  float x = -(w - 1.9f) * .5f, total = (float)s.size(), i = 0;
  for (char ch : s) {
    float a = alpha * sat(reveal * (total + 4) - i) ;
    i += 1;
    const char* g = glyph((unsigned char)ch);
    if (a > .01f) {
      V3 prev{}; bool has = false;
      for (const char* p = g; *p;) {
        if (*p == ' ') { has = false; p++; continue; }
        float gx = (float)(p[0] - '0'), gy = (float)(p[1] - '0');
        p += 2;
        V3 q = center + right * ((x + gx) * u) + up * ((gy - 3) * u);
        if (has) line(prev, q, size * .055f, col, a * .75f);
        float tw = .75f + .25f * std::sin(time * 3 + gx * 5 + gy * 3 + i);
        point(q, size * .13f, mix(col, {1, 1, 1}, .5f), a * .85f * tw);
        prev = q; has = true;
      }
    }
    x += glyphWidth((unsigned char)ch) + 1.9f;
  }
}

void Game::drawHand(const Hand& h) {
  if (!h.active || in.flat) return;
  V3 c = mix(ICE, h.kind == K_NONE ? WARM : V3{1, .95f, .8f}, h.grab);
  auto seg = [&](int a, int b) { line(h.j[a], h.j[b], .0032f, c, .55f); };
  const int root[5] = {J_THUMB, J_INDEX, J_MIDDLE, J_RING, J_LITTLE}, n[5] = {4, 5, 5, 5, 5};
  for (int f = 0; f < 5; f++) {
    for (int k = 0; k + 1 < n[f]; k++) seg(root[f] + k, root[f] + k + 1);
    for (int k = 0; k < n[f]; k++) point(h.j[root[f] + k], k + 1 == n[f] ? .0085f : .0060f, mix(c, {1, 1, 1}, .4f), k + 1 == n[f] ? 1.f : .7f);
    seg(J_WRIST, root[f]);
  }
  for (int f = 1; f < 4; f++) seg(root[f] + 1, root[f + 1] + 1);
  if (h.grab > .1f) point(h.p, .010f + .022f * h.grab, c, .5f * h.grab);
}

void Game::buildDraw() {
  DrawList& d = draw;
  d.pts.clear(); d.lines.clear();
  for (auto& v : d.world) v.clear();
  const float r = R();
  V3 shake = trauma > 0 ? V3{std::sin(time * 71), std::sin(time * 83 + 1), std::sin(time * 67 + 2)} * (.006f * trauma * trauma) : V3{};
  const V3 keep = planetPos;
  planetPos += shake;
  d.C = planetPos; d.R = r; d.planetM = trs(planetPos, pq, r);
  d.sun = toWorld(sunP); d.sunK = 1.9f * r;
  d.time = time; d.life = sat(lifeAvg * 1.6f);
  if (bangT < 0) d.flash = 0;

  // Alberi e case: rifatti solo quando qualcosa cresce
  if (d.planetDirty) {
    for (auto& v : d.planet) v.clear();
    const Palette& P = d.pal;
    for (const Site& s : sites) {
      if (s.g < .02f) continue;
      V3 t = rot(axisAngle(s.n, s.rot), perp(s.n)), b = cross(t, s.n);
      float k = .050f * s.size * s.g;
      V3 col = mix(P.lush, P.grass, s.type == M_PALM ? .75f : s.type == M_ROUND ? .45f : .08f) * s.tint;
      if (s.blossom) col = mix(lin(1, .66f, .80f), lin(1, .90f, .95f), s.tint.x - .7f);
      d.planet[s.type].push_back(makeInst(s.n * s.r, t * k, s.n * k, b * k, col));
    }
    for (const Village& v : villages) for (const House& h : v.houses) {
      float g = h.g * (1 + .35f * std::sin(h.g * PI)), k = h.size * g;
      V3 t = rot(axisAngle(h.n, h.rot), perp(h.n)), b = cross(t, h.n);
      d.planet[h.type].push_back(makeInst(h.n * h.r, t * k, h.n * k, b * k, h.tint));
    }
  }
  // Tutto cio' che si muove sul pianeta: base (n, avanti) -> mondo
  auto place = [&](MeshId m, V3 n, V3 fwd, float alt, float size, V3 tint, float emis = 0) {
    V3 y = rot(pq, n), z = rot(pq, norm(fwd - n * dot(fwd, n))), x = cross(y, z);
    float k = size * r;
    d.world[m].push_back(makeInst(toWorld(y * alt), x * k, y * k, z * k, tint, emis));
  };
  for (const Boat& b : boats) place(M_BOAT, b.n, b.dir, 1.006f + .003f * std::sin(time * 2 + b.n.x * 20), .062f, b.tint);
  for (const Balloon& b : balloons) {
    place(M_BALLOON, b.n, b.drift, 1.05f + b.alt, .105f * sat(b.t * .5f), b.tint);
    point(toWorld(rot(pq, b.n) * (1.05f + b.alt + .025f)), r * .05f, WARM, .35f + .25f * std::sin(b.t * 3));
  }
  for (const Whale& w : whale) if (w.on) {
    float a = w.t * .42f, alt = 1 + .30f * std::sin(PI * w.t) - .07f;
    V3 ax = cross(w.n, w.dir), n = rot(axisAngle(ax, a), w.n), f = rot(axisAngle(ax, a), w.dir);
    float pitch = std::cos(PI * w.t) * 1.05f;
    V3 fw = norm(f * std::cos(pitch) + n * std::sin(pitch)), up = norm(cross(fw, ax));
    V3 y = rot(pq, up), z = rot(pq, fw), x = cross(y, z);
    float k = .26f * r;
    d.world[M_WHALE].push_back(makeInst(toWorld(rot(pq, n) * alt), x * k, y * k, z * k));
  }
  // Fasci dei fari, solo di notte
  for (const Village& v : villages) for (const House& h : v.houses) if (h.type == M_LIGHTHOUSE && h.g >= 1) {
    V3 n = rot(pq, h.n), p = n * (h.r + 1.53f * h.size);
    float night = 1 - smooth(-.05f, .25f, dot(n, norm(sunP - p)));
    if (night < .05f) continue;
    V3 t = perp(n), b = cross(n, t); float a = time * .9f + h.rot;
    V3 q = t * std::cos(a) + b * std::sin(a);
    point(toWorld(p), r * .06f, WARM, night);
    for (float s : {-1.f, 1.f}) d.lines.push_back({toWorld(p), r * .006f, toWorld(p + q * (s * .42f) + n * .02f), r * .050f, WARM.x, WARM.y, WARM.z, night * .32f});
  }

  // Sole
  V3 sw = toWorld(sunP);
  float sr = r * .20f;
  d.world[M_BALL].push_back(makeInst(sw, {sr, 0, 0}, {0, sr, 0}, {0, 0, sr}, {1, .66f, .26f}, 2.2f));
  point(sw, sr * 5.5f, {1, .55f, .20f}, .50f); point(sw, sr * 2.2f, {1, .75f, .40f}, .55f);
  for (int i = 0; i < 9; i++) { float a = i * 2.4f + time * .15f, l = 1.35f + .30f * std::sin(time * 1.7f + i * 1.9f); V3 fr = norm(head - sw), t = perp(fr), b = cross(fr, t), q = t * std::cos(a) + b * std::sin(a); d.lines.push_back({sw + q * (sr * .95f), sr * .16f, sw + q * (sr * l), sr * .02f, 1, .62f, .28f, .5f}); }
  // Luna
  V3 mw = toWorld(moonP); float mr = r * .13f;
  d.world[M_BALL].push_back(makeInst(mw, {mr, 0, 0}, {0, mr, 0}, {0, 0, mr}, {.78f, .78f, .86f}, 0, .1f));
  const V3 cr[4] = {{.5f, .4f, .7f}, {-.6f, .2f, .6f}, {.1f, -.6f, .7f}, {-.2f, .7f, .5f}};
  for (V3 c : cr) { V3 n = norm(c); float k = mr * .30f; d.world[M_BALL].push_back(makeInst(mw + n * (mr * .80f), {k, 0, 0}, {0, k, 0}, {0, 0, k}, {.62f, .62f, .72f}, 0, .1f)); }
  point(mw, mr * 2.4f, ICE, .10f);
  // Nuvole
  const float puff[14][4] = {{0, .02f, 0, .20f}, {.19f, -.01f, .05f, .165f}, {-.20f, 0, -.04f, .170f}, {.10f, .11f, -.07f, .145f}, {-.09f, .12f, .06f, .150f}, {.06f, -.02f, .17f, .145f}, {-.05f, -.02f, -.18f, .145f},
                             {.33f, -.04f, 0, .105f}, {-.34f, -.03f, .03f, .110f}, {-.15f, -.02f, .15f, .125f}, {.18f, 0, -.14f, .125f}, {.01f, .19f, -.01f, .105f}, {-.25f, .07f, .05f, .105f}, {.25f, .07f, -.03f, .105f}};
  for (int i = 0; i < 3; i++) {
    Cloud& c = cloud[i];
    float g = .55f + .45f * c.water;
    V3 tint = mix({1.f, 1.f, 1.02f}, {.50f, .56f, .68f}, c.rain * .8f) * (.80f + .2f * c.water);
    d.clouds[i] = toWorld(c.p); d.cloudR[i] = r * .34f * g;
    for (int k = 0; k < 14; k++) {
      V3 o = rot(c.q, V3{puff[k][0], puff[k][1], puff[k][2]}) * g;
      float s = puff[k][3] * g * (1 + .06f * std::sin(time * 1.1f + k * 1.7f + c.phase)) * r;
      V3 x = rot(c.q, {s, 0, 0}), y = rot(c.q, {0, s * .86f, 0}), z = rot(c.q, {0, 0, s});
      Inst in1 = makeInst(toWorld(c.p + o), x, y, z, tint, 0, 1);
      in1.e[3] = (float)(i + 1);
      d.world[M_BALL].push_back(in1);
    }
  }
  // Meteore
  for (const Meteor& m : meteor) if (m.state) {
    V3 p = toWorld(m.p); float k = std::max(.014f, m.size * r) * (m.state == 2 ? .8f : 1.f);
    d.world[M_ROCK].push_back(makeInst(p, rot(m.q, {k, 0, 0}), rot(m.q, {0, k, 0}), rot(m.q, {0, 0, k}), {1, 1, 1}, m.state == 1 ? .25f : .5f));
    V3 c = m.state == 1 ? EMBER : STAR;
    point(p, k * 3.6f, c, .8f);
    if (m.state == 1) {
      V3 t = p - m.v * (r * .75f);
      d.lines.push_back({p, k * 1.0f, t, k * .1f, 1, .5f, .2f, .75f});
      ring(p, norm(head - p), k * (2.6f + .5f * std::sin(time * 8)), .0016f, WARM, .55f, 20);
    }
  }
  // Razzo
  if (rocketPhase > 0) {
    float g = rocketPhase == 1 ? smooth(0, 9, rocketT) : 1, k = r * .16f * std::max(.02f, g);
    V3 y = rocketUp, x = perp(y), z = cross(x, y);
    d.world[M_ROCKET].push_back(makeInst(toWorld(rocketP), x * k, y * k, z * k));
    if (rocketPhase < 3) point(toWorld(rocketP + rocketUp * (.2f * g)), r * .06f, {1, .3f, .25f}, .5f + .5f * std::sin(time * 7));
    if (rocketPhase >= 2 && rocketPhase < 6) point(toWorld(rocketP), r * .09f, WARM, .8f);
  }
  // Particelle
  for (const Particle& p : parts) {
    float a = sat(p.life / p.max * 1.6f);
    if (p.kind == 2) d.lines.push_back({toWorld(p.p), r * .006f, toWorld(p.p - p.v * .035f), r * .002f, p.c.x, p.c.y, p.c.z, .55f});
    else point(toWorld(p.p), p.size * r, p.c, a * .9f);
  }
  // Mondi completati: brillano lontani, sopra la testa del pianeta
  for (size_t i = 0; i < gallery.size() && i < 12; i++) {
    float a = -.62f + .21f * (i % 7), e = .55f + .20f * (i / 7);
    V3 f = norm(V3{planetPos.x - head.x, 0, planetPos.z - head.z}), rt = cross(f, {0, 1, 0});
    V3 p = head + (f * std::cos(a) + rt * std::sin(a)) * (2.3f * std::cos(e)) + V3{0, 2.3f * std::sin(e), 0};
    Palette g = palette(gallery[i]); float k = .055f;
    d.world[M_BALL].push_back(makeInst(p, {k, 0, 0}, {0, k, 0}, {0, 0, k}, mix(g.grass, g.shallow, .4f) * 1.4f, 0, .4f));
    point(p, k * 2.6f, g.atmo, .35f);
  }
  // Anello stanza/cosmo
  if (in.canRoom && bangT < 0) {
    V3 p = ringWorld(), n = norm(head - p);
    float k = r * .22f, pu = .7f + .3f * std::sin(time * 2);
    ring(p, n, k, .0022f, wantRoom ? WARM : ICE, .8f * pu, 32); ring(p, n, k * .86f, .0012f, {1, 1, 1}, .4f, 32);
    V3 rt = norm(cross({0, 1, 0}, n));
    drawText(wantRoom ? "COSMO" : "STANZA", p, rt, cross(n, rt), .011f, 1, .8f, wantRoom ? ICE : WARM);
  }
  // Cosa posso prendere? Un anello sottile lo dice.
  auto halo = [&](int kind, int idx, float al) {
    V3 c; float q;
    if (kind == K_SUN) { c = sw; q = r * .30f; } else if (kind == K_MOON) { c = mw; q = r * .20f; }
    else if (kind == K_CLOUD) { c = toWorld(cloud[idx].p); q = r * .48f; } else return;
    ring(c, norm(head - c), q * (1 + .04f * std::sin(time * 5)), .0018f, WARM, al);
  };
  for (const Hand& h : hand) if (h.active && !h.held) halo(h.hover, h.hidx, .8f);
  if (msg.t < msg.dur) {
    float pu = .30f + .30f * std::sin(time * 3.2f);
    if (msg.id == 1) for (int i = 0; i < 3; i++) halo(K_CLOUD, i, pu);
    if (msg.id == 3) halo(K_SUN, 0, pu);
  }
  if (bangCharge > 0) ring(planetPos, toHead, r * (1.9f - .5f * bangCharge), .003f, {1, 1, 1}, sat(bangCharge));
  // Testo: dietro e sopra il pianeta, rivolto verso gli occhi
  if (!msg.text.empty() && msg.t < msg.dur) {
    float a = std::min(sat(msg.t * 1.5f), sat((msg.dur - msg.t) * 1.2f));
    V3 f = planetPos - head; f.y = 0; f = norm(f);
    V3 p = head + f * .95f; p.y = std::max(planetPos.y + r * 2.9f, head.y + (in.flat ? .235f : .36f));
    V3 n = norm(head - p), rt = norm(cross({0, 1, 0}, n)), up = cross(n, rt);
    float big = msg.id == 16 || msg.id == 17 ? .062f : .038f;
    drawText(msg.text, p, rt, up, big, sat(msg.t / 1.4f), a, STAR);
    if (!msg.sub.empty()) drawText(msg.sub, p - up * (big * 1.55f), rt, up, .019f, sat((msg.t - .7f) / 1.2f), a * .8f, ICE);
  }
  for (const Hand& h : hand) drawHand(h);
  planetPos = keep;
}

// ================================================================ salvataggio

namespace {
constexpr uint32_t SAVE_MAGIC = 0x314D4C50;  // "PLM1"
struct SaveHead { uint32_t magic, seed; int32_t pal, villages, gallery; uint32_t milestones; int32_t complete, tutorial, worlds, hint; };
struct SaveVillage { int32_t cell, target, light; };
}  // namespace

void Game::save() {
  if (path.empty()) return;
  std::string tmp = path + ".tmp";  // scrittura atomica: un'interruzione non rovina il mondo salvato
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) return;
  SaveHead h{SAVE_MAGIC, seed, palId, (int32_t)villages.size(), (int32_t)gallery.size(), milestones, complete, tutorial, worlds, hintMeteor};
  bool ok = std::fwrite(&h, sizeof h, 1, f) == 1;
  std::vector<uint8_t> b(NV * 2);
  for (int i = 0; i < NV; i++) { b[i * 2] = (uint8_t)(cells[i].life * 255); b[i * 2 + 1] = (uint8_t)(cells[i].m * 255); }
  ok = ok && std::fwrite(b.data(), b.size(), 1, f) == 1;
  for (const Village& v : villages) { SaveVillage s{v.cell, v.target, v.lighthouse}; ok = ok && std::fwrite(&s, sizeof s, 1, f) == 1; }
  for (int g : gallery) { int32_t x = g; ok = ok && std::fwrite(&x, 4, 1, f) == 1; }
  ok = std::fclose(f) == 0 && ok;
  if (ok) { std::remove(path.c_str()); std::rename(tmp.c_str(), path.c_str()); }
  else std::remove(tmp.c_str());
}

bool Game::load() {
  if (path.empty()) return false;
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  SaveHead h{};
  std::vector<uint8_t> b(NV * 2);
  std::vector<SaveVillage> vs;
  std::vector<int> gal;
  bool ok = std::fread(&h, sizeof h, 1, f) == 1 && h.magic == SAVE_MAGIC && h.villages >= 0 && h.villages <= 6 && h.gallery >= 0 && h.gallery < 10000 && h.pal >= 0 &&
            std::fread(b.data(), b.size(), 1, f) == 1;
  for (int i = 0; ok && i < h.villages; i++) { SaveVillage s{}; ok = std::fread(&s, sizeof s, 1, f) == 1 && s.cell >= 0 && s.cell < NV && s.target >= 0 && s.target < 32; vs.push_back(s); }
  for (int i = 0; ok && i < h.gallery; i++) { int32_t x = 0; ok = std::fread(&x, 4, 1, f) == 1 && x >= 0; gal.push_back(x); }
  std::fclose(f);
  if (!ok) return false;
  newWorld(h.seed, h.pal);
  for (int i = 0; i < NV; i++) { cells[i].life = cells[i].h > 0 ? b[i * 2] / 255.f : 0; cells[i].m = b[i * 2 + 1] / 255.f; cells[i].sun = .4f; }
  for (const SaveVillage& s : vs) {
    Village v{};
    v.cell = s.cell; v.n = cells[s.cell].n; v.target = s.target; v.lighthouse = s.light != 0; v.timer = .3f;
    villages.push_back(v);
    for (Site& t : sites) if (dot(t.n, v.n) > std::cos(.15f)) t.blocked = true;
  }
  gallery = gal;
  milestones = h.milestones; complete = h.complete != 0; tutorial = h.tutorial; worlds = h.worlds; hintMeteor = h.hint;
  if (complete) { rocketPhase = 6; rocketVillage = 0; if (villages.empty()) rocketPhase = 0; }
  return true;
}

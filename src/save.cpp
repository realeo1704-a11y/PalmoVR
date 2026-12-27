// PALMO - salvataggi. "PLM3" conserva tutte le galassie con i loro mondi; "PLM1" (0.1) e "PLM2" (0.2) si aprono ancora.
#include <cstdio>
#include <cstring>

#include "game.h"
#include "game_util.h"

namespace {
constexpr uint32_t SAVE_1 = 0x314D4C50, SAVE_2 = 0x324D4C50, SAVE_3 = 0x334D4C50;
constexpr uint32_t FIRST_SEED = 20261227u;
inline uint32_t nextSeed(uint32_t s) { return s * 1664525u + 1013904223u; }  // cosi' la 0.1 passava da un mondo al successivo

struct Old1 { uint32_t magic, seed; int32_t pal, villages, gallery; uint32_t milestones; int32_t complete, tutorial, worlds, hint; };
struct Old2 { uint32_t recipes, learned; int32_t fish, bestWave, bestScore, room, bodies, spare[9]; };
struct OldBody { int32_t type, home; V3 p, v; float m, r, food; struct { int32_t a, b, c; uint32_t seed; } look; };

struct Head { uint32_t magic, version, learned, nextId, homeId; int32_t tutorial, hint, room, cur, gals, constels, worlds, spare[8]; };
struct GalHead { uint32_t id; float hue; int32_t bodies, vines; char name[24]; };
struct BodyRec { int32_t type; uint32_t id, parent; V3 p, v, col; Q q; float m, r, food, ang, orbR; int32_t world; };
struct WorldRec { uint32_t seed; Genes g; float temp, giant, age; int32_t giantCell, giantType; uint32_t milestones; int32_t complete, met, vill; };

struct File {
  FILE* f = nullptr; bool ok = true;
  void w(const void* p, size_t n) { ok = ok && (!n || std::fwrite(p, n, 1, f) == 1); }
  bool r(void* p, size_t n) { ok = ok && (!n || std::fread(p, n, 1, f) == 1); return ok; }
  template <class T> void put(const T& t) { w(&t, sizeof t); }
  template <class T> bool get(T& t) { return r(&t, sizeof t); }
};
// Fiumi, impronte e alberi piantati: in fondo al file, un mondo dopo l'altro. I versi stanno in tre numeri da 16 bit.
struct Dir16 { int16_t x, y, z; };
inline Dir16 pack(V3 n) { auto k = [](float a) { return (int16_t)std::lround(clampf(a, -1, 1) * 32000); }; return {k(n.x), k(n.y), k(n.z)}; }
inline V3 unpack(Dir16 d) { return norm(V3{(float)d.x, (float)d.y, (float)d.z}); }
void putDirs(File& F, const std::vector<V3>& v) { F.put((int32_t)v.size()); for (V3 n : v) F.put(pack(n)); }
bool getDirs(File& F, std::vector<V3>& v, int most) { int32_t n = 0; if (!F.get(n) || n < 0 || n > most) return false; for (int i = 0; i < n; i++) { Dir16 d{}; if (!F.get(d)) return false; v.push_back(unpack(d)); } return true; }
void putNature(File& F, const World& w) {
  const int32_t n[3] = {(int32_t)w.rivers.size(), (int32_t)w.prints.size(), (int32_t)w.plants.size()}; F.put(n);
  for (const River& r : w.rivers) putDirs(F, r.p);
  for (const Print& p : w.prints) { F.put(p.hue); putDirs(F, p.p); }
  for (const Plant& p : w.plants) F.put(p);
}
bool getNature(File& F, World& w) {
  int32_t n[3] = {0, 0, 0}; if (!F.get(n) || n[0] < 0 || n[0] > 32 || n[1] < 0 || n[1] > 32 || n[2] < 0 || n[2] > 64) return false;
  for (int i = 0; i < n[0]; i++) { River r; if (!getDirs(F, r.p, 400)) return false; r.done = true; if (r.p.size() > 1) w.rivers.push_back(std::move(r)); }
  for (int i = 0; i < n[1]; i++) { Print p; p.g = 1; if (!F.get(p.hue) || !getDirs(F, p.p, 400)) return false; p.hue = std::isfinite(p.hue) ? sat(p.hue) : 0; w.prints.push_back(std::move(p)); }
  for (int i = 0; i < n[2]; i++) { Plant p; if (!F.get(p) || p.type < 0 || p.type >= MESH_COUNT || !std::isfinite(p.n.x + p.n.y + p.n.z + p.rot + p.size + p.g + p.hue)) return false; p.n = norm(p.n); p.size = clampf(p.size, .2f, 2); p.g = sat(p.g); p.hue = sat(p.hue); w.plants.push_back(p); }
  return true;
}
// La 0.1.2 teneva i disegni sul fondo del cielo, come direzioni. La figura resta la stessa, ma entra nella galassia.
void fromSky(const Constel& c, Constel& to) {
  V3 m{}; for (const V3& s : c.stars) m += norm(s); m = len(m) > .1f * c.stars.size() ? norm(m) : V3{0, 0, -1};
  const V3 x = norm(cross(m, V3{0, 1, 0}) + V3{1e-4f, 0, 0}), y = cross(x, m); std::vector<V3> a; float wide = 0;
  for (const V3& s : c.stars) { const V3 q = norm(s); const float u = dot(q, x), v = dot(q, y), h = std::sqrt(u * u + v * v), g = std::atan2(h, dot(q, m)); a.push_back(h > 1e-5f ? V3{u / h * g, v / h * g, 0} : V3{}); wide = std::max(wide, g); }
  const float k = std::min(1.f, .45f / std::max(.01f, wide)), yaw = clampf(std::atan2(m.x, -m.z), -.40f, .40f), up = clampf(std::asin(clampf(m.y, -1, 1)), -.40f, .20f); const int n = (int)to.stars.size();
  for (const V3& s : a) { const float w = yaw + s.x * k, h = up + s.y * k; to.stars.push_back(V3{0, .22f, .95f} + V3{std::sin(w) * std::cos(h), std::sin(h), -std::cos(w) * std::cos(h)} * .82f); }
  for (const auto& l : c.links) to.links.push_back({l.first + n, l.second + n});
}
inline bool fin(V3 v, float lim) { return std::isfinite(v.x + v.y + v.z) && len(v) < lim; }
}  // namespace

void Game::save() {
  if (path.empty() || gals.empty()) return;
  if (level == WORLD) storeHome();
  const std::string tmp = path + ".tmp";  // scrittura atomica: un'interruzione non rovina i mondi salvati
  File F; F.f = std::fopen(tmp.c_str(), "wb"); if (!F.f) return;
  Head h{}; h.magic = SAVE_3; h.version = 2; h.learned = learned; h.nextId = nextId; h.homeId = homeId; h.tutorial = tutorial; h.hint = hintMeteor; h.room = wantRoom || !in.canRoom; h.cur = cur; h.gals = (int32_t)gals.size(); h.constels = (int32_t)gals.size(); h.worlds = worlds;
  F.put(h);
  for (const Galaxy& g : gals) {
    std::vector<const Body*> bs; for (const Body& b : g.bodies) if (!b.gone && !b.birth && b.type != B_DUST) bs.push_back(&b);
    GalHead gh{}; gh.id = g.id; gh.hue = g.hue; gh.bodies = (int32_t)bs.size(); gh.vines = (int32_t)g.vines.size(); std::strncpy(gh.name, g.name.c_str(), sizeof gh.name - 1); F.put(gh);
    for (const Body* b : bs) {
      BodyRec r{b->type, b->id, b->parent, rot(conj(frame), b->p - galC), rot(conj(frame), b->v), b->col, b->q, b->m, b->r, b->food, b->ang, b->orbR, b->w ? 1 : 0}; F.put(r);
      if (!b->w) continue; const World& w = *b->w;
      WorldRec wr{w.seed, w.g, w.temp, w.giant, w.age, w.giantCell, w.giantType, w.milestones, w.complete, w.met, (int32_t)w.vill.size()}; F.put(wr);
      std::vector<uint8_t> c(NM * 2); for (int i = 0; i < NM; i++) { c[i * 2] = (uint8_t)(sat(w.c[i].life) * 255); c[i * 2 + 1] = (uint8_t)(sat(w.c[i].m) * 255); }
      F.w(c.data(), c.size()); F.w(w.vill.data(), w.vill.size() * sizeof(VillageSeed));
    }
    for (const Vine& v : g.vines) F.put(v);
  }
  for (const Galaxy& g : gals) { const Constel& c = g.ink; const int32_t n[2] = {(int32_t)c.stars.size(), (int32_t)c.links.size()}; F.put(n); F.w(c.stars.data(), c.stars.size() * sizeof(V3)); for (const auto& l : c.links) { const int32_t k[2] = {l.first, l.second}; F.put(k); } }
  for (const Galaxy& g : gals) for (const Body& b : g.bodies) if (!b.gone && !b.birth && b.type != B_DUST && b.w) putNature(F, *b.w);
  const bool ok = std::fclose(F.f) == 0 && F.ok;
  if (ok) { std::remove(path.c_str()); std::rename(tmp.c_str(), path.c_str()); } else std::remove(tmp.c_str());
}

bool Game::load() {
  if (path.empty()) return false;
  File F; F.f = std::fopen(path.c_str(), "rb"); if (!F.f) return false;
  uint32_t magic = 0; F.get(magic); std::rewind(F.f);
  bool done = false;
  gals.clear(); home.reset(); homeId = 0; nextId = 1; slotUsed[0] = slotUsed[1] = 0;

  if (F.ok && magic == SAVE_3) {
    Head h{}; bool ok = F.get(h) && (h.version == 1 || h.version == 2) && h.gals > 0 && h.gals <= 16 && h.constels >= 0 && h.constels <= 64 && h.cur >= 0 && h.cur < h.gals && (h.version == 1 || h.constels == h.gals);
    for (int i = 0; ok && i < h.gals; i++) {
      GalHead gh{}; ok = F.get(gh) && gh.bodies >= 0 && gh.bodies <= 80 && gh.vines >= 0 && gh.vines <= 32 && std::isfinite(gh.hue); if (!ok) break;
      gh.name[sizeof gh.name - 1] = 0; Galaxy g; g.id = gh.id; g.hue = gh.hue; g.name = gh.name;
      for (int k = 0; ok && k < gh.bodies; k++) {
        BodyRec r{}; ok = F.get(r) && r.type >= 0 && r.type <= B_MOON && fin(r.p, 20) && fin(r.v, 20) && fin(r.col, 20) && std::isfinite(r.m + r.r + r.food + r.ang + r.orbR + r.q.x + r.q.y + r.q.z + r.q.w) && r.r > 0 && r.r < .3f; if (!ok) break;
        Body b; b.type = r.type; b.id = r.id; b.parent = r.parent; b.p = galC + rot(frame, r.p); b.v = rot(frame, r.v); b.col = r.col; b.q = normq(r.q); b.m = r.m; b.r = r.r; b.food = r.food; b.ang = r.ang; b.orbR = r.orbR; b.t = 99;
        if (r.world) {
          WorldRec w{}; ok = F.get(w) && w.g.flora >= 0 && w.g.flora <= 4 && w.g.pal >= 0 && std::isfinite(w.g.leaf + w.g.sea + w.g.glow + w.temp + w.giant + w.age) && w.giantCell >= -1 && w.giantCell < NM && w.vill >= 0 && w.vill <= 6; if (!ok) break;
          b.w = makeWorld(w.seed, w.g, 0); World& o = *b.w; std::vector<uint8_t> c(NM * 2); ok = F.r(c.data(), c.size()); float s = 0; int n = 0;
          for (int q = 0; q < NM; q++) { o.c[q].life = c[q * 2] / 255.f; if (o.c[q].h > 0) { s += o.c[q].life; n++; } o.c[q].m = c[q * 2 + 1] / 255.f; } o.life = n ? s / n : 0;
          o.temp = clampf(w.temp, -1.3f, 1.6f); o.giant = sat(w.giant); o.giantCell = w.giantCell; o.giantType = w.giantType == M_BLOOM ? M_BLOOM : M_GIANT; if (o.giantCell < 0) o.giant = 0; o.age = w.age; o.milestones = w.milestones; o.complete = w.complete != 0; o.met = w.met != 0; o.acc = 1;
          o.vill.resize((size_t)w.vill); ok = ok && F.r(o.vill.data(), o.vill.size() * sizeof(VillageSeed)); for (const VillageSeed& v : o.vill) ok = ok && v.cell >= 0 && v.cell < NV && v.target >= 0 && v.target < 32;
          for (MTree& t : o.trees) t.g = o.c[t.cell].life > t.thr * .8f ? .8f : 0;
        }
        g.bodies.push_back(std::move(b));
      }
      for (int k = 0; ok && k < gh.vines; k++) { Vine v{}; ok = F.get(v) && std::isfinite(v.g); g.vines.push_back(v); }
      gals.push_back(std::move(g));
    }
    for (int i = 0; ok && i < h.constels; i++) {
      int32_t n[2]; ok = F.get(n) && n[0] >= 0 && n[0] <= 1000 && n[1] >= 0 && n[1] <= 4000; if (!ok) break; Constel c; c.stars.resize((size_t)n[0]); ok = F.r(c.stars.data(), c.stars.size() * sizeof(V3)); for (V3& s : c.stars) { ok = ok && fin(s, 9); }
      for (int k = 0; ok && k < n[1]; k++) { int32_t l[2]; ok = F.get(l) && l[0] >= 0 && l[0] < n[0] && l[1] >= 0 && l[1] < n[0]; c.links.push_back({l[0], l[1]}); }
      if (!ok) break;
      if (h.version == 2) gals[(size_t)i].ink = std::move(c); else if (!c.stars.empty()) fromSky(c, gals[(size_t)h.cur].ink);
    }
    if (h.version == 2) for (Galaxy& g : gals) for (Body& b : g.bodies) if (ok && b.w) ok = getNature(F, *b.w);
    if (ok) {
      cur = h.cur; nextId = h.nextId; learned = h.learned; tutorial = h.tutorial; hintMeteor = h.hint; wantRoom = h.room != 0; worlds = h.worlds;
      for (const Galaxy& g : gals) { nextId = std::max(nextId, g.id + 1); for (const Body& b : g.bodies) nextId = std::max(nextId, b.id + 1); }
      homeId = h.homeId; Body* b = body(homeId); if (!b || !b->w) { b = nullptr; for (Body& k : bodies()) if (k.w && (!b || k.w->life > b->w->life)) b = &k; }
      if (!b) {  // nessun mondo in questa galassia: se ne offre uno nuovo, senza buttare via il resto
        Genes g; g.pal = (int)(nextId % 4); Body k; k.type = B_PLANET; k.r = .042f; k.m = .030f; k.w = makeWorld(FIRST_SEED + nextId * 7919u, g, 0); k.p = galC + rot(frame, {.42f, 0, .06f}); const uint32_t id = addBody(k); circularize(*body(id), 1); b = body(id);
      }
      if (b) { homeId = b->id; home = b->w; loadHome0(); sunP = norm(sunP) * clampf(orbitFor(2.62f, home->temp), 1.62f, 4.3f); done = true; }
    }
  } else if (F.ok && (magic == SAVE_1 || magic == SAVE_2)) {
    Old1 h{}; Old2 m{}; std::vector<uint8_t> b(NV * 2); std::vector<VillageSeed> vs; std::vector<int32_t> old; std::vector<OldBody> obs;
    bool ok = F.get(h) && h.villages >= 0 && h.villages <= 6 && h.gallery >= 0 && h.gallery < 10000 && h.pal >= 0;
    if (ok && magic == SAVE_2) ok = F.get(m) && m.bodies >= 0 && m.bodies <= 64;
    ok = ok && F.r(b.data(), b.size());
    for (int i = 0; ok && i < h.villages; i++) { VillageSeed s{}; ok = F.get(s) && s.cell >= 0 && s.cell < NV && s.target >= 0 && s.target < 32; vs.push_back(s); }
    for (int i = 0; ok && i < h.gallery; i++) { int32_t x = 0; ok = F.get(x) && x >= 0; old.push_back(x); }
    for (int i = 0; ok && i < m.bodies; i++) { OldBody s{}; ok = F.get(s); obs.push_back(s); }
    if (ok) {
      gals.push_back({}); cur = 0; initGalaxy(gals[0], true);
      Genes g; g.pal = h.pal % 4; g.glow = .47f; Body k; k.type = B_PLANET; k.r = .042f; k.m = .030f; k.w = makeWorld(h.seed, g, 0); World& w = *k.w;
      for (int i = 0; i < NM; i++) { if (w.c[i].h > 0) w.c[i].life = b[i * 2] / 255.f; w.c[i].m = b[i * 2 + 1] / 255.f; }
      w.vill = vs; w.milestones = h.milestones; w.complete = h.complete != 0; w.met = true; k.p = galC + rot(frame, {.42f, 0, .06f}); homeId = addBody(k); home = body(homeId)->w; tutorial = h.tutorial; worlds = h.worlds; hintMeteor = h.hint; wantRoom = m.room != 1;
      loadHome0();
      for (int i = 0; i < NV; i++) if (cells[i].h > 0) { cells[i].life = b[i * 2] / 255.f; cells[i].m = b[i * 2 + 1] / 255.f; }  // qui i dati a piena risoluzione ci sono: niente interpolazione
      // I puntini nello sfondo erano mondi schiacciati: si ricalcolano le loro terre e tornano pianeti veri.
      std::vector<uint32_t> chain{FIRST_SEED}; while ((int)chain.size() <= h.pal && chain.size() < 4000) chain.push_back(nextSeed(chain.back()));
      const bool known = (int)chain.size() > h.pal && chain[h.pal] == h.seed; int n = 0;
      for (int32_t p : old) { if (n >= 12) break; Genes q; q.pal = p % 4; q.glow = hash1((uint32_t)p + 3u); const uint32_t sd = known && p < h.pal ? chain[p] : (uint32_t)(hash1((uint32_t)p * 7u + 1u) * 1e9f); Body o; o.type = B_PLANET; o.r = .036f; o.m = .026f; o.w = makeWorld(sd, q, .75f); o.w->complete = true; o.w->met = true; const float a = 2.4f * n + 1.2f; o.p = galC + rot(frame, V3{std::cos(a), 0, std::sin(a)} * (.34f + .035f * n)); const uint32_t id = addBody(o); circularize(*body(id), 1); n++; }
      if (n && old.size()) learned &= ~(1u << L_OLD);
      for (const OldBody& s : obs) if (s.type == 0 && !s.home && n < 13 && fin(s.p, 9)) { Genes q; q.pal = std::abs(s.look.a) % 4; q.leaf = .13f * (std::abs(s.look.b) % 6) - .3f; q.glow = hash1(s.look.seed); Body o; o.type = B_PLANET; o.r = clampf(s.r * 1.3f, .026f, .044f); o.m = o.r * .8f; o.w = makeWorld(s.look.seed * 977u + 13u, q, .25f); o.p = galC + rot(frame, s.p); const uint32_t id = addBody(o); circularize(*body(id), 1); n++; }
      circularize(*body(homeId), 1); done = true;
    }
  }
  std::fclose(F.f);
  if (!done) { gals.clear(); home.reset(); homeId = 0; }
  return done;
}

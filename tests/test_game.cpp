// Prove della simulazione e dell'audio, senza grafica: un "giocatore" muove davvero le mani.
// Uso: test_game [nome]  (senza argomenti le esegue tutte)
#include <cstdio>
#include <cstring>
#include <memory>

#include "../src/audio.h"
#include "../src/game.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; std::printf("  FALLITO %s:%d  %s  ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::puts(""); } } while (0)

struct Player {
  std::unique_ptr<Game> g{new Game};
  FrameInput in;
  explicit Player(const char* save = nullptr) { g->init(save); in.dt = 1.f / 72; in.canRoom = true; step(1); }
  void step(int n = 1) { for (int i = 0; i < n; i++) { g->update(in); in.toggleRoom = false; } }
  // Mette il punto di presa della mano s esattamente in p (compensando l'offset del controller).
  void at(int s, V3 p) { HandInput& h = in.hand[s]; h.active = true; h.pos = p - rot(h.rot, V3{s ? -.018f : .018f, -.040f, -.012f}); }
  void grip(int s, bool on) { in.hand[s].squeeze = on ? 1.f : 0.f; }
  void move(int s, V3 to, float sec) {
    V3 a = g->hand[s].p; int n = std::max(1, (int)(sec * 72));
    for (int i = 1; i <= n; i++) { at(s, mix(a, to, (float)i / n)); step(); }
  }
  bool finite() const {
    auto ok = [](V3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && len(v) < 1e4f; };
    for (const Cell& c : g->cells) if (!std::isfinite(c.life + c.m + c.sun + c.scorch) || c.life < 0 || c.life > 1) return false;
    for (const Particle& p : g->parts) if (!ok(p.p)) return false;
    for (const auto& l : g->draw.world) for (const Inst& i : l) for (float f : i.m) if (!std::isfinite(f)) return false;
    for (const GPoint& p : g->draw.pts) if (!ok(p.p) || !std::isfinite(p.size + p.a)) return false;
    for (const GLine& p : g->draw.lines) if (!ok(p.p0) || !ok(p.p1)) return false;
    return ok(g->planetPos) && ok(g->sunP) && ok(g->rocketP);
  }
};

static void testWorld() {
  for (uint32_t s = 1; s <= 12; s++) {
    Game g; g.init(nullptr); g.newWorld(s * 7919, (int)s);
    int land = 0; for (const Cell& c : g.cells) land += c.h > 0;
    CHECK(land > NV * .40f && land < NV * .52f, "terra %d", land);
    CHECK(g.sites.size() > 700 && g.sites.size() < 2200, "alberi possibili %d", (int)g.sites.size());
    Rng r(s);
    for (int k = 0; k < 200; k++) {  // la discesa sui vicini deve trovare la cella giusta
      V3 d = r.dir(); int a = g.nearest(d, r.i(NV)), b = 0;
      for (int i = 0; i < NV; i++) if (dot(g.cells[i].n, d) > dot(g.cells[b].n, d)) b = i;
      CHECK(a == b, "nearest %d %d", a, b);
    }
  }
}

static void testGrab() {
  Player p; Game& g = *p.g;
  p.step(200);
  CHECK(g.msg.text == "PRENDI UNA NUVOLA", "messaggio '%s'", g.msg.text.c_str());
  for (int s = 0; s < 2; s++) p.at(s, {s ? .3f : -.3f, -.3f, -.2f});
  // Nuvola: presa, portata sul pianeta, piove
  p.at(1, g.toWorld(g.cloud[0].p)); p.step(3);
  CHECK(g.hand[1].hover == K_CLOUD && g.hand[1].hidx == 0, "hover %d", g.hand[1].hover);
  p.at(1, g.toWorld(g.cloud[0].p)); p.grip(1, true); p.step(3);
  CHECK(g.hand[1].kind == K_CLOUD, "kind %d", g.hand[1].kind);
  p.move(1, g.toWorld({0, 1.5f, .5f}), .6f); p.step(72 * 4);
  CHECK(g.watered > .02f, "acqua %.3f", g.watered);
  CHECK(g.cloud[0].water < .85f, "la nuvola si svuota %.2f", g.cloud[0].water);
  p.grip(1, false); p.step(2);
  CHECK(g.hand[1].kind == K_NONE, "rilascio");
  // Sole
  p.at(1, g.toWorld(g.sunP)); p.step(2); p.grip(1, true); p.step(3);
  CHECK(g.hand[1].kind == K_SUN, "sole %d", g.hand[1].kind);
  p.move(1, g.toWorld({2.4f, 1.f, 1.5f}), .8f);
  CHECK(g.sunP.x > 1.5f, "sole spostato %.2f", g.sunP.x);
  p.grip(1, false); p.step(4);
  // Pianeta con una mano: segue rigidamente
  V3 c0 = g.planetPos;
  p.at(1, c0 + V3{0, -.13f, .05f}); p.step(2); p.grip(1, true); p.step(2);
  CHECK(g.hand[1].kind == K_PLANET, "pianeta %d", g.hand[1].kind);
  p.move(1, g.hand[1].p + V3{.10f, .05f, 0}, .5f);
  CHECK(len(g.planetPos - (c0 + V3{.10f, .05f, 0})) < .012f, "trasporto %.3f", len(g.planetPos - c0));
  p.grip(1, false); p.step(30);
  // Due mani: si ingrandisce
  V3 c = g.planetPos;
  p.at(0, c + V3{-.14f, 0, .03f}); p.at(1, c + V3{.14f, 0, .03f}); p.step(3); p.grip(0, true); p.grip(1, true); p.step(3);
  float s0 = g.scale;
  for (int i = 0; i < 60; i++) { float w = .14f + .09f * i / 60; p.at(0, c + V3{-w, 0, .03f}); p.at(1, c + V3{w, 0, .03f}); p.step(); }
  CHECK(g.scale > s0 * 1.4f, "scala %.2f", g.scale);
  p.grip(0, false); p.step(5); p.grip(1, false); p.step(5);
  // Anello: stanza <-> cosmo, una volta per presa
  p.at(1, g.ringWorld()); p.step(2); p.grip(1, true); p.step(20);
  CHECK(g.wantRoom, "stanza"); p.grip(1, false); p.step(3); p.at(1, g.ringWorld()); p.step(2); p.grip(1, true); p.step(20);
  CHECK(!g.wantRoom, "cosmo");
  CHECK(p.finite(), "valori finiti");
}

// Una partita completa giocata con le mani, senza scorciatoie: la mano destra porta le nuvole
// sopra i punti piu' aridi e afferra le meteore. Misura anche il ritmo del gioco.
static void testPlaythrough() {
  Player p; Game& g = *p.g;
  p.at(0, {-.45f, -.4f, -.1f});
  float tForest = 0, tVill = 0, tWhale = 0, tPad = 0, tEnd = 0; int maxParts = 0; size_t maxPts = 0, maxLines = 0;
  int cur = -1, met = -1;
  Rng r(3);
  V3 goal{0, 1, 0}; float goalT = 0;
  p.at(1, {.4f, -.3f, -.2f});
  for (int f = 0; f < 72 * 60 * 14 && !g.complete; f++) {
    V3 hp = g.hand[1].p; float sp = 1.3f / 72;  // la mano non supera 1,3 m/s
    auto go = [&](V3 to) { V3 d = to - hp; float l = len(d); p.at(1, l < sp ? to : hp + d * (sp / l)); return l < .02f; };
    int inc = -1; for (int i = 0; i < 4; i++) if (g.meteor[i].state == 1 && len(g.meteor[i].p) < 7) inc = i;
    if (g.hand[1].kind == K_METEOR) { if (go(g.toWorld(norm(g.toHead) * 1.7f)) || ++met > 60) { p.grip(1, false); met = 0; } }
    else if (inc >= 0) {
      if (g.hand[1].kind != K_NONE) p.grip(1, false);
      V3 m = g.meteor[inc].p; V3 aim = len(m) > 3.2f ? norm(m) * 3.2f : m;
      go(g.toWorld(aim));
      p.grip(1, g.hand[1].hover == K_METEOR && !g.hand[1].held);
      met = 0;
    } else if (g.hand[1].kind == K_CLOUD) {
      goalT -= p.in.dt;
      if (goalT <= 0) { goalT = 2.5f; float w = 9; for (int k = 0; k < 60; k++) { int i = r.i(NV); const Cell& c = g.cells[i]; if (c.h <= 0) continue; V3 n = rot(g.pq, c.n); float s = c.m + .5f * c.life + (dot(n, g.toHead) < -.3f ? 1.f : 0.f); if (s < w) { w = s; goal = n; } } }
      go(g.toWorld(goal * 1.6f));
      if (g.cloud[cur].water < .03f) { p.grip(1, false); cur = -1; }
    } else {
      p.grip(1, false);
      cur = 0; for (int i = 1; i < 3; i++) if (g.cloud[i].water > g.cloud[cur].water) cur = i;
      if (go(g.toWorld(g.cloud[cur].p)) && g.cloud[cur].water > .4f) { p.grip(1, g.hand[1].hover == K_CLOUD); cur = g.hand[1].hidx; }
    }
    p.step();
    if (!tForest && g.trees > 25) tForest = g.worldTime;
    if (!tVill && !g.villages.empty()) tVill = g.worldTime;
    if (!tWhale && (g.whale[0].on || g.whale[1].on)) tWhale = g.worldTime;
    if (!tPad && g.rocketPhase) tPad = g.worldTime;
    maxParts = std::max(maxParts, (int)g.parts.size()); maxPts = std::max(maxPts, g.draw.pts.size()); maxLines = std::max(maxLines, g.draw.lines.size());
    if (f % 720 == 0) CHECK(p.finite(), "valori finiti a t=%.0f", g.worldTime);
  }
  tEnd = g.worldTime;
  std::printf("  ritmo: bosco %.0fs, villaggio %.0fs, balene %.0fs, razzo %.0fs, saluto %.0fs | vita %.2f alberi %d villaggi %d meteore prese %d cadute %d | max particelle %d punti %d linee %d\n",
              tForest, tVill, tWhale, tPad, tEnd, g.lifeAvg, g.trees, (int)g.villages.size(), g.caught, g.impacts, maxParts, (int)maxPts, (int)maxLines);
  CHECK(tForest > 0 && tForest < 90, "bosco"); CHECK(tVill > 0 && tVill < 180, "villaggio"); CHECK(tWhale > 0, "balene");
  CHECK(g.complete, "il finale arriva"); CHECK(g.caught > 0, "meteore prese");
}

static void testBigBangAndSave() {
  const char* path = "palmo_test.sav";
  std::remove(path);
  uint32_t trees0; float life0; size_t vill0;
  {
    Player p(path); Game& g = *p.g;
    Rng r(2);
    for (int i = 0; i < 72 * 100; i++) { if (i % 6 == 0) g.rainAt(r.dir(), .2f, .5f); for (Meteor& m : g.meteor) m.state = 0; p.step(); }
    CHECK(g.villages.size() >= 2, "villaggi %d", (int)g.villages.size());
    trees0 = (uint32_t)g.trees; life0 = g.lifeAvg; vill0 = g.villages.size();
    g.save();
  }
  {
    Player p(path); Game& g = *p.g;
    p.step(10);  // il primo passo di simulazione ricalcola la media: subito dopo il caricamento deve coincidere
    CHECK(std::fabs(g.lifeAvg - life0) < .02f, "vita %.3f -> %.3f", life0, g.lifeAvg);
    p.step(72 * 8);
    CHECK(g.villages.size() >= vill0, "villaggi ricaricati %d", (int)g.villages.size());
    CHECK(g.trees > (int)trees0 * 3 / 4, "alberi %d -> %d", (int)trees0, g.trees);
    // Impatto nel punto piu' vivo: li' brucia tutto, poi (con la pioggia) la vita torna
    int hit = 0; for (int i = 0; i < NV; i++) if (g.cells[i].life > g.cells[hit].life) hit = i;
    V3 hn = g.cells[hit].n;
    auto local = [&] { float s = 0; int n = 0; for (const Cell& c : g.cells) if (c.h > 0 && dot(c.n, hn) > std::cos(.2f)) { s += c.life; n++; } return s / n; };
    float before = local();
    g.impact(hn); p.step(72 * 2);
    float burnt = local();
    CHECK(before > .5f && burnt < before * .3f, "impatto %.2f -> %.2f", before, burnt);
    for (int i = 0; i < 72 * 90; i++) { if (i % 60 == 0) g.rainAt(hn, .3f, .6f); for (Meteor& m : g.meteor) m.state = 0; p.step(); }
    CHECK(local() > .4f, "ricrescita %.2f -> %.2f", burnt, local());
    // Big Bang: si schiaccia il mondo tra le mani
    V3 c = g.planetPos;
    p.at(0, c + V3{-.15f, 0, 0}); p.at(1, c + V3{.15f, 0, 0}); p.step(3); p.grip(0, true); p.grip(1, true); p.step(4);
    CHECK(g.hand[0].kind == K_PLANET && g.hand[1].kind == K_PLANET, "due mani");
    for (int i = 0; i < 72 * 3; i++) { float w = std::max(.075f, .15f - .10f * i / 60); p.at(0, c + V3{-w, 0, 0}); p.at(1, c + V3{w, 0, 0}); p.step(); }
    p.grip(0, false); p.grip(1, false); p.step(72 * 6);
    CHECK(g.lifeAvg < .05f && g.villages.empty(), "mondo nuovo: vita %.2f", g.lifeAvg);
    CHECK(std::fabs(g.viewScale - 1) < .05f, "scala %.2f", g.viewScale);
    CHECK(p.finite(), "valori finiti");
  }
  {  // un salvataggio rovinato non deve bloccare l'avvio
    FILE* f = std::fopen(path, "wb"); std::fputs("PLM1 spazzatura", f); std::fclose(f);
    Player p(path); p.step(10); CHECK(p.finite(), "salvataggio rovinato");
  }
  std::remove(path);
}

static void testHandTracking() {
  Player p; Game& g = *p.g;
  p.step(30);
  auto pose = [&](V3 at, float gap) {  // mano aperta con pollice e indice a distanza gap
    HandInput& h = p.in.hand[1]; h.active = h.joints = true;
    V3 palm = at + V3{0, -.03f, .09f};
    for (V3& j : h.j) j = palm;
    h.j[J_WRIST] = palm + V3{0, 0, .07f};
    const int root[4] = {J_INDEX, J_MIDDLE, J_RING, J_LITTLE};
    for (int f = 0; f < 4; f++) for (int k = 0; k < 5; k++) h.j[root[f] + k] = palm + V3{-.03f + .02f * f, 0, -.02f - .025f * k};
    for (int k = 0; k < 4; k++) h.j[J_THUMB + k] = palm + V3{-.04f, 0, -.01f * k};
    h.j[J_INDEX + 4] = at + V3{0, gap * .5f, 0}; h.j[J_THUMB + 3] = at - V3{0, gap * .5f, 0};
  };
  pose(g.toWorld(g.cloud[1].p), .07f); p.step(3);
  CHECK(!g.hand[1].held, "mano aperta non prende (grab %.2f)", g.hand[1].grab);
  pose(g.toWorld(g.cloud[1].p), .010f); p.step(3);
  CHECK(g.hand[1].kind == K_CLOUD, "pizzico prende: %d", g.hand[1].kind);
  for (int i = 0; i < 72; i++) { pose(g.toWorld({.1f, 1.5f, .5f}), .010f); p.step(); }
  CHECK(len(g.cloud[1].p - V3{.1f, 1.5f, .5f}) < .15f, "nuvola segue le dita");
  p.in.hand[1].active = false; p.step(2);
  CHECK(!g.hand[1].held && g.hand[1].kind == K_NONE, "mano persa = presa lasciata");
  CHECK(p.finite(), "valori finiti");
}

// Rende "sec" secondi e restituisce picco e volume medio; scene(i) viene chiamata prima di ogni blocco.
template <class F> static void renderAudio(float sec, F scene, float& peak, float& rms) {
  audioInit(48000);
  std::vector<float> b(256 * 2);
  double e = 0; long n = 0; bool ok = true; peak = 0;
  for (int i = 0; i < (int)(48000 * sec / 256); i++) {
    scene(i);
    audioRender(b.data(), 256);
    for (float x : b) { ok &= std::isfinite(x); peak = std::max(peak, std::fabs(x)); e += x * x; n++; }
  }
  rms = (float)std::sqrt(e / n);
  CHECK(ok, "NaN nell'audio");
}

// Ovunque guardi il giocatore all'avvio (e dopo un ricentraggio), il sistema gli sta davanti e niente gli va in faccia.
static void testComfort() {
  auto inFront = [](Player& p, const char* when) {
    Game& g = *p.g; const FrameInput& in = p.in;
    auto look = [&](V3 w, float maxDeg, const char* what) {
      V3 d = rot(conj(in.headRot), w - in.headPos);
      float a = std::acos(clampf(-d.z / len(d), -1, 1)) * 180 / PI;
      CHECK(a < maxDeg, "%s: %s a %.0f gradi", when, what, a);
    };
    look(g.planetPos, 25, "pianeta"); look(g.toWorld(g.sunP), 52, "sole"); look(g.ringWorld(), 60, "anello");
    for (Cloud& c : g.cloud) look(g.toWorld(c.p), 50, "nuvola");
  };
  for (float yaw : {0.f, 1.6f, 3.1f, -2.2f}) {
    std::unique_ptr<Game> g(new Game); g->init(nullptr);
    Player p; p.g = std::move(g);
    p.in.headPos = {.4f, 1.6f, -.3f}; p.in.headRot = axisAngle({0, 1, 0}, yaw);
    p.step(2); inFront(p, "avvio");
    p.in.headRot = axisAngle({0, 1, 0}, yaw + 1.9f); p.in.headPos = {-1, 1.2f, 1}; p.g->recenter();
    p.step(2); inFront(p, "ricentraggio");
    float near = 9;
    for (int i = 0; i < 72 * 90; i++) { p.step(); near = std::min(near, len(p.g->toWorld(p.g->moonP) - p.in.headPos) - p.g->R() * .13f); for (Cloud& c : p.g->cloud) near = std::min(near, len(p.g->toWorld(c.p) - p.in.headPos) - p.g->R() * .4f); }
    CHECK(near > .17f, "qualcosa passa a %.2f m dagli occhi", near);
  }
}

static void testAudio() {
  float pk, rms; Rng r(4);
  renderAudio(12, [](int) { audioLevels(0, 0, 0, 0, 0, 0, 0); }, pk, rms);
  std::printf("  quiete:  picco %.2f rms %.3f\n", pk, rms);
  CHECK(rms > .008f && rms < .12f && pk < .6f, "quiete %.3f %.2f", rms, pk);
  renderAudio(12, [&](int i) {  // pianeta vivo: pioggia e qualche effetto ai volumi usati dal gioco
    audioLevels(1, .2f, 0, 0, 0, .8f, 5);
    if (i % 40 == 0) audioEvent(SFX_POP, 700, .06f, 0);
    if (i % 600 == 300) { audioEvent(SFX_WHALE, 200, .22f, -.4f); audioEvent(SFX_SPLASH, 0, .4f, .3f); }
  }, pk, rms);
  std::printf("  vivo:    picco %.2f rms %.3f\n", pk, rms);
  CHECK(rms > .015f && rms < .20f && pk < .85f, "vivo %.3f %.2f", rms, pk);
  renderAudio(12, [&](int i) {  // peggio del peggio: deve solo restare limitato e finito
    audioLevels(1, .3f, .9f, -.5f, 1, 1, 6);
    for (int k = 0; k < 3; k++) audioEvent((Sfx)r.i(10), 50 + r.f() * 900, 1, r.f(-1, 1));
    if (i == 5) for (int k = 0; k < 400; k++) audioEvent(SFX_BOOM, 50, 1, 0);  // coda piena
  }, pk, rms);
  std::printf("  stress:  picco %.2f rms %.3f\n", pk, rms);
  CHECK(pk <= .901f, "picco %.3f", pk);
}

int main(int argc, char** argv) {
  struct { const char* n; void (*f)(); } T[] = {{"mondo", testWorld}, {"presa", testGrab}, {"partita", testPlaythrough}, {"bigbang", testBigBangAndSave}, {"mani", testHandTracking}, {"comfort", testComfort}, {"audio", testAudio}};
  for (auto& t : T) {
    if (argc > 1 && std::strcmp(argv[1], t.n)) continue;
    int b = fails;
    t.f();
    std::printf("%s %s\n", fails == b ? "OK     " : "ERRORE ", t.n);
  }
  return fails ? 1 : 0;
}

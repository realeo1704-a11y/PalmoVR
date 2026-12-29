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
  void step(int n = 1) { for (int i = 0; i < n; i++) { g->update(in); in.menu = false; } }
  // Mette il punto di presa della mano s esattamente in p (compensando l'offset del controller).
  void at(int s, V3 p) { HandInput& h = in.hand[s]; h.active = true; h.pos = p - rot(h.rot, V3{s ? -.018f : .018f, -.040f, -.012f}); }
  void grip(int s, bool on) { in.hand[s].squeeze = on ? 1.f : 0.f; }     // mano intera: porta
  void pinch(int s, bool on) { in.hand[s].trigger = on ? 1.f : 0.f; }    // dita: toccano la vita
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
    // Schiacciato tra le mani il mondo non si perde: va nella galassia, e allargandolo ci si rientra
    const float life = g.lifeAvg; const uint32_t id = g.homeId, sd = g.home->seed; V3 c = g.planetPos;
    p.at(0, c + V3{-.15f, 0, 0}); p.at(1, c + V3{.15f, 0, 0}); p.step(3); p.grip(0, true); p.grip(1, true); p.step(4);
    CHECK(g.hand[0].kind == K_PLANET && g.hand[1].kind == K_PLANET, "due mani");
    for (int i = 0; i < 72 * 3 && g.level == WORLD; i++) { float w = std::max(.075f, .15f - .10f * i / 60); p.at(0, c + V3{-w, 0, 0}); p.at(1, c + V3{w, 0, 0}); p.step(); }
    CHECK(g.level == GALAXY, "schiacciato: si passa alla galassia (%d)", g.level); p.grip(0, false); p.grip(1, false); p.step(72 * 4);
    Body* b = g.body(id); CHECK(b && b->w && std::fabs(b->w->life - life) < .06f, "il mondo e' in orbita e vivo: %.2f -> %.2f", life, b && b->w ? b->w->life : -1.f); if (!b) return;
    CHECK(len(b->p - g.galC) > .12f && len(b->p - g.galC) < 1.f, "in orbita a %.2f m", len(b->p - g.galC)); CHECK(b->show < 1.1f, "rimpicciolito %.2f", b->show);
    p.at(0, b->p + V3{-.03f, 0, 0}); p.at(1, b->p + V3{.03f, 0, 0}); p.step(1); p.at(0, b->p + V3{-.03f, 0, 0}); p.at(1, b->p + V3{.03f, 0, 0}); p.grip(0, true); p.grip(1, true); p.step(3);
    CHECK(g.hand[0].kind == K_BODY && g.hand[1].kind == K_BODY, "preso con due mani: %d %d", g.hand[0].kind, g.hand[1].kind); c = mix(g.hand[0].p, g.hand[1].p, .5f);
    for (int i = 0; i < 72 * 2 && g.level != WORLD; i++) { const float w = .03f + .12f * i / 72; p.at(0, c + V3{-w, 0, 0}); p.at(1, c + V3{w, 0, 0}); p.step(); }
    CHECK(g.level == WORLD && g.homeId == id && g.home->seed == sd, "allargato: si rientra nello stesso mondo (%d)", g.level); p.grip(0, false); p.grip(1, false); p.step(72 * 5);
    CHECK(std::fabs(g.lifeAvg - life) < .10f && g.villages.size() >= 1, "vita %.2f -> %.2f, villaggi %d", life, g.lifeAvg, (int)g.villages.size());
    CHECK(g.R() > .07f && g.R() < .40f, "di nuovo grande: %.3f m", g.R());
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
  p.in.hand[1].active = false; p.step(10); CHECK(g.hand[1].kind == K_CLOUD, "persa per un istante: non cade niente"); p.step(20);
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
    look(g.planetPos, 25, "pianeta"); look(g.toWorld(g.sunP), 52, "sole"); look(g.galC, 25, "galassia");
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
  const struct { const char* n; ShellSound s; } W[4] = {{"vivo", {1, 1, .55f, .1f, .7f, .4f, 0, 0, 147, 0}}, {"gelo", {1, -1, .15f, .9f, .1f, 0, 0, .8f, 185, 1}}, {"lava", {1, 1, 0, .8f, 0, 1, 1, 0, 123, 2}}, {"spoglio", {1, -1, .5f, .9f, 0, .3f, 0, 0, 208, 3}}};
  float each[4]; int wi = 0; for (const auto& w : W) { renderAudio(2, [&](int) { audioShell(w.s); }, pk, rms); renderAudio(9, [&](int) { audioLevels(1, 0, 0, 0, 0, .7f, 4); audioShell(w.s); }, pk, rms); each[wi++] = rms; std::printf("  conchiglia %s, senza cuore: picco %.2f rms %.3f\n", w.n, pk, rms); CHECK(rms > .025f && rms < .16f && pk < .75f, "%s %.3f %.2f", w.n, rms, pk); }
  CHECK(each[0] != each[3], "mondi diversi, suoni diversi");
  for (const auto& w : W) {  // un mondo all'orecchio: si sente bene, non distorce, e il resto tace
    renderAudio(9, [&](int i) { audioLevels(1, 0, 0, 0, 0, .7f, 4); audioShell(w.s); if (i % 110 == 0) audioEvent(SFX_HEART, 46, .55f, .5f); }, pk, rms); std::printf("  conchiglia, mondo %s: picco %.2f rms %.3f\n", w.n, pk, rms); CHECK(rms > .02f && rms < .20f && pk < .85f, "%s %.3f %.2f", w.n, rms, pk); }
  audioShell({}); renderAudio(4, [](int) {}, pk, rms); audioRustle(1, 0); renderAudio(4, [](int) { audioLevels(0, 0, 0, 0, 0, .5f, 0); }, pk, rms); CHECK(rms > .008f && pk < .7f, "fruscio %.3f %.2f", rms, pk); audioRustle(0, 0);
  renderAudio(12, [&](int i) {  // peggio del peggio: deve solo restare limitato e finito
    audioLevels(1, .3f, .9f, -.5f, 1, 1, 6);
    for (int k = 0; k < 3; k++) audioEvent((Sfx)r.i(SFX_COUNT), 50 + r.f() * 900, 1, r.f(-1, 1));
    if (i == 5) for (int k = 0; k < 400; k++) audioEvent(SFX_BOOM, 50, 1, 0);  // coda piena
  }, pk, rms);
  std::printf("  stress:  picco %.2f rms %.3f\n", pk, rms);
  CHECK(pk <= .901f, "picco %.3f", pk);
}

// ---------------------------------------------------------------- la galassia viva (0.1.2)

static void ready(Player& p) { p.g->tutorial = 3; p.g->learned = ~0u; p.step(3); }
static void away(Player& p) { p.at(0, {-.5f, -.55f, -.05f}); p.at(1, {.5f, -.55f, -.05f}); p.step(2); }
// Mano nuda dalle 26 articolazioni: palmo in "palm", palmo rivolto verso n, dita verso f.
static void bare(Player& p, int s, V3 palm, V3 n, V3 f, float pinch = 0, float fist = 0) {
  HandInput& h = p.in.hand[s]; h.active = h.joints = true; n = norm(n); f = norm(f - n * dot(f, n)); const V3 t = cross(f, n) * (s ? 1.f : -1.f);  // t = lato pollice
  for (V3& j : h.j) j = palm;
  h.j[J_WRIST] = palm - f * .07f; const int root[4] = {J_INDEX, J_MIDDLE, J_RING, J_LITTLE};
  for (int i = 0; i < 4; i++) for (int k = 0; k < 5; k++) { const float l = .02f + .028f * k; h.j[root[i] + k] = palm + t * (.030f - .020f * i) + f * (l * (1 - fist * .75f)) + n * (fist * .03f); }
  for (int k = 0; k < 4; k++) h.j[J_THUMB + k] = palm + t * (.045f + .008f * k) + f * (.015f * k) + n * (.006f * k);
  if (pinch > 0) h.j[J_THUMB + 3] = mix(h.j[J_THUMB + 3], h.j[J_INDEX + 4] - t * .006f, pinch);
}
static uint32_t putWorld(Game& g, V3 l, float life, Genes q = {}) { Body b; b.type = B_PLANET; b.r = .04f; b.m = .03f; b.p = g.galC + l; b.w = g.makeWorld((uint32_t)(int)(l.x * 1000) * 31u + 77u + (uint32_t)(int)(l.z * 991), q, life); b.t = 99; const uint32_t id = g.addBody(b); g.circularize(*g.body(id), 1); return id; }

static void testMenu() {
  Player p; Game& g = *p.g; ready(p); away(p); p.step(60);
  CHECK(g.menuK < .01f, "menu chiuso all'inizio");
  const V3 palm{-.16f, -.14f, -.34f};
  bare(p, 0, palm, V3{0, -1, 0}, {0, .3f, -1}); p.step(40); CHECK(g.menuK < .05f, "palmo in giu': niente pulsanti (%.2f)", g.menuK);
  bare(p, 1, palm + V3{.40f, 0, 0}, -palm, {0, 1, -.3f}); bare(p, 0, palm, V3{0, -1, 0}, {0, .3f, -1}); p.step(40); CHECK(g.menuK < .05f, "il palmo destro non apre il menu (%.2f)", g.menuK);
  bare(p, 0, palm, -palm, {0, 1, -.3f}); p.step(40); CHECK(g.menuK > .9f && g.btns.size() >= 4, "palmo sinistro verso gli occhi: %d pulsanti (%.2f)", (int)g.btns.size(), g.menuK);
  auto touch = [&](int id) {  // l'indice destro arriva sul pulsante e si ritira
    V3 at; bool found = false; for (const Btn& b : g.btns) if (b.id == id) { at = b.p; found = true; } CHECK(found, "pulsante %d presente", id); if (!found) return;
    const V3 f = norm(at - p.in.headPos), n = norm(cross(f, V3{0, 1, 0}));
    for (int i = 0; i < 40; i++) { const float d = .12f * std::fabs(1 - i / 20.f); bare(p, 1, at - f * (.132f + d) - n * .0f - cross(f, n) * 0.f, n, f); const V3 e = at - f * d - p.in.hand[1].j[J_INDEX + 4]; for (V3& j : p.in.hand[1].j) j += e; p.step(); }
    bare(p, 1, {.5f, -.4f, -.1f}, {0, -1, 0}, {0, 0, -1}); p.step(6);
  };
  const bool room = g.wantRoom; touch(B_ROOM); CHECK(g.wantRoom == room && g.starry, "stanza stellata"); touch(B_ROOM); CHECK(g.wantRoom != room, "cosmo"); touch(B_ROOM); CHECK(g.wantRoom == room && !g.starry, "e ritorno, una volta per tocco");
  touch(B_MORE); CHECK(g.menuMore && g.btns.size() >= 10, "seconda pagina: %d", (int)g.btns.size()); const int m0 = g.mood; touch(B_MUSIC); CHECK(g.mood == (m0 + 1) % 4, "si preme anche in fondo alla pagina"); touch(B_BACK); CHECK(!g.menuMore, "e si torna indietro");
  touch(B_GALAXY); CHECK(g.level == GALAXY, "galassia col pulsante (%d)", g.level); p.step(150);
  bool any = false; for (const Btn& b : g.btns) any |= b.id == B_WORLD; CHECK(any, "nella galassia i pulsanti cambiano"); touch(B_WORLD); CHECK(g.level == WORLD, "ritorno al mondo (%d)", g.level);
  p.in.hand[0].active = false; p.step(40); CHECK(g.menuK < .05f, "mano via: menu chiuso");
  CHECK(p.finite(), "valori finiti");
}

static void testGrow() {  // un mondo creato nella galassia cresce davvero
  Player p; Game& g = *p.g; ready(p); away(p); g.leaveWorld(); p.step(150);
  p.at(1, g.galC + V3{.30f, .02f, .34f}); p.step(4); p.pinch(1, true); p.step(72 * 3); CHECK(g.hand[1].kind == K_DUST, "nasce (%d)", g.hand[1].kind); p.pinch(1, false); p.step(4); away(p);
  Body* b = nullptr; for (Body& k : g.bodies()) if (k.w && k.id != g.homeId) b = &k; CHECK(b && b->w, "un mondo nuovo"); if (!b) return; const uint32_t id = b->id;
  CHECK(b->w->life < .02f && b->r > .025f, "nasce spoglio: vita %.2f, raggio %.3f", b->w->life, b->r);
  float t10 = 0, t40 = 0; int f = 0; for (; f < 72 * 260; f++) { p.step(); b = g.body(id); if (!b) break; b->w->temp = 0; if (!t10 && b->w->life > .10f) t10 = f / 72.f; if (!t40 && b->w->life > .40f) { t40 = f / 72.f; break; } }
  CHECK(b && t10 > 5 && t40 > 0, "da solo: 10%% a %.0f s, 40%% a %.0f s", t10, t40); if (!b) return; CHECK(b->w->sprouted > 8, "alberi %d", b->w->sprouted);
  for (int k = 0; k < 72 * 60 && b && b->w->giant < .9f; k++) { p.step(); b = g.body(id); if (b) b->w->temp = 0; } CHECK(b && b->w->giant > .8f, "pianta gigante %.2f", b ? b->w->giant : -1.f);
  std::printf("  crescita: 10%% a %.0f s, 40%% a %.0f s\n", t10, t40);
}

static void testTransplant() {
  {  // pizzico breve accanto a un mondo: una luna; lunghissimo nel vuoto: una stella
    Player o; Game& k = *o.g; ready(o); away(o); k.leaveWorld(); o.step(150); k.timeK = 0; const uint32_t w = putWorld(k, {-.30f, .02f, .30f}, .4f); auto count = [&](int type) { int n = 0; for (const Body& b : k.bodies()) n += b.type == type; return n; };
    o.at(1, k.body(w)->p + V3{.02f, .12f, .02f}); o.step(3); o.pinch(1, true); o.step(43); o.pinch(1, false); o.step(4); uint32_t of = 0; for (const Body& b : k.bodies()) if (b.type == B_MOON) of = b.parent; CHECK(count(B_MOON) == 1 && of == w, "luna: %d, attorno a %u (atteso %u)", count(B_MOON), of, w);
    const int s = count(B_STAR); o.at(1, k.galC + V3{.40f, .20f, .20f}); o.step(3); o.pinch(1, true); o.step(72 * 5 + 30); o.pinch(1, false); o.step(4); CHECK(count(B_STAR) == s + 1, "stella: %d -> %d", s, count(B_STAR));
  }
  Player p; Game& g = *p.g; ready(p); away(p); g.leaveWorld(); p.step(150); Genes q; q.leaf = .3f; q.flora = 2; g.timeK = 0;
  const uint32_t a = putWorld(g, {-.32f, .02f, .25f}, .7f, q), b = putWorld(g, {.34f, .02f, .25f}, 0); p.step(2); const float before = g.body(b)->w->life;
  Body* k = g.body(a); p.at(1, k->p + V3{0, .02f, .038f}); p.step(3); k = g.body(a); p.at(1, k->p + V3{0, .02f, .038f}); p.pinch(1, true); p.step(3); CHECK(g.hand[1].kind == K_SPIN, "dita sul bosco (%d)", g.hand[1].kind);
  const V3 c = g.body(a)->p; p.move(1, c + V3{0, .03f, .13f}, .5f); CHECK(g.hand[1].kind == K_TUFT, "pizzico di bosco (%d)", g.hand[1].kind); CHECK(len(g.body(a)->p - c) < .10f, "il mondo resta dov'era");
  for (int i = 0; i < 90; i++) { const V3 to = g.body(b)->p + V3{0, .01f, .05f}; p.at(1, mix(g.hand[1].p, to, .15f)); p.step(); } p.at(1, g.body(b)->p + V3{0, .01f, .05f}); p.step(2); p.pinch(1, false); p.step(3);
  Body* n = g.body(b); n->w->temp = 0; CHECK(n->w->g.flora == 2 && std::fabs(n->w->g.leaf - .3f) < .01f, "attecchisce con le sue piante"); g.timeK = 1; away(p); p.step(72 * 3); const float now = g.body(b)->w->life; CHECK(now > before + .02f, "vita %.3f -> %.3f", before, now);
  for (int i = 0; i < 72 * 25; i++) { p.step(); g.body(b)->w->temp = 0; } CHECK(g.body(b)->w->life > now * 1.6f, "e si allarga: %.3f -> %.3f", now, g.body(b)->w->life);
  // A mano intera, invece, il mondo si sposta
  k = g.body(a); p.at(1, k->p); p.step(2); k = g.body(a); p.at(1, k->p); p.grip(1, true); p.step(3); CHECK(g.hand[1].kind == K_BODY, "il pugno porta (%d)", g.hand[1].kind); p.move(1, g.galC + V3{0, .1f, .45f}, .6f); p.step(20); CHECK(len(g.body(a)->p - g.hand[1].p) < .03f, "segue la mano (%.3f)", len(g.body(a)->p - g.hand[1].p)); p.grip(1, false);
}

static void testClimate() {
  for (float t : {-.8f, 0.f, .4f, .75f, 1.2f}) CHECK(std::isfinite(Game::lifeCap(t)) && Game::lifeCap(t) >= 0 && Game::lifeCap(t) <= 1.01f, "vita possibile a %.1f: %.2f", t, Game::lifeCap(t));
  Player p; Game& g = *p.g; ready(p); away(p); g.leaveWorld(); p.step(150);
  const uint32_t hot = putWorld(g, {.20f, 0, .02f}, .5f), mild = putWorld(g, {-.48f, 0, .06f}, .5f), cold = putWorld(g, {.10f, 0, -.86f}, .5f);
  for (int i = 0; i < 72 * 45; i++) p.step(); Body *h = g.body(hot), *m = g.body(mild), *c = g.body(cold); CHECK(h && m && c, "mondi ancora in orbita"); if (!h || !m || !c) return;
  std::printf("  clima: vicino %.2f (vita %.2f), in mezzo %.2f (%.2f), lontano %.2f (%.2f)\n", h->w->temp, h->w->life, m->w->temp, m->w->life, c->w->temp, c->w->life);
  CHECK(h->w->temp > .5f && std::fabs(m->w->temp) < .40f && c->w->temp < -.35f, "fasce"); CHECK(m->w->life > h->w->life && m->w->life > c->w->life, "in mezzo si vive meglio");
  int cactus = 0, pine = 0; for (const MTree& t : h->w->trees) cactus += t.type == M_CACTUS; for (const MTree& t : c->w->trees) pine += t.type == M_CONIFER; CHECK(cactus > 5, "cactus %d", cactus); CHECK(pine > 20, "pini %d", pine);
  // Anche nel mondo in mano: avvicinando il sole diventa deserto
  g.enterWorld(g.homeId, false); p.step(100); const float t0 = g.home->temp; for (int i = 0; i < 72 * 25; i++) { g.sunP = norm(g.sunP) * 1.65f; p.step(); } CHECK(g.home->temp > t0 + .35f, "sole vicino: %.2f -> %.2f", t0, g.home->temp);
}

static void testPalms() {
  Player p; Game& g = *p.g; ready(p); p.in.hand[0].active = p.in.hand[1].active = false; Rng r(3); for (int i = 0; i < 72 * 40; i++) { if (i % 6 == 0) g.rainAt(r.dir(), .2f, .5f); for (Meteor& m : g.meteor) m.state = 0; p.step(); }
  auto rest = [&] { bare(p, 0, {-.45f, -.5f, -.1f}, {0, -1, 0}, {0, 0, -1}); bare(p, 1, {.45f, -.5f, -.1f}, {0, -1, 0}, {0, 0, -1}); p.step(80); };
  // Battere le mani e girare o sfregare le dita sopra il mondo non fa piu' niente: il mondo resta dov'e', com'e'
  auto calm = [&](const char* what, V3 at, float life) { CHECK(g.level == WORLD && len(g.planetPos - at) < .02f && std::fabs(g.home->life - life) < .02f && g.hand[0].kind == K_NONE && g.hand[1].kind == K_NONE, "%s: livello %d, spostato %.3f, vita %.3f -> %.3f, mani %d %d", what, g.level, len(g.planetPos - at), life, g.home->life, g.hand[0].kind, g.hand[1].kind); };
  rest(); { const V3 at = g.planetPos; const float l = g.home->life; for (int i = 0; i < 24; i++) { const float d = std::max(.030f, .28f - .02f * i); bare(p, 0, {-d, -.12f, -.30f}, {1, 0, 0}, {0, .4f, -1}); bare(p, 1, {d, -.12f, -.30f}, {-1, 0, 0}, {0, .4f, -1}); p.step(); } calm("mani che battono", at, l); }
  rest(); { const V3 C = g.planetPos + V3{0, g.R() + .06f, .03f}, at = g.planetPos; const float l = g.home->life; for (int i = 0; i < 72 * 2; i++) { const float a = i * .11f; bare(p, 1, C, {0, -1, 0}, {0, -.2f, -1}); const V3 e = C + V3{std::cos(a) * .045f, 0, std::sin(a) * .045f} - p.in.hand[1].j[J_INDEX + 4]; for (V3& j : p.in.hand[1].j) j += e; p.step(); } calm("dito che gira", at, l); }
  // Il palmo accostato fa buio
  rest(); { const V3 n = norm(V3{.3f, .2f, .9f}); for (int i = 0; i < 90; i++) { bare(p, 1, g.planetPos + n * (g.R() + .045f), -n, {0, 1, 0}); p.step(); } CHECK(g.home->cov[1] > .7f, "buio %.2f", g.home->cov[1]); rest(); CHECK(g.home->cov[1] < .05f, "e poi di nuovo luce %.2f", g.home->cov[1]); }
  // Il pugno gira come una manopola
  rest(); { p.in.hand[1] = HandInput{}; p.at(1, {.30f, .02f, -.40f}); p.step(5); p.grip(1, true); p.step(5); CHECK(g.hand[1].kind == K_TIME, "manopola (%d)", g.hand[1].kind); const Q q0 = p.in.hand[1].rot; const float t0 = g.worldTime; for (int i = 0; i <= 60; i++) { p.in.hand[1].rot = normq(q0 * axisAngle({0, -1, 0}, i * .02f)); p.step(); } CHECK(g.timeK > 8, "in senso orario accelera: x%.1f", g.timeK);
    for (int i = 60; i >= -60; i--) { p.in.hand[1].rot = normq(q0 * axisAngle({0, -1, 0}, i * .02f)); p.step(); } CHECK(g.timeK < .05f, "all'indietro si ferma: x%.2f", g.timeK); p.grip(1, false); p.step(3); CHECK(g.timeK == 1, "lasciando torna normale"); (void)t0; }
  // Un pugno vero si chiude con pollice e indice che si toccano per primi: deve restare un pugno
  rest(); { const V3 C{.28f, .06f, -.38f}; for (int i = 0; i < 30; i++) { const float k = std::min(1.f, i / 8.f); bare(p, 1, C, {-.3f, 0, 1}, {0, 1, -.2f}, std::min(1.f, k * 3), k); p.step(); } CHECK(g.hand[1].kind == K_TIME && g.hand[1].whole, "pugno riconosciuto (%d)", g.hand[1].kind); rest(); }
  { const V3 C = g.toWorld(g.cloud[0].p); for (int i = 0; i < 20; i++) { bare(p, 1, C, {0, -1, 0}, {0, 0, -1}, 1); const V3 e = g.toWorld(g.cloud[0].p) - mix(p.in.hand[1].j[J_THUMB + 3], p.in.hand[1].j[J_INDEX + 4], .5f); if (!g.hand[1].held) for (V3& j : p.in.hand[1].j) j += e; p.step(); } CHECK(g.hand[1].kind == K_CLOUD && !g.hand[1].whole, "il pizzico resta un pizzico (%d)", g.hand[1].kind); }
  CHECK(p.finite(), "valori finiti");
}

static void testCross() {
  Player p; Game& g = *p.g; ready(p); away(p); g.leaveWorld(); p.step(150); g.timeK = 0; Genes x, y; x.leaf = 0; y.leaf = .4f; y.flora = 1;
  const uint32_t a = putWorld(g, {-.30f, .02f, .30f}, .6f, x), b = putWorld(g, {.30f, .02f, .30f}, .5f, y); p.step(2); size_t n = g.bodies().size();
  for (int s = 0; s < 2; s++) { p.at(s, g.body(s ? b : a)->p); } p.step(2); for (int s = 0; s < 2; s++) p.at(s, g.body(s ? b : a)->p); p.grip(0, true); p.grip(1, true); p.step(3); CHECK(g.hand[0].kind == K_BODY && g.hand[1].kind == K_BODY, "uno per mano %d %d", g.hand[0].kind, g.hand[1].kind);
  const V3 c = mix(g.hand[0].p, g.hand[1].p, .5f); for (int i = 0; i < 72 * 3 && g.body(a); i++) { const float w = std::max(.040f, .28f - .24f * i / 60); p.at(0, c - V3{w, 0, 0}); p.at(1, c + V3{w, 0, 0}); p.step(); }
  CHECK(!g.body(a) && !g.body(b) && g.bodies().size() == n - 1, "due diventano uno"); Body* k = nullptr; for (Body& q : g.bodies()) if (q.w && q.id != g.homeId) k = &q; CHECK(k && k->w->life > .25f && std::fabs(k->w->g.leaf - .2f) < .12f && k->w->g.flora == 1, "figlio: foglie %.2f piante %d vita %.2f", k ? k->w->g.leaf : -1.f, k ? k->w->g.flora : -1, k ? k->w->life : -1.f); CHECK(k && k->r > .045f, "piu' grande %.3f", k ? k->r : 0.f); p.grip(0, false); p.grip(1, false); p.step(30); CHECK(p.finite(), "valori finiti");
}

static void testGalaxyLife() {  // cinque minuti: niente disastri, musica, semi, rampicanti, maree
  Player p; Game& g = *p.g; ready(p); away(p); g.leaveWorld(); p.step(100); const uint32_t home = g.homeId;
  std::vector<uint32_t> ids{putWorld(g, {-.45f, 0, .1f}, .6f), putWorld(g, {.10f, 0, -.52f}, 0), putWorld(g, {.55f, 0, .15f}, .5f), putWorld(g, {-.2f, 0, .62f}, 0)}; Body m; m.type = B_MOON; m.r = .007f; m.m = 0; m.parent = ids[0]; m.orbR = .07f; m.p = g.body(ids[0])->p; const uint32_t moon = g.addBody(m);
  float near = 9, far = 0; size_t vines = 0, seeds = 0; for (int f = 0; f < 72 * 180; f++) { p.step(); for (const Body& b : g.bodies()) { near = std::min(near, len(b.p - p.in.headPos) - b.r); far = std::max(far, len(b.p - g.galC)); } vines = std::max(vines, g.gals[0].vines.size()); seeds = std::max(seeds, g.seeds.size()); }
  int alive = 0; for (uint32_t i : ids) alive += g.body(i) != nullptr; std::printf("  galassia: %d note in 3 minuti, semi %d, ponti %d, mai a meno di %.2f m dagli occhi, al massimo a %.2f m dal centro\n", g.notes, (int)seeds, (int)vines, near, far);
  CHECK(alive == 4 && g.body(home), "nessun mondo perso (%d)", alive); CHECK(g.notes > 60, "orchestra %d", g.notes); CHECK(seeds > 0, "semi in viaggio"); CHECK(near > .20f, "distanza dal viso %.2f", near); CHECK(far < 2.3f, "nessuno scappa %.2f", far);
  CHECK(g.body(moon) && g.body(ids[0])->w->tide > .05f, "la luna fa la marea");
  { const uint32_t u = putWorld(g, {.30f, 0, .40f}, .8f), v = putWorld(g, {.42f, 0, .40f}, .6f); g.body(u)->w->giant = 1; g.body(u)->w->giantCell = 5; g.body(v)->v = g.body(u)->v; for (int i = 0; i < 72 * 8; i++) p.step(); bool link = false; for (const Vine& w : g.gals[0].vines) link |= w.a == u || w.b == u; CHECK(link, "due mondi vicini si prendono per mano"); }
  CHECK(p.finite(), "valori finiti");
}

static void testNebula() {
  Player p; Game& g = *p.g; ready(p); away(p); g.leaveWorld(); p.step(120); g.press(B_GAS); p.step(72 * 3); CHECK(g.gasOn && g.gas.size() > 300, "gas %d", (int)g.gas.size());
  // Una mano che passa trascina il gas
  const V3 C = g.galC; auto mean = [&] { V3 v{}; int n = 0; for (const Gas& q : g.gas) if (len(q.p - C) < .35f) { v += q.v; n++; } return v * (1.f / std::max(1, n)); };
  for (int i = 0; i < 50; i++) { p.at(1, C + V3{-.35f + .014f * i, 0, .05f}); p.step(); } CHECK(mean().x > .02f, "il gas segue la mano: %.3f m/s", mean().x);
  p.at(1, C + V3{.12f, .05f, .12f}); p.step(3); p.grip(1, true); for (int i = 0; i < 72 * 5; i++) { p.at(1, C + V3{.12f + .10f * std::sin(i * .03f), .05f, .12f + .10f * std::cos(i * .03f)}); p.step(); } const int stars0 = [&] { int n = 0; for (const Body& b : g.bodies()) n += b.type == B_STAR; return n; }();
  p.grip(1, false); p.step(5); int stars = 0; V3 col; for (const Body& b : g.bodies()) if (b.type == B_STAR) { stars++; col = b.col; } CHECK(stars == stars0 + 1, "nasce una stella (%d -> %d)", stars0, stars); CHECK(std::max(col.x, std::max(col.y, col.z)) > .8f, "colorata %.2f %.2f %.2f", col.x, col.y, col.z);
  g.press(B_GAS); away(p); p.step(72 * 20); CHECK(g.gas.empty(), "il gas si dirada"); stars = 0; for (const Body& b : g.bodies()) stars += b.type == B_STAR; CHECK(stars == stars0 + 1, "le due stelle convivono (%d)", stars); CHECK(p.finite(), "valori finiti");
}

static void testDrawingAndUniverse() {
  const char* path = "palmo_v3.sav"; std::remove(path); float life = 0; uint32_t home = 0; size_t worlds = 0;
  {
    Player p(path); Game& g = *p.g; ready(p); away(p); g.press(B_DRAW); CHECK(!g.drawing, "si disegna solo nella galassia"); g.leaveWorld(); p.step(150);
    const uint32_t w1 = putWorld(g, {.02f, .02f, .30f}, .5f); g.press(B_DRAW); CHECK(g.drawing, "si disegna"); const size_t many = g.bodies().size();
    auto seg = [&](V3 a, V3 b) { p.at(1, a); p.step(3); p.pinch(1, true); p.step(3); p.move(1, b, .4f); p.pinch(1, false); p.step(3); }; const V3 A = g.galC + V3{-.22f, .14f, .30f}, B = g.galC + V3{0, .24f, .34f}, C = g.galC + V3{.22f, .12f, .28f};
    seg(A, B); seg(B, C); CHECK(g.ink().stars.size() == 3 && g.ink().links.size() == 2, "3 stelle e 2 linee: %d %d", (int)g.ink().stars.size(), (int)g.ink().links.size());
    if (g.ink().stars.size() == 3) CHECK(len(g.inkPos(g.ink().stars[0]) - A) < .012f && len(g.inkPos(g.ink().stars[1]) - B) < .012f && len(g.inkPos(g.ink().stars[2]) - C) < .012f, "le stelle stanno dove sta la mano: %.3f %.3f %.3f", len(g.inkPos(g.ink().stars[0]) - A), len(g.inkPos(g.ink().stars[1]) - B), len(g.inkPos(g.ink().stars[2]) - C));
    // Un tratto proprio attraverso un mondo: non lo prende, non lo sposta dalla sua orbita, non ne fa nascere altri
    { const V3 o = g.body(w1)->p; const float r0 = g.body(w1)->orbR; seg(o + V3{-.10f, 0, .01f}, o + V3{.10f, 0, .01f}); CHECK(g.body(w1) && std::fabs(g.body(w1)->orbR - r0) < 1e-4f && g.bodies().size() == many && g.hand[1].kind == K_NONE, "i pianeti non c'entrano: corpi %d -> %d", (int)many, (int)g.bodies().size()); }
    CHECK(g.ink().links.size() == 3, "terzo tratto (%d)", (int)g.ink().links.size()); g.press(B_UNDO); CHECK(g.ink().links.size() == 2 && g.ink().stars.size() == 3, "annulla: %d %d", (int)g.ink().stars.size(), (int)g.ink().links.size());
    { const Constel keep = g.ink(); p.at(1, C + V3{.05f, -.10f, .02f}); p.step(3); p.pinch(1, true); p.step(5); for (int k = 0; k < 6; k++) { g.press(B_UNDO); p.step(60); } g.press(B_CLEAR); p.step(2); g.press(B_CLEAR); p.step(60); p.pinch(1, false); p.step(5); CHECK(p.finite() && g.ink().links.size() <= 1, "annullare e pulire mentre si disegna"); g.ink() = keep; }  // con --mem: nessuna stella fantasma
    g.press(B_DONE); CHECK(!g.drawing, "fine");
    // I pianeti girano, il disegno resta fermo; e se ci si ricentra viene dietro alla galassia
    { away(p); const V3 a = g.inkPos(g.ink().stars[1]), o = g.body(w1)->p; p.step(72 * 6); CHECK(len(g.inkPos(g.ink().stars[1]) - a) < 1e-4f && len(g.body(w1)->p - o) > .05f, "fermo mentre i mondi passano (%.3f)", len(g.body(w1)->p - o)); g.timeK = 0; const float d = len(a - g.body(w1)->p); p.in.headRot = axisAngle({0, 1, 0}, .7f); p.step(2); const float d1 = len(a - g.body(w1)->p); g.recenter(); p.step(1); const float d2 = len(g.inkPos(g.ink().stars[1]) - g.body(w1)->p); CHECK(std::fabs(d2 - d1) < .02f, "ricentrato con la galassia: %.3f, %.3f, %.3f", d, d1, d2); CHECK(len(g.inkPos(g.ink().stars[1]) - a) > .10f, "si e' spostato davvero"); p.in.headRot = Q{}; g.recenter(); p.step(1); g.timeK = 1; p.step(5); }
    g.bodies().erase(std::remove_if(g.bodies().begin(), g.bodies().end(), [&](const Body& b) { return b.id == w1; }), g.bodies().end());
    // Tutta la galassia in un palmo, poi un'altra
    away(p); p.step(150); putWorld(g, {-.4f, 0, .2f}, .5f); p.step(10); const V3 v{0, .20f, -.42f}; p.at(0, v + V3{-.20f, 0, 0}); p.at(1, v + V3{.20f, 0, 0}); p.step(3); p.grip(0, true); p.step(2); p.grip(1, true); p.step(3); CHECK(g.hand[0].kind == K_VOID && g.hand[1].kind == K_VOID, "due pugni nel vuoto %d %d", g.hand[0].kind, g.hand[1].kind);
    for (int i = 0; i < 72 * 2 && g.level == GALAXY; i++) { const float w = std::max(.035f, .20f - .20f * i / 60); p.at(0, v + V3{-w, 0, 0}); p.at(1, v + V3{w, 0, 0}); p.step(); } CHECK(g.level == UNIVERSE, "universo (%d)", g.level); p.grip(0, false); p.grip(1, false); away(p); p.step(150);
    p.at(1, {.22f, .12f, -.45f}); p.step(3); p.pinch(1, true); p.step(72 * 2 + 10); CHECK(g.gals.size() == 2, "una galassia nuova (%d)", (int)g.gals.size()); CHECK(g.gals[1].ink.stars.empty() && g.gals[0].ink.stars.size() == 3, "ogni galassia ha i suoi disegni"); p.pinch(1, false); away(p); p.step(200);
    V3 at = g.gals[0].p; p.at(0, at + V3{-.05f, 0, 0}); p.at(1, at + V3{.05f, 0, 0}); p.step(2); p.grip(0, true); p.grip(1, true); p.step(3); CHECK(g.hand[0].kind == K_GALAXY && g.hand[1].kind == K_GALAXY, "presa con due mani %d %d", g.hand[0].kind, g.hand[1].kind);
    for (int i = 0; i < 72 * 2 && g.level == UNIVERSE; i++) { const float w = .05f + .16f * i / 60; p.at(0, at + V3{-w, 0, 0}); p.at(1, at + V3{w, 0, 0}); p.step(); } CHECK(g.level == GALAXY && g.cur == 0, "si riapre la prima (%d, %d)", g.level, g.cur); p.grip(0, false); p.grip(1, false); away(p); p.step(100);
    worlds = 0; for (const Body& b : g.bodies()) worlds += b.w != nullptr; CHECK(worlds == 2, "con i suoi mondi (%d)", (int)worlds); g.save(); home = g.homeId; life = g.body(home)->w->life; CHECK(p.finite(), "valori finiti");
  }
  { Player p(path); Game& g = *p.g; p.step(5); size_t n = 0; for (const Body& b : g.bodies()) n += b.w != nullptr; CHECK(g.gals.size() == 2 && n == worlds && g.homeId == home, "riaperto: galassie %d mondi %d", (int)g.gals.size(), (int)n); CHECK(g.gals[0].ink.stars.size() == 3 && g.gals[0].ink.links.size() == 2 && g.gals[1].ink.stars.empty() && len(g.gals[0].ink.stars[0] - V3{-.22f, .14f, .30f}) < .012f, "costellazioni salvate al loro posto"); g.save(); }
  {  // un salvataggio della 0.1.2: li' i disegni erano direzioni nel cielo. La figura deve arrivare intera, dentro la galassia
    std::vector<uint8_t> f; { FILE* h = std::fopen(path, "rb"); int c; while ((c = std::fgetc(h)) != EOF) f.push_back((uint8_t)c); std::fclose(h); } const size_t tail = 2 * 8 + 3 * sizeof(V3) + 2 * 8 + worlds * (12 + 32) + 5;  // disegni, e i mondi senza fiumi ne' altro
     f.resize(f.size() - tail);
    auto put = [&](const void* q, size_t n) { const uint8_t* b = (const uint8_t*)q; f.insert(f.end(), b, b + n); }; const int32_t one = 1, n[2] = {3, 2}, l[4] = {0, 1, 1, 2}; std::memcpy(&f[4], &one, 4); std::memcpy(&f[40], &one, 4); const V3 s[3] = {norm(V3{-.9f, .1f, -1}), norm(V3{-.5f, .9f, -1}), norm(V3{.1f, .2f, -1})}; put(n, sizeof n); put(s, sizeof s); put(l, sizeof l);
    { FILE* h = std::fopen(path, "wb"); std::fwrite(f.data(), f.size(), 1, h); std::fclose(h); } Player p(path); Game& g = *p.g; p.step(2); const Constel& c = g.ink(); CHECK(g.gals.size() == 2 && c.stars.size() == 3 && c.links.size() == 2, "disegni della 0.1.2: %d stelle", (int)c.stars.size());
    if (c.stars.size() == 3) { for (const V3& q : c.stars) CHECK(len(q) < .80f && q.z < .60f, "dentro la galassia (%.2f, %.2f, %.2f)", q.x, q.y, q.z); CHECK(c.stars[1].y > c.stars[0].y + .05f && c.stars[1].y > c.stars[2].y + .05f && c.stars[0].x < c.stars[1].x && c.stars[1].x < c.stars[2].x, "stessa figura"); }
    p.step(5); size_t n1 = 0; { const Game& k = g; for (const Body& b : k.bodies()) n1 += b.w != nullptr; CHECK(n1 == worlds, "e i mondi restano (%d)", (int)n1); }
  }
  { Player p(path); Game& g = *p.g; p.step(5); CHECK(std::fabs(g.home->life - life) < .03f || std::fabs(g.lifeAvg - life) < .05f, "vita %.3f", g.home->life); CHECK(g.level == WORLD, "si riparte dal mondo"); }
  std::remove(path);
}

// Il salvataggio che chi gioca ha gia': mondo identico, e i puntini nello sfondo tornano pianeti con le loro terre vere.
static void testOldSaves() {
  const uint32_t s0 = 20261227u, s1 = s0 * 1664525u + 1013904223u, s2 = s1 * 1664525u + 1013904223u;
  for (int ver = 1; ver <= 2; ver++) {
    const char* path = ver == 1 ? "palmo_v1.sav" : "palmo_v2.sav"; std::remove(path); std::vector<float> h0;
    Player a; Game& g = *a.g; g.newWorld(s2, 2); { Player o; for (int i = 0; i < NM; i++) h0.push_back(o.g->home->c[i].h); CHECK(o.g->home->seed == s0, "primo mondo"); }
    Rng r(2); for (int i = 0; i < 72 * 45; i++) { if (i % 6 == 0) g.rainAt(r.dir(), .2f, .5f); for (Meteor& m : g.meteor) m.state = 0; a.step(); } const int32_t vill = (int32_t)g.villages.size();
    { FILE* f = std::fopen(path, "wb"); struct { uint32_t magic, seed; int32_t pal, villages, gallery; uint32_t milestones; int32_t complete, tutorial, worlds, hint; } h{ver == 1 ? 0x314D4C50u : 0x324D4C50u, s2, 2, vill, 2, 3, 0, 3, 2, 2}; std::fwrite(&h, sizeof h, 1, f);
      struct Body2 { int32_t type, home; V3 p, v; float m, r, food; int32_t look[3]; uint32_t seed; }; if (ver == 2) { int32_t m[16] = {5, -1, 3, 4, 777, 2, 2}; std::fwrite(m, sizeof m, 1, f); }
      std::vector<uint8_t> b(NV * 2); for (int i = 0; i < NV; i++) { b[i * 2] = (uint8_t)(g.cells[i].life * 255); b[i * 2 + 1] = (uint8_t)(g.cells[i].m * 255); } std::fwrite(b.data(), b.size(), 1, f); for (const Village& v : g.villages) { int32_t s[3] = {v.cell, v.target, v.lighthouse}; std::fwrite(s, sizeof s, 1, f); } int32_t gal[2] = {0, 1}; std::fwrite(gal, sizeof gal, 1, f);
      if (ver == 2) { Body2 q[2] = {{1, 0, {0, 0, 0}, {}, 1, .05f, 0, {0, 0, -1}, 1}, {0, 0, {.4f, 0, 0}, {0, 0, .3f}, .02f, .025f, 0, {1, 3, -1}, 55}}; std::fwrite(q, sizeof q, 1, f); } std::fclose(f); }
    const float life = g.lifeAvg; const int trees = g.trees;
    { Player p(path); Game& q = *p.g; p.step(10); CHECK(std::fabs(q.lifeAvg - life) < .02f, "v%d vita %.3f -> %.3f", ver, life, q.lifeAvg); CHECK((int)q.villages.size() == vill, "villaggi"); CHECK(q.home->seed == s2 && q.tutorial == 3, "stesso mondo");
      const Body *w0 = nullptr, *w1 = nullptr; int n = 0; for (const Body& b : q.bodies()) if (b.w) { n++; if (b.w->seed == s0) w0 = &b; if (b.w->seed == s1) w1 = &b; } CHECK(w0 && w1 && n == (ver == 1 ? 3 : 4), "v%d: i due vecchi mondi sono tornati (%d)", ver, n);
      if (w0) { float e = 0; for (int i = 0; i < NM; i++) e = std::max(e, std::fabs(w0->w->c[i].h - h0[i])); CHECK(e < 1e-6f, "con le stesse terre (%.6f)", e); CHECK(w0->w->life > .3f, "e vivi (%.2f)", w0->w->life); }
      p.step(72 * 8); CHECK(q.trees > trees * 3 / 4, "alberi %d -> %d", trees, q.trees); q.save(); } { Player p(path); p.step(3); int n = 0; for (const Body& b : p.g->bodies()) n += b.w != nullptr; CHECK(n == (ver == 1 ? 3 : 4), "risalvato nel formato nuovo (%d)", n); }
    std::remove(path);
  }
}

// ---------------------------------------------------------------- la natura che risponde (0.1.3)
// Un mondo gia' verde tra le mani.
static void green(Player& p, float sec = 40) { Game& g = *p.g; ready(p); p.in.hand[0].active = p.in.hand[1].active = false; Rng r(3); for (int i = 0; i < 72 * sec; i++) { if (i % 6 == 0) g.rainAt(r.dir(), .2f, .5f); for (Meteor& m : g.meteor) m.state = 0; p.step(); } }
static void gone(Player& p) { for (int s = 0; s < 2; s++) p.in.hand[s] = HandInput{}; p.step(30); }
// La punta dell'indice nudo in un punto; le altre dita un poco piu' indietro.
static void finger(Player& p, V3 at, V3 out) { out = norm(out); bare(p, 1, at + out * .13f, perp(out), -out); const V3 e = at - p.in.hand[1].j[J_INDEX + 4]; for (V3& j : p.in.hand[1].j) j += e; for (int k : {J_MIDDLE, J_RING, J_LITTLE}) for (int i = 2; i < 5; i++) p.in.hand[1].j[k + i] += out * .035f; p.in.hand[1].j[J_THUMB + 3] += out * .03f; }
static V3 out(const Game& g, int cell) { return rot(g.pq, g.cells[cell].n); }
template <class F> static int pick(const Game& g, F f) { int b = -1; float bs = -9; for (int i = 0; i < NV; i++) { const float s = dot(out(g, i), g.toHead); if (f(g.cells[i]) && s > bs) { bs = s; b = i; } } return b; }
static int count(const Game& g, int mesh) { return (int)g.draw.world[mesh].size(); }

// Un mondo gia' vivo, lasciato in pace, resta vivo: nessuno deve tornare e trovarlo spento.
static void testAlone() {
  Player p; Game& g = *p.g; green(p, 45); auto wait = [&](int s) { for (int i = 0; i < 72 * s; i++) { for (Meteor& k : g.meteor) k.state = 0; p.step(); } }; wait(120); const float a = g.lifeAvg; const int t = g.trees; wait(60 * 13); int dry = 0, n = 0; for (const Cell& c : g.cells) if (c.h > 0 && c.life > .35f) { n++; dry += c.m < .15f; }
  std::printf("  da solo: vita %.3f, dopo 13 minuti %.3f; alberi %d -> %d; bosco secco %d su %d\n", a, g.lifeAvg, t, g.trees, dry, n); CHECK(g.lifeAvg > a - .01f && g.trees > t * .97f, "un mondo vivo resta vivo"); CHECK(dry < n / 50, "il bosco non si secca");
}

static void testSea() {
  const char* path = "palmo_mare.sav"; std::remove(path); float reef = 0; int at = 0; uint32_t home = 0;
  { Player p(path); Game& g = *p.g; green(p); at = pick(g, [](const Cell& c) { return c.h < -.18f && c.h > -.45f; }); const float before = g.cells[at].life;
    for (int i = 0; i < 72 * 14; i++) { finger(p, g.planetPos + out(g, at) * (g.R() - .012f), out(g, at)); p.step(); }
    CHECK(g.dipK[1] > .8f, "il mare si apre: %.2f", g.dipK[1]); CHECK(g.cells[at].life > before + .3f, "coralli: %.2f -> %.2f", before, g.cells[at].life); CHECK(count(g, M_CORAL) + count(g, M_ALGA) > 12, "coralli visibili %d", count(g, M_CORAL) + count(g, M_ALGA)); CHECK(g.hand[1].kind == K_NONE, "la mano resta libera"); CHECK(p.finite(), "valori finiti");
    const float land = g.lifeAvg; gone(p); p.step(72 * 5); CHECK(g.dipK[1] < .02f && count(g, M_CORAL) == 0, "e si richiude: %.2f", g.dipK[1]); CHECK(std::fabs(g.lifeAvg - land) < .08f, "la vita sulla terra non cambia: %.2f %.2f", land, g.lifeAvg);
    reef = g.cells[at].life; g.save(); home = g.homeId;
    // sulla terra non si apre niente
    const int l = pick(g, [](const Cell& c) { return c.h > .10f && c.h < .25f; }); for (int i = 0; i < 90; i++) { finger(p, g.planetPos + out(g, l) * (g.R() * 1.01f), out(g, l)); p.step(); } CHECK(g.dipK[1] < .05f, "sulla terra no: %.2f", g.dipK[1]); }
  { Player p(path); Game& g = *p.g; int near = at; float best = 0; for (int i = 0; i < NV; i++) if (g.cells[i].h < 0 && dot(g.cells[i].n, g.cells[at].n) > .996f) best = std::max(best, g.cells[i].life); (void)near; CHECK(g.homeId == home && best > reef * .6f, "la barriera si salva: %.2f -> %.2f", reef, best); }
  std::remove(path);
}

static void testRivers() {
  const char* path = "palmo_fiumi.sav"; std::remove(path); size_t n = 0; V3 a, z;
  { Player p(path); Game& g = *p.g; green(p, 25);
    const int m = pick(g, [](const Cell& c) { return c.h > .45f; }); for (int i = 0; i < 60; i++) { finger(p, g.planetPos + out(g, m) * (g.R() * (1 + terrainDisp(g.cells[m].h)) + .004f), out(g, m)); p.step(); }
    CHECK(g.home->rivers.size() == 1, "sorgente: %d", (int)g.home->rivers.size()); if (g.home->rivers.empty()) return; gone(p); int f = 0; while (f++ < 72 * 25 && !g.home->rivers[0].done) p.step();
    const River r = g.home->rivers[0]; CHECK(r.done && r.p.size() > 8, "arriva da solo: %d punti in %.1f s", (int)r.p.size(), f / 72.f); CHECK(g.cells[g.nearest(r.p.back())].h <= .02f, "finisce nel mare (%.3f)", g.cells[g.nearest(r.p.back())].h);
    float gap = 0; for (size_t i = 1; i < r.p.size(); i++) gap = std::max(gap, len(r.p[i] - r.p[i - 1])); CHECK(gap < .07f, "senza salti: %.3f", gap); p.step(3); CHECK(g.draw.water.size() >= 24 && p.finite(), "nastro d'acqua %d", (int)g.draw.water.size());
    int c = 0; float wet = 1; for (int i = 0; i < NV; i++) if (g.cells[i].h > 0 && len(g.cells[i].n - r.p[r.p.size() / 2]) < .05f) { wet = std::min(wet, g.cells[i].m); c++; } p.step(72 * 2); CHECK(c > 0 && wet > .5f, "rive bagnate %.2f", wet);
    // Il secondo segue il dito, anche lontano dalla strada piu' corta
    int k = -1; for (int i = 0; i < NV && k < 0; i++) if (g.cells[i].h > .42f && dot(out(g, i), g.toHead) > .1f && len(g.cells[i].n - r.p[0]) > .45f) k = i; if (k < 0) for (int i = 0; i < NV && k < 0; i++) if (g.cells[i].h > .42f && len(g.cells[i].n - r.p[0]) > .3f) k = i;
    const V3 n0 = g.cells[k].n, ax = perp(n0); for (int i = 0; i < 60; i++) { finger(p, g.planetPos + rot(g.pq, n0) * (g.R() * (1 + terrainDisp(g.cells[k].h)) + .004f), rot(g.pq, n0)); p.step(); }
    V3 e = n0; for (int i = 0; i < 72 * 3 && g.home->rivers.size() == 2 && !g.home->rivers[1].done; i++) { e = rot(axisAngle(ax, .45f * i / (72 * 3.f)), n0); const int q = g.nearest(e); finger(p, g.planetPos + rot(g.pq, e) * (g.R() * (1 + terrainDisp(g.cells[q].h)) + .005f), rot(g.pq, e)); p.step(); }
    CHECK(g.home->rivers.size() == 2, "secondo fiume"); if (g.home->rivers.size() < 2) return; float best = 9; for (const V3& q : g.home->rivers[1].p) best = std::min(best, len(q - e)); CHECK(best < .12f || g.home->rivers[1].done, "segue il dito: %.3f", best);
    gone(p); for (int i = 0; i < 72 * 25 && !g.home->rivers[1].done; i++) p.step(); CHECK(g.home->rivers[1].done, "e poi va al mare"); { const V3 q = g.home->rivers[1].p.back(); float join = 9; for (const V3& k : g.home->rivers[0].p) join = std::min(join, len(k - q)); CHECK(g.cells[g.nearest(q)].h <= .02f || join < .02f, "mare o confluenza: h %.2f, altro fiume a %.2f", g.cells[g.nearest(q)].h, join); } n = g.home->rivers.size(); a = r.p[0]; z = g.home->rivers[1].p.back();
    g.leaveWorld(); p.step(200); CHECK(g.draw.water.size() > 40 && p.finite(), "si vede anche dalla galassia %d", (int)g.draw.water.size()); g.save(); }
  { Player p(path); Game& g = *p.g; p.step(2); CHECK(g.home->rivers.size() == n && n && len(g.home->rivers[0].p[0] - a) < .001f && len(g.home->rivers[n - 1].p.back() - z) < .001f, "i fiumi si salvano (%d)", (int)g.home->rivers.size()); CHECK(g.draw.water.size() > 40, "e si rivedono"); }
  std::remove(path);
}

static void testCaress() {
  Player p; Game& g = *p.g; green(p); const int l = pick(g, [](const Cell& c) { return c.h > .05f && c.h < .30f && c.life > .5f; }); const V3 n0 = g.cells[l].n, ax = perp(n0); float cov = 0, bend = 0;
  for (int i = 0; i < 72 * 4; i++) { const V3 n = rot(axisAngle(ax, .45f * std::sin(i * .05f)), n0), w = rot(g.pq, n); const float h = std::max(0.f, g.cells[g.nearest(n)].h); bare(p, 1, g.planetPos + w * (g.R() * (1 + terrainDisp(h)) + .022f), -w, cross(w, rot(g.pq, ax))); p.step(); cov = std::max(cov, i > 40 ? g.home->cov[1] : 0.f); bend = std::max(bend, g.draw.touchK[0]); }
  int open = 0; for (float b : g.bloom) open += b > 0; CHECK(open > 25 && count(g, M_FLOWER) > 15, "fiori aperti %d, disegnati %d", open, count(g, M_FLOWER)); CHECK(bend > .3f, "il bosco si piega %.2f", bend); CHECK(cov < .55f, "accarezzare non fa buio: %.2f", cov); CHECK(g.hand[1].kind == K_NONE && g.home->prints.empty(), "non afferra e non lascia impronte"); CHECK(p.finite(), "valori finiti");
  gone(p); p.step(72 * 100); open = 0; for (float b : g.bloom) open += b > 0; CHECK(open == 0, "poi si richiudono: %d", open);
  // Il viso vicinissimo: compaiono le cose piccole
  const int before = count(g, M_FERN) + count(g, M_GRASS); p.in.headPos = g.planetPos + rot(g.pq, n0) * (g.R() + .16f); p.step(90); CHECK(before == 0 && g.closeK > .7f && count(g, M_FERN) + count(g, M_GRASS) > 40, "da vicino: %.2f, %d cose", g.closeK, count(g, M_FERN) + count(g, M_GRASS));
}

// La mano appoggiata: ogni articolazione segue la curva del mondo.
static void laid(Player& p, int s, V3 n, V3 f, float lift = .010f) { const Game& g = *p.g; bare(p, s, g.planetPos + n * (g.R() + .02f), -n, f); for (V3& j : p.in.hand[s].j) { const V3 d = norm(j - g.planetPos); j = g.planetPos + d * (g.R() * (1 + terrainDisp(std::max(0.f, g.cells[g.nearest(rot(conj(g.pq), d))].h))) + lift); } }
static void testPrint() {
  const char* path = "palmo_impronta.sav"; std::remove(path); size_t n = 0;
  { Player p(path); Game& g = *p.g; green(p); const int l = pick(g, [](const Cell& c) { return c.h > .05f && c.h < .25f; }); const V3 a = g.cells[l].n;
    for (int i = 0; i < 100; i++) { const V3 w = rot(g.pq, a); laid(p, 1, w, cross(w, perp(w))); p.step(); }
    CHECK(g.home->prints.size() == 1, "impronta: %d", (int)g.home->prints.size()); if (g.home->prints.empty()) return; n = g.home->prints[0].p.size(); CHECK(n > 24, "fiori %d", (int)n); float wide = 0; for (const V3& q : g.home->prints[0].p) wide = std::max(wide, len(q - g.home->prints[0].p[0])); CHECK(wide > .5f, "grande come una mano: %.2f", wide);
    for (int i = 0; i < 100; i++) { const V3 w = rot(g.pq, a); laid(p, 1, w, cross(w, perp(w))); p.step(); } CHECK(g.home->prints.size() == 1, "tenendola li' non si ripete"); gone(p); p.step(72 * 4); CHECK(count(g, M_FLOWER) + count(g, M_LILY) >= (int)n && p.finite(), "si vede: %d", count(g, M_FLOWER) + count(g, M_LILY));
    // una mano sospesa a 7 cm fa buio, non lascia impronte
    for (int i = 0; i < 120; i++) { const V3 w = rot(g.pq, a); bare(p, 1, g.planetPos + w * (g.R() + .06f), -w, perp(w)); p.step(); } CHECK(g.home->prints.size() == 1 && g.home->cov[1] > .5f, "sospesa: buio %.2f", g.home->cov[1]); g.save(); }
  { Player p(path); CHECK(p.g->home->prints.size() == 1 && p.g->home->prints[0].p.size() == n, "si salva"); } std::remove(path);
}

static void testSapling() {
  const char* path = "palmo_albero.sav"; std::remove(path);
  { Player p(path); Game& g = *p.g; green(p); const V3 rest{.30f, -.25f, -.30f}; auto up = [&](V3 at, int f) { for (int i = 0; i < f; i++) { bare(p, 1, at, {0, 1, 0}, {0, 0, -1}); p.step(); } };
    up(rest, 40); CHECK(g.sprout <= 0, "non subito"); up(rest, 72 * 7); CHECK(g.sprout > .9f, "cresce: %.2f", g.sprout); CHECK(g.menuK < .05f, "e non apre i pulsanti");
    const int l = pick(g, [](const Cell& c) { return c.h > .05f && c.h < .25f; }); const V3 a = g.cells[l].n; for (int i = 0; i < 80 && g.home->plants.empty(); i++) { const V3 w = rot(g.pq, a), to = g.planetPos + w * (g.R() + .020f) - V3{0, .03f, 0}; bare(p, 1, mix(rest, to, std::min(1.f, i / 50.f)), {0, 1, 0}, {0, 0, -1}); p.step(); }
    CHECK(g.home->plants.size() == 1 && g.sprout <= 0, "piantato: %d", (int)g.home->plants.size()); if (g.home->plants.empty()) return; CHECK(len(g.home->plants[0].n - a) < .35f, "dove l'ho messo: %.2f", len(g.home->plants[0].n - a)); p.step(72 * 10); CHECK(g.home->plants[0].g > .99f && p.finite(), "adulto %.2f", g.home->plants[0].g);
    // girando la mano le foglie se ne vanno
    up(rest, 72 * 4); CHECK(g.sprout > .2f, "un altro %.2f", g.sprout); for (int i = 0; i < 60; i++) { bare(p, 1, rest, {0, -1, 0}, {0, 0, -1}); p.step(); } CHECK(g.sprout <= 0 && g.home->plants.size() == 1, "mano girata");
    // preso con l'altra mano e piantato su un mondo della galassia
    gone(p); g.leaveWorld(); p.step(200); g.timeK = 0; const uint32_t w = putWorld(g, {-.30f, .02f, .30f}, .4f); up({.34f, -.30f, -.30f}, 72 * 8); CHECK(g.sprout > .9f, "cresce anche nella galassia: %.2f", g.sprout);
    auto left = [&](V3 at, float pinch) { bare(p, 0, at, {0, -1, 0}, {0, 0, -1}, pinch); const V3 e = at - mix(p.in.hand[0].j[J_THUMB + 3], p.in.hand[0].j[J_INDEX + 4], .5f); for (V3& j : p.in.hand[0].j) j += e; }; const V3 top = g.saplingTop();
    for (int i = 0; i < 20; i++) { left(top, 0); bare(p, 1, {.34f, -.30f, -.30f}, {0, 1, 0}, {0, 0, -1}); p.step(); } for (int i = 0; i < 10; i++) { left(top, 1); bare(p, 1, {.34f, -.30f, -.30f}, {0, 1, 0}, {0, 0, -1}); p.step(); } CHECK(g.hand[0].kind == K_SAPLING && g.sprout <= 0, "preso con la sinistra (%d)", g.hand[0].kind);
    const Body* b = g.body(w); int c = 0; float hb = -9; for (int i = 0; i < NM; i++) if (b->w->c[i].h > .05f && rot(b->q, g.ico.v[i]).z > hb) { hb = rot(b->q, g.ico.v[i]).z; c = i; } for (int i = 0; i < 60; i++) { b = g.body(w); const V3 to = b->p + rot(b->q, g.ico.v[c]) * (b->r + .01f); left(mix(top, to, i / 59.f), 1); p.in.hand[1].active = false; p.step(); } b = g.body(w); left(b->p + rot(b->q, g.ico.v[c]) * (b->r + .01f), 0); p.step(4);
    CHECK(g.body(w)->w->plants.size() == 1, "piantato lassu': %d", (int)g.body(w)->w->plants.size()); gone(p); g.save(); }
  { Player p(path); Game& g = *p.g; int n = 0; for (const Body& b : g.bodies()) if (b.w) n += (int)b.w->plants.size(); CHECK(n == 2, "si salvano: %d", n); } std::remove(path);
}

static void testFlocks() {
  Player p; Game& g = *p.g; green(p, 60); CHECK(g.birds.size() > 12 && g.fish.size() > 6, "uccelli %d, pesci %d", (int)g.birds.size(), (int)g.fish.size());
  const V3 at = g.planetPos + norm(g.toHead + V3{.5f, .2f, 0}) * (g.R() + .07f); for (int i = 0; i < 72 * 4; i++) { finger(p, at, at - g.planetPos); p.step(); } int n = 0; for (const Bird& b : g.birds) n += len(g.toWorld(b.p) - at) < .07f; CHECK(n > (int)g.birds.size() * 2 / 3, "seguono il dito: %d su %d", n, (int)g.birds.size());
  for (const Fish& f : g.fish) CHECK(g.cells[g.nearest(f.n)].h < .02f, "i pesci restano in acqua (%.2f)", g.cells[g.nearest(f.n)].h);
  gone(p); g.leaveWorld(); p.step(200); g.timeK = 0; const uint32_t a = putWorld(g, {-.30f, .02f, .32f}, .7f), b = putWorld(g, {.32f, .02f, .32f}, 0); p.step(2); const float l0 = g.body(b)->w->life;
  for (int i = 0; i < 60; i++) { const Body* k = g.body(a); finger(p, k->p + V3{0, .01f, k->r + .012f}, {0, .2f, 1}); p.step(); } CHECK(g.guests.size() == 16, "uno stormo parte: %d", (int)g.guests.size());
  for (int i = 0; i < 72 * 3 && !g.guests.empty(); i++) { const V3 A = g.body(a)->p, B = g.body(b)->p; const float k = std::min(1.f, i / 110.f); finger(p, mix(A, B, k) + V3{0, .02f, g.body(b)->r + .015f}, {0, .2f, 1}); p.step(); } g.timeK = 1; g.body(b)->w->temp = 0; p.step(40); CHECK(g.guests.empty() && g.body(b)->w->life > l0 + .01f, "si ferma sull'altro mondo: rimasti %d, vita %.3f -> %.3f", (int)g.guests.size(), l0, g.body(b)->w->life); CHECK(p.finite(), "valori finiti");
}

static void testShell() {
  Player p; Game& g = *p.g; ready(p); away(p); const V3 c = g.planetPos; p.at(1, c + V3{.10f, -.08f, .05f}); p.step(3); p.grip(1, true); p.step(3); CHECK(g.hand[1].kind == K_PLANET, "preso"); CHECK(g.shellK < .01f, "lontano: silenzio"); const V3 off = g.hand[1].p - g.planetPos;
  p.move(1, V3{.078f + g.R() + .02f, -.02f, .02f} + off, .8f); p.step(60); CHECK(g.shellK > .8f && true, "all'orecchio: %.2f", g.shellK); CHECK(len(g.planetPos - V3{.078f + g.R() + .02f, -.02f, .02f}) < .02f, "resta dov'e' la mano"); p.move(1, c + off, .6f); p.step(120); CHECK(g.shellK < .05f, "e poi tace: %.2f", g.shellK); p.grip(1, false); away(p);
  g.leaveWorld(); p.step(200); g.timeK = 0; const uint32_t a = putWorld(g, {-.30f, .02f, .30f}, .6f); p.at(0, g.body(a)->p); p.step(3); p.at(0, g.body(a)->p); p.grip(0, true); p.step(3); CHECK(g.hand[0].kind == K_BODY, "un mondo piccolo (%d)", g.hand[0].kind); p.move(0, {-.078f - .04f - .015f, -.02f, .02f}, .8f); p.step(80); CHECK(g.shellK > .7f, "all'altro orecchio: %.2f", g.shellK); CHECK(p.finite(), "valori finiti");
}

// Una galassia rimasta senza mondi non deve far perdere tutto il resto.
static void testEmptyGalaxy() {
  const char* path = "palmo_vuota.sav"; std::remove(path);
  { Player p(path); Game& g = *p.g; ready(p); away(p); g.leaveWorld(); p.step(150); g.ink().stars = {{.1f, .1f, .1f}, {.2f, .1f, .1f}}; g.ink().links = {{0, 1}}; g.bodies().erase(std::remove_if(g.bodies().begin(), g.bodies().end(), [](const Body& b) { return b.w != nullptr; }), g.bodies().end()); p.step(30); g.press(B_WORLD); p.step(30); CHECK(p.finite(), "valori finiti"); g.save(); }
  { Player p(path); Game& g = *p.g; p.step(3); CHECK(g.ink().stars.size() == 2 && g.home && g.body(g.homeId), "disegni %d, un mondo nuovo %d", (int)g.ink().stars.size(), g.home != nullptr); CHECK(p.finite(), "valori finiti"); } std::remove(path);
}

// Un giocatore che fa di tutto, a caso: nessun gesto, in nessun ordine, deve rompere il gioco.
static uint32_t chaosFrom = 1, chaosN = 6;
static void testChaos() {
  const char* path = "palmo_caso.sav"; std::remove(path); int seen[KIND_COUNT] = {0}, levels[3] = {0}; int riv = 0, pr = 0, pl = 0, gu = 0;
  for (uint32_t s = chaosFrom; s < chaosFrom + chaosN; s++) {
    Player p(path); Game& g = *p.g; g.tutorial = 3; if (s & 1) g.learned = 0; Rng r(s * 977); bool nude[2] = {false, true}; V3 at[2], to[2]; float gr[2] = {0, 0}, pi2[2] = {0, 0}; int left[2] = {0, 0}, pose[2] = {0, 0}; Q q[2]; V3 n[2], f[2];
    if (s == 2 || s == 5) green(p, 20);
    for (int k = 0; k < 72 * 75; k++) {
      p.in.dt = r.f() < .02f ? r.f(0, .3f) : 1.f / 72; p.in.menu = r.f() < .002f; p.in.canRoom = s != 3;
      if (r.f() < .012f) g.press(r.f() < .3f ? r.i(B_MORE) : r.i(BUTTON_COUNT)); if (r.f() < .0006f) g.press(100 + r.i(8)); if (r.f() < .01f) g.calm = false; if (r.f() < .001f) g.recenter(); if (r.f() < .001f) g.save(); if (r.f() < .002f) { p.in.headPos = r.dir() * r.f(0, .5f); p.in.headRot = axisAngle(r.dir(), r.f(-1.f, 1.f)); } if (r.f() < .004f) { p.in.headPos = {}; p.in.headRot = {}; }
      for (int h = 0; h < 2; h++) {
        if (--left[h] <= 0) {
          left[h] = 10 + r.i(140); const int what = r.i(9); V3 c = g.planetPos; if (g.level != WORLD && !g.bodies().empty()) c = g.bodies()[(size_t)r.i((int)g.bodies().size())].p; const V3 d = r.dir();
          to[h] = what < 3 ? c + d * (g.level == WORLD ? g.R() * r.f(.9f, 1.15f) : .045f) : what == 3 ? c : what == 4 ? g.toWorld(g.sunP) : what == 5 ? g.toWorld(g.cloud[r.i(3)].p) : what == 6 ? g.galC + d * r.f(0, .6f) : what == 7 ? V3{h ? .12f : -.12f, 0, .02f} : V3{r.f(-.5f, .5f), r.f(-.5f, .3f), r.f(-.7f, 0)};
          gr[h] = r.f() < .35f ? 1.f : 0.f; pi2[h] = r.f() < .35f ? 1.f : 0.f; q[h] = axisAngle(r.dir(), r.f(0, 3)); pose[h] = r.f() < .16f ? 1 + r.i(2) : 0; if (pose[h] == 1) { left[h] = 72 * 8; to[h] = {h ? .3f : -.3f, -.25f, -.3f}; } if (pose[h] == 2) left[h] = 130; n[h] = r.f() < .3f ? V3{0, 1, 0} : r.f() < .5f ? norm(c - to[h]) : r.dir(); f[h] = r.dir(); if (r.f() < .10f) nude[h] = !nude[h]; if (r.f() < .06f) { p.in.hand[h] = HandInput{}; left[h] = r.i(60); at[h] = to[h]; continue; } p.in.hand[h].active = true;
        }
        if (!p.in.hand[h].active) continue; at[h] = mix(at[h], to[h], .06f);
        if (pose[h] == 1) { at[h] = to[h]; bare(p, h, at[h], {0, 1, 0}, {0, 0, -1}); } else if (pose[h] == 2 && g.level == WORLD) laid(p, h, n[h], f[h]);
        else if (nude[h]) bare(p, h, at[h], n[h], f[h], pi2[h], gr[h]); else { p.in.hand[h] = HandInput{}; p.in.hand[h].rot = q[h]; p.at(h, at[h]); p.pinch(h, pi2[h] > 0); p.grip(h, gr[h] > 0); }
      }
      p.step(); for (int h = 0; h < 2; h++) if (g.hand[h].held) seen[g.hand[h].kind]++; levels[g.level]++; gu += !g.guests.empty();
      if (k % 72 == 0) { CHECK(p.finite(), "giocatore %u, secondo %d", s, k / 72); CHECK(g.home != nullptr && len(g.planetPos - g.calmPos) < 30, "mondo vicino"); if (fails > 3) return; }
      if (k % 720 == 719) for (const Galaxy& u : g.gals) for (const Body& b : u.bodies) CHECK(std::isfinite(len(b.p)) && len(b.p - g.galC) < 6 && b.r > 0 && b.r < .3f, "corpo tipo %d a %.1f m, raggio %.3f", b.type, len(b.p - g.galC), b.r);
    }
    for (const Body& b : g.bodies()) if (b.w) { riv += (int)b.w->rivers.size(); pr += (int)b.w->prints.size(); pl += (int)b.w->plants.size(); } g.save();
    // Finito il caos, tutto deve tornare normale: niente resta in mano, il tempo scorre, e si entra ed esce dai mondi
    p.in.dt = 1.f / 72; p.in.headPos = {}; p.in.headRot = {}; if (g.drawing) g.press(B_DONE); if (g.gasOn) g.press(B_GAS); gone(p); p.step(72 * 17); CHECK(!g.hand[0].held && !g.hand[1].held && g.timeK == 1 && g.dipK[0] < .01f && g.dipK[1] < .01f && g.shellK < .01f && g.sprout <= 0 && g.menuK < .01f, "giocatore %u: tempo %.1f, mare %.2f %.2f, orecchio %.2f, albero %.2f, menu %.2f", s, g.timeK, g.dipK[0], g.dipK[1], g.shellK, g.sprout, g.menuK);
    if (g.level == UNIVERSE) { g.press(B_GALAXY); p.step(200); } CHECK(g.level != UNIVERSE, "dall'universo si rientra"); if (g.level == GALAXY) { g.press(B_WORLD); p.step(300); } CHECK(g.level == WORLD && g.gal < .02f && len(g.planetPos) < 1.2f, "giocatore %u: di nuovo nel mondo (livello %d, %.2f, a %.2f m)", s, g.level, g.gal, len(g.planetPos)); g.press(B_GALAXY); p.step(200); CHECK(g.level == GALAXY && g.body(g.homeId), "e di nuovo fuori"); CHECK(p.finite(), "valori finiti alla fine");
  }
  int kinds = 0; for (int k = 1; k < KIND_COUNT; k++) kinds += seen[k] > 0; std::printf("  a caso: %d gesti diversi su %d, passi mondo/galassia/universo %d/%d/%d, fiumi %d impronte %d alberi %d stormi %d\n", kinds, KIND_COUNT - 1, levels[0], levels[1], levels[2], riv, pr, pl, gu); CHECK(kinds >= 9 || chaosN < 6, "gesti provati %d", kinds); std::remove(path);
}

#include "test_wonders.inc"

int main(int argc, char** argv) {
  struct { const char* n; void (*f)(); } T[] = {{"mondo", testWorld}, {"presa", testGrab}, {"partita", testPlaythrough}, {"bigbang", testBigBangAndSave}, {"mani", testHandTracking}, {"comfort", testComfort}, {"audio", testAudio},
    {"menu", testMenu}, {"crescita", testGrow}, {"trapianto", testTransplant}, {"clima", testClimate}, {"palmi", testPalms}, {"incrocio", testCross}, {"galassia", testGalaxyLife}, {"nebulosa", testNebula}, {"disegno", testDrawingAndUniverse}, {"vecchi", testOldSaves},
    {"dasolo", testAlone}, {"mare", testSea}, {"fiumi", testRivers}, {"carezza", testCaress}, {"impronta", testPrint}, {"albero", testSapling}, {"stormi", testFlocks}, {"orecchio", testShell}, {"vuota", testEmptyGalaxy}, {"caso", testChaos},
    {"puntare", testPointing}, {"onde", testWaves}, {"laghi", testLakes}, {"boschi", testWoods}, {"oasi", testOases}, {"cascate", testFalls}, {"galassia2", testGalaxy2}, {"disegno2", testInk2}};
  if (argc > 2) { chaosFrom = (uint32_t)std::atoi(argv[2]); chaosN = 4; }  // test_game caso 100: altri giocatori
  for (auto& t : T) {
    if (argc > 1 && std::strcmp(argv[1], t.n)) continue;
    int b = fails;
    t.f();
    std::printf("%s %s\n", fails == b ? "OK     " : "ERRORE ", t.n);
  }
  return fails ? 1 : 0;
}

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
static uint32_t putWorld(Game& g, V3 l, float life, Genes q = {}) { Body b; b.type = B_PLANET; b.r = .04f; b.m = .03f; b.p = g.galC + l; b.w = g.makeWorld((uint32_t)(l.x * 1000) * 31u + 77u + (uint32_t)(l.z * 991), q, life); b.t = 99; const uint32_t id = g.addBody(b); g.circularize(*g.body(id), 1); return id; }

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
  const bool room = g.wantRoom; touch(B_ROOM); CHECK(g.wantRoom != room, "stanza/cosmo"); touch(B_ROOM); CHECK(g.wantRoom == room, "e ritorno, una volta per tocco");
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
  // Il temporale accelera
  const uint32_t a1 = putWorld(g, {-.5f, 0, .1f}, 0), a2 = putWorld(g, {.1f, 0, -.55f}, 0); { WRef r; Body* k = g.body(a1); r.w = k->w.get(); r.C = k->p; r.R = k->r; r.q = k->q; r.b = k; g.doStorm(r); }
  for (int k = 0; k < 72 * 35; k++) { p.step(); g.body(a1)->w->temp = g.body(a2)->w->temp = 0; } const float l1 = g.body(a1)->w->life, l2 = g.body(a2)->w->life;
  std::printf("  crescita: 10%% a %.0f s, 40%% a %.0f s; dopo 35 s con temporale %.2f, senza %.2f\n", t10, t40, l1, l2); CHECK(l1 > l2 * 1.5f && l1 > .05f, "la pioggia conta: %.3f contro %.3f", l1, l2);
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

static void testWeatherHands() {
  Player p; Game& g = *p.g; ready(p); p.in.hand[0].active = p.in.hand[1].active = false; Rng r(3); for (int i = 0; i < 72 * 40; i++) { if (i % 6 == 0) g.rainAt(r.dir(), .2f, .5f); for (Meteor& m : g.meteor) m.state = 0; p.step(); }
  auto rest = [&] { bare(p, 0, {-.45f, -.5f, -.1f}, {0, -1, 0}, {0, 0, -1}); bare(p, 1, {.45f, -.5f, -.1f}, {0, -1, 0}, {0, 0, -1}); p.step(80); };
  // Muovere le mani normalmente non scatena niente
  rest(); for (int i = 0; i < 72 * 6; i++) { bare(p, 1, V3{.25f * std::sin(i * .03f), -.05f, -.38f + .06f * std::sin(i * .05f)}, {0, -1, -.2f}, {0, 0, -1}); p.step(); } CHECK(g.home->storm <= 0 && g.home->snow <= 0 && g.home->cyc <= 0, "gesti normali: %.1f %.1f %.1f", g.home->storm, g.home->snow, g.home->cyc);
  // Le mani battono
  rest(); for (int i = 0; i < 24; i++) { const float d = std::max(.030f, .28f - .02f * i); bare(p, 0, {-d, -.12f, -.30f}, {1, 0, 0}, {0, .4f, -1}); bare(p, 1, {d, -.12f, -.30f}, {-1, 0, 0}, {0, .4f, -1}); p.step(); } CHECK(g.home->storm > .5f, "temporale %.2f", g.home->storm);
  // Il dito gira in tondo sopra il mondo
  rest(); { const V3 C = g.planetPos + V3{0, g.R() + .06f, .03f}; for (int i = 0; i < 72 * 2 && g.home->cyc <= 0; i++) { const float a = i * .11f; bare(p, 1, C, {0, -1, 0}, {0, -.2f, -1}); const V3 e = C + V3{std::cos(a) * .045f, 0, std::sin(a) * .045f} - p.in.hand[1].j[J_INDEX + 4]; for (V3& j : p.in.hand[1].j) j += e; p.step(); } CHECK(g.home->cyc > .5f, "ciclone %.2f", g.home->cyc); }
  // Le dita si sfregano sopra il mondo, come col sale
  rest(); { const V3 C = g.planetPos + V3{0, g.R() + .09f, .04f}; for (int i = 0; i < 72 * 3 && g.home->snow <= 0; i++) { bare(p, 1, C, {0, -1, 0}, {0, -.2f, -1}, .8f); const V3 e = C - p.in.hand[1].j[J_INDEX + 4]; for (V3& j : p.in.hand[1].j) j += e; p.in.hand[1].j[J_THUMB + 3] = C + V3{.012f * std::sin(i * .55f), -.010f, .004f}; p.step(); } CHECK(g.home->snow > .5f, "neve %.2f", g.home->snow); }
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
  CHECK(!g.body(a) && !g.body(b) && g.bodies().size() == n - 1, "due diventano uno"); Body* k = nullptr; for (Body& q : g.bodies()) if (q.w && q.id != g.homeId) k = &q; CHECK(k && k->w->life > .3f && std::fabs(k->w->g.leaf - .2f) < .12f && k->w->g.flora == 1, "figlio: foglie %.2f piante %d vita %.2f", k ? k->w->g.leaf : -1.f, k ? k->w->g.flora : -1, k ? k->w->life : -1.f); CHECK(k && k->r > .045f, "piu' grande %.3f", k ? k->r : 0.f); p.grip(0, false); p.grip(1, false); p.step(30); CHECK(p.finite(), "valori finiti");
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
    Player p(path); Game& g = *p.g; ready(p); away(p); g.press(B_DRAW); CHECK(g.drawing, "si disegna"); const V3 planet = g.planetPos;
    auto seg = [&](V3 a, V3 b) { p.at(1, a); p.step(3); p.pinch(1, true); p.step(3); p.move(1, b, .4f); p.pinch(1, false); p.step(3); };
    seg({-.2f, .15f, -.4f}, {0, .22f, -.4f}); seg({0, .22f, -.4f}, {.2f, .15f, -.4f}); CHECK(g.constels.back().stars.size() == 3 && g.constels.back().links.size() == 2, "3 stelle e 2 linee: %d %d", (int)g.constels.back().stars.size(), (int)g.constels.back().links.size());
    seg(planet + V3{-.1f, 0, .1f}, planet + V3{.1f, 0, .1f}); CHECK(g.hand[1].kind == K_NONE && len(g.planetPos - planet) < .02f, "il pianeta non c'entra: fermo dov'era"); g.press(B_UNDO); CHECK(g.constels.back().links.size() == 2, "annulla"); g.press(B_DONE); CHECK(!g.drawing, "fine");
    // Tutta la galassia in un palmo, poi un'altra
    g.leaveWorld(); away(p); p.step(150); putWorld(g, {-.4f, 0, .2f}, .5f); p.step(10); const V3 v{0, .20f, -.42f}; p.at(0, v + V3{-.20f, 0, 0}); p.at(1, v + V3{.20f, 0, 0}); p.step(3); p.grip(0, true); p.step(2); p.grip(1, true); p.step(3); CHECK(g.hand[0].kind == K_VOID && g.hand[1].kind == K_VOID, "due pugni nel vuoto %d %d", g.hand[0].kind, g.hand[1].kind);
    for (int i = 0; i < 72 * 2 && g.level == GALAXY; i++) { const float w = std::max(.035f, .20f - .20f * i / 60); p.at(0, v + V3{-w, 0, 0}); p.at(1, v + V3{w, 0, 0}); p.step(); } CHECK(g.level == UNIVERSE, "universo (%d)", g.level); p.grip(0, false); p.grip(1, false); away(p); p.step(150);
    p.at(1, {.22f, .12f, -.45f}); p.step(3); p.pinch(1, true); p.step(72 * 2 + 10); CHECK(g.gals.size() == 2, "una galassia nuova (%d)", (int)g.gals.size()); p.pinch(1, false); away(p); p.step(200);
    V3 at = g.gals[0].p; p.at(0, at + V3{-.05f, 0, 0}); p.at(1, at + V3{.05f, 0, 0}); p.step(2); p.grip(0, true); p.grip(1, true); p.step(3); CHECK(g.hand[0].kind == K_GALAXY && g.hand[1].kind == K_GALAXY, "presa con due mani %d %d", g.hand[0].kind, g.hand[1].kind);
    for (int i = 0; i < 72 * 2 && g.level == UNIVERSE; i++) { const float w = .05f + .16f * i / 60; p.at(0, at + V3{-w, 0, 0}); p.at(1, at + V3{w, 0, 0}); p.step(); } CHECK(g.level == GALAXY && g.cur == 0, "si riapre la prima (%d, %d)", g.level, g.cur); p.grip(0, false); p.grip(1, false); away(p); p.step(100);
    worlds = 0; for (const Body& b : g.bodies()) worlds += b.w != nullptr; CHECK(worlds == 2, "con i suoi mondi (%d)", (int)worlds); g.save(); home = g.homeId; life = g.body(home)->w->life; CHECK(p.finite(), "valori finiti");
  }
  { Player p(path); Game& g = *p.g; p.step(5); size_t n = 0; for (const Body& b : g.bodies()) n += b.w != nullptr; CHECK(g.gals.size() == 2 && n == worlds && g.homeId == home, "riaperto: galassie %d mondi %d", (int)g.gals.size(), (int)n); CHECK(!g.constels.empty() && g.constels[0].stars.size() == 3 && g.constels[0].links.size() == 2, "costellazioni"); CHECK(std::fabs(g.home->life - life) < .03f || std::fabs(g.lifeAvg - life) < .05f, "vita %.3f", g.home->life); CHECK(g.level == WORLD, "si riparte dal mondo"); }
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

int main(int argc, char** argv) {
  struct { const char* n; void (*f)(); } T[] = {{"mondo", testWorld}, {"presa", testGrab}, {"partita", testPlaythrough}, {"bigbang", testBigBangAndSave}, {"mani", testHandTracking}, {"comfort", testComfort}, {"audio", testAudio},
    {"menu", testMenu}, {"crescita", testGrow}, {"trapianto", testTransplant}, {"clima", testClimate}, {"meteo", testWeatherHands}, {"incrocio", testCross}, {"galassia", testGalaxyLife}, {"nebulosa", testNebula}, {"disegno", testDrawingAndUniverse}, {"vecchi", testOldSaves}};
  for (auto& t : T) {
    if (argc > 1 && std::strcmp(argv[1], t.n)) continue;
    int b = fails;
    t.f();
    std::printf("%s %s\n", fails == b ? "OK     " : "ERRORE ", t.n);
  }
  return fails ? 1 : 0;
}

// PALMO - versione browser: serve per provare e fotografare il gioco senza visore.
#include <emscripten.h>
#include <emscripten/html5.h>

#include <cstdio>
#include <new>
#include <vector>

#include "audio.h"
#include "flat.h"
#include "game_util.h"

static Game game;
static FlatInput inp;
static double last = 0;
static bool manual = false;

static void frame() {
  if (manual) return;
  double now = emscripten_get_now();
  float dt = last > 0 ? (float)((now - last) / 1000.0) : 0.f;
  last = now;
  int w, h;
  emscripten_get_canvas_element_size("#canvas", &w, &h);
  flatFrame(game, w, h, dt, inp);
  inp.wheel = 0;
}

extern float flatHalf, flatAlpha;
extern "C" {
EMSCRIPTEN_KEEPALIVE void web_pointer(float x, float y, int down) { inp.x = x; inp.y = y; inp.down = down != 0; }
EMSCRIPTEN_KEEPALIVE void web_wheel(float d) { inp.wheel += d; }
EMSCRIPTEN_KEEPALIVE void web_audio_init(float sr) { audioInit(sr); }
EMSCRIPTEN_KEEPALIVE void web_audio(float* out, int frames) { audioRender(out, frames); }

// --- comandi per le prove automatiche ---
EMSCRIPTEN_KEEPALIVE void dbg_manual(int on) { manual = on != 0; last = 0; }
EMSCRIPTEN_KEEPALIVE void dbg_run(float sec) {
  FrameInput in;
  in.headPos = flatEye; in.headRot = flatRot; in.dt = 1.f / 60;
  for (int i = 0; i < (int)(sec * 60); i++) game.update(in);
}
EMSCRIPTEN_KEEPALIVE void dbg_care(float sec) {  // un giardiniere ideale: pioggia ovunque
  FrameInput in;
  in.headPos = flatEye; in.headRot = flatRot; in.dt = 1.f / 60;
  Rng r(5);
  for (int i = 0; i < (int)(sec * 60); i++) { if (i % 6 == 0) game.rainAt(r.dir(), .25f, .5f); for (Meteor& m : game.meteor) m.state = 0; game.update(in); }
}
EMSCRIPTEN_KEEPALIVE void dbg_sun(float x, float y, float z) { game.sunP = {x, y, z}; game.sunV = {}; }
EMSCRIPTEN_KEEPALIVE void dbg_spin(float a) { game.pq = normq(axisAngle({0, 1, 0}, a) * game.pq); }
EMSCRIPTEN_KEEPALIVE void dbg_eye(float x, float y, float z, float pitch, float yaw) { flatEye = {x, y, z}; flatRot = normq(axisAngle({0, 1, 0}, yaw) * axisAngle({1, 0, 0}, pitch)); }
EMSCRIPTEN_KEEPALIVE void dbg_mute() { game.msg.dur = 0; }
EMSCRIPTEN_KEEPALIVE void dbg_world(int seed, int pal) { game.newWorld((uint32_t)seed, pal); }
// Mani in stile visore (non piatte) in due punti dello spazio, per vederne l'aspetto.
EMSCRIPTEN_KEEPALIVE void dbg_hands(float lx, float ly, float lz, float lg, float rx, float ry, float rz, float rg, int frames) {
  FrameInput in;
  in.headPos = flatEye; in.headRot = flatRot; in.dt = 1.f / 60; in.canRoom = true;
  Q q = axisAngle({1, 0, 0}, 1.1f);
  in.hand[0].active = lx > -9; in.hand[0].pos = {lx, ly, lz}; in.hand[0].rot = q; in.hand[0].squeeze = in.hand[0].trigger = lg;
  in.hand[1].active = rx > -9; in.hand[1].pos = {rx, ry, rz}; in.hand[1].rot = q; in.hand[1].squeeze = in.hand[1].trigger = rg;
  for (int i = 0; i < frames; i++) game.update(in);
}
// Mani finte che restano dove le si mette. j = 1: mano nuda, con le dita; 0: controller.
static FrameInput vr;
EMSCRIPTEN_KEEPALIVE void dbg_pose(int s, float x, float y, float z, float pitch, float yaw, float roll, float pinch, float fist, int j) {
  HandInput& h = vr.hand[s]; h.active = y < 9; h.joints = j != 0; h.pos = {x, y, z}; h.rot = normq(axisAngle({0, 1, 0}, yaw) * axisAngle({1, 0, 0}, pitch) * axisAngle({0, 0, 1}, roll)); h.trigger = pinch; h.squeeze = fist;
  if (j) synthHand(s, h.pos, h.rot, pinch, fist, h.j);
}
EMSCRIPTEN_KEEPALIVE void dbg_twist(int s, float a) { vr.hand[s].rot = normq(vr.hand[s].rot * axisAngle({0, 1, 0}, a)); }
EMSCRIPTEN_KEEPALIVE void dbg_step(int n) { vr.headPos = flatEye; vr.headRot = flatRot; vr.dt = 1.f / 72; for (int i = 0; i < n; i++) game.update(vr); }
EMSCRIPTEN_KEEPALIVE void dbg_ready() { game.tutorial = 3; game.learned = ~0u; game.msg.dur = 0; }
EMSCRIPTEN_KEEPALIVE void dbg_room(int on) { vr.canRoom = true; game.wantRoom = on != 0; }
EMSCRIPTEN_KEEPALIVE void dbg_press(int b) { game.press(b); }
EMSCRIPTEN_KEEPALIVE void dbg_menu() { vr.menu = true; dbg_step(1); vr.menu = false; }
EMSCRIPTEN_KEEPALIVE int dbg_world2(float x, float y, float z, float r, int pal, float leaf, int flora, float glow, float life, int ring) {  // un mondo in orbita
  Genes g; g.pal = pal; g.leaf = leaf; g.flora = flora; g.glow = glow; g.ring = ring; Body b; b.type = B_PLANET; b.p = game.galC + V3{x, y, z}; b.r = r; b.m = r * .8f; b.w = game.makeWorld((uint32_t)(leaf * 1000 + 5000 + pal * 31 + (int)(x * 100) * 7 + flora), g, life); b.t = 99;
  const uint32_t id = game.addBody(b); game.circularize(*game.body(id), 1); return (int)id;
}
EMSCRIPTEN_KEEPALIVE int dbg_star(float x, float y, float z, float r, float cr, float cg, float cb) { Body b; b.type = B_STAR; b.p = game.galC + V3{x, y, z}; b.r = r; b.m = 1; b.col = {cr, cg, cb}; return (int)game.addBody(b); }
EMSCRIPTEN_KEEPALIVE int dbg_moon(int parent) { Body b; b.type = B_MOON; b.r = .0075f; b.m = 0; b.parent = (uint32_t)parent; b.orbR = .065f; if (Body* p = game.body((uint32_t)parent)) b.p = p->p; return (int)game.addBody(b); }
EMSCRIPTEN_KEEPALIVE int dbg_id(int i) { return i < (int)game.bodies().size() ? (int)game.bodies()[i].id : 0; }
EMSCRIPTEN_KEEPALIVE void dbg_set(int id, int what, float v) { World* w = id ? (game.body((uint32_t)id) ? game.body((uint32_t)id)->w.get() : nullptr) : game.home.get(); if (!w) return; if (what == 0) w->temp = v; if (what == 1) { w->giant = v; } if (what == 2) w->g.glow = v; if (what == 3) w->g.leaf = v; if (what == 4) w->g.flora = (int)v; if (what == 5) { w->cov[0] = v; w->covN[0] = norm(V3{-.75f, .35f, .55f}); } if (!id) game.draw.planetDirty = true; }
EMSCRIPTEN_KEEPALIVE void dbg_enter(int id) { game.enterWorld((uint32_t)id, false); }
EMSCRIPTEN_KEEPALIVE int dbg_cross(int a, int b) { return (int)game.crossWorlds((uint32_t)a, (uint32_t)b); }
EMSCRIPTEN_KEEPALIVE void dbg_link(float x0, float y0, float z0, float x1, float y1, float z1) { Constel& c = game.ink(); auto star = [&](V3 p) { for (int i = 0; i < (int)c.stars.size(); i++) if (len(c.stars[i] - p) < .02f) return i; c.stars.push_back(p); return (int)c.stars.size() - 1; }; const int a = star({x0, y0, z0}), b = star({x1, y1, z1}); c.links.push_back({a, b}); }
// La natura che risponde, senza mani: un punto del lato visibile scelto per quota, e cio' che ci lascerebbe un gesto.
EMSCRIPTEN_KEEPALIVE int dbg_spot(float lo, float hi, float x, float y) { const V3 want = norm(game.toHead + rot(game.frame, {x, y, 0})); int b = -1; float bs = -2; for (int i = 0; i < NV; i++) { const float s = dot(rot(game.pq, game.cells[i].n), want); if (game.cells[i].h >= lo && game.cells[i].h <= hi && s > bs) { bs = s; b = i; } } return b; }
EMSCRIPTEN_KEEPALIVE const char* dbg_cell(int i) { static std::string s; const Cell& c = game.cells[i]; const V3 p = game.toWorld(rot(game.pq, c.n) * (1 + terrainDisp(c.h))); s = "[" + std::to_string(p.x) + "," + std::to_string(p.y) + "," + std::to_string(p.z) + "," + std::to_string(c.h) + "," + std::to_string(c.life) + "]"; return s.c_str(); }
EMSCRIPTEN_KEEPALIVE void dbg_plant(int cell, float hue, float grown) { WRef r; r.w = game.home.get(); r.C = game.planetPos; r.R = game.R(); r.q = game.pq; game.plantTree(r, rot(game.pq, game.cells[cell].n), 1, hue); if (!game.home->plants.empty()) game.home->plants.back().g = grown; }
EMSCRIPTEN_KEEPALIVE void dbg_turn(int cell, float x, float y) { game.pq = normq(fromTo(rot(game.pq, game.cells[cell].n), norm(game.toHead + V3{x, y, 0})) * game.pq); game.planetAng = {}; }
EMSCRIPTEN_KEEPALIVE int dbg_river(int k) { if (game.home->rivers.empty()) return -1; const River& r = game.home->rivers.back(); return k < 0 ? (int)r.p.size() : game.nearest(r.p[(size_t)std::min<int>(k, (int)r.p.size() - 1)]); }
EMSCRIPTEN_KEEPALIVE void dbg_print(int cell) { Print p; p.g = 1; p.hue = .1f; const V3 n = game.cells[cell].n; for (int i = 0; i < 26; i++) p.p.push_back(norm(n + V3{.10f * std::sin(i * 2.4f), .06f * std::cos(i * 1.7f), .10f * std::cos(i * 2.4f)})); game.home->prints.push_back(p); }
// Regia: una mano nuda posata dove si vuole, come nelle prove. a = palmo, n = verso del palmo, f = verso delle dita; tip = 1: "a" e' la punta dell'indice.
EMSCRIPTEN_KEEPALIVE void dbg_bare(int s, float ax, float ay, float az, float nx, float ny, float nz, float fx, float fy, float fz, float pinch, float fist, int tip, float curl) {
  HandInput& h = vr.hand[s]; h = HandInput{}; h.active = h.joints = true; V3 n = norm(V3{nx, ny, nz}), f{fx, fy, fz}; f = norm(f - n * dot(f, n)); const V3 t = cross(f, n) * (s ? 1.f : -1.f), palm{ax, ay, az};
  h.j[J_PALM] = palm; h.j[J_WRIST] = palm - f * .068f; const int root[4] = {J_INDEX, J_MIDDLE, J_RING, J_LITTLE}; const float L[4] = {.96f, 1.05f, .98f, .80f};
  for (int i = 0; i < 4; i++) { const float cl = std::max(fist, i ? curl : 0.f); V3 p = palm + t * (.030f - .020f * i) - f * .034f; h.j[root[i]] = p; p = palm + t * (.034f - .0225f * i) + f * (.030f - .004f * std::fabs(i - 1.f)); h.j[root[i] + 1] = p; float a = .10f; const float seg[3] = {.042f, .026f, .021f}; for (int k = 0; k < 3; k++) { a += .10f + cl * (k ? 1.25f : 1.05f); p += (f * std::cos(a) + n * std::sin(a) + t * (.10f * (1.2f - i) * (1 - cl))) * (seg[k] * L[i]); h.j[root[i] + 2 + k] = p; } }
  V3 p = palm + t * .030f - f * .034f; h.j[J_THUMB] = p; p += norm(t * .85f + f * .50f + n * .22f) * .036f; h.j[J_THUMB + 1] = p; p += norm(t * mixf(.55f, -.1f, fist) + f * .75f + n * mixf(.20f, .75f, fist)) * .030f; h.j[J_THUMB + 2] = p; p += norm(t * mixf(.40f, -.3f, fist) + f * .75f + n * mixf(.20f, .85f, fist)) * .025f; h.j[J_THUMB + 3] = p;
  if (pinch > 0) { const V3 m = mix(h.j[J_THUMB + 3], h.j[J_INDEX + 4], .5f); h.j[J_THUMB + 3] = mix(h.j[J_THUMB + 3], m, pinch * .92f); h.j[J_INDEX + 4] = mix(h.j[J_INDEX + 4], m, pinch * .92f); h.j[J_INDEX + 3] = mix(h.j[J_INDEX + 3], mix(h.j[J_INDEX + 2], m, .55f) + n * -.008f, pinch * .7f); }
  if (tip) { const V3 e = palm - (tip == 2 ? mix(h.j[J_THUMB + 3], h.j[J_INDEX + 4], .5f) : h.j[J_INDEX + 4]); for (V3& j : h.j) j += e; }
}
// La mano si appoggia al mondo: ogni articolazione segue la curva.
EMSCRIPTEN_KEEPALIVE void dbg_lay(int s, float lift) { for (V3& j : vr.hand[s].j) { const V3 d = norm(j - game.planetPos); const int c = game.nearest(rot(conj(game.pq), d)); j = game.planetPos + d * (game.R() * (1 + terrainDisp(std::max(0.f, game.cells[c].h))) + lift); } }
EMSCRIPTEN_KEEPALIVE void dbg_hidehand(int s) { vr.hand[s] = HandInput{}; }
EMSCRIPTEN_KEEPALIVE void dbg_sunat(float x, float y, float z) { game.sunP = rot(game.frame, V3{x, y, z}); game.sunV = {}; }
EMSCRIPTEN_KEEPALIVE void dbg_temp(float t) { game.home->temp = t; game.sunP = norm(game.sunP) * clampf(Game::orbitFor(2.62f, t), 1.62f, 4.3f); }
EMSCRIPTEN_KEEPALIVE void dbg_quiet(int learned) { game.tutorial = 3; game.learned = ~0u; game.found = learned ? ~0ull : 0; game.msg = Message{}; }
// Una partita nuova di zecca, sul mondo che si vuole.
static bool noGiant = false; EMSCRIPTEN_KEEPALIVE void dbg_giant(int on) { noGiant = !on; }
// Il punto piu' adatto a girare: in mezzo a una pianura (0) o in mare aperto (1). out = quanto spazio c'e' attorno, in millesimi.
static int roomy = 0; EMSCRIPTEN_KEEPALIVE int dbg_roomy() { return roomy; }
EMSCRIPTEN_KEEPALIVE int dbg_open(int sea) { int b = -1; float bs = -1; for (int i = 0; i < NV; i += 5) { const Cell& c = game.cells[i]; if (sea ? c.h > -.12f : c.h < .04f || c.h > .24f || std::fabs(c.n.y) > .72f) continue; float d = 9; for (int k = 0; k < NV; k += 3) { const float h = game.cells[k].h; if (sea ? h > 0 : h <= 0 || h > .40f) d = std::min(d, len(game.cells[k].n - c.n)); } if (d > bs) { bs = d; b = i; } } roomy = (int)(bs * 1000); return b; }
EMSCRIPTEN_KEEPALIVE void dbg_newgame(int seed, int pal) { game.~Game(); new (&game) Game(); game.init(nullptr); if (seed) { const uint32_t old = game.homeId; game.newWorld((uint32_t)seed, pal); for (Body& b : game.bodies()) if (b.id == old) b.gone = true; } }
static bool ownHead = false; static V3 headAt; EMSCRIPTEN_KEEPALIVE void dbg_head(int on, float x, float y, float z) { ownHead = on != 0; headAt = {x, y, z}; }  // la testa puo' stare altrove rispetto alla cinepresa
EMSCRIPTEN_KEEPALIVE void dbg_tick(float dt) { vr.headPos = ownHead ? headAt : flatEye; vr.headRot = flatRot; vr.dt = dt; if (noGiant && game.home) { game.home->giant = 1e-4f; if (game.home->giantCell < 0) game.home->giantCell = 0; } for (Meteor& m : game.meteor) m.state = 0; if (game.rocketPhase && game.rocketPhase < 6) game.rocketPhase = 0; game.update(vr); }
EMSCRIPTEN_KEEPALIVE void dbg_lens(float half, float alpha) { flatHalf = half; flatAlpha = alpha; }
EMSCRIPTEN_KEEPALIVE int dbg_near(float x, float y, float z) { return game.nearest(norm(V3{x, y, z})); }
EMSCRIPTEN_KEEPALIVE int dbg_fall() { return game.fallCell(); }
EMSCRIPTEN_KEEPALIVE int dbg_site(int type) { return game.siteOf(type); }
EMSCRIPTEN_KEEPALIVE void dbg_opt(int what, int v) { if (what == 0) game.mood = v; if (what == 1) game.skyPick = v; if (what == 2) game.handPick = v; if (what == 3) game.lefty = v != 0; if (what == 4) game.starry = v != 0; if (what == 5) game.wantRoom = v != 0; if (what == 6) game.penCol = v; if (what == 7) game.mirror = v != 0; if (what == 8) { vr.canRoom = v != 0; } if (what == 9) game.calm = v != 0; audioMood(game.mood); }
EMSCRIPTEN_KEEPALIVE void dbg_kill(int id) { for (Body& b : game.bodies()) if ((int)b.id == id) b.gone = true; }
EMSCRIPTEN_KEEPALIVE void dbg_found(int f) { game.found |= 1ull << f; }
EMSCRIPTEN_KEEPALIVE int dbg_has(int f) { return (int)(game.found >> f & 1); }
EMSCRIPTEN_KEEPALIVE void dbg_boat(int cell) { game.boats.push_back({game.cells[cell].n, perp(game.cells[cell].n), 0, {1, .55f + .2f * game.boats.size(), .4f}}); }
EMSCRIPTEN_KEEPALIVE void dbg_clearhands() { game.home->rivers.clear(); game.home->lakes.clear(); game.home->plants.clear(); game.home->prints.clear(); game.home->rings.clear(); game.home->oases.clear(); }
EMSCRIPTEN_KEEPALIVE void dbg_grow(float life) { for (Cell& c : game.cells) if (c.h > 0) { c.life = life * (1 - smooth(.42f, .75f, c.h)); c.m = .7f; } }
EMSCRIPTEN_KEEPALIVE void dbg_cloud(int i, float x, float y, float z, float rain) { game.cloud[i].p = rot(game.frame, V3{x, y, z}); game.cloud[i].rain = rain; game.cloud[i].water = 1; }
EMSCRIPTEN_KEEPALIVE int dbg_field(int k) { int n = 0; for (const Field& f : game.field) if (f.type == (k ? M_LAVENDER : M_SUNFLOWER)) { if (!n++) return game.nearest(f.n); } return -1; }
EMSCRIPTEN_KEEPALIVE int dbg_btn(int id) { for (int i = 0; i < (int)game.btns.size(); i++) if (game.btns[(size_t)i].id == id) return i; return -1; }
EMSCRIPTEN_KEEPALIVE const char* dbg_pos(int what, int i) {  // 0 pulsante, 1 corpo della galassia, 2 stella disegnata, 3 centro galassia, 4 cima dell'alberello, 5 luna di casa, 6 pianeta, 7 scritta
  static std::string s; V3 p; float r = 0; if (what == 0 && i >= 0 && i < (int)game.btns.size()) p = game.btns[(size_t)i].p; if (what == 1) if (const Body* b = game.body((uint32_t)i)) { p = b->p; r = b->r; } if (what == 2 && i < (int)game.ink().stars.size()) p = game.inkPos(game.ink().stars[(size_t)i]); if (what == 3) p = game.galC; if (what == 4) p = game.saplingTop(); if (what == 5) { p = game.toWorld(game.moonP); r = game.R() * .13f; } if (what == 6) { p = game.planetPos; r = game.R(); } if (what == 8 && i < 3) p = game.toWorld(game.cloud[i].p); if (what == 9) p = game.toWorld(game.sunP); if (what == 10 && !game.deer.empty()) { V3 m{}; for (const Deer& q : game.deer) m += q.n; p = game.planetPos + rot(game.pq, norm(m)) * game.R(); r = (float)game.deer.size(); } if (what == 11) { if (i < (int)game.birds.size()) { p = game.toWorld(game.birds[(size_t)i].p); r = game.birds[(size_t)i].sit; } else r = (float)game.birds.size(); } if (what == 12) { r = game.fallMax(); p = {(float)game.home->rivers.size(), game.perch[0] ? 1.f : 0.f, game.perch[1] ? 1.f : 0.f}; }
  s = "[" + std::to_string(p.x) + "," + std::to_string(p.y) + "," + std::to_string(p.z) + "," + std::to_string(r) + "]"; return s.c_str(); }
EMSCRIPTEN_KEEPALIVE void dbg_reef(float v) { for (Cell& c : game.cells) if (c.h <= -.012f) c.life = v; }
EMSCRIPTEN_KEEPALIVE void dbg_sprout(float g) { game.sprout = g; }
EMSCRIPTEN_KEEPALIVE void dbg_food(int id, float k) { if (Body* b = game.body((uint32_t)id)) b->food = k; }
extern int audioCount[32]; extern float audioLast[32];
EMSCRIPTEN_KEEPALIVE int dbg_sounds(int k) { return k < 32 ? audioCount[k] : (int)audioLast[k & 31]; }
EMSCRIPTEN_KEEPALIVE void dbg_music(float k) { audioBed(k); }
EMSCRIPTEN_KEEPALIVE void dbg_time(float k) { game.timeK = k; }
// Schermo piatto, a passi: il puntatore e' quello di web_pointer.
EMSCRIPTEN_KEEPALIVE void dbg_flat(int n, int w, int h) { emscripten_set_canvas_element_size("#canvas", w, h); for (int i = 0; i < n; i++) { flatFrame(game, w, h, 1.f / 60, inp); inp.wheel = 0; } }
EMSCRIPTEN_KEEPALIVE float dbg_bench(int n) { const double a = emscripten_get_now(); for (int i = 0; i < n; i++) game.update(vr); return (float)((emscripten_get_now() - a) / n); }
EMSCRIPTEN_KEEPALIVE const char* dbg_where(int kind, int i) {  // dove sta una cosa: [x/z, y/z] rispetto agli occhi e posizione vera
  static char b[128]; V3 p = kind == 0 ? game.planetPos : kind == 1 ? (i < (int)game.btns.size() ? game.btns[i].p : V3{}) : kind == 2 ? (i < (int)game.bodies().size() ? game.bodies()[i].p : V3{}) : kind == 3 ? game.gals[i].p : game.toWorld(game.cloud[i].p);
  const V3 l = rot(conj(flatRot), p - flatEye); std::snprintf(b, sizeof b, "[%.4f,%.4f,%.4f,%.4f,%.4f]", l.x / -l.z, l.y / -l.z, p.x, p.y, p.z); return b;
}
EMSCRIPTEN_KEEPALIVE void dbg_draw(int w, int h) { emscripten_set_canvas_element_size("#canvas", w, h); flatDraw(game, w, h); }
EMSCRIPTEN_KEEPALIVE const char* dbg_state() {
  static char b[2048];
  std::string bs; for (const Body& k : game.bodies()) { char q[96]; std::snprintf(q, sizeof q, "%s[%d,%d,%.2f,%.2f,%.2f]", bs.empty() ? "" : ",", (int)k.id, k.type, k.w ? k.w->life : -1.f, k.w ? k.w->temp : 0.f, k.w ? k.w->giant : 0.f); bs += q; }
  std::snprintf(b, sizeof b, "{\"life\":%.3f,\"trees\":%d,\"villages\":%d,\"boats\":%d,\"balloons\":%d,\"rocket\":%d,\"complete\":%d,\"caught\":%d,\"impacts\":%d,\"parts\":%d,\"t\":%.1f,\"msg\":\"%s\",\"level\":%d,\"temp\":%.2f,\"giant\":%.2f,\"timeK\":%.1f,\"notes\":%d,\"gals\":%d,\"menu\":%.2f,\"gas\":%d,\"pts\":%d,\"lines\":%d,\"bodies\":[%s]}",
                game.lifeAvg, game.trees, (int)game.villages.size(), (int)game.boats.size(), (int)game.balloons.size(), game.rocketPhase, game.complete, game.caught, game.impacts, (int)game.parts.size(), game.worldTime, game.msg.t < game.msg.dur ? game.msg.text.c_str() : "", game.level, game.home->temp, game.home->giant, game.timeK, game.notes, (int)game.gals.size(), game.menuK, (int)game.gas.size(), (int)game.draw.pts.size(), (int)game.draw.lines.size(), bs.c_str());
  return b;
}
}

int main() {
  EmscriptenWebGLContextAttributes a;
  emscripten_webgl_init_context_attributes(&a);
  a.majorVersion = 2; a.antialias = false; a.alpha = true; a.depth = false; a.preserveDrawingBuffer = true;
  EMSCRIPTEN_WEBGL_CONTEXT_HANDLE c = emscripten_webgl_create_context("#canvas", &a);
  if (c <= 0) { std::puts("WebGL2 non disponibile"); return 1; }
  emscripten_webgl_make_context_current(c);
  audioInit(48000);
  game.init("/mondo.sav");
  if (!rendererInit(game.ico) || !flatInit()) { std::printf("RENDERER ERROR: %s\n", rendererError()); return 1; }
  std::puts("PALMO pronto");
  emscripten_set_main_loop(frame, 0, 0);
  return 0;
}

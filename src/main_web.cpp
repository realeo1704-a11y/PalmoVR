// PALMO - versione browser: serve per provare e fotografare il gioco senza visore.
#include <emscripten.h>
#include <emscripten/html5.h>

#include <cstdio>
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
EMSCRIPTEN_KEEPALIVE void dbg_reef(float v) { for (Cell& c : game.cells) if (c.h <= -.012f) c.life = v; }
EMSCRIPTEN_KEEPALIVE void dbg_sprout(float g) { game.sprout = g; }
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
  a.majorVersion = 2; a.antialias = false; a.alpha = false; a.depth = false; a.preserveDrawingBuffer = true;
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

// PALMO - versione browser: serve per provare e fotografare il gioco senza visore.
#include <emscripten.h>
#include <emscripten/html5.h>

#include <cstdio>
#include <vector>

#include "audio.h"
#include "flat.h"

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
EMSCRIPTEN_KEEPALIVE void dbg_draw(int w, int h) { emscripten_set_canvas_element_size("#canvas", w, h); flatDraw(game, w, h); }
EMSCRIPTEN_KEEPALIVE const char* dbg_state() {
  static char b[512];
  std::snprintf(b, sizeof b, "{\"life\":%.3f,\"trees\":%d,\"villages\":%d,\"boats\":%d,\"balloons\":%d,\"rocket\":%d,\"complete\":%d,\"caught\":%d,\"impacts\":%d,\"parts\":%d,\"t\":%.1f,\"msg\":\"%s\"}",
                game.lifeAvg, game.trees, (int)game.villages.size(), (int)game.boats.size(), (int)game.balloons.size(), game.rocketPhase, game.complete, game.caught, game.impacts, (int)game.parts.size(), game.worldTime, game.msg.t < game.msg.dur ? game.msg.text.c_str() : "");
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
  game.init(nullptr);
  if (!rendererInit(game.ico) || !flatInit()) { std::printf("RENDERER ERROR: %s\n", rendererError()); return 1; }
  std::puts("PALMO pronto");
  emscripten_set_main_loop(frame, 0, 0);
  return 0;
}

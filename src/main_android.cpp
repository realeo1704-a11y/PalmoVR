// PALMO - ingresso Android (NativeActivity, nessuna riga di Java).
// Sul visore parte OpenXR; se non c'e' un runtime (telefono, emulatore) il gioco va a schermo.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <aaudio/AAudio.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <jni.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <string>

#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include "audio.h"
#include "flat.h"
#include "xr.h"
#include "xr_ext.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "PALMO", __VA_ARGS__)

namespace {

struct App {
  android_app* a = nullptr;
  Game game;
  bool resumed = false, xr = false;
  EGLDisplay dpy = EGL_NO_DISPLAY;
  EGLConfig cfg = nullptr;
  EGLContext ctx = EGL_NO_CONTEXT;
  EGLSurface tiny = EGL_NO_SURFACE, win = EGL_NO_SURFACE;
  FlatInput touch;
  int touchAge = 0;
  bool touching = false;
};

// ---------------------------------------------------------------- audio

AAudioStream* stream = nullptr;
std::atomic<bool> audioLost{false};

aaudio_data_callback_result_t audioCb(AAudioStream*, void*, void* data, int32_t frames) {
  audioRender((float*)data, frames);
  return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
void audioErr(AAudioStream*, void*, aaudio_result_t) { audioLost = true; }  // es. cuffie scollegate: si riapre dal thread principale

void audioClose() {
  if (!stream) return;
  AAudioStream_requestStop(stream);
  AAudioStream_close(stream);
  stream = nullptr;
}
void audioOpen(bool first) {
  audioClose();
  audioLost = false;
  AAudioStreamBuilder* b = nullptr;
  if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
  AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
  AAudioStreamBuilder_setChannelCount(b, 2);
  AAudioStreamBuilder_setSampleRate(b, 48000);
  AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
  AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_GAME);
  AAudioStreamBuilder_setDataCallback(b, audioCb, nullptr);
  AAudioStreamBuilder_setErrorCallback(b, audioErr, nullptr);
  if (first) audioInit(48000);
  aaudio_result_t r = AAudioStreamBuilder_openStream(b, &stream);
  AAudioStreamBuilder_delete(b);
  if (r != AAUDIO_OK) { LOG("audio non disponibile: %s", AAudio_convertResultToText(r)); stream = nullptr; return; }
  AAudioStream_setBufferSizeInFrames(stream, AAudioStream_getFramesPerBurst(stream) * 3);
  AAudioStream_requestStart(stream);
}

// ---------------------------------------------------------------- EGL

bool eglStart(App& s) {
  s.dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (!eglInitialize(s.dpy, nullptr, nullptr)) return false;
  const EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 0, EGL_SAMPLES, 0, EGL_NONE};
  EGLint n = 0;
  EGLConfig c[64];
  if (!eglChooseConfig(s.dpy, ca, c, 64, &n) || n < 1) return false;
  s.cfg = c[0];
  for (int i = 0; i < n; i++) {  // esattamente RGBA8, senza multisample
    EGLint r, a, sm;
    eglGetConfigAttrib(s.dpy, c[i], EGL_RED_SIZE, &r); eglGetConfigAttrib(s.dpy, c[i], EGL_ALPHA_SIZE, &a); eglGetConfigAttrib(s.dpy, c[i], EGL_SAMPLES, &sm);
    if (r == 8 && a == 8 && sm == 0) { s.cfg = c[i]; break; }
  }
  const EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}, pa[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
  s.ctx = eglCreateContext(s.dpy, s.cfg, EGL_NO_CONTEXT, xa);
  s.tiny = eglCreatePbufferSurface(s.dpy, s.cfg, pa);
  return s.ctx != EGL_NO_CONTEXT && s.tiny != EGL_NO_SURFACE && eglMakeCurrent(s.dpy, s.tiny, s.tiny, s.ctx);
}

// ---------------------------------------------------------------- eventi

void onCmd(android_app* a, int32_t cmd) {
  App& s = *(App*)a->userData;
  switch (cmd) {
    case APP_CMD_RESUME: s.resumed = true; if (!stream) audioOpen(false); break;
    case APP_CMD_PAUSE: s.resumed = false; audioClose(); s.game.save(); break;
    case APP_CMD_TERM_WINDOW:
      if (s.win != EGL_NO_SURFACE) { eglMakeCurrent(s.dpy, s.tiny, s.tiny, s.ctx); eglDestroySurface(s.dpy, s.win); s.win = EGL_NO_SURFACE; }
      break;
    default: break;
  }
}

int32_t onInput(android_app* a, AInputEvent* e) {
  App& s = *(App*)a->userData;
  if (s.xr || AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;
  int act = AMotionEvent_getAction(e) & AMOTION_EVENT_ACTION_MASK;
  s.touch.x = AMotionEvent_getX(e, 0);
  s.touch.y = AMotionEvent_getY(e, 0);
  if (act == AMOTION_EVENT_ACTION_DOWN) { s.touching = true; s.touchAge = 0; }
  if (act == AMOTION_EVENT_ACTION_UP || act == AMOTION_EVENT_ACTION_CANCEL) s.touching = false;
  return 1;
}

void pump(App& s, int timeoutMs) {
  android_poll_source* src = nullptr;
  int ev;
  while (ALooper_pollOnce(s.a->destroyRequested ? 0 : timeoutMs, nullptr, &ev, (void**)&src) >= 0) {
    if (src) src->process(s.a, src);
    if (s.a->destroyRequested) return;
    timeoutMs = 0;
  }
}

// ---------------------------------------------------------------- avvio

bool startXr(App& s) {
  PFN_xrInitializeLoaderKHR init = nullptr;
  if (XR_FAILED(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction*)&init)) || !init) return false;
  XrLoaderInitInfoAndroidKHR li{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR, nullptr, s.a->activity->vm, s.a->activity->clazz};
  if (XR_FAILED(init((const XrLoaderInitInfoBaseHeaderKHR*)&li))) return false;
  XrInstanceCreateInfoAndroidKHR ai{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
  ai.applicationVM = s.a->activity->vm;
  ai.applicationActivity = s.a->activity->clazz;
  XrGraphicsBindingOpenGLESAndroidKHR gb{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
  gb.display = s.dpy; gb.config = s.cfg; gb.context = s.ctx;
  const char* ex[] = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME};
  XrPlatform p;
  p.graphicsBinding = &gb;
  p.instanceNext = &ai;
  p.extensions = ex;
  p.extensionCount = 1;
  p.getProc = [](const char* n) { return (void*)eglGetProcAddress(n); };
  p.log = [](const char* m) { LOG("%s", m); };
  return xrInit(p);
}

double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

void loopXr(App& s) {
  while (!s.a->destroyRequested) {
    pump(s, xrRunning() || s.resumed ? 0 : 250);
    if (audioLost) audioOpen(false);
    if (!xrPoll(s.game)) { ANativeActivity_finish(s.a->activity); break; }
    if (xrRunning()) xrFrame(s.game);
    else usleep(20000);  // sessione non ancora pronta: niente giri a vuoto
  }
}

void loopFlat(App& s) {
  if (!flatInit()) { LOG("flat: shader non compilato"); return; }
  double last = now();
  int frames = 0;
  while (!s.a->destroyRequested) {
    pump(s, s.resumed && s.a->window ? 0 : 250);
    if (audioLost) audioOpen(false);
    if (!s.resumed || !s.a->window) { last = now(); continue; }
    if (s.win == EGL_NO_SURFACE) {
      s.win = eglCreateWindowSurface(s.dpy, s.cfg, s.a->window, nullptr);
      if (s.win == EGL_NO_SURFACE || !eglMakeCurrent(s.dpy, s.win, s.win, s.ctx)) { LOG("finestra non disponibile"); usleep(100000); continue; }
    }
    EGLint w = 0, h = 0;
    eglQuerySurface(s.dpy, s.win, EGL_WIDTH, &w);
    eglQuerySurface(s.dpy, s.win, EGL_HEIGHT, &h);
    double t = now();
    s.touch.down = s.touching && s.touchAge++ > 0;  // un frame di "hover" prima della presa
    flatFrame(s.game, w, h, (float)(t - last), s.touch);
    last = t;
    eglSwapBuffers(s.dpy, s.win);
    if (++frames == 120) { GLenum e = glGetError(); LOG("120 frame a schermo, glGetError=0x%x", e); }
  }
}

}  // namespace

void android_main(android_app* a) {
  static App s;
  s.a = a;
  a->userData = &s;
  a->onAppCmd = onCmd;
  a->onInputEvent = onInput;
  JNIEnv* env = nullptr;
  a->activity->vm->AttachCurrentThread(&env, nullptr);

  audioInit(48000);
  std::string save = std::string(a->activity->internalDataPath ? a->activity->internalDataPath : ".") + "/mondo.sav";
  s.game.init(save.c_str());
#ifdef PALMO_PROVA  // solo nell'APK per emulatore: subito una galassia piena, per provare il driver grafico
  s.game.tutorial = 3; s.game.learned = ~0u;
  { World& w = *s.game.home; River r; for (int i = 0; i < 26; i++) r.p.push_back(norm(V3{std::sin(i * .035f), .45f + .04f * std::sin(i * .7f), std::cos(i * .035f)})); r.done = true; w.rivers.push_back(r); Print q; q.g = 1; for (int i = 0; i < 20; i++) q.p.push_back(norm(V3{.10f * std::sin(i * 2.4f), .1f * std::cos(i * 1.7f), 1})); w.prints.push_back(q); for (MCell& c : w.c) { c.m = .8f; c.life = .7f; } for (int i = 0; i < 4; i++) { Plant k; k.n = norm(V3{std::sin(i * 1.5f), .3f, std::cos(i * 1.5f)}); k.type = M_GIANT; k.g = 1; k.hue = .25f * i; w.plants.push_back(k); } }
  s.game.leaveWorld();
  for (int i = 0; i < 6; i++) { Genes g; g.pal = i % 4; g.flora = i % 4; g.leaf = .15f * i; g.ring = i & 1; Body b; b.r = .042f; b.m = .03f; b.w = s.game.makeWorld(100u + (uint32_t)i, g, .7f); b.p = s.game.galC + V3{.20f * ((float)i - 2.5f), 0, .3f * (i & 1 ? 1.f : -1.f)}; const uint32_t id = s.game.addBody(b); s.game.circularize(*s.game.body(id), 1); }
  s.game.press(B_GAS);
#endif
  if (!eglStart(s)) LOG("EGL non disponibile");
  else {
    LOG("GL: %s", (const char*)glGetString(GL_RENDERER));
    s.xr = startXr(s);
    LOG("modalita': %s", s.xr ? "OpenXR" : "schermo");
    if (!rendererInit(s.game.ico)) LOG("renderer: %s", rendererError());
    else if (s.xr) loopXr(s);
    else loopFlat(s);
  }
  s.game.save();
  if (s.xr) xrShutdown();
  while (!a->destroyRequested) pump(s, 250);
  audioClose();
  a->activity->vm->DetachCurrentThread();
  _exit(0);  // lo stato e' globale: la prossima apertura riparte da un processo pulito
}

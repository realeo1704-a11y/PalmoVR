#include "xr.h"

#include <GLES3/gl3.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include "xr_ext.h"

namespace {

XrPlatform plat;
XrInstance instance = XR_NULL_HANDLE;
XrSystemId systemId = XR_NULL_SYSTEM_ID;
XrSession session = XR_NULL_HANDLE;
XrSpace local = XR_NULL_HANDLE, viewSpace = XR_NULL_HANDLE;
XrSessionState state = XR_SESSION_STATE_UNKNOWN;
bool running = false, everFocused = false, introduced = false;
int recenterIn = 0;
XrTime lastTime = 0;

struct Eye {
  XrSwapchain sc = XR_NULL_HANDLE;
  int w = 0, h = 0;
  std::vector<GLuint> tex, fbo;
  GLuint msFbo = 0, msColor = 0, depth = 0;
};
Eye eyes[2];
bool msrtt = false;  // MSAA risolto direttamente nella memoria a piastrelle della GPU mobile
typedef void (*PFN_RbMs)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
typedef void (*PFN_FbTexMs)(GLenum, GLenum, GLenum, GLuint, GLint, GLsizei);
PFN_RbMs rbStorageMs = nullptr;
PFN_FbTexMs fbTexMs = nullptr;

XrActionSet actionSet = XR_NULL_HANDLE;
XrAction aGrip, aTrigger, aSqueeze, aMenu, aHaptic;
XrPath handPath[2], simplePath = XR_NULL_PATH;
XrSpace gripSpace[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
bool fullController[2] = {false, false};

bool hasHands = false, hasSource = false;
XrTime rateNext = 0; int rateTry = 0;

// Da dove arriva ogni mano: 0 nessuna, 1 controller, 2 mano nuda. Quando il Quest perde di vista un controller alterna le fonti
// anche venti volte al secondo: si cambia solo se la novita' dura, e intanto resta l'ultima posa buona.
void diary(const char* fmt, ...);
struct Source { int now = 0, was = 0; XrTime since = 0, open = 0; HandInput last; bool sure = true, seen = false; V3 first, palm; };
Source source[2];
void steady(Source& s, HandInput& o, XrTime t, const char* side) {
  // Un controller appoggiato sul tavolo mentre si gioca a mani nude non e' una mano: conta se lo si preme, lo si muove o lo si raggiunge.
  if (o.active && !o.joints && s.now != 1 && s.was == 2) {
    if (!s.seen) { s.seen = true; s.first = o.pos; }
    if (o.trigger < .1f && o.squeeze < .1f && len(o.pos - s.first) < .03f && len(o.pos - s.palm) > .15f) o = HandInput{};
  } else s.seen = false;
  const int want = !o.active ? 0 : o.joints ? 2 : 1;
  if (s.now && want != s.now && t - s.since < 350000000) { o = s.last; return; }
  if (want != s.now && want) {
    if (want == 2 && s.was == 1) { s.sure = false; s.open = 0; diary("%s: mano a %.0f cm dall'ultimo posto del controller", side, len(o.j[J_PALM] - s.last.pos) * 100); }
    if (want == 1) s.sure = true;
    s.was = want;
  }
  s.now = want; s.since = t;
  if (want == 2) {
    s.palm = o.j[J_PALM];
    // Dopo un controller il visore puo' vedere la mano che ancora lo impugna e crederla un pugno nudo: la mano vale quando si apre.
    if (!s.sure) { const float curl = (len(o.j[J_MIDDLE + 4] - o.j[J_PALM]) + len(o.j[J_RING + 4] - o.j[J_PALM])) * .5f; if (curl < .078f) s.open = 0; else if (!s.open) s.open = t; else if (t - s.open > 150000000) { s.sure = true; diary("%s: mano aperta, vale", side); } }
    o.sure = s.sure;
  }
  if (want) s.last = o;
}

XrHandTrackerEXT tracker[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
PFN_xrCreateHandTrackerEXT pCreateHandTracker = nullptr;
PFN_xrDestroyHandTrackerEXT pDestroyHandTracker = nullptr;
PFN_xrLocateHandJointsEXT pLocateJoints = nullptr;

bool hasPass = false, passOn = false, hasRate = false;
XrPassthroughFB pass = XR_NULL_HANDLE;
XrPassthroughLayerFB passLayer = XR_NULL_HANDLE;
PFN_xrPassthroughStartFB pPassStart = nullptr;
PFN_xrPassthroughPauseFB pPassPause = nullptr;
PFN_xrPassthroughLayerResumeFB pLayerResume = nullptr;
PFN_xrPassthroughLayerPauseFB pLayerPause = nullptr;
PFN_xrDestroyPassthroughFB pPassDestroy = nullptr;
PFN_xrDestroyPassthroughLayerFB pLayerDestroy = nullptr;

void logf(const char* fmt, long long v = 0) {
  char b[256];
  std::snprintf(b, sizeof b, fmt, v);
  if (plat.log) plat.log(b);
}
void diary(const char* fmt, ...) {
  char b[512];
  va_list a;
  va_start(a, fmt);
  std::vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  if (plat.log) plat.log(b);
}
bool ok(XrResult r, const char* what) {
  if (XR_SUCCEEDED(r)) return true;
  std::string s = std::string("OpenXR: ") + what + " = %lld";
  logf(s.c_str(), (long long)r);
  return false;
}
#define TRY(call) do { if (!ok(call, #call)) return false; } while (0)

template <class T> bool proc(const char* name, T& f) {
  PFN_xrVoidFunction p = nullptr;
  if (XR_FAILED(xrGetInstanceProcAddr(instance, name, &p)) || !p) { f = nullptr; return false; }
  f = reinterpret_cast<T>(p);
  return true;
}
XrPath path(const char* s) { XrPath p = XR_NULL_PATH; ok(xrStringToPath(instance, s, &p), s); return p; }
V3 v3(XrVector3f v) { return {v.x, v.y, v.z}; }
Q quat(XrQuaternionf q) { return {q.x, q.y, q.z, q.w}; }
constexpr XrSpaceLocationFlags POSE_OK = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;

bool createActions() {
  XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO};
  std::strcpy(si.actionSetName, "palmo");
  std::strcpy(si.localizedActionSetName, "Palmo");
  TRY(xrCreateActionSet(instance, &si, &actionSet));
  handPath[0] = path("/user/hand/left");
  handPath[1] = path("/user/hand/right");
  auto mk = [&](XrAction& a, XrActionType t, const char* n, const char* loc) {
    XrActionCreateInfo i{XR_TYPE_ACTION_CREATE_INFO};
    i.actionType = t;
    std::strcpy(i.actionName, n);
    std::strcpy(i.localizedActionName, loc);
    i.countSubactionPaths = 2;
    i.subactionPaths = handPath;
    return ok(xrCreateAction(actionSet, &i, &a), n);
  };
  if (!mk(aGrip, XR_ACTION_TYPE_POSE_INPUT, "grip", "Mano") || !mk(aTrigger, XR_ACTION_TYPE_FLOAT_INPUT, "trigger", "Dita (grilletto)") ||
      !mk(aSqueeze, XR_ACTION_TYPE_FLOAT_INPUT, "squeeze", "Mano intera (impugnatura)") || !mk(aMenu, XR_ACTION_TYPE_BOOLEAN_INPUT, "menu", "Pulsanti nel palmo") ||
      !mk(aHaptic, XR_ACTION_TYPE_VIBRATION_OUTPUT, "haptic", "Vibrazione"))
    return false;

  auto suggest = [&](const char* profile, std::vector<XrActionSuggestedBinding> b) {
    XrInteractionProfileSuggestedBinding s{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    s.interactionProfile = path(profile);
    s.suggestedBindings = b.data();
    s.countSuggestedBindings = (uint32_t)b.size();
    return ok(xrSuggestInteractionProfileBindings(instance, &s), profile);
  };
  bool touch = suggest("/interaction_profiles/oculus/touch_controller",
                       {{aGrip, path("/user/hand/left/input/grip/pose")}, {aGrip, path("/user/hand/right/input/grip/pose")},
                        {aTrigger, path("/user/hand/left/input/trigger/value")}, {aTrigger, path("/user/hand/right/input/trigger/value")},
                        {aSqueeze, path("/user/hand/left/input/squeeze/value")}, {aSqueeze, path("/user/hand/right/input/squeeze/value")},
                        {aMenu, path("/user/hand/left/input/y/click")}, {aMenu, path("/user/hand/right/input/b/click")},
                        {aMenu, path("/user/hand/left/input/x/click")}, {aMenu, path("/user/hand/right/input/a/click")},
                        {aHaptic, path("/user/hand/left/output/haptic")}, {aHaptic, path("/user/hand/right/output/haptic")}});
  bool simple = suggest("/interaction_profiles/khr/simple_controller",
                        {{aGrip, path("/user/hand/left/input/grip/pose")}, {aGrip, path("/user/hand/right/input/grip/pose")},
                         {aTrigger, path("/user/hand/left/input/select/click")}, {aTrigger, path("/user/hand/right/input/select/click")},
                         {aMenu, path("/user/hand/left/input/menu/click")}, {aMenu, path("/user/hand/right/input/menu/click")},
                         {aHaptic, path("/user/hand/left/output/haptic")}, {aHaptic, path("/user/hand/right/output/haptic")}});
  simplePath = path("/interaction_profiles/khr/simple_controller");
  if (!touch && !simple) return false;

  XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
  at.countActionSets = 1;
  at.actionSets = &actionSet;
  TRY(xrAttachSessionActionSets(session, &at));
  for (int i = 0; i < 2; i++) {
    XrActionSpaceCreateInfo s{XR_TYPE_ACTION_SPACE_CREATE_INFO};
    s.action = aGrip;
    s.subactionPath = handPath[i];
    s.poseInActionSpace.orientation.w = 1;
    TRY(xrCreateActionSpace(session, &s, &gripSpace[i]));
  }
  return true;
}

bool createSwapchains() {
  uint32_t n = 0;
  TRY(xrEnumerateViewConfigurationViews(instance, systemId, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &n, nullptr));
  std::vector<XrViewConfigurationView> v(n, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
  TRY(xrEnumerateViewConfigurationViews(instance, systemId, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, n, &n, v.data()));
  if (n != 2) return false;
  uint32_t nf = 0;
  TRY(xrEnumerateSwapchainFormats(session, 0, &nf, nullptr));
  std::vector<int64_t> fm(nf);
  TRY(xrEnumerateSwapchainFormats(session, nf, &nf, fm.data()));
  if (std::find(fm.begin(), fm.end(), (int64_t)GL_SRGB8_ALPHA8) == fm.end()) { logf("OpenXR: manca il formato SRGB8_ALPHA8"); return false; }

  const char* ext = (const char*)glGetString(GL_EXTENSIONS);
  if (ext && std::strstr(ext, "GL_EXT_multisampled_render_to_texture") && plat.getProc) {
    rbStorageMs = (PFN_RbMs)plat.getProc("glRenderbufferStorageMultisampleEXT");
    fbTexMs = (PFN_FbTexMs)plat.getProc("glFramebufferTexture2DMultisampleEXT");
  }
  msrtt = rbStorageMs && fbTexMs;
  logf("MSAA diretto: %lld", msrtt);

  for (int i = 0; i < 2; i++) {
    Eye& e = eyes[i];
    e.w = (int)v[i].recommendedImageRectWidth;
    e.h = (int)v[i].recommendedImageRectHeight;
    XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    c.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    c.format = GL_SRGB8_ALPHA8;
    c.sampleCount = 1; c.width = (uint32_t)e.w; c.height = (uint32_t)e.h; c.faceCount = 1; c.arraySize = 1; c.mipCount = 1;
    TRY(xrCreateSwapchain(session, &c, &e.sc));
    uint32_t k = 0;
    TRY(xrEnumerateSwapchainImages(e.sc, 0, &k, nullptr));
    std::vector<XrSwapchainImageOpenGLESKHR> im(k, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
    TRY(xrEnumerateSwapchainImages(e.sc, k, &k, (XrSwapchainImageBaseHeader*)im.data()));
    glGenRenderbuffers(1, &e.depth);
    glBindRenderbuffer(GL_RENDERBUFFER, e.depth);
    if (msrtt) rbStorageMs(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, e.w, e.h);
    else glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, e.w, e.h);
    if (!msrtt) {
      glGenRenderbuffers(1, &e.msColor);
      glBindRenderbuffer(GL_RENDERBUFFER, e.msColor);
      glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_SRGB8_ALPHA8, e.w, e.h);
      glGenFramebuffers(1, &e.msFbo);
      glBindFramebuffer(GL_FRAMEBUFFER, e.msFbo);
      glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, e.msColor);
      glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, e.depth);
      if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { logf("framebuffer MSAA incompleto"); return false; }
    }
    for (auto& t : im) {
      GLuint f;
      glGenFramebuffers(1, &f);
      glBindFramebuffer(GL_FRAMEBUFFER, f);
      if (msrtt) {
        fbTexMs(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.image, 0, 4);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, e.depth);
      } else glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.image, 0);
      GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
      if (st != GL_FRAMEBUFFER_COMPLETE) { logf("framebuffer incompleto: 0x%llx", st); return false; }
      e.tex.push_back(t.image);
      e.fbo.push_back(f);
    }
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  return true;
}

void createPassthrough() {
  PFN_xrCreatePassthroughFB create = nullptr;
  PFN_xrCreatePassthroughLayerFB createLayer = nullptr;
  if (!proc("xrCreatePassthroughFB", create) || !proc("xrCreatePassthroughLayerFB", createLayer) || !proc("xrPassthroughStartFB", pPassStart) ||
      !proc("xrPassthroughPauseFB", pPassPause) || !proc("xrPassthroughLayerResumeFB", pLayerResume) || !proc("xrPassthroughLayerPauseFB", pLayerPause) ||
      !proc("xrDestroyPassthroughFB", pPassDestroy) || !proc("xrDestroyPassthroughLayerFB", pLayerDestroy)) { hasPass = false; return; }
  XrPassthroughCreateInfoFB c{XR_TYPE_PASSTHROUGH_CREATE_INFO_FB, nullptr, 0};
  if (!ok(create(session, &c, &pass), "xrCreatePassthroughFB")) { hasPass = false; return; }
  XrPassthroughLayerCreateInfoFB l{XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB, nullptr, pass, 0, XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB};
  if (!ok(createLayer(session, &l, &passLayer), "xrCreatePassthroughLayerFB")) { pPassDestroy(pass); pass = XR_NULL_HANDLE; hasPass = false; }
}

void setPassthrough(bool on) {  // le telecamere restano spente finche' non servono
  if (!hasPass || on == passOn) return;
  if (on) {
    if (!ok(pPassStart(pass), "xrPassthroughStartFB")) { hasPass = false; return; }
    ok(pLayerResume(passLayer), "xrPassthroughLayerResumeFB");
  } else {
    ok(pLayerPause(passLayer), "xrPassthroughLayerPauseFB");
    ok(pPassPause(pass), "xrPassthroughPauseFB");
  }
  passOn = on;
}

void requestRefreshRate() {
  PFN_xrEnumerateDisplayRefreshRatesFB en = nullptr;
  PFN_xrRequestDisplayRefreshRateFB rq = nullptr;
  if (!proc("xrEnumerateDisplayRefreshRatesFB", en) || !proc("xrRequestDisplayRefreshRateFB", rq)) return;
  uint32_t n = 0;
  if (XR_FAILED(en(session, 0, &n, nullptr)) || !n) return;
  std::vector<float> r(n);
  if (XR_FAILED(en(session, n, &n, r.data()))) return;
  float best = 0;
  for (float x : r) if (x <= 90.5f && x > best) best = x;
  PFN_xrGetDisplayRefreshRateFB get = nullptr; float hz = 0;
  if (proc("xrGetDisplayRefreshRateFB", get) && XR_SUCCEEDED(get(session, &hz)) && rateTry) { logf("frequenza attuale: %lld Hz", (long long)(hz + .5f)); if (hz > best - 1) { rateNext = 0; return; } }
  if (best > 0) { ok(rq(session, best), "xrRequestDisplayRefreshRateFB"); logf("frequenza richiesta: %lld Hz", (long long)best); }
}

void readInput(FrameInput& in, XrTime t) {
  if (state != XR_SESSION_STATE_FOCUSED) return;
  XrActiveActionSet as{actionSet, XR_NULL_PATH};
  XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO};
  si.countActiveActionSets = 1;
  si.activeActionSets = &as;
  if (xrSyncActions(session, &si) != XR_SUCCESS) return;
  for (int h = 0; h < 2; h++) {
    HandInput& o = in.hand[h];
    XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
    gi.subactionPath = handPath[h];
    auto fl = [&](XrAction a) { gi.action = a; XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT}; return XR_SUCCEEDED(xrGetActionStateFloat(session, &gi, &s)) && s.isActive ? s.currentState : 0.f; };
    o.trigger = fl(aTrigger);
    o.squeeze = fl(aSqueeze);
    gi.action = aMenu;
    XrActionStateBoolean b{XR_TYPE_ACTION_STATE_BOOLEAN};
    if (XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &b)) && b.isActive && b.changedSinceLastSync && b.currentState) in.menu = true;
    gi.action = aGrip;
    XrActionStatePose ps{XR_TYPE_ACTION_STATE_POSE};
    bool grip = false;
    if (XR_SUCCEEDED(xrGetActionStatePose(session, &gi, &ps)) && ps.isActive) {
      XrSpaceLocation l{XR_TYPE_SPACE_LOCATION};
      if (XR_SUCCEEDED(xrLocateSpace(gripSpace[h], local, t, &l)) && (l.locationFlags & POSE_OK) == POSE_OK) {
        grip = true;
        o.pos = v3(l.pose.position);
        o.rot = normq(quat(l.pose.orientation));
      }
    }
    // Il controller vero ha la precedenza; altrimenti le mani nude (che il runtime puo' anche presentare come "simple controller").
    if (hasHands && tracker[h] != XR_NULL_HANDLE && !(grip && fullController[h])) {
      XrHandJointLocationEXT jl[XR_HAND_JOINT_COUNT_EXT];
      XrHandJointLocationsEXT ls{XR_TYPE_HAND_JOINT_LOCATIONS_EXT};
      ls.jointCount = XR_HAND_JOINT_COUNT_EXT;
      ls.jointLocations = jl;
      XrHandJointsLocateInfoEXT li{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
      li.baseSpace = local;
      li.time = t;
      if (XR_SUCCEEDED(pLocateJoints(tracker[h], &li, &ls)) && ls.isActive) {
        bool all = true;
        for (int j = 0; j < J_COUNT; j++) { all &= (jl[j].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0; o.j[j] = v3(jl[j].pose.position); }
        if (all) { o.joints = true; o.trigger = o.squeeze = 0; }
      }
    }
    o.active = grip || o.joints;
    steady(source[h], o, t, h ? "destra" : "sinistra");
  }
}

void sendHaptics(Game& g) {
  for (int h = 0; h < 2; h++) {
    if (g.hand[h].hapAmp <= .01f) continue;
    XrHapticVibration v{XR_TYPE_HAPTIC_VIBRATION};
    v.amplitude = sat(g.hand[h].hapAmp);
    v.duration = (XrDuration)(g.hand[h].hapDur * 1e9f);
    v.frequency = XR_FREQUENCY_UNSPECIFIED;
    XrHapticActionInfo i{XR_TYPE_HAPTIC_ACTION_INFO};
    i.action = aHaptic;
    i.subactionPath = handPath[h];
    xrApplyHapticFeedback(session, &i, (const XrHapticBaseHeader*)&v);
  }
}

// Diario nel log per la messa a punto sul visore: quando le mani si vedono, cosa prendono e cosa mancano.
void writeDiary(const Game& g, const FrameInput& in, XrDuration period) {
  static const char* const KIND[] = {"niente", "pianeta", "sole", "luna", "nuvola", "meteora", "superficie", "pizzico di bosco", "mondo della galassia", "mondo nuovo", "tempo", "galassia tra i pugni", "gas", "penna", "galassia", "galassia nuova", "albero", "stella disegnata"};
  static_assert(sizeof KIND / sizeof *KIND == KIND_COUNT, "aggiorna i nomi");
  static const char* const LEVEL[] = {"mondo", "galassia", "universo"};
  static int level = WORLD; static bool menu = false, pen = false;
  static const char* const SRC[] = {"assente", "controller", "mano nuda"};
  static int src[2] = {0, 0}, kind[2] = {K_NONE, K_NONE};
  static bool held[2] = {false, false}, room = false;
  static float since[2] = {0, 0}, clock = 0, report = 0, seen[2] = {0, 0};
  clock += in.dt;
  for (int s = 0; s < 2; s++) {
    const Hand& h = g.hand[s];
    const char* side = s ? "destra" : "sinistra";
    const int now = !h.active ? 0 : h.joints ? 2 : 1;
    if (now) seen[s] += in.dt;
    if (now != src[s]) { src[s] = now; diary("%s: %s", side, SRC[now]); }
    if (h.held && !held[s]) {
      float best = 9; int near = K_NONE;
      auto to = [&](int k, V3 c, float r) { float d = len(h.p - c) - r; if (d < best) { best = d; near = k; } };
      to(K_PLANET, g.planetPos, g.R());
      to(K_SUN, g.toWorld(g.sunP), g.R() * .26f);
      to(K_MOON, g.toWorld(g.moonP), g.R() * .20f);
      for (const Cloud& c : g.cloud) to(K_CLOUD, g.toWorld(c.p), g.R() * .42f);
      if (g.level == GALAXY) for (const Body& b : g.bodies()) to(K_BODY, b.p, b.r);
      if (h.kind != K_NONE) diary("%s prende: %s, a %.0f cm dagli occhi", side, KIND[h.kind], len(h.p - in.headPos) * 100);
      else if (room == g.wantRoom) diary("%s a vuoto: %s a %.1f cm dalla mano, a %.0f cm dagli occhi", side, KIND[near], best * 100, len(h.p - in.headPos) * 100);
      since[s] = clock; kind[s] = h.kind;
    } else if (!h.held && held[s] && kind[s] != K_NONE) diary("%s lascia: %s dopo %.2f s%s", side, KIND[kind[s]], clock - since[s], h.active ? "" : " (mano persa)");
    held[s] = h.held;
  }
  if (room != g.wantRoom) { room = g.wantRoom; diary("stanza: %d", room); }
  if (pen != g.drawing) { pen = g.drawing; diary("disegno: %s, %d stelle, %d tratti", pen ? "inizio" : "fine", (int)g.ink().stars.size(), (int)g.ink().links.size()); }
  if (level != g.level) { level = g.level; diary("livello: %s", LEVEL[level]); }
  if (menu != (g.menuK > .5f)) { menu = !menu; diary("pulsanti nel palmo: %s", menu ? "aperti" : "chiusi"); }
  static uint64_t lastF = ~0ull; if (lastF == ~0ull) lastF = g.found; if (g.found != lastF) { for (int i = 0; i < FOUND_COUNT; i++) if ((g.found & ~lastF) >> i & 1) diary("scoperta %d (%s), %d su %d", i, Game::howTo(i), g.foundCount(), (int)FOUND_COUNT); lastF = g.found; }
  if (g.home) {  // la natura che risponde: cosa riconosce davvero
    static const char* const WHAT[] = {"mare aperto", "fiume", "impronta", "albero nel palmo", "albero piantato", "vicinissimo", "all'orecchio", "stormo in viaggio"}; static float last[8] = {0};
    const float now2[8] = {std::max(g.dipK[0], g.dipK[1]) > .5f ? 1.f : 0.f, (float)g.home->rivers.size(), (float)g.home->prints.size(), g.sprout > 0 ? 1.f : 0.f, (float)g.home->plants.size(), g.closeK > .5f ? 1.f : 0.f, g.shellK > .4f ? 1.f : 0.f, g.guests.empty() ? 0.f : 1.f};
    for (int i = 0; i < 8; i++) { if (now2[i] > last[i]) diary("natura: %s", WHAT[i]); last[i] = now2[i]; }
  }
  if ((report += in.dt) >= 10) {
    diary("stato: %.0f Hz, vita %.0f%%, alberi %d, villaggi %d, meteore %d, impatti %d, scala %.2f, razzo %d, mani viste %.0f%%/%.0f%%, corpi %d, galassie %d, tempo x%.1f, disegno %d punti %d linee %d mondi", period > 0 ? 1e9 / (double)period : 0., g.lifeAvg * 100, g.trees, (int)g.villages.size(), g.caught, g.impacts, g.scale, g.rocketPhase, seen[0] / report * 100, seen[1] / report * 100, (int)g.bodies().size(), (int)g.gals.size(), g.timeK, (int)g.draw.pts.size(), (int)g.draw.lines.size(), (int)g.draw.minis.size());
    if (g.home && g.level == WORLD) { float w = 0; int n = 0, dry = 0; for (const Cell& c : g.cells) if (c.h > 0) { w += c.m; dry += c.m < .10f; n++; } diary("mondo: clima %.2f (%s), sole a %.2f raggi, acqua %.0f%%, terre secche %.0f%%", g.home->temp, Game::climateName(g.home->temp), len(g.sunP), 100 * w / std::max(1, n), 100.f * dry / std::max(1, n)); }
    report = seen[0] = seen[1] = 0;
  }
}

bool renderEye(Eye& e, Game& g, const XrView& v) {
  uint32_t i = 0;
  XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
  if (!ok(xrAcquireSwapchainImage(e.sc, &ai, &i), "xrAcquireSwapchainImage")) return false;
  XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
  wi.timeout = XR_INFINITE_DURATION;
  bool good = ok(xrWaitSwapchainImage(e.sc, &wi), "xrWaitSwapchainImage");
  if (good) {
    glBindFramebuffer(GL_FRAMEBUFFER, msrtt ? e.fbo[i] : e.msFbo);
    glViewport(0, 0, e.w, e.h);
    V3 p = v3(v.pose.position);
    const XrFovf& f = v.fov;
    rendererDraw(g.draw, viewFromPose(p, normq(quat(v.pose.orientation))), projTan(std::tan(f.angleLeft), std::tan(f.angleRight), std::tan(f.angleUp), std::tan(f.angleDown), .02f, 100.f), p);
    if (!msrtt) {
      glBindFramebuffer(GL_READ_FRAMEBUFFER, e.msFbo);
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, e.fbo[i]);
      glBlitFramebuffer(0, 0, e.w, e.h, 0, 0, e.w, e.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    const GLenum d = GL_DEPTH_ATTACHMENT;
    glBindFramebuffer(GL_FRAMEBUFFER, msrtt ? e.fbo[i] : e.msFbo);
    glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &d);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
  }
  XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
  return ok(xrReleaseSwapchainImage(e.sc, &ri), "xrReleaseSwapchainImage") && good;
}

bool setup() {
  uint32_t n = 0;
  TRY(xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr));
  std::vector<XrExtensionProperties> ex(n, {XR_TYPE_EXTENSION_PROPERTIES});
  TRY(xrEnumerateInstanceExtensionProperties(nullptr, n, &n, ex.data()));
  auto has = [&](const char* s) { for (auto& e : ex) if (!std::strcmp(e.extensionName, s)) return true; return false; };
  std::vector<const char*> use(plat.extensions, plat.extensions + plat.extensionCount);
  use.push_back(XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME);
  for (const char* s : use) if (!has(s)) { std::string m = std::string("OpenXR: manca ") + s; logf(m.c_str()); return false; }
  hasHands = has(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
  hasPass = has(PALMO_EXT_PASSTHROUGH);
  hasRate = has(PALMO_EXT_REFRESH);
  hasSource = hasHands && has(PALMO_EXT_HAND_SOURCE);
  if (hasHands) use.push_back(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
  if (hasSource) use.push_back(PALMO_EXT_HAND_SOURCE);
  if (hasPass) use.push_back(PALMO_EXT_PASSTHROUGH);
  if (hasRate) use.push_back(PALMO_EXT_REFRESH);

  XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
  ci.next = plat.instanceNext;
  std::strcpy(ci.applicationInfo.applicationName, "Palmo");
  std::strcpy(ci.applicationInfo.engineName, "Palmo");
  ci.applicationInfo.applicationVersion = 1;
  ci.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
  ci.enabledExtensionCount = (uint32_t)use.size();
  ci.enabledExtensionNames = use.data();
  TRY(xrCreateInstance(&ci, &instance));
  XrSystemGetInfo gi{XR_TYPE_SYSTEM_GET_INFO};
  gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
  TRY(xrGetSystem(instance, &gi, &systemId));

  XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES};
  XrSystemHandTrackingPropertiesEXT hp{XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT};
  XrSystemPassthroughPropertiesFB pp{XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES_FB, nullptr, XR_FALSE};
  if (hasPass) sp.next = &pp;
  if (hasHands) { hp.next = sp.next; sp.next = &hp; }
  TRY(xrGetSystemProperties(instance, systemId, &sp));
  hasHands = hasHands && hp.supportsHandTracking;
  hasPass = hasPass && pp.supportsPassthrough;
  logf("mani: %lld", hasHands);
  logf("solo mani vere: %lld", hasSource);
  logf("passthrough: %lld", hasPass);

  PFN_xrGetOpenGLESGraphicsRequirementsKHR req = nullptr;
  if (!proc("xrGetOpenGLESGraphicsRequirementsKHR", req)) return false;
  XrGraphicsRequirementsOpenGLESKHR gr{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
  TRY(req(instance, systemId, &gr));

  XrSessionCreateInfo sc{XR_TYPE_SESSION_CREATE_INFO};
  sc.next = plat.graphicsBinding;
  sc.systemId = systemId;
  TRY(xrCreateSession(instance, &sc, &session));
  XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
  rs.poseInReferenceSpace.orientation.w = 1;
  rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
  TRY(xrCreateReferenceSpace(session, &rs, &local));
  rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
  TRY(xrCreateReferenceSpace(session, &rs, &viewSpace));
  if (!createActions() || !createSwapchains()) return false;

  if (hasHands) {
    if (proc("xrCreateHandTrackerEXT", pCreateHandTracker) && proc("xrDestroyHandTrackerEXT", pDestroyHandTracker) && proc("xrLocateHandJointsEXT", pLocateJoints)) {
      for (int i = 0; i < 2; i++) {
        XrHandTrackerCreateInfoEXT h{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
        h.hand = i ? XR_HAND_RIGHT_EXT : XR_HAND_LEFT_EXT;
        h.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
        XrHandTrackingDataSourceEXT real = XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT;  // solo mani vere: non quelle ricostruite dai controller
        XrHandTrackingDataSourceInfoEXT from{XR_TYPE_HAND_TRACKING_DATA_SOURCE_INFO_EXT, nullptr, 1, &real};
        if (hasSource) h.next = &from;
        if (!ok(pCreateHandTracker(session, &h, &tracker[i]), "xrCreateHandTrackerEXT")) tracker[i] = XR_NULL_HANDLE;
      }
    } else hasHands = false;
  }
  if (hasPass) createPassthrough();
  return true;
}

}  // namespace

bool xrInit(const XrPlatform& p) {
  plat = p;
  if (setup()) return true;
  xrShutdown();
  return false;
}

bool xrRunning() { return running; }

bool xrPoll(Game& g) {
  XrEventDataBuffer e{XR_TYPE_EVENT_DATA_BUFFER};
  while (xrPollEvent(instance, &e) == XR_SUCCESS) {
    switch (e.type) {
      case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED: {
        state = ((const XrEventDataSessionStateChanged*)&e)->state;
        logf("stato sessione: %lld", state);
        if (state == XR_SESSION_STATE_READY) {
          XrSessionBeginInfo b{XR_TYPE_SESSION_BEGIN_INFO};
          b.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
          running = ok(xrBeginSession(session, &b), "xrBeginSession");
          lastTime = 0;
        } else if (state == XR_SESSION_STATE_STOPPING) {
          running = false;
          setPassthrough(false);
          ok(xrEndSession(session), "xrEndSession");
          g.save();
        } else if (state == XR_SESSION_STATE_FOCUSED) {
          if (hasRate) { rateTry = 0; requestRefreshRate(); rateNext = 1; }  // chiesta prima del focus il Quest la ignora; a volte anche subito dopo: si riprova
          if (!everFocused) recenterIn = 3;  // ora la testa e' davvero dentro il visore
          everFocused = true;
        } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) return false;
        break; }
      case XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING:
        if (((const XrEventDataReferenceSpaceChangePending*)&e)->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL) recenterIn = 8;
        break;
      case XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED:
        for (int h = 0; h < 2; h++) {
          XrInteractionProfileState s{XR_TYPE_INTERACTION_PROFILE_STATE};
          if (XR_SUCCEEDED(xrGetCurrentInteractionProfile(session, handPath[h], &s))) fullController[h] = s.interactionProfile != XR_NULL_PATH && s.interactionProfile != simplePath;
        }
        break;
      case XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB: {
        const auto* r = (const XrEventDataDisplayRefreshRateChangedFB*)&e;
        diary("frequenza: %.0f -> %.0f Hz", r->fromDisplayRefreshRate, r->toDisplayRefreshRate);
        break; }
      case XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING: return false;
      default: break;
    }
    e = {XR_TYPE_EVENT_DATA_BUFFER};
  }
  return true;
}

void xrFrame(Game& g) {
  XrFrameState fs{XR_TYPE_FRAME_STATE};
  XrFrameWaitInfo fw{XR_TYPE_FRAME_WAIT_INFO};
  if (!ok(xrWaitFrame(session, &fw, &fs), "xrWaitFrame")) return;
  XrFrameBeginInfo fb{XR_TYPE_FRAME_BEGIN_INFO};
  if (!ok(xrBeginFrame(session, &fb), "xrBeginFrame")) return;

  const XrTime t = fs.predictedDisplayTime;
  XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
  XrCompositionLayerProjectionView pv[2];
  XrCompositionLayerProjection proj{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
  XrCompositionLayerPassthroughFB pl{XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB, nullptr, 0, XR_NULL_HANDLE, passLayer};
  const XrCompositionLayerBaseHeader* layers[2];
  uint32_t nLayers = 0;

  XrViewState vs{XR_TYPE_VIEW_STATE};
  XrViewLocateInfo vl{XR_TYPE_VIEW_LOCATE_INFO};
  vl.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
  vl.displayTime = t;
  vl.space = local;
  uint32_t n = 0;
  constexpr XrViewStateFlags VOK = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
  const bool posed = XR_SUCCEEDED(xrLocateViews(session, &vl, &vs, 2, &n, views)) && n == 2 && (vs.viewStateFlags & VOK) == VOK;
  if (posed) {
    FrameInput in;
    const bool focused = state == XR_SESSION_STATE_FOCUSED;
    in.dt = focused && lastTime ? (float)((double)(t - lastTime) * 1e-9) : 0.f;  // in pausa quando si apre il menu di sistema
    lastTime = t;
    in.headPos = mix(v3(views[0].pose.position), v3(views[1].pose.position), .5f);
    in.headRot = normq(quat(views[0].pose.orientation));
    in.canRoom = hasPass;
    if (recenterIn > 0 && --recenterIn == 0) { g.recenter(); if (!introduced) { introduced = true; g.intro(); } }
    if (focused && rateNext == 1) rateNext = t + 2000000000; else if (focused && rateNext > 1 && t > rateNext && rateTry < 4) { rateTry++; rateNext = t + 4000000000; requestRefreshRate(); }
    readInput(in, t);
    g.update(in);
    if (focused) { sendHaptics(g); writeDiary(g, in, fs.predictedDisplayPeriod); }
    setPassthrough(g.wantRoom || g.draw.room > 0);

    if (fs.shouldRender) {
      rendererUpload(g.draw);
      bool good = true;
      for (int i = 0; i < 2; i++) {
        good = renderEye(eyes[i], g, views[i]) && good;
        pv[i] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        pv[i].pose = views[i].pose;
        pv[i].fov = views[i].fov;
        pv[i].subImage.swapchain = eyes[i].sc;
        pv[i].subImage.imageRect.extent = {eyes[i].w, eyes[i].h};
      }
      if (good) {
        proj.space = local;
        proj.viewCount = 2;
        proj.views = pv;
        if (passOn) {
          pl.layerHandle = passLayer;
          proj.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
          layers[nLayers++] = (const XrCompositionLayerBaseHeader*)&pl;
        }
        layers[nLayers++] = (const XrCompositionLayerBaseHeader*)&proj;
      }
    }
  }
  XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO};
  fe.displayTime = t;
  fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
  fe.layerCount = nLayers;
  fe.layers = layers;
  ok(xrEndFrame(session, &fe), "xrEndFrame");
}

void xrShutdown() {
  if (passLayer != XR_NULL_HANDLE && pLayerDestroy) pLayerDestroy(passLayer);
  if (pass != XR_NULL_HANDLE && pPassDestroy) pPassDestroy(pass);
  passLayer = XR_NULL_HANDLE; pass = XR_NULL_HANDLE; passOn = false;
  for (XrHandTrackerEXT& t : tracker) { if (t != XR_NULL_HANDLE && pDestroyHandTracker) pDestroyHandTracker(t); t = XR_NULL_HANDLE; }
  for (Eye& e : eyes) { if (e.sc != XR_NULL_HANDLE) xrDestroySwapchain(e.sc); e = Eye{}; }
  if (session != XR_NULL_HANDLE) xrDestroySession(session);
  if (instance != XR_NULL_HANDLE) xrDestroyInstance(instance);
  session = XR_NULL_HANDLE; instance = XR_NULL_HANDLE; running = false; state = XR_SESSION_STATE_UNKNOWN;
}

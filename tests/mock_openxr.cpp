// Runtime OpenXR finto e severo: fa girare src/xr.cpp senza visore, nel browser.
// Controlla tipi delle strutture, ordine delle chiamate e ciclo di vita della sessione,
// simula controller, mani, passthrough, ricentraggio, menu di sistema e uscita, e mostra i due occhi affiancati.
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5.h>

#include <cstdio>
#include <cstring>
#include <deque>
#include <set>
#include <string>
#include <vector>

#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include "../src/audio.h"
#include "../src/xr.h"
#include "../src/xr_ext.h"

static int errors = 0;
static std::string report;
static void fail(const char* w) { errors++; report += std::string(w) + "; "; std::printf("XRTEST ERRORE: %s\n", w); }
#define REQ(c, w) do { if (!(c)) { fail(w); return XR_ERROR_VALIDATION_FAILURE; } } while (0)
#define TYPE(p, t) REQ((p) && (p)->type == (t), #t)

constexpr int EW = 640, EH = 680;
static Game game;
static int frameNo = 0;
static bool begun = false, waited = false, inFrame = false, passStarted = false, layerOn = false, haptic = false, sawPassLayer = false, sawBlend = false, handsUsed = false;
static std::vector<std::string> paths{""};
static std::deque<XrSessionState> pending;
static std::deque<int> extraEvents;  // 1 = profilo cambiato, 2 = ricentraggio
struct Act { std::string name; XrActionType type; };
static std::vector<Act> acts{{}};
struct Sc { GLuint tex[3]; int next = 0, cur = -1; bool ready = false; int released = -1; };
static Sc scs[3];
static int nSc = 0;
static XrPosef headPose, grip[2];
static float trig[2], sqz[2];
static bool roomBtn = false, roomPrev = false, controllers = true, flick = false;  // flick: controller perso di vista per un istante, e mani inventate al suo posto
static XrSessionState cur = XR_SESSION_STATE_UNKNOWN;

template <class H> static H handle(uint64_t v) { return (H)v; }
template <class H> static uint64_t id(H h) { return (uint64_t)h; }

extern "C" {
XrResult xrEnumerateInstanceExtensionProperties(const char*, uint32_t cap, uint32_t* n, XrExtensionProperties* p) {
  const char* e[] = {"XR_KHR_opengl_es_enable", "XR_EXT_hand_tracking", "XR_FB_passthrough", "XR_FB_display_refresh_rate", "XR_EXT_hand_tracking_data_source", "XR_ALTRA_estensione"};
  *n = 6;
  for (uint32_t i = 0; i < cap; i++) { TYPE(&p[i], XR_TYPE_EXTENSION_PROPERTIES); std::strcpy(p[i].extensionName, e[i]); }
  return XR_SUCCESS;
}
XrResult xrCreateInstance(const XrInstanceCreateInfo* i, XrInstance* o) { TYPE(i, XR_TYPE_INSTANCE_CREATE_INFO); REQ(i->enabledExtensionCount == 5, "estensioni abilitate"); *o = handle<XrInstance>(1); return XR_SUCCESS; }
XrResult xrDestroyInstance(XrInstance) { return XR_SUCCESS; }
XrResult xrGetSystem(XrInstance, const XrSystemGetInfo* i, XrSystemId* o) { TYPE(i, XR_TYPE_SYSTEM_GET_INFO); *o = 7; return XR_SUCCESS; }
XrResult xrGetSystemProperties(XrInstance, XrSystemId s, XrSystemProperties* p) {
  TYPE(p, XR_TYPE_SYSTEM_PROPERTIES); REQ(s == 7, "systemId");
  int seen = 0;
  for (XrBaseOutStructure* b = (XrBaseOutStructure*)p->next; b; b = b->next) {
    if (b->type == XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT) { ((XrSystemHandTrackingPropertiesEXT*)b)->supportsHandTracking = XR_TRUE; seen |= 1; }
    if (b->type == XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES_FB) { ((XrSystemPassthroughPropertiesFB*)b)->supportsPassthrough = XR_TRUE; seen |= 2; }
  }
  REQ(seen == 3, "catena delle proprieta'");
  return XR_SUCCESS;
}
XrResult xrStringToPath(XrInstance, const char* s, XrPath* p) { for (size_t i = 1; i < paths.size(); i++) if (paths[i] == s) { *p = i; return XR_SUCCESS; } paths.push_back(s); *p = paths.size() - 1; return XR_SUCCESS; }
static bool reqDone = false;
static XrResult mReq(XrInstance, XrSystemId, XrGraphicsRequirementsOpenGLESKHR* r) { TYPE(r, XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR); reqDone = true; return XR_SUCCESS; }
XrResult xrCreateSession(XrInstance, const XrSessionCreateInfo* i, XrSession* o) { TYPE(i, XR_TYPE_SESSION_CREATE_INFO); REQ(reqDone, "requisiti grafici non chiesti prima della sessione"); REQ(i->next, "manca il contesto grafico"); *o = handle<XrSession>(2); pending.push_back(XR_SESSION_STATE_IDLE); pending.push_back(XR_SESSION_STATE_READY); return XR_SUCCESS; }
XrResult xrDestroySession(XrSession) { return XR_SUCCESS; }
XrResult xrCreateReferenceSpace(XrSession, const XrReferenceSpaceCreateInfo* i, XrSpace* o) { TYPE(i, XR_TYPE_REFERENCE_SPACE_CREATE_INFO); REQ(i->poseInReferenceSpace.orientation.w == 1, "quaternione non unitario"); *o = handle<XrSpace>(i->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL ? 10 : 11); return XR_SUCCESS; }
XrResult xrCreateActionSet(XrInstance, const XrActionSetCreateInfo* i, XrActionSet* o) { TYPE(i, XR_TYPE_ACTION_SET_CREATE_INFO); *o = handle<XrActionSet>(3); return XR_SUCCESS; }
XrResult xrCreateAction(XrActionSet, const XrActionCreateInfo* i, XrAction* o) {
  TYPE(i, XR_TYPE_ACTION_CREATE_INFO); REQ(i->countSubactionPaths == 2, "subaction");
  for (const char* c = i->actionName; *c; c++) REQ((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '-' || *c == '_' || *c == '.', "nome azione non valido");
  acts.push_back({i->actionName, i->actionType}); *o = handle<XrAction>(acts.size() - 1); return XR_SUCCESS;
}
static bool attached = false;
XrResult xrSuggestInteractionProfileBindings(XrInstance, const XrInteractionProfileSuggestedBinding* s) {
  TYPE(s, XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING); REQ(!attached, "binding dopo l'attach");
  // Percorsi ammessi dalla specifica per i due profili usati.
  const bool touch = paths[s->interactionProfile] == "/interaction_profiles/oculus/touch_controller";
  std::set<std::string> okp;
  for (std::string h : {"/user/hand/left", "/user/hand/right"}) {
    for (const char* c : {"/input/grip/pose", "/input/aim/pose", "/output/haptic"}) okp.insert(h + c);
    if (touch) for (const char* c : {"/input/trigger/value", "/input/squeeze/value", "/input/thumbstick"}) okp.insert(h + c);
    else for (const char* c : {"/input/select/click", "/input/menu/click"}) okp.insert(h + c);
  }
  if (touch) for (const char* c : {"/user/hand/left/input/x/click", "/user/hand/left/input/y/click", "/user/hand/left/input/menu/click", "/user/hand/right/input/a/click", "/user/hand/right/input/b/click"}) okp.insert(c);
  for (uint32_t i = 0; i < s->countSuggestedBindings; i++) if (!okp.count(paths[s->suggestedBindings[i].binding])) { fail(("percorso non supportato " + paths[s->suggestedBindings[i].binding]).c_str()); return XR_ERROR_PATH_UNSUPPORTED; }
  return XR_SUCCESS;
}
XrResult xrAttachSessionActionSets(XrSession, const XrSessionActionSetsAttachInfo* i) { TYPE(i, XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO); REQ(!attached, "doppio attach"); attached = true; return XR_SUCCESS; }
XrResult xrCreateActionSpace(XrSession, const XrActionSpaceCreateInfo* i, XrSpace* o) { TYPE(i, XR_TYPE_ACTION_SPACE_CREATE_INFO); REQ(acts[id(i->action)].type == XR_ACTION_TYPE_POSE_INPUT, "spazio da azione non pose"); *o = handle<XrSpace>(paths[i->subactionPath] == "/user/hand/left" ? 20 : 21); return XR_SUCCESS; }
XrResult xrEnumerateViewConfigurationViews(XrInstance, XrSystemId, XrViewConfigurationType, uint32_t cap, uint32_t* n, XrViewConfigurationView* v) { *n = 2; for (uint32_t i = 0; i < cap; i++) { TYPE(&v[i], XR_TYPE_VIEW_CONFIGURATION_VIEW); v[i].recommendedImageRectWidth = EW; v[i].recommendedImageRectHeight = EH; } return XR_SUCCESS; }
XrResult xrEnumerateSwapchainFormats(XrSession, uint32_t cap, uint32_t* n, int64_t* f) { *n = 2; if (cap) { f[0] = GL_RGBA16F; f[1] = GL_SRGB8_ALPHA8; } return XR_SUCCESS; }
XrResult xrCreateSwapchain(XrSession, const XrSwapchainCreateInfo* i, XrSwapchain* o) {
  TYPE(i, XR_TYPE_SWAPCHAIN_CREATE_INFO); REQ(i->format == GL_SRGB8_ALPHA8 && i->sampleCount == 1 && i->mipCount == 1 && i->faceCount == 1 && i->arraySize == 1, "parametri swapchain");
  Sc& s = scs[++nSc]; glGenTextures(3, s.tex);
  for (GLuint t : s.tex) { glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, GL_SRGB8_ALPHA8, (int)i->width, (int)i->height); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); }
  *o = handle<XrSwapchain>(nSc); return XR_SUCCESS;
}
XrResult xrDestroySwapchain(XrSwapchain) { return XR_SUCCESS; }
XrResult xrEnumerateSwapchainImages(XrSwapchain s, uint32_t cap, uint32_t* n, XrSwapchainImageBaseHeader* b) { *n = 3; auto* im = (XrSwapchainImageOpenGLESKHR*)b; for (uint32_t i = 0; i < cap; i++) { TYPE(&im[i], XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR); im[i].image = scs[id(s)].tex[i]; } return XR_SUCCESS; }
XrResult xrAcquireSwapchainImage(XrSwapchain h, const XrSwapchainImageAcquireInfo* i, uint32_t* o) { TYPE(i, XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO); Sc& s = scs[id(h)]; REQ(s.cur < 0, "acquire senza release"); REQ(inFrame, "acquire fuori dal frame"); s.cur = s.next; s.next = (s.next + 1) % 3; *o = (uint32_t)s.cur; return XR_SUCCESS; }
XrResult xrWaitSwapchainImage(XrSwapchain h, const XrSwapchainImageWaitInfo* i) { TYPE(i, XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO); Sc& s = scs[id(h)]; REQ(s.cur >= 0 && !s.ready, "wait senza acquire"); s.ready = true; return XR_SUCCESS; }
XrResult xrReleaseSwapchainImage(XrSwapchain h, const XrSwapchainImageReleaseInfo* i) { TYPE(i, XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO); Sc& s = scs[id(h)]; REQ(s.ready, "release senza wait"); s.released = s.cur; s.cur = -1; s.ready = false; return XR_SUCCESS; }
XrResult xrPollEvent(XrInstance, XrEventDataBuffer* e) {
  TYPE(e, XR_TYPE_EVENT_DATA_BUFFER);
  if (!pending.empty()) { auto* s = (XrEventDataSessionStateChanged*)e; s->type = XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED; s->next = nullptr; s->state = cur = pending.front(); pending.pop_front(); return XR_SUCCESS; }
  if (!extraEvents.empty()) {
    int k = extraEvents.front(); extraEvents.pop_front();
    if (k == 1) ((XrEventDataInteractionProfileChanged*)e)->type = XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED;
    else if (k == 3) { auto* r = (XrEventDataDisplayRefreshRateChangedFB*)e; r->type = XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB; r->next = nullptr; r->fromDisplayRefreshRate = 72; r->toDisplayRefreshRate = 90; }
    else { auto* r = (XrEventDataReferenceSpaceChangePending*)e; r->type = XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING; r->referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; }
    return XR_SUCCESS;
  }
  return XR_EVENT_UNAVAILABLE;
}
XrResult xrBeginSession(XrSession, const XrSessionBeginInfo* i) { TYPE(i, XR_TYPE_SESSION_BEGIN_INFO); REQ(cur == XR_SESSION_STATE_READY && !begun, "begin fuori da READY"); begun = true; for (auto s : {XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_FOCUSED}) pending.push_back(s); extraEvents.push_back(1); return XR_SUCCESS; }
XrResult xrEndSession(XrSession) { REQ(cur == XR_SESSION_STATE_STOPPING && begun, "end fuori da STOPPING"); begun = false; pending.push_back(XR_SESSION_STATE_IDLE); pending.push_back(XR_SESSION_STATE_EXITING); return XR_SUCCESS; }
XrResult xrGetCurrentInteractionProfile(XrSession, XrPath, XrInteractionProfileState* s) { TYPE(s, XR_TYPE_INTERACTION_PROFILE_STATE); s->interactionProfile = XR_NULL_PATH; if (controllers) xrStringToPath(XR_NULL_HANDLE, "/interaction_profiles/oculus/touch_controller", &s->interactionProfile); return XR_SUCCESS; }
XrResult xrWaitFrame(XrSession, const XrFrameWaitInfo* i, XrFrameState* s) { TYPE(i, XR_TYPE_FRAME_WAIT_INFO); TYPE(s, XR_TYPE_FRAME_STATE); REQ(begun, "frame senza sessione"); REQ(!waited, "doppio wait"); waited = true; s->predictedDisplayPeriod = 11111111; s->predictedDisplayTime = 1000000000LL + frameNo * 11111111LL; s->shouldRender = cur == XR_SESSION_STATE_VISIBLE || cur == XR_SESSION_STATE_FOCUSED; return XR_SUCCESS; }
XrResult xrBeginFrame(XrSession, const XrFrameBeginInfo* i) { TYPE(i, XR_TYPE_FRAME_BEGIN_INFO); REQ(waited && !inFrame, "begin senza wait"); waited = false; inFrame = true; return XR_SUCCESS; }
XrResult xrLocateViews(XrSession, const XrViewLocateInfo* i, XrViewState* s, uint32_t cap, uint32_t* n, XrView* v) {
  TYPE(i, XR_TYPE_VIEW_LOCATE_INFO); TYPE(s, XR_TYPE_VIEW_STATE); REQ(cap == 2 && id(i->space) == 10, "locateViews");
  *n = 2; s->viewStateFlags = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
  for (int k = 0; k < 2; k++) { TYPE(&v[k], XR_TYPE_VIEW); v[k].pose = headPose; v[k].pose.position.x += k ? .032f : -.032f; v[k].fov = {k ? -.70f : -.86f, k ? .86f : .70f, .72f, -.86f}; }
  return XR_SUCCESS;
}
XrResult xrSyncActions(XrSession, const XrActionsSyncInfo* i) { TYPE(i, XR_TYPE_ACTIONS_SYNC_INFO); REQ(cur == XR_SESSION_STATE_FOCUSED, "sync senza focus"); return XR_SUCCESS; }
static int side(XrPath p) { return paths[p] == "/user/hand/right"; }
XrResult xrGetActionStateFloat(XrSession, const XrActionStateGetInfo* i, XrActionStateFloat* s) { TYPE(i, XR_TYPE_ACTION_STATE_GET_INFO); TYPE(s, XR_TYPE_ACTION_STATE_FLOAT); REQ(acts[id(i->action)].type == XR_ACTION_TYPE_FLOAT_INPUT, "azione non float"); s->isActive = controllers; s->currentState = acts[id(i->action)].name == "trigger" ? trig[side(i->subactionPath)] : sqz[side(i->subactionPath)]; return XR_SUCCESS; }
XrResult xrGetActionStateBoolean(XrSession, const XrActionStateGetInfo* i, XrActionStateBoolean* s) { TYPE(i, XR_TYPE_ACTION_STATE_GET_INFO); TYPE(s, XR_TYPE_ACTION_STATE_BOOLEAN); REQ(acts[id(i->action)].type == XR_ACTION_TYPE_BOOLEAN_INPUT, "azione non bool"); bool r = side(i->subactionPath); s->isActive = controllers; s->currentState = r && roomBtn; s->changedSinceLastSync = r && roomBtn != roomPrev; if (r) roomPrev = roomBtn; return XR_SUCCESS; }
XrResult xrGetActionStatePose(XrSession, const XrActionStateGetInfo* i, XrActionStatePose* s) { TYPE(i, XR_TYPE_ACTION_STATE_GET_INFO); TYPE(s, XR_TYPE_ACTION_STATE_POSE); s->isActive = controllers && !flick; return XR_SUCCESS; }
XrResult xrLocateSpace(XrSpace a, XrSpace b, XrTime, XrSpaceLocation* l) { TYPE(l, XR_TYPE_SPACE_LOCATION); REQ(id(b) == 10 && (id(a) == 20 || id(a) == 21), "locateSpace"); l->locationFlags = 15; l->pose = grip[id(a) - 20]; return XR_SUCCESS; }
XrResult xrApplyHapticFeedback(XrSession, const XrHapticActionInfo* i, const XrHapticBaseHeader* h) { TYPE(i, XR_TYPE_HAPTIC_ACTION_INFO); TYPE(h, XR_TYPE_HAPTIC_VIBRATION); auto* v = (const XrHapticVibration*)h; REQ(v->amplitude > 0 && v->amplitude <= 1 && v->duration > 0, "vibrazione"); haptic = true; return XR_SUCCESS; }

static GLuint blitProg = 0, blitVao = 0;
XrResult xrEndFrame(XrSession, const XrFrameEndInfo* i) {
  TYPE(i, XR_TYPE_FRAME_END_INFO); REQ(inFrame, "end senza begin"); inFrame = false;
  REQ(i->displayTime == 1000000000LL + frameNo * 11111111LL, "displayTime");
  bool room = false;
  for (uint32_t k = 0; k < i->layerCount; k++) {
    if (i->layers[k]->type == XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB) { REQ(k == 0, "passthrough deve stare sotto"); REQ(passStarted && layerOn, "passthrough non avviato"); REQ(((const XrCompositionLayerPassthroughFB*)i->layers[k])->layerHandle != XR_NULL_HANDLE, "layer nullo"); room = sawPassLayer = true; continue; }
    REQ(i->layers[k]->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION, "tipo di layer");
    auto* p = (const XrCompositionLayerProjection*)i->layers[k];
    REQ(p->viewCount == 2 && id(p->space) == 10, "proiezione");
    if (room) { REQ(p->layerFlags & XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT, "manca la fusione alfa"); sawBlend = true; }
    for (int e = 0; e < 2; e++) { TYPE(&p->views[e], XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW); auto& sub = p->views[e].subImage; REQ(scs[id(sub.swapchain)].released >= 0 && sub.imageRect.extent.width == EW && sub.imageRect.extent.height == EH, "subImage"); }
    // "Visore": i due occhi affiancati sul canvas, con una finta stanza sotto quando c'e' il passthrough.
    if (!blitProg) {
      auto sh = [](GLenum t, const char* s) { GLuint x = glCreateShader(t); glShaderSource(x, 1, &s, nullptr); glCompileShader(x); return x; };
      blitProg = glCreateProgram();
      glAttachShader(blitProg, sh(GL_VERTEX_SHADER, "#version 300 es\nout vec2 t; void main(){ t = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); gl_Position = vec4(t * 2.0 - 1.0, 0.0, 1.0); }"));
      glAttachShader(blitProg, sh(GL_FRAGMENT_SHADER, "#version 300 es\nprecision highp float; in vec2 t; uniform sampler2D s; uniform float room; out vec4 o; void main(){ vec4 c = texture(s, t); float g = 0.10 + 0.10 * step(0.5, fract(t.x * 8.0)) * step(t.y, 0.45) + 0.08 * step(0.45, t.y); c.rgb += room * (1.0 - c.a) * vec3(g * 1.1, g, g * 0.85); o = vec4(pow(c.rgb, vec3(1.0 / 2.2)), 1.0); }"));
      glLinkProgram(blitProg); glGenVertexArrays(1, &blitVao);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glUseProgram(blitProg); glBindVertexArray(blitVao); glActiveTexture(GL_TEXTURE0);
    glUniform1f(glGetUniformLocation(blitProg, "room"), room ? 1.f : 0.f);
    for (int e = 0; e < 2; e++) { Sc& s = scs[id(p->views[e].subImage.swapchain)]; glViewport(e * EW, 0, EW, EH); glBindTexture(GL_TEXTURE_2D, s.tex[s.released]); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
    glBindVertexArray(0);
  }
  GLenum ge = glGetError(); if (ge) fail("errore GL nel frame");
  return XR_SUCCESS;
}
static XrResult mCreateHT(XrSession, const XrHandTrackerCreateInfoEXT* i, XrHandTrackerEXT* o) { TYPE(i, XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT); const auto* from = (const XrHandTrackingDataSourceInfoEXT*)i->next; REQ(from && from->type == XR_TYPE_HAND_TRACKING_DATA_SOURCE_INFO_EXT && from->requestedDataSourceCount == 1 && from->requestedDataSources[0] == XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT, "solo mani vere"); *o = handle<XrHandTrackerEXT>(30 + (i->hand == XR_HAND_RIGHT_EXT)); return XR_SUCCESS; }
static XrResult mDestroyHT(XrHandTrackerEXT) { return XR_SUCCESS; }
static XrResult mJoints(XrHandTrackerEXT t, const XrHandJointsLocateInfoEXT* i, XrHandJointLocationsEXT* l) {
  TYPE(i, XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT); TYPE(l, XR_TYPE_HAND_JOINT_LOCATIONS_EXT); REQ(l->jointCount == 26 && l->jointLocations, "articolazioni");
  l->isActive = !controllers || flick; if (controllers && !flick) return XR_SUCCESS;
  handsUsed = true;
  int s = (int)id(t) - 30; float m = s ? 1.f : -1.f;
  for (int j = 0; j < 26; j++) {  // mano piatta, palmo in giu'
    V3 p{m * .16f, -.16f, -.34f};
    if (j == 1) p.z += .07f;
    if (j >= 2 && j < 6) p += V3{-m * (.030f + .012f * (j - 2)), 0, -.022f * (j - 2)};
    if (j >= 6 && flick) { p += V3{-m * .02f, -.03f, -.02f}; } else if (j >= 6) { int f = (j - 6) / 5, k = (j - 6) % 5; p += V3{-m * (.030f - .020f * f), .004f * k, -.010f - .026f * k}; }
    l->jointLocations[j].locationFlags = 15; l->jointLocations[j].pose.position = {p.x, p.y, p.z}; l->jointLocations[j].pose.orientation = {0, 0, 0, 1}; l->jointLocations[j].radius = .008f;
  }
  return XR_SUCCESS;
}
static XrResult mCP(XrSession, const XrPassthroughCreateInfoFB* i, XrPassthroughFB* o) { TYPE(i, XR_TYPE_PASSTHROUGH_CREATE_INFO_FB); *o = handle<XrPassthroughFB>(40); return XR_SUCCESS; }
static XrResult mDP(XrPassthroughFB) { return XR_SUCCESS; }
static XrResult mStart(XrPassthroughFB) { REQ(!passStarted, "doppio start"); passStarted = true; return XR_SUCCESS; }
static XrResult mPause(XrPassthroughFB) { REQ(passStarted, "pausa senza start"); passStarted = false; return XR_SUCCESS; }
static XrResult mCL(XrSession, const XrPassthroughLayerCreateInfoFB* i, XrPassthroughLayerFB* o) { TYPE(i, XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB); REQ(id(i->passthrough) == 40, "passthrough"); *o = handle<XrPassthroughLayerFB>(41); return XR_SUCCESS; }
static XrResult mDL(XrPassthroughLayerFB) { return XR_SUCCESS; }
static XrResult mLR(XrPassthroughLayerFB) { layerOn = true; return XR_SUCCESS; }
static XrResult mLP(XrPassthroughLayerFB) { layerOn = false; return XR_SUCCESS; }
static float asked = 0;
static XrResult mER(XrSession, uint32_t cap, uint32_t* n, float* r) { const float v[4] = {72, 80, 90, 120}; *n = 4; for (uint32_t i = 0; i < cap; i++) r[i] = v[i]; return XR_SUCCESS; }
static XrResult mGR(XrSession, float* r) { *r = asked > 0 ? asked : 72; return XR_SUCCESS; }
// Come il Quest vero: prima del focus, e nell'istante in cui arriva, la richiesta e' accettata ma non ha effetto.
static int rateAsks = 0;
static XrResult mRR(XrSession, float r) { if (cur == XR_SESSION_STATE_FOCUSED && ++rateAsks > 1) { asked = r; extraEvents.push_back(3); } return XR_SUCCESS; }
XrResult xrGetInstanceProcAddr(XrInstance, const char* n, PFN_xrVoidFunction* f) {
  struct { const char* n; PFN_xrVoidFunction f; } t[] = {{"xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction)mReq}, {"xrGetDisplayRefreshRateFB", (PFN_xrVoidFunction)mGR}, {"xrCreateHandTrackerEXT", (PFN_xrVoidFunction)mCreateHT}, {"xrDestroyHandTrackerEXT", (PFN_xrVoidFunction)mDestroyHT}, {"xrLocateHandJointsEXT", (PFN_xrVoidFunction)mJoints},
    {"xrCreatePassthroughFB", (PFN_xrVoidFunction)mCP}, {"xrDestroyPassthroughFB", (PFN_xrVoidFunction)mDP}, {"xrPassthroughStartFB", (PFN_xrVoidFunction)mStart}, {"xrPassthroughPauseFB", (PFN_xrVoidFunction)mPause}, {"xrCreatePassthroughLayerFB", (PFN_xrVoidFunction)mCL},
    {"xrDestroyPassthroughLayerFB", (PFN_xrVoidFunction)mDL}, {"xrPassthroughLayerResumeFB", (PFN_xrVoidFunction)mLR}, {"xrPassthroughLayerPauseFB", (PFN_xrVoidFunction)mLP}, {"xrEnumerateDisplayRefreshRatesFB", (PFN_xrVoidFunction)mER}, {"xrRequestDisplayRefreshRateFB", (PFN_xrVoidFunction)mRR}};
  for (auto& e : t) if (!std::strcmp(e.n, n)) { *f = e.f; return XR_SUCCESS; }
  *f = nullptr; return XR_ERROR_FUNCTION_UNSUPPORTED;
}
}

static void setGrip(int s, V3 grab, float g) {
  Q q = axisAngle({1, 0, 0}, 1.1f);  // mano naturale: dita in avanti, pollice in alto
  V3 p = grab - rot(q, V3{s ? -.018f : .018f, -.040f, -.012f});
  grip[s].position = {p.x, p.y, p.z}; grip[s].orientation = {q.x, q.y, q.z, q.w}; trig[s] = g; sqz[s] = g;
}

static bool finished = false;
static V3 lastGrip;
// Un copione di 1000 frame: ingresso dal portale, nuvola, pulsanti nel palmo, mani nude, menu di sistema, ricentraggio, galassia, uscita.
static bool step() {
  if (finished) return false;
  const int f = frameNo;
  headPose.orientation = {-.13f, 0, 0, .9915f};
  headPose.position = {f > 710 ? .5f : 0.f, 0, 0};
  const V3 hp{headPose.position.x, 0, 0}, c = game.toWorld(game.cloud[0].p);
  setGrip(0, hp + V3{-.24f, -.16f, -.30f}, 0);
  if (f < 240) setGrip(1, mix(V3{.3f, -.2f, -.2f}, c, sat((f - 180) / 50.f)), 0);  // il mondo sta entrando dal portale
  else if (f < 270) setGrip(1, c, f > 250 ? 1.f : 0.f);
  else if (f < 335) setGrip(1, mix(c, game.toWorld({.2f, 1.5f, .6f}), .1f), 1);
  else setGrip(1, hp + V3{.30f, -.30f, -.20f}, 0);
  // Preme il pulsante "id" del palmo con la punta dell'indice destro.
  auto touch = [&](int id, int from) { if (f < from || f >= from + 24) return; for (const Btn& b : game.btns) if (b.id == id) { const float back = .08f * std::fabs(1 - (f - from) / 12.f); const V3 want = b.p + norm(hp - b.p) * back; static V3 tip; if (f == from) tip = {}; Q q = axisAngle({1, 0, 0}, 1.1f); const V3 cur = game.hand[1].j[J_INDEX + 4]; tip = f == from ? game.hand[1].p : V3{grip[1].position.x, grip[1].position.y, grip[1].position.z}; (void)tip; const V3 off = cur - lastGrip; const V3 p = want - off; grip[1].position = {p.x, p.y, p.z}; grip[1].orientation = {q.x, q.y, q.z, q.w}; trig[1] = sqz[1] = 0; } };
  flick = (f >= 282 && f < 330 && f % 5 < 2) || (f >= 400 && f < 480); if (f > 400 && f < 484 && (game.hand[0].held || game.hand[1].held || game.timeK != 1)) fail("una mano chiusa sul controller non e' un pugno");
  if (f > 284 && f < 334 && (game.hand[1].joints || game.hand[1].kind != K_CLOUD)) fail("un controller perso per un istante non deve far cadere la nuvola");
  if (f == 245 && !(game.wantRoom && passStarted && sawPassLayer && sawBlend)) fail("si doveva cominciare nella stanza vera");
  if (f == 330 && std::fabs(game.R() - .15f) > .004f) fail("il mondo doveva essere entrato dal portale");
  if (f == 330 && !(game.hand[1].kind == K_CLOUD && game.watered > .002f)) fail("il controller doveva tenere la nuvola e far piovere");
  roomBtn = (f >= 340 && f < 346) || (f >= 756 && f < 762);  // un pulsante qualsiasi apre il menu del palmo
  if (f == 365 && game.btns.size() < 4) fail("i pulsanti del palmo non sono comparsi");
  touch(B_ROOM, 370);
  if (f == 398) { if (!game.starry || !game.wantRoom) fail("il pulsante STELLATA doveva mescolare stanza e stelle"); game.press(B_ROOM); }
  if (f == 575 && (game.wantRoom || passStarted)) fail("il pulsante COSMO doveva spegnere le telecamere");
  if (f == 530) { controllers = false; extraEvents.push_back(1); }
  if (f == 570 && !(handsUsed && game.hand[0].joints && game.hand[1].joints)) fail("mani nude non usate");
  if (f == 630) pending.push_back(XR_SESSION_STATE_VISIBLE);
  static float tPause = 0;
  if (f == 640) tPause = game.time;
  if (f == 670) { if (game.time != tPause) fail("il gioco doveva essere in pausa"); pending.push_back(XR_SESSION_STATE_FOCUSED); }
  if (f == 720) extraEvents.push_back(2);
  if (f == 750 && std::fabs(game.planetPos.x - .5f) > .05f) fail("ricentraggio");
  if (f == 752) { controllers = true; extraEvents.push_back(1); }
  touch(B_ROOM, 782);
  if (f == 830 && !(game.wantRoom && passStarted)) fail("il pulsante STANZA doveva riaccendere le telecamere");
  if (f == 835) { game.press(B_GALAXY); for (int i = 0; i < 6; i++) { Genes g; g.pal = i % 4; g.flora = i % 4; g.ring = i & 1; Body b; b.r = .04f; b.m = .03f; b.w = game.makeWorld(100u + i, g, .6f); b.p = game.galC + V3{.18f * (i - 2.5f), 0, .3f * (i & 1 ? 1.f : -1.f)}; const uint32_t id = game.addBody(b); game.circularize(*game.body(id), 1); } }
  if (f == 930 && (game.level != GALAXY || game.draw.minis.size() < 7)) fail("la galassia doveva avere sette mondi");
  if (f == 960) pending.push_back(XR_SESSION_STATE_VISIBLE), pending.push_back(XR_SESSION_STATE_SYNCHRONIZED), pending.push_back(XR_SESSION_STATE_STOPPING);
  lastGrip = {grip[1].position.x, grip[1].position.y, grip[1].position.z};
  if (!xrPoll(game)) {
    finished = true;
    if (begun) fail("sessione non terminata");
    if (passStarted) fail("passthrough lasciato acceso");
    if (!haptic) fail("nessuna vibrazione");
    if (asked != 90) fail("frequenza");
    xrShutdown();
    std::printf("XRTEST %s dopo %d frame\n", errors ? "FALLITO" : "OK", frameNo);
    return false;
  }
  if (xrRunning()) xrFrame(game);
  frameNo++;
  if (frameNo > 1050) { fail("l'app non e' uscita"); finished = true; return false; }
  return true;
}

extern "C" {
EMSCRIPTEN_KEEPALIVE int xt_run(int n) { int i = 0; while (i < n && step()) i++; return i; }
EMSCRIPTEN_KEEPALIVE void xt_care(float s) { FrameInput in; in.headPos = {0, 0, 0}; in.dt = 1.f / 60; in.canRoom = true; Rng r(5); for (int i = 0; i < (int)(s * 60); i++) { if (i % 6 == 0) game.rainAt(r.dir(), .25f, .5f); for (Meteor& m : game.meteor) m.state = 0; game.update(in); } }
EMSCRIPTEN_KEEPALIVE const char* xt_report() { static std::string s; s = std::string(finished ? "finito" : "in corso") + " frame=" + std::to_string(frameNo) + " errori=" + std::to_string(errors) + " " + report; return s.c_str(); }
EMSCRIPTEN_KEEPALIVE void web_pointer(float, float, int) {}
EMSCRIPTEN_KEEPALIVE void web_wheel(float) {}
EMSCRIPTEN_KEEPALIVE void web_audio_init(float) {}
EMSCRIPTEN_KEEPALIVE void web_audio(float*, int) {}
}

int main() {
  EmscriptenWebGLContextAttributes a;
  emscripten_webgl_init_context_attributes(&a);
  a.majorVersion = 2; a.antialias = false; a.alpha = false; a.preserveDrawingBuffer = true;
  emscripten_webgl_make_context_current(emscripten_webgl_create_context("#canvas", &a));
  emscripten_set_canvas_element_size("#canvas", EW * 2, EH);
  headPose.orientation.w = 1;
  audioInit(48000);
  game.init(nullptr);
  if (!rendererInit(game.ico)) { std::printf("RENDERER ERROR: %s\n", rendererError()); return 1; }
  static int binding = 1;
  XrPlatform p;
  p.graphicsBinding = &binding;
  p.log = [](const char* s) { std::printf("  xr: %s\n", s); };
  std::puts(xrInit(p) ? "XRTEST avviato" : "XRTEST FALLITO: init");
  return 0;
}

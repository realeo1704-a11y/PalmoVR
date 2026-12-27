// PALMO - i pulsanti nel palmo sinistro e il meteo fatto con le mani.
#include "audio.h"
#include "font.h"
#include "game.h"
#include "game_util.h"

namespace {
constexpr float BTN_R = .0195f, STEP = .0515f;
inline float rayDist(const FrameInput& in, V3 c) { const V3 o = c - in.rayO; const float t = dot(o, in.rayD); return t < 0 ? 99.f : len(o - in.rayD * t); }
// Le pagine della guida: un gesto alla volta.
const char* const GUIDE[][2] = {
    {"DUE MANI SU UN MONDO", "ALLARGALE PER ENTRARE, SCHIACCIALO PER USCIRE"},
    {"PIZZICA E TIRA VIA", "UN PIZZICO DI BOSCO, DA POSARE ALTROVE"},
    {"PIZZICO NEL VUOTO", "NELLA GALASSIA NASCE UN MONDO: PI" U_GRAVE " TIENI, PI" U_GRAVE " CRESCE"},
    {"PIZZICO BREVE ACCANTO", "A UN MONDO: NASCE UNA LUNA"},
    {"BATTI LE MANI", "ARRIVA IL TEMPORALE"},
    {"GIRA UN DITO IN TONDO", "SOPRA UN MONDO: NASCE UN CICLONE CHE PORTA I SEMI"},
    {"SFREGA LE DITA", "SOPRA UN MONDO, COME COL SALE: NEVICA"},
    {"PUGNO NEL VUOTO", "GIRA IL POLSO: IL TEMPO CORRE O SI FERMA"},
    {"COPRI UN MONDO COL PALMO", "GLI FAI BUIO E IL BOSCO SI ACCENDE"},
    {"DUE MONDI, UNO PER MANO", "PREMILI PIANO: SI INCROCIANO"},
    {"DUE PUGNI NEL VUOTO", "STRINGILI: TUTTA LA GALASSIA IN UN PALMO"}};
constexpr int GUIDES = sizeof GUIDE / sizeof *GUIDE;
}  // namespace

const char* Game::buttonName(int id) const {
  switch (id) {
    case B_WORLD: return "MONDO"; case B_GALAXY: return "GALASSIA"; case B_UNIVERSE: return "UNIVERSO"; case B_ROOM: return wantRoom ? "COSMO" : "STANZA"; case B_DRAW: return "DISEGNA";
    case B_GAS: return gasOn ? "FINE" : "NEBULOSA"; case B_CENTER: return "CENTRA"; case B_GUIDE: return "GESTI"; case B_UNDO: return "ANNULLA"; case B_CLEAR: return clearT > 0 ? "SICURO?" : "PULISCI"; default: return "FINE";
  }
}

void Game::guide() { say(GUIDE[guidePage][0], GUIDE[guidePage][1], 9, 200 + guidePage); guidePage = (guidePage + 1) % GUIDES; }

void Game::press(int id) {
  audioEvent(SFX_WOOD, 900, .35f, pan(menuP)); audioEvent(SFX_CHIME, audioNote(6 + id), .16f, pan(menuP));
  switch (id) {
    case B_WORLD: {
      uint32_t to = body(homeId) ? homeId : 0; float best = -1; if (!to) for (const Body& b : bodies()) if (b.w && b.w->life > best) { best = b.w->life; to = b.id; }
      if (to) enterWorld(to, false); else say("NESSUN MONDO, ANCORA", "PIZZICA IL VUOTO E TIENI", 5, 81); break; }
    case B_GALAXY: if (level == WORLD) leaveWorld(); else if (level == UNIVERSE) enterGalaxy(cur); break;
    case B_UNIVERSE: if (level == GALAXY) { gals[cur].p = seatPos({0, -.15f, -.62f}); leaveGalaxy(); } break;
    case B_ROOM: wantRoom = !wantRoom; audioEvent(SFX_WHOOSH, 0, .8f, 0); break;
    case B_DRAW: drawing = true; if (constels.empty()) constels.push_back({}); if (teachOnce(L_DRAW)) say("DISEGNA NEL CIELO", in.flat ? "CLICCA E TRASCINA DA STELLA A STELLA" : "PIZZICA UN PUNTO LONTANO E TRASCINA", 7, 82); break;
    case B_GAS: gasOn = !gasOn; if (gasOn && teachOnce(L_GAS)) say("MUOVI IL GAS CON LE MANI", "STRINGILO IN UN PUGNO: NASCE UNA STELLA DI QUEL COLORE", 9, 83); break;
    case B_CENTER: recenter(); break;
    case B_GUIDE: guide(); break;
    case B_UNDO: if (!constels.empty()) { Constel& c = constels.back(); if (!c.links.empty()) { const std::pair<int, int> e = c.links.back(); c.links.pop_back(); for (int n = 0; n < 2 && !c.stars.empty(); n++) { const int k = (int)c.stars.size() - 1; bool used = k != e.first && k != e.second; for (auto& l : c.links) used |= l.first == k || l.second == k; if (!used) c.stars.pop_back(); } } else if (!c.stars.empty()) c.stars.pop_back(); } break;
    case B_CLEAR: if (clearT > 0) { constels.clear(); constels.push_back({}); clearT = 0; } else clearT = 3; break;
    case B_DONE: drawing = false; save(); break;
    default: break;
  }
  if (id != B_DRAW && id != B_UNDO && id != B_CLEAR && id != B_GUIDE && !in.flat) menuPin = std::min(menuPin, 1.f);
}

void Game::updateMenu(float dt) {
  const Hand& l = hand[0]; Hand& r = hand[1];
  menuPin = std::max(0.f, menuPin - dt); clearT = std::max(0.f, clearT - dt); pressT = std::max(0.f, pressT - dt);
  if (in.menu) menuPin = menuPin > 0 ? 0.f : 15.f;
  bool want = false;
  if (in.flat) want = introT < 0;
  else if (l.active && !(l.held && l.kind != K_NONE)) {  // il palmo sinistro che guarda negli occhi
    const V3 to = norm(head - l.palm); const float f = dot(l.palmN, to), v = dot(rot(headQ, {0, 0, -1}), -to);
    want = (f > (menuK > .5f ? .42f : .62f) && v > .55f) || menuPin > 0;
  } else want = menuPin > 0;
  if (introT >= 0) want = false;
  menuK += ((want ? 1.f : 0.f) - menuK) * damp(want ? 9.f : 12.f, dt); if (menuK < .01f) menuK = 0;
  btns.clear();
  if (menuK <= 0) { pressed = -1; return; }
  if (want && teachOnce(L_MENU) && !in.flat) for (int i = 0; i < 4; i++) audioEvent(SFX_CHIME, audioNote(5 + i * 2), .08f, pan(l.palm));

  int ids[6], n = 0; bool any = false; for (const Body& b : bodies()) any |= b.w != nullptr && !b.birth;
  if (drawing) for (int k : {B_DONE, B_UNDO, B_CLEAR}) ids[n++] = k;
  else if (level == WORLD) { for (int k : {B_GALAXY, B_DRAW, B_GUIDE, B_CENTER}) ids[n++] = k; }
  else if (level == GALAXY) { if (any) ids[n++] = B_WORLD; for (int k : {B_UNIVERSE, B_GAS, B_DRAW, B_GUIDE}) ids[n++] = k; }
  else for (int k : {B_GALAXY, B_DRAW, B_GUIDE, B_CENTER}) ids[n++] = k;
  if (in.canRoom && n < 6 && !drawing) ids[n++] = B_ROOM;

  const V3 at = in.flat ? V3{} : l.active ? l.palm + l.palmN * .035f + V3{0, .030f, 0} : head + rot(headQ, {-.08f, -.16f, -.42f});
  menuP = menuK < .25f || in.flat ? at : mix(menuP, at, damp(22, dt));
  const V3 f = norm(head - menuP), rt = norm(cross({0, 1, 0}, f)), up = cross(f, rt); const int cols = 3;
  for (int i = 0; i < n; i++) {
    V3 p;
    if (in.flat) p = head + rot(headQ, {.190f, .150f - .056f * i, -.50f});
    else { const int row = i / cols, in1 = std::min(cols, n - row * cols); p = menuP + rt * (((i % cols) - (in1 - 1) * .5f) * STEP) + up * ((.5f - row) * STEP * 1.12f + .012f); }
    btns.push_back({ids[i], p, 0});
  }
  // Si preme col polpastrello dell'altra mano (o pizzicandoci sopra).
  int under = -1; float best = 9;
  for (int i = 0; i < n; i++) {
    float d = 9;
    if (in.flat) d = rayDist(in, btns[i].p); else if (r.active) d = std::min(len(r.j[J_INDEX + 4] - btns[i].p), r.grab > .7f && !r.held ? len(r.p - btns[i].p) - .010f : 9.f);
    btns[i].near = 1 - sat((d - .014f) / .045f); if (d < best) { best = d; under = i; }
  }
  if (in.flat) {
    if (best < BTN_R * 1.15f) { pressT = .05f; if (in.press && pressed < 0) { pressed = btns[under].id; press(pressed); } }
    if (!in.press) pressed = -1;
  } else {
    if (best < .060f && !(r.held && r.kind != K_NONE)) pressT = std::max(pressT, .08f);  // vicino ai pulsanti la mano non afferra altro
    if (pressed >= 0 && best > .034f) pressed = -1;
    if (menuK > .8f && pressed < 0 && best < .0165f) { pressed = btns[under].id; r.buzz(.8f, .04f); hand[0].buzz(.3f, .03f); press(pressed); }
  }
}

// ================================================================ meteo con le mani

void Game::updateGestures(float dt) {
  if (level == UNIVERSE || introT >= 0 || drawing || gasOn) return;
  // --- buio: un palmo aperto accostato al mondo ---
  auto shade = [&](World& w, V3 C, float r) {
    for (int s = 0; s < 2; s++) {
      const Hand& h = hand[s]; float k = 0;
      if (h.active && !in.flat && !(h.held && h.kind != K_NONE) && h.grab < .6f) { const V3 o = h.palm - C; const float d = len(o) - r; k = smooth(.115f, .050f, d) * smooth(.15f, .55f, dot(h.palmN, norm(-o))); if (k > .05f) w.covN[s] = norm(o); }
      w.cov[s] += (k - w.cov[s]) * damp(5, dt); if (w.cov[s] < .004f) w.cov[s] = 0;
      if (w.cov[s] > .7f && w.life > .25f && teachOnce(L_NIGHT)) { say("DI NOTTE IL BOSCO SI ACCENDE", "", 5, 84); audioEvent(SFX_HUM, 293, .12f, pan(C)); }
    }
  };
  if (level == WORLD) shade(*home, planetPos, R()); else for (Body& b : bodies()) if (b.w && !b.birth) shade(*b.w, b.p, b.r);

  // --- temporale: le mani battono ---
  const Hand &a = hand[0], &b = hand[1]; clapT = std::max(0.f, clapT - dt);
  if (a.active && b.active && !in.flat && !(a.held && a.kind != K_NONE) && !(b.held && b.kind != K_NONE)) {
    const float d = len(a.palm - b.palm), v = dot(a.v - b.v, norm(b.palm - a.palm)), lim = a.joints || b.joints ? .095f : .175f;
    if (d < lim && clapD >= lim && v > .55f && clapT <= 0 && menuK < .5f) {
      clapT = 1.2f; const V3 m = mix(a.palm, b.palm, .5f); WRef r = worldNear(m, level == WORLD ? 9 : .30f);
      if (!r.w && level == GALAXY) { float best = .5f; for (Body& k : bodies()) if (k.w && !k.birth) { const float q = angleBetween(k.p - head, rot(headQ, {0, 0, -1})); if (q < best) { best = q; r = refOf(k); } } }
      if (r.w) { doStorm(r); hand[0].buzz(1, .15f); hand[1].buzz(1, .15f); }
    }
    clapD = d;
  } else clapD = 9;

  for (int s = 0; s < 2; s++) {
    Hand& h = hand[s]; if (!h.active || (s == 0 && in.flat)) continue;
    const bool busy = h.held && h.kind != K_NONE && h.kind != K_DUST; h.shakeT += dt; h.cirT = std::max(0.f, h.cirT - dt);
    const V3 tip = in.flat ? h.p : h.j[J_INDEX + 4]; WRef r;
    if (in.flat) { if (level == WORLD && rayDist(in, planetPos) < R() * 1.35f && !in.press) r = homeRef(); else if (level == GALAXY && !in.press) for (Body& k : bodies()) if (k.w && !k.birth && rayDist(in, k.p) < k.r + .05f) r = refOf(k); }
    else r = worldNear(tip, level == WORLD ? .17f : .13f);
    const V3 v = dt > 0 ? (tip - h.cirP) * (1 / dt) : V3{}; h.cirP = tip;
    if (!r.w || busy) { h.cirA *= std::exp(-dt * 5); h.shakes = 0; h.cirC = v; continue; }
    const V3 n = in.flat ? norm(head - r.C) : norm(tip - r.C); const float sp = len(v);
    // --- ciclone: la direzione del dito gira sempre dalla stessa parte ---
    if (sp > .10f && sp < 3 && len(h.cirC) > .05f) {
      const V3 p = flatten(h.cirC, n), q = flatten(v, n); if (len(p) > 1e-3f && len(q) > 1e-3f) h.cirA += clampf(std::atan2(dot(cross(p, q), n), dot(p, q)), -.8f, .8f);
    }
    h.cirA *= std::exp(-dt * (sp > .10f ? .55f : 3.f)); if (sp > .05f) h.cirC = mix(h.cirC, v, damp(24, dt));
    if (std::fabs(h.cirA) > 2 * PI * 1.55f && h.cirT <= 0) { h.cirA = 0; h.cirT = 2; h.shakes = 0; doCyclone(r, n); h.buzz(.7f, .2f); continue; }
    // --- neve: dita che si sfregano o mano che scuote, avanti e indietro in fretta ---
    V3 q = v; float lim = .16f;
    if (h.joints) { const V3 g = h.j[J_THUMB + 3] - h.j[J_INDEX + 4]; const V3 dg = dt > 0 ? (g - h.start) * (1 / dt) : V3{}; if (!h.held || h.kind == K_NONE) h.start = g; if (sp < .16f) { q = dg; lim = .055f; } }
    if (len(q) > lim && len(q) < 1.8f) {
      const V3 u = norm(q); if (dot(u, h.offP) < -.35f || h.shakes == 0) { h.shakes = h.shakeT < .30f ? h.shakes + 1 : 1; h.shakeT = 0; if (h.shakes > 1) h.cirA *= .5f; h.offP = u; }
      if (h.shakes >= 7) { h.shakes = 0; doSnow(r); h.buzz(.4f, .15f); }
    } else if (h.shakeT > .35f) h.shakes = 0;
  }
}

// ================================================================ disegno

void Game::icon(int id, V3 c, V3 rt, V3 up, float s, V3 col, float al) {
  const float w = s * .085f; auto P = [&](float x, float y) { return c + rt * (x * s) + up * (y * s); };
  auto L = [&](float x0, float y0, float x1, float y1) { line(P(x0, y0), P(x1, y1), w, col, al); };
  auto arc = [&](float x, float y, float r0, float r1, float a0, float a1, int n) { V3 p = P(x + r0 * std::cos(a0), y + r0 * std::sin(a0)); for (int i = 1; i <= n; i++) { const float k = (float)i / n, a = a0 + (a1 - a0) * k, r = r0 + (r1 - r0) * k; const V3 q = P(x + r * std::cos(a), y + r * std::sin(a)); line(p, q, w, col, al); p = q; } };
  switch (id) {
    case B_WORLD: arc(0, 0, .5f, .5f, 0, 2 * PI, 14); arc(0, -.62f, .62f, .62f, 1.05f, 2.09f, 5); arc(0, .62f, .62f, .62f, 4.19f, 5.24f, 5); break;
    case B_GALAXY: arc(0, 0, .06f, .58f, 0, 4.4f, 12); arc(0, 0, .06f, .58f, PI, PI + 4.4f, 12); break;
    case B_UNIVERSE: arc(-.30f, .22f, .05f, .24f, 0, 5, 8); arc(.30f, .26f, .05f, .22f, 1, 6, 8); arc(.02f, -.30f, .05f, .27f, 2, 7, 8); break;
    case B_ROOM: if (wantRoom) { for (int i = 0; i < 4; i++) { const float a = i * PI / 4; L(-.5f * std::cos(a), -.5f * std::sin(a), .5f * std::cos(a), .5f * std::sin(a)); } } else { L(-.45f, -.45f, .45f, -.45f); L(-.45f, -.45f, -.45f, .10f); L(.45f, -.45f, .45f, .10f); L(-.60f, .05f, 0, .55f); L(0, .55f, .60f, .05f); } break;
    case B_DRAW: L(-.50f, -.30f, -.20f, .35f); L(-.20f, .35f, .18f, -.05f); L(.18f, -.05f, .52f, .40f); for (auto& q : {std::make_pair(-.50f, -.30f), std::make_pair(-.20f, .35f), std::make_pair(.18f, -.05f), std::make_pair(.52f, .40f)}) point(P(q.first, q.second), s * .24f, col, al); break;
    case B_GAS: arc(-.18f, .05f, .30f, .30f, .6f, 5.2f, 10); arc(.22f, .10f, .26f, .26f, -2.2f, 2.6f, 10); arc(.02f, -.24f, .20f, .20f, 2.8f, 6.8f, 8); break;
    case B_CENTER: L(-.5f, 0, -.16f, 0); L(.5f, 0, .16f, 0); L(0, .5f, 0, .16f); L(0, -.5f, 0, -.16f); arc(0, 0, .30f, .30f, 0, 2 * PI, 12); break;
    case B_GUIDE: arc(0, .22f, .24f, .24f, 2.7f, -1.2f, 9); L(.09f, .0f, 0, -.14f); point(P(0, -.40f), s * .26f, col, al); break;
    case B_UNDO: arc(.05f, -.05f, .38f, .38f, -1.8f, 2.4f, 10); L(-.23f, .20f, -.50f, .16f); L(-.23f, .20f, -.18f, .48f); break;
    case B_CLEAR: L(-.36f, -.36f, .36f, .36f); L(-.36f, .36f, .36f, -.36f); break;
    default: L(-.42f, .02f, -.12f, -.32f); L(-.12f, -.32f, .46f, .36f); break;
  }
}

void Game::drawMenu() {
  if (menuK <= .02f) return;
  for (const Btn& b : btns) {
    const V3 f = norm(head - b.p), rt = norm(cross({0, 1, 0}, f)), up = cross(f, rt); const bool on = pressed == b.id, act = (b.id == B_GAS && gasOn);
    const float k = menuK * (1 + .16f * b.near - (on ? .14f : 0)), r = BTN_R * k; const V3 c = on || act ? STAR : mix(ICE, WARM, b.near);
    ring(b.p, f, r, .0013f, c, .95f * menuK, 30); ring(b.p, f, r * .88f, .0007f, {1, 1, 1}, .30f * menuK, 30); point(b.p - f * .004f, r * 1.7f, c, (.10f + .30f * b.near + (on ? .5f : 0)) * menuK);
    icon(b.id, b.p + up * (r * .12f), rt, up, r * .98f, mix(c, {1, 1, 1}, .5f), menuK); label(buttonName(b.id), b.p - up * (r * 1.36f), .0062f * k, mix(c, {1, 1, 1}, .4f), .95f * menuK);
  }
}

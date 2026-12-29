// PALMO - le novita' della 0.1.5 nella galassia, e tutto cio' che ognuno puo' scegliere per se': musica, cielo, mani, nomi, scoperte.
#include "audio.h"
#include "font.h"
#include "game.h"
#include "game_util.h"

const V3 INK[6] = {{.55f, .80f, 1.f}, {1.f, .80f, .36f}, {1.f, .45f, .66f}, {.45f, 1.f, .62f}, {.72f, .48f, 1.f}, {1.f, .42f, .28f}};
namespace {
const char* const MOOD[4] = {"NOTTE CALMA", "ALBA", "ABISSI", "DANZA"};
const char* const SKYN[5] = {"VIOLA", "SMERALDO", "ALBA", "ABISSO", "ORO"};
const V3 SKYC[5] = {{1, 1, 1}, {.30f, 1.15f, .80f}, {1.50f, .64f, .50f}, {.24f, .60f, 1.65f}, {1.45f, .92f, .24f}};
const char* const HANDN[7] = {"LUCE", "ORO", "MARE", "ROSA", "BOSCO", "STELLE", "FIORI"};
const V3 HANDC[7] = {{.55f, .80f, 1.f}, {1.f, .74f, .30f}, {.20f, .95f, .90f}, {1.f, .45f, .70f}, {.45f, 1.f, .50f}, {.80f, .70f, 1.f}, {.62f, 1.f, .72f}};
// Come si fa ogni scoperta: stesso ordine di enum Found.
const char* const HOW[FOUND_COUNT] = {
    "TOCCA IL MARE", "FAI ONDE VICINO A UNA BARCA", "UNO SCHIAFFO AL MARE", "DUE COLPETTI SULL'ACQUA", "CORRI COL DITO SULL'ACQUA", "DITO FERMO SU UNA PIANURA", "SFIORA UN LAGO", "GUARDA IL MARE DI NOTTE", "DITO NEL MARE DI NOTTE", "CERCA UNA CASCATA AL SOLE",
    "FAI CRESCERE UN BOSCO SULL'ACQUA", "SCALDA UN MONDO", "SCALDA UN MONDO", "CERCA UN CAMPO GIALLO", "CERCA UN CAMPO VIOLA", "DISEGNA UN CERCHIO SUL BOSCO", "MANO VELOCE SUI FIORI", "ASPETTA ACCANTO A UN TUO ALBERO", "PORTA UN DITO NEI PRATI", "DITO FERMO, SOSPESO SUL MONDO",
    "MUOVI UN PIZZICO DI BOSCO SUL MONDO", "DUE COLPETTI SULLA TERRA", "DUE PALMI ATTORNO AL MONDO", "PALMO FERMO SUL GHIACCIO", "PALMO FERMO SUL DESERTO", "GUARDA I POLI DI NOTTE", "GUARDA LE VALLI ALL'ALBA", "FAI PIOVERE COL SOLE", "AVVICINA IL VISO",
    "PRENDI UN MONDO DELLA GALASSIA", "AVVICINA LA MANO A UN MONDO", "PREMI PARATA", "DUE PUGNI: GIRA LA GALASSIA", "POSA UN BOSCO SU UNA LUNA", "TOCCA UNA STELLA", "PREMI MONDI", "PREMI NOME",
    "DISEGNA: PREMI COLORE", "DISEGNA: PREMI SPECCHIO", "TOCCA UNA TUA COSTELLAZIONE", "DISEGNA: SPOSTA UNA STELLA COL PUGNO", "PREMI MUSICA", "PREMI CIELO", "PREMI MANI", "PREMI STELLATA", "PREMI MANCINO", "PREMI SCOPERTE", "PREMI TOGLI", "PREMI VOLUME", "PREMI SCRITTE"};
inline int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
inline float raySphere(const FrameInput& in, V3 c) { const V3 o = c - in.rayO; const float t = dot(o, in.rayD); return t < 0 ? 99.f : len(o - in.rayD * t); }
}  // namespace

const char* Game::howTo(int f) { return HOW[f]; }
int Game::foundCount() const { int n = 0; for (int i = 0; i < FOUND_COUNT; i++) n += (int)(found >> i & 1); return n; }

// ================================================================ scelte

void Game::applyChoices() {
  mood = clampi(mood, 0, 3); skyPick = clampi(skyPick, 0, 4); handPick = clampi(handPick, 0, 6); volume = clampi(volume, 0, 3); penCol = clampi(penCol, 0, 5);
  audioMood(mood); static const float V[4] = {1.f, .55f, .25f, 0.f}; audioVolume(V[volume]);
}

void Game::choose(int id) {
  switch (id) {
    case B_MUSIC: mood = (mood + 1) % 4; applyChoices(); say((std::string("MUSICA: ") + MOOD[mood]).c_str(), "", 3, 401); mark(F_MUSIC, true); break;
    case B_VOLUME: volume = (volume + 1) % 4; applyChoices(); { static const char* const N[4] = {"VOLUME PIENO", "VOLUME MEDIO", "VOLUME BASSO", "SILENZIO"}; say(N[volume], "", 3, 402); } mark(F_VOLUME, true); break;
    case B_SKY: skyPick = (skyPick + 1) % 5; say((std::string("CIELO: ") + SKYN[skyPick]).c_str(), "", 3, 404); mark(F_SKY, true); break;
    case B_HANDS: handPick = (handPick + 1) % 7; say((std::string("MANI: ") + HANDN[handPick]).c_str(), "", 3, 405); mark(F_HANDS, true); break;
    case B_LEFTY: lefty = !lefty; sprout = 0; menuPin = 15; say(lefty ? "MANCINO" : "DESTRO", lefty ? "PULSANTI NEL PALMO DESTRO, ALBERO NEL SINISTRO" : "PULSANTI NEL PALMO SINISTRO, ALBERO NEL DESTRO", 5, 406); mark(F_LEFTY, true); break;
    case B_CALM: calm = !calm; mark(F_CALM, true); say(calm ? "SCRITTE SPENTE" : "SCRITTE ACCESE", "", 2.5f, 407); break;
    case B_SCORE: {
      mark(F_SCORE, true); scoreT = 9; const int n = foundCount(); int next = -1; for (int k = 0; k < FOUND_COUNT; k++) { const int i = (scoreAt + k) % FOUND_COUNT; if (!(found >> i & 1)) { next = i; scoreAt = i + 1; break; } }
      say(("SCOPERTE: " + std::to_string(n) + " SU " + std::to_string((int)FOUND_COUNT)).c_str(), next < 0 ? "LE HAI TROVATE TUTTE!" : HOW[next], 8, 408); break; }
    case B_NAME: {
      if (level == WORLD && home) { home->nameSeed = rng.next() | 1u; home->name = worldName(home->nameSeed); say(home->name.c_str(), "ORA SI CHIAMA COSI'", 4, 409); }
      else { Galaxy& g = gals[(size_t)cur]; g.name = worldName(rng.next() | 1u); say(g.name.c_str(), "NOME NUOVO PER LA GALASSIA", 4, 409); }
      mark(F_NAME, true); break; }
    case B_TAKEBACK: takeBack(); break;
    case B_PARADE: if (level != GALAXY) break; parade = parade > 0 ? .01f : 11.f; if (parade > 1) { audioEvent(SFX_WHOOSH, 0, .6f, 0); for (int i = 0; i < 6; i++) audioEvent(SFX_PLUCK, audioNote(5 + i), .12f, -.6f + .24f * i); mark(F_PARADE, true); } break;
    case B_PWORLDS: palmWorlds = !palmWorlds; if (palmWorlds) mark(F_PALMWORLDS, true); menuPin = std::max(menuPin, 6.f); break;
    case B_COLOR: penCol = (penCol + 1) % 6; mark(F_INKCOL, true); break;
    case B_MIRROR: mirror = !mirror; say(mirror ? "SPECCHIO ACCESO" : "SPECCHIO SPENTO", mirror ? "OGNI TRATTO NASCE ANCHE DALL'ALTRA PARTE" : "", 3, 410); mark(F_MIRROR, true); break;
    default: break;
  }
}

// ================================================================ mondi nel palmo

void Game::visitWorld(uint32_t id) {
  Body* b = body(id); if (!b || !b->w || (level == WORLD && id == homeId)) return;
  if (level == WORLD) leaveWorld(); else if (level == UNIVERSE) enterGalaxy(cur);
  enterWorld(id, false); palmWorlds = false; menuPin = 0; for (Hand& h : hand) h.buzz(.8f, .1f);
}
std::vector<uint32_t> Game::palmList() const {
  std::vector<std::pair<float, uint32_t>> v; for (const Body& b : bodies()) if (b.w && !b.birth && !b.gone && !(level == WORLD && b.id == homeId)) v.push_back({-b.w->life, b.id});
  std::sort(v.begin(), v.end()); std::vector<uint32_t> r; for (size_t i = 0; i < v.size() && i < 8; i++) r.push_back(v[i].second); return r;
}

// ================================================================ galassia

// Che temperatura avrebbe un mondo in quel punto, e quale stella lo scalda.
float Game::tempAt(V3 p, const Body** by, float* lum) const {
  float best = 0, l1 = 1, d1 = .50f; const Body* s1 = nullptr;
  for (const Body& s : bodies()) if (s.type == B_STAR || s.type == B_HOLE || s.type == B_PULSAR) { const float L = s.type == B_STAR ? (1.35f + .5f * (s.col.z - s.col.x)) * (s.r / .052f) * (1 + .08f * s.food) : .45f, d = len(s.p - p), f = L / (d * d); if (f > best) { best = f; l1 = L; d1 = d; s1 = &s; } }
  if (by) *by = s1; if (lum) *lum = l1; return best > 0 ? heat(.50f * std::sqrt(std::max(.1f, l1)), d1) : -1.3f;
}

void Game::turnGalaxy(float a) {
  const Q q = axisAngle({0, 1, 0}, a); auto turn = [&](V3& p) { p = galC + rot(q, p - galC); };
  for (Body& b : bodies()) { turn(b.p); b.v = rot(q, b.v); b.trail.clear(); } for (Seed& s : seeds) { turn(s.p); s.v = rot(q, s.v); }
  const Q l = conj(frame) * q * frame; for (V3& s : ink().stars) s = rot(l, s);
}

void Game::updateChoices(float dt) {
  scoreT = std::max(0.f, scoreT - dt); parade = std::max(0.f, parade - dt); for (float& f : songGlow) f = std::max(0.f, f - dt * 1.1f);
  draw.skyTint = mix(draw.skyTint, SKYC[skyPick], damp(2.5f, dt)); draw.skyK += ((skyPick ? .85f : 0.f) - draw.skyK) * damp(2.5f, dt);
  if (handPick == 5) for (const Hand& h : hand) if (h.active && !in.flat && len(h.v) > .12f && rng.f() < dt * 70) { const int k = rng.i(5); static const int T[5] = {J_THUMB + 3, J_INDEX + 4, J_MIDDLE + 4, J_RING + 4, J_LITTLE + 4}; spark(h.j[T[k]], h.v * .08f + rng.dir() * .02f, mix(STAR, VIOLET, rng.f()), 1.1f, .0045f); }
  if (level != GALAXY) { parade = 0; songLive = false; return; }
  // --- la parata: tutti i mondi in fila, davanti a chi guarda ---
  if (parade > 0) {
    std::vector<Body*> v; for (Body& b : bodies()) if (b.w && !b.birth) v.push_back(&b); std::sort(v.begin(), v.end(), [](const Body* a, const Body* b) { return a->id < b->id; });
    const int n = (int)v.size(), row = std::min(n, 7); for (int i = 0; i < n; i++) { const int y = i / row, m = std::min(row, n - y * row); const float x = (i % row - (m - 1) * .5f) * .135f; const V3 to = seatPos({x, -.02f - .17f * y + .012f * std::sin(time * 1.3f + i), -.66f + .10f * std::fabs(x)}); bool held = false; for (const Hand& h : hand) held |= h.held && h.body == v[(size_t)i]->id; if (held) continue; Body& b = *v[(size_t)i]; b.p = mix(b.p, to, damp(4.5f, dt)); b.v = {}; b.trail.clear(); }
    if (parade <= dt * 1.5f) { parade = 0; for (Body* b : v) b->orbA = 1.7f; audioEvent(SFX_WHOOSH, 0, .4f, 0); }  // ognuno torna alla sua orbita
  }
  // --- lune verdi ---
  for (Body& b : bodies()) if (b.type == B_MOON && b.food > 0) b.food = std::min(1.f, b.food + dt * timeK / 7);
  // --- una stella sfiorata fa una fiammata ---
  for (Body& b : bodies()) {
    if (b.type != B_STAR || b.cool > 0 || drawing || gasOn) continue; bool hit = false; int by = 0;
    for (int s = 0; s < 2; s++) { const Hand& h = hand[s]; if (!h.active || h.held) continue; if (in.flat ? raySphere(in, b.p) < b.r && in.press : len(h.j[J_INDEX + 4] - b.p) < b.r + .014f) { hit = true; by = s; } }
    if (!hit) continue; b.cool = 2.6f; flareT = 1.8f; flareAt = b.id; hand[by].buzz(.9f, .15f); boom(b.p, b.col, 110, .8f, 1.6f, .010f); audioEvent(SFX_BOOM, 70, .35f, pan(b.p)); for (int i = 0; i < 5; i++) audioEvent(SFX_CHIME, audioNote(3 + i * 2), .13f, pan(b.p)); for (Body& o : bodies()) if (o.w && !o.birth) sing(o); mark(F_FLARE);
  }
  flareT = std::max(0.f, flareT - dt);
  // --- una costellazione toccata suona: la luce corre lungo i tratti ---
  Constel& c = ink(); songGlow.resize(c.stars.size(), 0.f);
  if (songLive) {
    songT += dt; bool more = false; for (size_t i = 0; i < songAt.size() && i < c.stars.size(); i++) if (songAt[i] >= 0) { if (songT >= songAt[i]) { songAt[i] = -1; songGlow[i] = 1; const V3 p = inkPos(c.stars[i]); const int n = (int)clampf(6 + c.stars[i].y * 22, 0, 16); audioEvent(i & 1 ? SFX_PLUCK : SFX_CHIME, audioNote(n), i & 1 ? .22f : .15f, pan(p)); } else more = true; }
    if (!more) songLive = false;
  } else if (!drawing && !gasOn && !c.stars.empty() && !c.links.empty()) {
    songWait = std::max(0.f, songWait - dt); int from = -1, by = 0; float best = .022f;
    for (int s = 0; s < 2 && songWait <= 0; s++) { const Hand& h = hand[s]; if (!h.active || h.held || pressT > 0) continue; for (size_t i = 0; i < c.stars.size(); i++) { const V3 p = inkPos(c.stars[i]); const float d = in.flat ? (in.press ? raySphere(in, p) : 9.f) : len(h.j[J_INDEX + 4] - p); if (d < best) { best = d; from = (int)i; by = s; } } }
    if (from >= 0) {  // distanza lungo i tratti: ogni stella si accende quando la luce ci arriva
      const size_t n = c.stars.size(); std::vector<float> at(n, 1e9f); at[(size_t)from] = 0; for (size_t k = 0; k < n; k++) { bool ch = false; for (const auto& l : c.links) { const float d = len(c.stars[(size_t)l.first] - c.stars[(size_t)l.second]) / .42f; float &a = at[(size_t)l.first], &b = at[(size_t)l.second]; if (a + d < b - 1e-5f) { b = a + d; ch = true; } if (b + d < a - 1e-5f) { a = b + d; ch = true; } } if (!ch) break; }
      songAt = at; for (float& a : songAt) if (a > 1e8f) a = -1; songT = 0; songLive = true; songWait = 1.2f; hand[by].buzz(.5f, .05f); mark(F_INKSONG);
    }
  }
}

// ================================================================ disegno

void Game::drawGreenMoon(V3 p, float r, float g, V3 col) {  // un boschetto grande come un'unghia
  const float k = smooth(0, 1, g); draw.world[M_PUFF].push_back(makeInst(p, {r * 1.02f, 0, 0}, {0, r * 1.02f, 0}, {0, 0, r * 1.02f}, mix(V3{.80f, .80f, .88f}, col, k * .85f), 0, .1f));
  for (int i = 0; i < 11; i++) { const float y = 1 - (i + .5f) / 11 * 2, q = std::sqrt(1 - y * y), a = i * 2.4f + time * .12f; const V3 n{std::cos(a) * q, y, std::sin(a) * q}, x = perp(n), z = cross(x, n); const float s = r * .85f * k * (.7f + .3f * (i % 3) / 2.f); if (s < r * .05f) continue; draw.world[i % 3 ? M_CONIFER : M_ROUND].push_back(makeInst(p + n * (r * .93f), x * s, n * s, z * s, col * 1.15f)); }
}

void Game::drawChoices() {
  const GalView v = galView(); const float k = smooth(0, 1, gal) * (1 - smooth(0, .9f, uni));
  if (level == GALAXY && k > .05f) {
    // Portando un mondo si vedono le fasce di clima attorno alla stella
    for (const Hand& h : hand) if (h.active && h.held && h.kind == K_BODY && !twoBody) for (const Body& b : bodies()) if (b.id == h.body && b.w) {
      const Body* s = nullptr; float lum = 1; const float t = tempAt(b.p, &s, &lum); if (!s) continue; const V3 up = rot(frame, norm({.10f, 1, .28f})), S = v.at(s->p); const float base = .50f * std::sqrt(std::max(.1f, lum));
      static const float T[5] = {.92f, .52f, .22f, -.20f, -.52f}; static const V3 C[6] = {{1.f, .22f, .10f}, {1.f, .62f, .20f}, {.75f, .95f, .25f}, {.25f, 1.f, .45f}, {.35f, .80f, 1.f}, {.60f, .75f, 1.f}}; static const char* const N[6] = {"LAVA", "DESERTO", "GIUNGLA", "TEMPERATO", "TAIGA", "GELO"}; float in0 = s->r * 1.2f;
      for (int i = 0; i < 6; i++) { const float o = i < 5 ? base / std::pow(2.f, T[i] / .92f) : in0 + .13f, m = (in0 + o) * .5f; if (o <= in0) continue; const bool here = std::string(climateName(t)) == N[i]; for (int q = 0; q < 3; q++) ring(S, up, mixf(in0, o, (q + .5f) / 3) * v.z, here ? .0030f : .0016f, C[i], (here ? .80f : .34f) * k, 72); const V3 f = norm(flatten(head - S, up)), side = cross(up, f); label(N[i], S + (f * .80f + side * .60f) * (m * v.z) + V3{0, .008f, 0}, here ? .022f : .015f, C[i], (here ? 1.f : .8f) * k); in0 = o; }
      mark(F_BANDS, true);
    }
    // Fiammata: archi di fuoco attorno alla stella
    if (flareT > 0) for (const Body& b : bodies()) if (b.id == flareAt) { const float g = std::sin(PI * sat(1 - flareT / 1.8f)); const V3 S = v.at(b.p); for (int i = 0; i < 9; i++) { const V3 n = norm(V3{std::sin(i * 2.4f + b.r * 99), std::cos(i * 1.7f), std::sin(i * 3.1f)}), t = perp(n); V3 q = S; for (int j = 0; j <= 10; j++) { const float a = PI * j / 10; const V3 e = S + (n * (b.r * (.92f + 1.5f * g * std::sin(a) * (.6f + .4f * (i % 3)))) + t * (std::cos(a) * b.r * .55f)); if (j) line(q, e, .0030f * g + .0008f, mix(b.col, EMBER, .4f), .85f * g); q = e; } } point(S, b.r * (6 + 6 * g), b.col, .55f * g); }
  }
  if (scoreT > 0) {  // le scoperte sono un piccolo cielo: una stella accesa per ognuna
    const float a = std::min(sat(scoreT), sat((9 - scoreT) * 2)); const V3 c = head + rot(frame, {0, .02f, -.80f}), n = norm(head - c), rt = norm(cross({0, 1, 0}, n)), up = cross(n, rt); V3 q0{}; bool prev = false;
    for (int i = 0; i < FOUND_COUNT; i++) { const float an = i * 2 * PI / FOUND_COUNT * 1.0f - PI * .5f, rd = .20f + .030f * std::sin(i * 2.4f); const V3 p = c + rt * (std::cos(an) * rd * 1.35f) + up * (std::sin(an) * rd * .72f - .03f); const bool on = found >> i & 1; point(p, on ? .015f : .007f, on ? STAR : ICE, a * (on ? .75f + .25f * std::sin(time * 3 + i) : .35f)); if (on && prev) line(q0, p, .0010f, ICE, .30f * a); prev = on; q0 = p; }
  }
  if (handPick == 6) for (const Hand& h : hand) if (h.active && !in.flat) { static const int T[5] = {J_THUMB + 3, J_INDEX + 4, J_MIDDLE + 4, J_RING + 4, J_LITTLE + 4}; for (int i = 0; i < 5; i++) { const V3 p = h.j[T[i]], y = norm(p - h.j[T[i] - 1]), x = perp(y), z = cross(x, y); prop(M_FLOWER, p, x * .013f, y * .011f, z * .013f, hue(.86f + i * .13f) * .7f + V3{.35f, .30f, .32f}); } }
}

V3 Game::handColor() const { return HANDC[handPick]; }

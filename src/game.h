// PALMO - simulazione e regole. Nessuna dipendenza da OpenGL, OpenXR o Android.
//
// Tre sistemi di coordinate:
//   mondo   : metri, quelli del visore
//   sistema : origine nel centro del pianeta, unita' = raggio del pianeta, assi del mondo
//   pianeta : come "sistema" ma ruotato insieme al pianeta (pq)
#pragma once
#include <string>
#include <vector>

#include "render.h"
#include "vmath.h"

constexpr int PLANET_SUB = 5;
constexpr int NV = 10 * (1 << (2 * PLANET_SUB)) + 2;  // 10242 celle
const V3 RING_POS{1.55f, -1.75f, .70f};               // anello stanza/cosmo, relativo al giocatore
constexpr float BASE_R = 0.15f;                       // raggio del pianeta a scala 1, in metri

// Ordine delle 26 articolazioni come in XR_EXT_hand_tracking.
enum Joint { J_PALM, J_WRIST, J_THUMB = 2, J_INDEX = 6, J_MIDDLE = 11, J_RING = 16, J_LITTLE = 21, J_COUNT = 26 };

struct HandInput {
  bool active = false;
  bool joints = false;   // true: hand tracking reale, j[] valido
  V3 pos; Q rot;         // posa grip (controller)
  V3 j[J_COUNT];
  float trigger = 0, squeeze = 0;
};

struct FrameInput {
  float dt = 0;
  V3 headPos; Q headRot;
  HandInput hand[2];
  bool toggleRoom = false;  // pulsante B/Y appena premuto
  bool canRoom = false;     // passthrough disponibile
  bool flat = false;        // modalita' schermo (browser / telefono)
  V3 rayO, rayD;            // raggio del puntatore in modalita' schermo
  bool press = false;
  float wheel = 0;
};

enum Kind { K_NONE, K_PLANET, K_SUN, K_MOON, K_CLOUD, K_METEOR, K_RING };

struct Hand {
  bool active = false, joints = false, held = false;
  V3 p, prev, v; Q q;
  V3 j[J_COUNT];
  float grab = 0;
  int kind = K_NONE, idx = 0;     // cosa sta tenendo
  int hover = K_NONE, hidx = 0;   // cosa potrebbe prendere
  V3 offP; Q offQ;
  float depth = .5f;
  float hapAmp = 0, hapDur = 0;   // richiesta di vibrazione, consumata dalla piattaforma
};

struct Cell { V3 n; float h = 0, m = 0, life = 0, sun = 0, scorch = 0, glow = 0; };
struct Site { V3 n; int cell; float r; uint8_t type; bool blossom, blocked; float thr, rot, size, g, v; V3 tint; };
struct House { V3 n; float r, rot, g, size; uint8_t type; V3 tint; };
struct Village { int cell; V3 n; int target; float timer; bool lighthouse; std::vector<House> houses; };
struct Cloud { V3 p; float water = 1, rain = 0, phase = 0; Q q; };
struct Meteor { int state = 0; V3 p, v; float t = 0, size = .12f; Q q; V3 axis; };  // 0 libera, 1 in caduta, 2 in mano, 3 lanciata via
struct Boat { V3 n, dir; float turn; V3 tint; };
struct Whale { bool on = false; V3 n, dir; float t = 0, wait = 0; bool splashed = false; };
struct Balloon { V3 n; V3 drift; float alt, t; V3 tint; };
struct Particle { V3 p, v; V3 c; float life, max, size; int kind; };  // 0 libera, 1 cade sul pianeta, 2 goccia di pioggia
struct Message { std::string text, sub; float t = 0, dur = 0; int id = 0; };

class Game {
 public:
  void init(const char* saveFile);  // nullptr = nessun salvataggio
  void update(const FrameInput& in);
  void save();
  void newWorld(uint32_t seed, int pal);

  DrawList draw;
  Hand hand[2];
  IcoMesh ico;

  // Stato leggibile dai test
  std::vector<Cell> cells;
  std::vector<Site> sites;
  std::vector<Village> villages;
  std::vector<Boat> boats;
  std::vector<Balloon> balloons;
  std::vector<Particle> parts;
  Cloud cloud[3];
  Meteor meteor[4];
  Whale whale[2];
  V3 planetPos, planetVel, planetAng, sunP, sunV, moonP;
  Q pq;
  float scale = 1, viewScale = 1;
  float lifeAvg = 0, watered = 0, time = 0, worldTime = 0;
  int trees = 0, caught = 0, impacts = 0, worlds = 0;
  bool complete = false, wantRoom = false;
  int rocketPhase = 0;
  float rocketT = 0;
  V3 rocketP, rocketV, rocketUp;
  Message msg;
  V3 toHead{0, 0, 1};  // dal pianeta verso gli occhi
  Q frame;             // orientamento (solo imbardata) del giocatore quando il gioco si e' messo davanti a lui

  float R() const { return BASE_R * viewScale; }
  V3 toWorld(V3 s) const { return planetPos + s * R(); }
  V3 toSys(V3 w) const { return (w - planetPos) * (1.f / R()); }
  V3 ringWorld() const { return toWorld(rot(frame, RING_POS)); }
  int nearest(V3 n, int start = 0) const;
  void say(const char* text, const char* sub, float dur, int id);
  void startBigBang();
  void recenter() { anchored = false; }  // riporta il pianeta davanti agli occhi
  void rainAt(V3 n, float amount, float radius);
  void impact(V3 n);

 private:
  std::vector<int> nb;  // 6 vicini per cella, -1 se assente
  std::vector<uint8_t> dyn;
  std::vector<float> geo;
  Rng rng{1};
  uint32_t seed = 1;
  int palId = 0;
  std::string path;
  float simAcc = 0, saveT = 0, villageT = 0, meteorT = 0, bangT = -1, bangCharge = 0, trauma = 0, plinkT = 0, fireT = 0, balloonT = 0, tutorialT = 0;
  int tutorial = 0, hintMeteor = 0, rocketVillage = -1, landCells = 1;
  unsigned milestones = 0;
  bool anchored = false;
  float twoDist = 0, twoScale = 1;
  V3 twoDir, twoMid, twoPos;
  Q twoQ;
  bool two = false;
  V3 head; Q headQ;
  std::vector<int> gallery;
  FrameInput in;

  float pan(V3 worldPos) const;
  void anchorTo(V3 headPos, Q headRot);
  void updateHands(float dt);
  void updateGrab(float dt);
  bool reach(const Hand& h, int kind, int idx, float& score) const;
  void simulate(float dt);
  void updateSky(float dt);
  void updateMeteors(float dt);
  void updateTrees(float dt);
  void updateVillages(float dt);
  void updateSeaAir(float dt);
  void updateRocket(float dt);
  void updateParticles(float dt);
  void updateStory(float dt);
  void spawn(V3 p, V3 v, V3 c, float life, float size, int kind);
  void burst(V3 p, V3 c, int n, float speed, float life, float size);
  bool once(unsigned bit) { if (milestones & (1u << bit)) return false; milestones |= 1u << bit; return true; }
  void buildDraw();
  void drawHand(const Hand& h);
  void drawText(const std::string& s, V3 center, V3 right, V3 up, float size, float reveal, float alpha, V3 col);
  void line(V3 a, V3 b, float w, V3 c, float al) { draw.lines.push_back({a, w, b, w, c.x, c.y, c.z, al}); }
  void point(V3 p, float s, V3 c, float al) { draw.pts.push_back({p, s, c.x, c.y, c.z, al}); }
  void ring(V3 c, V3 n, float r, float w, V3 col, float al, int seg = 28);
  bool load();
};

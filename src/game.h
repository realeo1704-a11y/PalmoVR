// PALMO - simulazione e regole. Nessuna dipendenza da OpenGL, OpenXR o Android.
//
// Tre sistemi di coordinate:
//   mondo   : metri, quelli del visore
//   sistema : origine nel centro del pianeta, unita' = raggio del pianeta, assi del mondo
//   pianeta : come "sistema" ma ruotato insieme al pianeta (pq)
#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "audio.h"
#include "render.h"
#include "vmath.h"

constexpr int PLANET_SUB = 5;
constexpr int NV = 10 * (1 << (2 * PLANET_SUB)) + 2;  // 10242 celle
constexpr int NM = 2562;                              // celle di un mondo piccolo: le prime dell'icosfera grande
constexpr float BASE_R = 0.15f;                       // raggio del pianeta a scala 1, in metri

// Ordine delle 26 articolazioni come in XR_EXT_hand_tracking.
enum Joint { J_PALM, J_WRIST, J_THUMB = 2, J_INDEX = 6, J_MIDDLE = 11, J_RING = 16, J_LITTLE = 21, J_COUNT = 26 };

struct HandInput {
  bool active = false;
  bool joints = false;   // true: hand tracking reale, j[] valido
  V3 pos; Q rot;         // posa grip (controller)
  V3 j[J_COUNT];
  float trigger = 0, squeeze = 0;
  bool sure = true;      // falso: forse e' una mano chiusa attorno a un controller, non un pugno nudo
};

struct FrameInput {
  float dt = 0;
  V3 headPos; Q headRot;
  HandInput hand[2];
  bool menu = false;        // un pulsante del controller appena premuto: mostra il menu
  bool canRoom = false;     // passthrough disponibile
  bool flat = false;        // modalita' schermo (browser / telefono)
  V3 rayO, rayD;            // raggio del puntatore in modalita' schermo
  bool press = false;
  float wheel = 0;
};

enum Kind { K_NONE, K_PLANET, K_SUN, K_MOON, K_CLOUD, K_METEOR,
            K_SPIN,    // dita posate su un mondo: lo fanno girare; tirando via si stacca un pizzico di bosco
            K_TUFT,    // il pizzico di bosco tra le dita
            K_BODY, K_DUST, K_TIME, K_VOID, K_GAS, K_PEN, K_GALAXY, K_NEWGAL,
            K_SAPLING, // l'albero cresciuto nel palmo, preso con l'altra mano
            K_INK,     // una stella disegnata, spostata col pugno
            KIND_COUNT };
// Si sale e si scende con lo stesso gesto: due mani che schiacciano o allargano.
enum Level { WORLD, GALAXY, UNIVERSE };
enum Button { B_WORLD, B_GALAXY, B_UNIVERSE, B_ROOM, B_DRAW, B_GAS, B_CENTER, B_GUIDE, B_UNDO, B_CLEAR, B_DONE,
              B_MORE, B_BACK, B_PWORLDS, B_PARADE, B_COLOR, B_MIRROR, B_MUSIC, B_VOLUME, B_SKY, B_HANDS, B_LEFTY, B_CALM, B_SCORE, B_NAME, B_TAKEBACK, BUTTON_COUNT };  // da 100 in su: i mondi mostrati nel palmo
// Le cinquanta novita' della 0.1.5. I posti sono nel salvataggio: non vanno spostati.
enum Found { F_RIPPLE, F_BOATS, F_SPLASH, F_WHALE, F_DOLPHIN, F_LAKE, F_LILY, F_JELLY, F_PLANKTON, F_FALLBOW, F_WILLOW, F_BAOBAB, F_BAMBOO, F_SUNFLOWER, F_LAVENDER, F_RING, F_PETALS, F_KIDS, F_DEER, F_PERCH,
             F_SPRINKLE, F_WAVE, F_HUG, F_THAW, F_SHADE, F_AURORA, F_MIST, F_RAINBOW, F_NEARSOUND, F_BANDS, F_CARD, F_PARADE, F_TURNGAL, F_MOONWOOD, F_FLARE, F_PALMWORLDS, F_NAME,
             F_INKCOL, F_MIRROR, F_INKSONG, F_INKMOVE, F_MUSIC, F_SKY, F_HANDS, F_STARROOM, F_LEFTY, F_SCORE, F_UNDO, F_VOLUME, F_CALM, FOUND_COUNT };

// Cio' che rende diverso un mondo da un altro, e che si mescola quando due mondi si uniscono.
struct Genes { int32_t pal = 0; float leaf = 0, sea = 0; int32_t flora = 0; float glow = .47f; int32_t ring = 0; };
struct MCell { float h = 0, m = 0, life = 0; };
struct MTree { int cell; float size, rot, thr, g; uint8_t type; };
struct VillageSeed { int32_t cell, target, light; };
struct River { std::vector<V3> p; bool done = false; };                       // dalla sorgente al mare, in coordinate pianeta
struct Print { std::vector<V3> p; float g = 0, hue = 0; };                    // l'impronta di una mano, fatta di fiori
struct Lake { V3 n; float r = .06f, h = .02f; };                              // un lago: centro, raggio, quota dell'acqua
struct Ring { std::vector<V3> p; float g = 0; };                              // un cerchio di funghi
struct Oasis { V3 n; float k = 0; };                                          // > 0 scaldata, < 0 rinfrescata
struct Plant { V3 n; int32_t type = 0; float rot = 0, size = 1, g = 0, hue = 0, kids = 0; };  // un albero cresciuto in un palmo
struct World {
  uint32_t seed = 1; Genes g; std::string name;
  float temp = 0, life = 0, giant = 0, age = 0; int giantCell = -1, giantType = 0;
  float tide = 0; V3 tideN{0, 1, 0}; float cov[2] = {0, 0}; V3 covN[2]; float seedT = 12, acc = 0;
  std::vector<MCell> c; std::vector<MTree> trees; std::vector<float> geo; std::vector<uint8_t> dyn;
  bool newGeo = true, newDyn = true; int slot = -1, sprouted = 0;
  // Memoria di quando ci si e' stati dentro
  std::vector<VillageSeed> vill; uint32_t milestones = 0; bool complete = false, met = false;
  // Cio' che ci hanno lasciato le mani
  std::vector<River> rivers; std::vector<Print> prints; std::vector<Plant> plants; std::vector<WaterV> rib; bool newRib = true;
  std::vector<Lake> lakes; std::vector<Ring> rings; std::vector<Oasis> oases; std::vector<uint8_t> order;
  float moonGreen = 0; V3 moonCol{.3f, .6f, .3f}; uint32_t nameSeed = 0;   // la luna piantata, il nome scelto
};
typedef std::shared_ptr<World> WorldP;
enum BodyType { B_PLANET, B_STAR, B_HOLE, B_PULSAR, B_DUST, B_MOON };
struct Body {
  uint32_t id = 0, parent = 0; int type = B_PLANET; V3 p, v, col{1.f, .70f, .30f}; Q q; float m = .01f, r = .02f;
  float t = 0, food = 0, cool = 0, ang = 0, show = 1, orbR = 0, orbA = 0; bool gone = false, birth = false; WorldP w; std::vector<V3> trail;
};
struct Vine { uint32_t a, b; float g; };
struct Seed { V3 p, v; uint32_t to; Genes g; float t; };
struct Constel { std::vector<V3> stars; std::vector<std::pair<int, int>> links; std::vector<uint8_t> scol, col;  // colori di stelle e tratti
  int starCol(size_t i) const { return i < scol.size() ? scol[i] % 6 : 0; } int linkCol(size_t i) const { return i < col.size() ? col[i] % 6 : 0; } };  // punti dentro la galassia: rispetto a galC e frame
struct Galaxy { uint32_t id = 0; std::string name; float hue = 0; std::vector<Body> bodies; std::vector<Vine> vines; Constel ink; V3 p, v; float spin = 0, show = 1; };
struct GalView { V3 c, piv; float z; V3 at(V3 p) const { return piv + (p - c) * z; } };  // la galassia come la si vede mentre si stringe
struct Gas { V3 p, v, c; float s, ph; };
struct Spark { V3 p, v, c; float life, max, size; int kind; };  // coordinate mondo: 0 frena, 1 cade, 2 va dritta
struct Popup { V3 p; std::string s; float t; V3 c; float size; };
struct Portal { V3 p, n, a, b; float r = .3f, open = 0, t = 0, life = 9, seed = 0; };
struct Btn { int id; V3 p; float near = 0; };
struct WRef { World* w = nullptr; V3 C; float R = 1; Q q; Body* b = nullptr; };  // un mondo qualunque; b nullo = quello in mano

struct Hand {
  bool active = false, joints = false, held = false;
  V3 p, prev, v; Q q;
  V3 j[J_COUNT];
  float grab = 0;
  int kind = K_NONE, idx = 0;     // cosa sta tenendo
  int hover = K_NONE, hidx = 0;   // cosa potrebbe prendere
  V3 offP; Q offQ;
  float depth = .5f;
  float lost = 0;                 // da quanto le telecamere non la vedono
  float hapAmp = 0, hapDur = 0;   // richiesta di vibrazione, consumata dalla piattaforma
  bool fist = false;              // mano nuda chiusa a pugno in questo istante
  bool whole = false;             // presa a mano piena (pugno, impugnatura) invece che con le dita
  V3 palm, palmN, fwd;            // centro del palmo, verso in cui guarda, direzione delle dita
  uint32_t body = 0;              // corpo della galassia che sta toccando (0 = il mondo in mano)
  V3 start; Q q0; float t = 0, far = 0; Genes g;
  void buzz(float a, float d) { if (a >= hapAmp) { hapAmp = a; hapDur = d; } }
};

struct Touch { bool on = false; V3 p, n; float alt = 9, speed = 0; int cell = 0; };  // un dito che sfiora il mondo in mano: punto (mondo), verso (pianeta), quota in metri
struct Bird { V3 p, v; float ph = 0, sit = 0; };
struct Ripple { V3 n; float t = 0, k = 1; };
struct Leap { V3 n, dir; float t = 0; };
struct Glow { V3 n; float t = 0, k = 1; };
struct Petal { V3 p, v, c; float t = 0, ph = 0; };
struct Deer { V3 n, dir; float turn = 0, ph = 0, run = 0; };
struct Field { V3 n; std::vector<V3> p; int type = 0; };
struct Tap { bool down = false; float t = 0, gap = 9, cool = 0; V3 n, last; };
struct Fish { V3 n, dir; float turn = 0, ph = 0; };
struct Cell { V3 n; float h = 0, m = 0, life = 0, sun = 0, scorch = 0, glow = 0; };
struct Site { V3 n; int cell; float r; uint8_t type, base; bool blossom, blocked; float thr, rot, size, g, v; V3 tint; };
struct House { V3 n; float r, rot, g, size; uint8_t type; V3 tint; };
struct Village { int cell; V3 n; int target; float timer; bool lighthouse; std::vector<House> houses; };
struct Cloud { V3 p; float water = 1, rain = 0, phase = 0; Q q; };
struct Meteor { int state = 0; V3 p, v; float t = 0, size = .12f; Q q; V3 axis; };  // 0 libera, 1 in caduta, 2 in mano, 3 lanciata via
struct Boat { V3 n, dir; float turn; V3 tint; float rock = 0; };
struct Whale { bool on = false; V3 n, dir; float t = 0, wait = 0; bool splashed = false; };
struct Balloon { V3 n; V3 drift; float alt, t; V3 tint; };
struct Particle { V3 p, v; V3 c; float life, max, size; int kind; };  // 0 libera, 1 cade sul pianeta, 2 goccia di pioggia
struct Message { std::string text, sub; float t = 0, dur = 0; int id = 0; };

class Game {
 public:
  void init(const char* saveFile);  // nullptr = nessun salvataggio
  void update(const FrameInput& in);
  void save();
  void newWorld(uint32_t seed, int pal);     // un mondo nuovo tra le mani (e nella galassia)
  WorldP makeWorld(uint32_t seed, Genes g, float life);
  void enterWorld(uint32_t bodyId, bool hands);  // il mondo piccolo diventa quello in mano
  void leaveWorld();                              // il mondo in mano torna nella sua orbita
  void enterGalaxy(int i);
  void leaveGalaxy();
  void press(int button);
  void sow(WRef r, V3 n, const Genes& g, float radius);
  uint32_t crossWorlds(uint32_t a, uint32_t b);         // due mondi diventano uno
  uint32_t addBody(Body b);
  Body* body(uint32_t id);
  WRef worldNear(V3 p, float within);               // il mondo piu' vicino a un punto della stanza
  void circularize(Body& b, float amount);
  void intro() { if (level == WORLD) introT = 0; }  // il mondo entra nella stanza da un portale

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
  bool complete = false, wantRoom = true;
  int rocketPhase = 0;
  float rocketT = 0;
  V3 rocketP, rocketV, rocketUp;
  Message msg;
  V3 toHead{0, 0, 1};  // dal pianeta verso gli occhi
  Q frame;             // orientamento (solo imbardata) del giocatore quando il gioco si e' messo davanti a lui


  int level = WORLD, tutorial = 0;
  float gal = 0, uni = 0, timeK = 1;   // dissolvenze tra i livelli; velocita' del tempo
  WorldP home;                          // il mondo in mano
  uint32_t homeId = 0;
  std::vector<Galaxy> gals; int cur = 0;
  std::vector<Body>& bodies() { return gals[(size_t)cur].bodies; }
  const std::vector<Body>& bodies() const { return gals[(size_t)cur].bodies; }
  std::vector<Seed> seeds;
  std::vector<Gas> gas;
  Constel& ink() { return gals[(size_t)cur].ink; }   // le costellazioni disegnate in questa galassia
  const Constel& ink() const { return gals[(size_t)cur].ink; }
  V3 inkPos(V3 q) const { return galC + rot(frame, q); }
  std::vector<Spark> sparks;
  std::vector<Popup> pops;
  std::vector<Portal> portals;
  std::vector<Btn> btns;
  float menuK = 0; bool drawing = false, gasOn = false;
  uint32_t learned = 0;
  int notes = 0;
  V3 galC, seat, calmPos;
  // nature.cpp: la natura che risponde
  Touch touch[2], rub[2]; V3 dipN[2]; float dipK[2] = {0, 0};   // mare aperto dalle dita
  std::vector<float> bloom;                             // fiori aperti da una carezza, per cella: 1 = appena, 0 = chiuso
  std::vector<Bird> birds, guests; std::vector<Fish> fish;  // guests: lo stormo che viaggia nella galassia
  float still[2] = {0, 0};                              // da quanto la mano e' ferma
  float sprout = 0, closeK = 0, shellK = 0;             // albero nel palmo destro; viso vicino; mondo all'orecchio
  V3 saplingTop() const;
  // wonders.cpp e choices.cpp: le novita' della 0.1.5
  uint64_t found = 0; int foundCount() const; bool mark(int f, bool quiet = false); static const char* howTo(int f);
  std::vector<Ripple> ripples; std::vector<Leap> leaps; std::vector<Glow> plank; std::vector<Petal> petals; std::vector<Deer> deer; std::vector<Field> field;
  float hug = 0, parade = 0, scoreT = 0, flareT = 0, lilyT = 0; bool perch[2] = {false, false};
  int mood = 0, skyPick = 0, handPick = 0, volume = 0, penCol = 0; bool lefty = false, calm = false, starry = false, mirror = false, palmWorlds = false, menuMore = false, songLive = false;
  std::vector<float> songGlow; std::vector<uint32_t> palmIds;
  int treeHand() const { return lefty && !in.flat ? 0 : 1; } int menuHand() const { return 1 - treeHand(); }
  float fallMax() const { float b = 0; for (const WaterV& w : rib) if (w.a < 1.5f) b = std::max(b, w.fall); return b; }
  int fallCell() const { float b = 0; V3 p{0, 1, 0}; for (const WaterV& w : rib) if (w.a < 1.5f && w.fall > b) { b = w.fall; p = w.n; } return b > 0 ? nearest(p) : -1; }  // dove un fiume cade di piu'
  int siteOf(int type) const { int c = -1; float b = -9; for (const Site& s : sites) if (s.type == type && s.g > .5f) { int n = 0; for (const Site& o : sites) n += o.type == type && o.g > .5f && dot(o.n, s.n) > .985f; const float k = n + dot(rot(pq, s.n), toHead); if (k > b) { b = k; c = s.cell; } } return c; }
  void visitWorld(uint32_t id); float tempAt(V3 p, const Body** by = nullptr, float* lum = nullptr) const; void turnGalaxy(float a); bool takeBack(); void tapAt(V3 n, int s); float darkAt(V3 n) const; static float oasisAt(const World& w, V3 n); static bool inLake(const World& w, V3 n, float more); void digMini(World& w, const Lake& l);
  bool plantTree(WRef r, V3 n, float grown, float hu);
  float surf(V3 n, int cell) const;                     // raggio esatto del terreno in una direzione
  V3 seatPos(V3 l) const { return seat + rot(frame, l); }
  // Temperatura in un punto del mondo: identica a climate() negli shader.
  static float localTemp(float temp, float y, float h) { return temp + .18f - .55f * y * y - .5f * std::max(0.f, h); }
  static float lifeCap(float t) { return .10f + .90f * smooth(-.62f, -.22f, t) * (1 - .78f * smooth(.40f, .72f, t)) * (1 - smooth(.85f, 1.1f, t)); }
  static float heat(float base, float d) { return clampf(.92f * std::log2(base / std::max(.01f, d)), -1.3f, 1.6f); }
  static float orbitFor(float base, float temp) { return base / std::pow(2.f, temp / .92f); }
  static Palette paletteOf(const Genes& g);
  static std::string worldName(uint32_t seed);
  static const char* climateName(float temp);
  int floraFor(const Genes& g, float t, float h, float rnd, int base) const;

  float R() const { return BASE_R * viewScale; }
  V3 toWorld(V3 s) const { return planetPos + s * R(); }
  V3 toSys(V3 w) const { return (w - planetPos) * (1.f / R()); }
  int nearest(V3 n, int start = 0) const;
  void say(const char* text, const char* sub, float dur, int id);
  void recenter() { anchored = false; }  // riporta tutto davanti agli occhi
  void rainAt(V3 n, float amount, float radius);
  void impact(V3 n);

 private:
  std::vector<int> nb;  // 6 vicini per cella, -1 se assente
  std::vector<uint8_t> dyn;
  std::vector<float> geo;
  Rng rng{1};
  uint32_t seed = 1;
  std::vector<int> nbM, mid;  // vicini nei mondi piccoli; genitori dei punti aggiunti dalla suddivisione
  std::string path;
  float simAcc = 0, saveT = 0, villageT = 0, meteorT = 0, crush = 0, trauma = 0, plinkT = 0, fireT = 0, balloonT = 0, tutorialT = 0;
  int hintMeteor = 0, rocketVillage = -1, landCells = 1;
  unsigned milestones = 0;
  bool anchored = false;
  float twoDist = 0, twoScale = 1;
  V3 twoDir, twoMid, twoPos;
  Q twoQ;
  bool two = false;
  V3 head; Q headQ;
  FrameInput in;
  float introT = -1, trailT = 0, galAcc = 0, squeak = 0, galScale = 1, voidD = 0, bodyD = 0, crossT = 0, dial = 0, dialA = 0, gasT = 0, idleT = 0, menuPin = 0, noteT = 0, homing = 0, siteScan = 0, tuftHint = 0;
  uint32_t nextId = 1, slotUsed[2] = {0, 0}; int guidePage = 0, penStar = -1; bool twoVoid = false, twoBody = false, penOn = false; int pressed = -1; float pressT = 0; V3 penFrom, penNow;
  std::vector<V3> gasVel; std::vector<float> scratch; V3 gasC[2]; float gasN[2] = {0, 0}, clearT = 0; V3 menuP;

  float pan(V3 worldPos) const;
  void anchorTo(V3 headPos, Q headRot);
  void updateHands(float dt);
  void updateGrab(float dt);
  bool reach(const Hand& h, int kind, int idx, float& score) const;
  void hover(Hand& h, int s);
  void take(Hand& h, int s);
  void hold(Hand& h, int s, float dt);
  void drop(Hand& h, int s);
  void twoHands(float dt);
  void planetPhysics(float dt);
  void simulate(float dt);
  void updateSky(float dt);
  void updateMeteors(float dt);
  void updateTrees(float dt);
  void updateVillages(float dt);
  void updateSeaAir(float dt);
  void updateRocket(float dt);
  void updateParticles(float dt);
  void updateStory(float dt);
  // worlds.cpp
  void heights(uint32_t seed, std::vector<float>& h) const;
  void loadHome0();  // costruisce terre, posti per gli alberi e il resto, poi chiama loadHome()
  void loadHome();   // dal mondo piccolo al mondo in mano...
  void storeHome();  // ...e ritorno
  void miniStep(World& w, float dt);
  void updateMini(World& w, float dt);
  void updateClimate(float dt);
  void updateGiant(World& w, float dt);
  PlanetSkin skinOf(const World& w, V3 C) const;
  void drawMini(const Body& b, V3 p, float r);
  void drawTuft(V3 p, Q q, const Genes& g, float size, float temp);
  WRef homeRef() { WRef r; r.w = home.get(); r.C = planetPos; r.R = R(); r.q = pq; return r; }
  WRef refOf(Body& b) { WRef r; r.w = b.w.get(); r.C = b.p; r.R = b.r; r.q = b.q; r.b = &b; return r; }
  int slotFor();
  void freeSlot(World& w);
  // galaxy.cpp
  void initGalaxy(Galaxy& g, bool withStar);
  void updateGalaxy(float dt);
  void stepGalaxy(float dt);
  void updateVines(float dt);
  void updateSeeds(float dt);
  void sing(Body& b);
  void supernova(size_t i);
  void drawGalaxy();
  // gestures.cpp
  void updateMenu(float dt);
  void updateGestures(float dt);
  void drawMenu();
  void guide();
  // sky.cpp
  void updateGas(float dt);
  void updatePen(float dt);
  V3 penAt(const Hand& h) const;
  void updateUniverse(float dt);
  void drawSky(); void drawInk(); void undoInk();
  GalView galView() const;
  V3 galaxySlot(int i) const;
  int starAt(V3 p) const;
  const char* buttonName(int id) const;
  void icon(int id, V3 c, V3 rt, V3 up, float s, V3 col, float al);
  V3 lightCol() const;
  // nature.cpp
  void updateNature(float dt); void updateTouch(float dt); void updateSea(float dt); void updateRivers(float dt); void updateCaress(float dt); void updatePrints(float dt); void updateSapling(float dt); void updateFlocks(float dt); void updateShell(float dt);
  void loadNature(); void seaDistance(); void bankOf(const River& r); void buildRibbon(const World& w, bool fine, std::vector<WaterV>& out) const; void pourRibbon(const std::vector<WaterV>& rib, V3 C, Q q, float r);
  void drawNature(); void drawSapling(V3 p, V3 up, float g, float hu); V3 plantTint(const World& w, const Plant& p) const; int nearestMini(V3 n, int c = 0) const;
  void planRoute(int from);
  std::vector<int> toSea, bank, route; int routeAt = 0; std::vector<WaterV> rib; bool ribNew = true; ShellSound shellV{};
  float reefT = 0, bankT = 0, springT[2] = {0, 0}, streamGo = 0, streamLen = 0, streamWait = 0, caressT = 0, printT[2] = {0, 0}, palmT = 0, sproutHue = 0, sproutLost = 0, leadT = 0, closeT = 0, shellSide = 1, shellT = 0, heartT = 0, heart2 = 0, guestT = 0, guestWait = 0, guestAge = 0;
  V3 streamN, streamDir; int streamCell = 0, streamHand = 0, guestHand = 0; uint32_t guestFrom = 0; Genes guestG;
  // wonders.cpp, choices.cpp
  void updateWonders(float dt); void loadWonders(); void drawWonders(); void updateRipples(float dt); void updateSeaLife(float dt); void updateLakes(float dt); void updateRings(float dt); void updatePetals(float dt); void updateDeer(float dt); void updateHug(float dt); void noteOrder(); void rebuildLand(); void refreshBias();
  void ripple(V3 n, float k); void sowSpot(V3 n, float radius, float most); void digHome(const Lake& l); void settleLake(const Lake& l); void willows(); void fields(); V3 kidN(const Plant& p, int i) const; void oasisUnder(World& w, V3 n, float t, float dt, bool here);
  void choose(int id); void applyChoices(); void updateChoices(float dt); void drawChoices(); void drawGreenMoon(V3 p, float r, float g, V3 col); std::vector<uint32_t> palmList() const; V3 handColor() const;
  std::vector<float> bias, songAt; Tap tap[2]; std::vector<V3> path1[2]; V3 dragN[2], dragDir[2]; float dragT[2] = {0, 0}, lakeT[2] = {0, 0}, lakeStep = 0, lakeRoom = 9, pathOff[2] = {0, 0}, perchT[2] = {0, 0}, hugBeat = 0, songT = 0, songWait = 0, voidA = 0, voidTurn = 0; int lakeHand = -1, scoreAt = 0; uint32_t flareAt = 0; const World* orderW = nullptr; size_t orderN[6] = {0};
  // comuni
  void updateExtras(float dt);
  void drawExtras();
  void openPortal(V3 p, float r, V3 a, V3 b, float life);
  void spark(V3 p, V3 v, V3 c, float life, float size, int kind = 0) { if (sparks.size() < 1500) sparks.push_back({p, v, c, life, life, size, kind}); }
  void boom(V3 p, V3 c, int n, float speed, float life, float size) { for (int i = 0; i < n; i++) spark(p, rng.dir() * (speed * rng.f(.3f, 1.f)), mix(c, {1, 1, 1}, rng.f(0, .4f)), life * rng.f(.5f, 1.f), size * rng.f(.5f, 1.f)); }
  void popup(V3 p, const std::string& s, V3 c, float size = .024f) { if (pops.size() < 12 && !calm) pops.push_back({p, s, 0, c, size}); }
  void label(const std::string& s, V3 p, float size, V3 c, float al) { const V3 n = norm(head - p), rt = norm(cross({0, 1, 0}, n)); drawText(s, p, rt, cross(n, rt), size, 1, al, c); }
  void prop(MeshId m, V3 p, V3 x, V3 y, V3 z, V3 tint, float emis = 0) { Inst i = makeInst(p, x, y, z, tint, emis); i.e[3] = -1; draw.world[m].push_back(i); }
  bool teachOnce(unsigned bit) { if (learned & (1u << bit)) return false; learned |= 1u << bit; return true; }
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

// Cose gia' spiegate a chi gioca. I posti sono nel salvataggio: non vanno spostati (i tre liberi erano il meteo della 0.1.2).
enum Learned { L_MENU, L_CRUSH, L_GALAXY, L_DUST, L_TUFT, L_SOW, L_CLIMATE, L_FREE1, L_FREE2, L_FREE3, L_TIME, L_NIGHT, L_MOON, L_GIANT, L_VINE, L_CROSS, L_GAS, L_UNIVERSE, L_DRAW, L_STAR, L_OLD, L_ENTER, L_FIST,
               L_SEA, L_RIVER, L_CARESS, L_NEAR, L_FLOCK, L_PRINT, L_SAPLING, L_SHELL };  // 31 posti: il prossimo e' l'ultimo

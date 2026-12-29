// PALMO - renderer OpenGL ES 3.0. Il gioco riempie una DrawList per frame,
// il renderer la disegna una volta per occhio. Gli shader producono sempre colore LINEARE:
// il framebuffer di destinazione deve essere sRGB.
#pragma once
#include <vector>

#include "vmath.h"

enum MeshId { M_CONIFER, M_ROUND, M_PALM, M_HOUSE, M_LIGHTHOUSE, M_BOAT, M_WHALE, M_BALLOON, M_ROCKET, M_BALL, M_ROCK,
              M_CACTUS, M_MUSH, M_CRYST, M_SPIRA, M_GIANT, M_BLOOM, M_PUFF, M_STICK,
              M_FLOWER, M_LILY, M_FERN, M_GRASS, M_CORAL, M_ALGA, M_WING, M_FISH,
              M_WILLOW, M_BAOBAB, M_BAMBOO, M_SUNFLOWER, M_LAVENDER, M_JELLY, M_DEER, M_DOLPHIN, M_PETAL, MESH_COUNT };

struct GPoint { V3 p; float size; float r, g, b, a; };                 // alone luminoso
struct GLine { V3 p0; float w0; V3 p1; float w1; float r, g, b, a; };     // segmento luminoso
// Istanza di mesh: matrice 3x4 per righe, tinta, extra (x = emissione, y = morbidezza, z = desaturazione, w = 1..3 nuvola, -1 oggetto in mano).
struct Inst { float m[12]; float c[4]; float e[4]; };

enum DiscStyle { D_PORTAL, D_RINGS, D_VORTEX, D_RAINBOW };
struct Disc { V3 p; float r; V3 n; float style; V3 a; float open; V3 b; float seed; bool soft() const { return style != D_PORTAL; } };

struct Palette { V3 soil, rock, grass, lush, deep, shallow, atmo; };

// Tutto cio' che da' un aspetto a un mondo, oltre alla forma delle terre.
struct PlanetSkin {
  Palette pal;
  float temp = 0, life = 0, tideAmp = 0;
  V3 glow{.2f, .8f, .7f}, tide{0, 1, 0}, cov[2];  // tide in coordinate pianeta, cov in coordinate mondo
  float covK[2] = {0, 0};
  V3 oasis[4]; float oasisK[4] = {0, 0, 0, 0};  // punti scaldati (> 0) o rinfrescati (< 0) da una mano, in coordinate pianeta
};
constexpr int MINI_SLOTS = 40;
// Acqua dei fiumi: un nastro posato sul terreno, in coordinate mondo. u = lungo il corso, s = da una riva all'altra (-1..1), fall = cascata, a = 1 fiume, 2 lago.
struct WaterV { V3 p, n; float u, s, fall, a; V3 c; };
// Un mondo piccolo della galassia: stessa pelle, terre a 2562 punti (i primi dell'icosfera grande).
struct Mini { int slot; V3 C; float R; M4 model; PlanetSkin skin; const float* geo; const uint8_t* dyn; bool *newGeo, *newDyn; };  // restano veri finche' il renderer non li ha caricati davvero

struct DrawList {
  std::vector<GPoint> pts;
  std::vector<GLine> lines;
  std::vector<Mini> minis;
  std::vector<Disc> discs;
  std::vector<WaterV> water;
  std::vector<Inst> world[MESH_COUNT];   // coordinate mondo, rifatte ogni frame
  std::vector<Inst> planet[MESH_COUNT];  // coordinate pianeta, caricate solo se planetDirty
  bool planetDirty = true;

  M4 planetM;
  V3 C;            // centro del pianeta (mondo)
  float R = .15f;  // raggio in metri
  V3 sun;
  float sunK = 1;  // distanza (m) alla quale il sole ha intensita' 1
  V3 clouds[3];
  float cloudR[3] = {0, 0, 0};
  PlanetSkin skin;      // il mondo in mano
  bool showMain = true;
  V3 starCol{1, 1, 1};
  float time = 0, room = 0, flash = 0;
  V3 dip[2]; float dipR[2] = {0, 0};         // dove le dita aprono il mare: verso (pianeta) e raggio
  V3 rip[4]; float ripT[4] = {0, 0, 0, 0}, ripK[4] = {0, 0, 0, 0};  // cerchi che si allargano: verso (pianeta), eta', forza (> 0 onda nel mare, < 0 luce nel bosco)
  V3 skyTint{1, 1, 1}; float skyK = 0;       // colore del cosmo scelto da chi gioca
  V3 touch[4]; float touchK[4] = {0, 0, 0, 0};  // dita che sfiorano il bosco: punto (mondo) e forza
  const float* geo = nullptr;    // NV * (nx,ny,nz,h)
  bool geoDirty = false;
  const uint8_t* dyn = nullptr;  // NV * (vita, umidita', bruciato, luci)
  bool dynDirty = false;
};

inline Inst makeInst(V3 pos, V3 x, V3 y, V3 z, V3 tint = {1, 1, 1}, float emis = 0, float soft = 0, float desat = 0) {
  return {{x.x, y.x, z.x, pos.x, x.y, y.y, z.y, pos.y, x.z, y.z, z.z, pos.z}, {tint.x, tint.y, tint.z, 1}, {emis, soft, desat, 0}};
}

// Icosfera condivisa tra simulazione e disegno.
struct IcoMesh { std::vector<V3> v; std::vector<uint32_t> idx; };
IcoMesh makeIco(int sub);

bool rendererInit(const IcoMesh& planet);
void rendererUpload(DrawList& d);
void rendererDraw(const DrawList& d, const M4& view, const M4& proj, V3 eye);
const char* rendererError();

// Quota del terreno rispetto al raggio (identica alla versione GLSL in render.cpp).
inline float seabed(float h) { return .022f + .10f * std::pow(std::max(0.f, -h), .8f); }  // quanto scende il fondo quando il mare si apre
inline float terrainDisp(float h) { return h > 0 ? 0.010f * std::min(1.f, h * 25.f) + 0.15f * std::pow(h, 1.35f) : 0.f; }

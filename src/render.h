// PALMO - renderer OpenGL ES 3.0. Il gioco riempie una DrawList per frame,
// il renderer la disegna una volta per occhio. Gli shader producono sempre colore LINEARE:
// il framebuffer di destinazione deve essere sRGB.
#pragma once
#include <vector>

#include "vmath.h"

enum MeshId { M_CONIFER, M_ROUND, M_PALM, M_HOUSE, M_LIGHTHOUSE, M_BOAT, M_WHALE, M_BALLOON, M_ROCKET, M_BALL, M_ROCK, MESH_COUNT };

struct GPoint { V3 p; float size; float r, g, b, a; };                 // alone luminoso
struct GLine { V3 p0; float w0; V3 p1; float w1; float r, g, b, a; };     // segmento luminoso
// Istanza di mesh: matrice 3x4 per righe, tinta, extra (x = emissione, y = morbidezza, z = desaturazione, w = libero).
struct Inst { float m[12]; float c[4]; float e[4]; };

struct Palette { V3 soil, rock, grass, lush, deep, shallow, atmo; };

struct DrawList {
  std::vector<GPoint> pts;
  std::vector<GLine> lines;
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
  Palette pal;
  float time = 0, room = 0, flash = 0, life = 0;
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
inline float terrainDisp(float h) { return h > 0 ? 0.010f * std::min(1.f, h * 25.f) + 0.15f * std::pow(h, 1.35f) : 0.f; }

// PALMO - vista su schermo piatto (browser, telefono): stesso gioco, stesso renderer del visore.
#pragma once
#include "game.h"

struct FlatInput { float x = 0, y = 0; bool down = false; float wheel = 0; };  // x,y in pixel dall'angolo in alto a sinistra

bool flatInit();
// Trasforma il puntatore in un raggio, aggiorna il gioco e disegna nel framebuffer 0.
void flatFrame(Game& g, int w, int h, float dt, const FlatInput& in);
void flatDraw(Game& g, int w, int h);
extern V3 flatEye;
extern Q flatRot;

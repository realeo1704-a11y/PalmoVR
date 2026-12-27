// PALMO - strato OpenXR, indipendente dalla piattaforma: chi lo usa fornisce il contesto grafico.
#pragma once
#include "game.h"

struct XrPlatform {
  const void* graphicsBinding = nullptr;  // XrGraphicsBindingOpenGLES...KHR gia' compilata
  const void* instanceNext = nullptr;     // es. XrInstanceCreateInfoAndroidKHR
  const char* const* extensions = nullptr;
  int extensionCount = 0;
  void* (*getProc)(const char*) = nullptr;  // eglGetProcAddress
  void (*log)(const char*) = nullptr;
};

bool xrInit(const XrPlatform& p);  // false = nessun visore: si puo' ripiegare sullo schermo
bool xrPoll(Game& g);              // false = l'app deve chiudersi
bool xrRunning();
void xrFrame(Game& g);
void xrShutdown();

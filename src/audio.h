// PALMO - tutto il suono e' sintetizzato: nessun campione, nessun file.
#pragma once

enum Sfx { SFX_PLUCK, SFX_CHIME, SFX_BOOM, SFX_WHALE, SFX_SPLASH, SFX_WHOOSH, SFX_POP, SFX_GRAB, SFX_FIREWORK, SFX_BIGBANG,
           SFX_BLUB, SFX_MARIMBA, SFX_WOOD, SFX_HUM, SFX_THUNDER, SFX_COUNT };

void audioInit(float sampleRate);
// Dal thread di gioco. pan: -1 sinistra .. +1 destra.
void audioEvent(Sfx type, float freq, float amp, float pan);
// Livelli continui (0..1): pioggia, meteora, razzo, vita del pianeta, villaggi (0..6).
void audioLevels(float rain, float rainPan, float meteor, float meteorPan, float rumble, float life, float villages);
// Respiro della galassia (0..1).
void audioMode(float galaxy);
// Dal thread audio: stereo interleaved.
void audioRender(float* out, int frames);
// Frequenza della nota n (0..) della scala pentatonica del gioco.
float audioNote(int n);

// PALMO - tutto il suono e' sintetizzato: nessun campione, nessun file.
#pragma once

enum Sfx { SFX_PLUCK, SFX_CHIME, SFX_BOOM, SFX_WHALE, SFX_SPLASH, SFX_WHOOSH, SFX_POP, SFX_GRAB, SFX_FIREWORK, SFX_BIGBANG,
           SFX_BLUB, SFX_MARIMBA, SFX_WOOD, SFX_HUM, SFX_HEART, SFX_COUNT };

void audioInit(float sampleRate);
// Dal thread di gioco. pan: -1 sinistra .. +1 destra.
void audioEvent(Sfx type, float freq, float amp, float pan);
// Livelli continui (0..1): pioggia, meteora, razzo, vita del pianeta, villaggi (0..6).
void audioLevels(float rain, float rainPan, float meteor, float meteorPan, float rumble, float life, float villages);
// Fruscio del bosco accarezzato (0..1).
void audioRustle(float level, float pan);
// Un mondo appoggiato all'orecchio. k = quanto e' vicino, side = -1 sinistro / +1 destro; il resto dice com'e' fatto (0..1), root in Hz.
struct ShellSound { float k = 0, side = 1, sea = 0, wind = 0, life = 0, warm = 0, lava = 0, ice = 0, root = 110, mode = 0; };
void audioShell(const ShellSound& s);
// Atmosfera della musica (0 notte calma, 1 alba, 2 abissi, 3 danza) e volume generale (0..1).
void audioMood(int m);
void audioVolume(float v); void audioBed(float v);
// Respiro della galassia (0..1).
void audioMode(float galaxy);
// Dal thread audio: stereo interleaved.
void audioRender(float* out, int frames);
// Frequenza della nota n (0..) della scala pentatonica del gioco.
float audioNote(int n);

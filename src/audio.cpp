#include "audio.h"

#include <atomic>
#include <cmath>
#include <cstring>

#include "vmath.h"

namespace {

float SR = 48000.f;

// --- coda eventi: un produttore (gioco), un consumatore (audio), senza lock ---
struct Ev { int type; float freq, amp, pan; };
constexpr unsigned QN = 128;
Ev ring[QN];
std::atomic<unsigned> qw{0}, qr{0};

std::atomic<float> aRain{0}, aRainPan{0}, aMet{0}, aMetPan{0}, aRum{0}, aLife{0}, aVill{0}, aGal{0};

struct Voice { int type = -1; float t = 0, freq = 0, amp = 0, l = 0, r = 0, p1 = 0, p2 = 0, lp = 0; };
constexpr int NVOICE = 28;
Voice voices[NVOICE];

uint32_t nseed = 22222;
inline float noise() { nseed = nseed * 1664525u + 1013904223u; return (float)(int32_t)nseed * (1.f / 2147483648.f); }
inline float osc(float& ph, float f) { ph += f / SR; if (ph >= 1.f) ph -= std::floor(ph); return std::sin(ph * 2 * PI); }
inline float smoothTo(float& v, float target, float k) { v += (target - v) * k; return v; }

// --- riverbero: 4 comb + 2 allpass per canale ---
struct Comb { float b[3000]; int n = 1, i = 0; float lp = 0;
  float run(float x, float fb) { float y = b[i]; lp += (y - lp) * .45f; b[i] = x + lp * fb; if (++i >= n) i = 0; return y; } };
struct Allp { float b[900]; int n = 1, i = 0;
  float run(float x) { float y = b[i]; b[i] = x + y * .5f; if (++i >= n) i = 0; return y - x * .5f; } };
Comb combs[2][4];
Allp allps[2][2];

// Progressione in Re: Dmaj9, Bm9, Gmaj9, Asus.
const float CH[4][5] = {{146.83f, 220.f, 277.18f, 329.63f, 369.99f},
                        {123.47f, 220.f, 277.18f, 293.66f, 369.99f},
                        {98.f, 196.f, 246.94f, 293.66f, 369.99f},
                        {110.f, 220.f, 246.94f, 293.66f, 329.63f}};
float padPh[5][3];
float padF[5];
float padLp[2] = {0, 0};
double songT = 0;
int lastStep = -1;
float sRain, sRainPan, sMet, sMetPan, sRum, sLife, sVill, rainLp, rainHp, rumLp, metPh, metLp;
float master = 0;
float sGal, galPh[3], galLp;

void startVoice(int type, float freq, float amp, float pan) {
  int best = 0;
  float oldest = -1;
  for (int i = 0; i < NVOICE; i++) {
    if (voices[i].type < 0) { best = i; break; }
    if (voices[i].t > oldest) { oldest = voices[i].t; best = i; }
  }
  Voice& v = voices[best];
  v = Voice{};
  v.type = type; v.freq = freq; v.amp = amp;
  float a = (clampf(pan, -1, 1) + 1) * PI * .25f;
  v.l = std::cos(a); v.r = std::sin(a);
}

// Un campione della voce; quando finisce, type torna -1. send = quota mandata al riverbero.
float voiceSample(Voice& v, float& send) {
  float t = v.t, s = 0;
  v.t += 1.f / SR;
  send = .5f;
  auto end = [&](float d) { if (t > d) v.type = -1; };
  switch (v.type) {
    case SFX_PLUCK: {
      float m = osc(v.p2, v.freq * 3.01f) * 1.6f * std::exp(-t * 9);
      v.p1 += v.freq / SR;
      s = std::sin(v.p1 * 2 * PI + m) * std::exp(-t * 3.4f) * std::min(1.f, t * 500);
      send = .7f; end(2.2f); break; }
    case SFX_CHIME: {
      v.p1 += 1.f / SR;
      float w = v.p1 * 2 * PI * v.freq;
      s = (std::sin(w) * std::exp(-t * 1.6f) + .5f * std::sin(w * 2.756f) * std::exp(-t * 2.8f) + .3f * std::sin(w * 5.404f) * std::exp(-t * 5)) * .6f * std::min(1.f, t * 300);
      send = .9f; end(4.f); break; }
    case SFX_BOOM: {
      float f = v.freq * (1 + 2.2f * std::exp(-t * 14));
      v.lp += (noise() - v.lp) * .08f;
      s = osc(v.p1, f) * std::exp(-t * 2.6f) * 1.3f + v.lp * 2.f * std::exp(-t * 4);
      s *= std::min(1.f, t * 400); end(2.5f); break; }
    case SFX_WHALE: {
      float f = v.freq * (1 + .35f * std::sin(t * 1.9f) + .12f * std::sin(t * 5.3f + 1));
      float e = std::sin(PI * std::min(1.f, t / 3.2f));
      s = (osc(v.p1, f) * .7f + osc(v.p2, f * 2.01f) * .2f) * e * e;
      send = 1.1f; end(3.2f); break; }
    case SFX_SPLASH: {
      v.lp += (noise() - v.lp) * (.12f + .5f * std::exp(-t * 7));
      s = v.lp * std::exp(-t * 5) * std::min(1.f, t * 120); end(1.3f); break; }
    case SFX_WHOOSH: {
      float e = std::sin(PI * std::min(1.f, t / .7f));
      v.lp += (noise() - v.lp) * (.04f + .25f * e);
      s = v.lp * e * 1.2f; end(.7f); break; }
    case SFX_POP: {
      s = osc(v.p1, v.freq * (1 + 1.4f * sat(t * 14))) * std::exp(-t * 26) * std::min(1.f, t * 900); end(.3f); break; }
    case SFX_GRAB: {
      s = osc(v.p1, v.freq * (1 - .35f * sat(t * 9))) * std::exp(-t * 20) * std::min(1.f, t * 900); send = .25f; end(.35f); break; }
    case SFX_FIREWORK: {
      v.lp += (noise() - v.lp) * .35f;
      float crackle = noise() > .985f - .01f * std::exp(-t) ? noise() * 1.5f : 0;
      s = v.lp * std::exp(-t * 11) + crackle * std::exp(-t * 2.4f) * .6f; send = .8f; end(1.8f); break; }
    case SFX_BIGBANG: {
      v.lp += (noise() - v.lp) * (.02f + .3f * std::exp(-t * 1.5f));
      s = osc(v.p1, 34 + 60 * std::exp(-t * 1.2f)) * std::exp(-t * .8f) * 1.4f + v.lp * 1.6f * std::exp(-t * 1.1f);
      s *= std::min(1.f, t * 60); send = 1.f; end(5.5f); break; }
    case SFX_BLUB: {
      const float u = t / .16f; s = osc(v.p1, v.freq * (1 + 1.6f * u * u)) * std::sin(PI * std::min(1.f, u)) * .9f; send = .45f; end(.16f); break; }
    case SFX_MARIMBA: {  // legno caldo: fondamentale e quarta armonica
      s = (osc(v.p1, v.freq) * std::exp(-t * 7) + .35f * osc(v.p2, v.freq * 3.98f) * std::exp(-t * 22)) * std::min(1.f, t * 900); send = .6f; end(1.f); break; }
    case SFX_WOOD: {
      s = (osc(v.p1, v.freq * (1 + .3f * std::exp(-t * 90))) * std::exp(-t * 30) + .4f * osc(v.p2, v.freq * 2.41f) * std::exp(-t * 48)) * std::min(1.f, t * 1500); send = .45f; end(.35f); break; }
    case SFX_HUM: {  // coro lontano
      const float e = std::sin(PI * std::min(1.f, t / 2.6f)), f = v.freq * (1 + .004f * std::sin(t * 31)); s = (osc(v.p1, f) + .5f * osc(v.p2, f * 2.003f)) * e * e * .8f; send = 1.1f; end(2.6f); break; }
    case SFX_THUNDER: {
      v.lp += (noise() - v.lp) * (.012f + .30f * std::exp(-t * 16)); const float roll = .6f + .4f * std::sin(t * 9 + v.freq) * std::sin(t * 5.3f);
      s = (v.lp * 3.2f * roll + .5f * osc(v.p1, v.freq * (1 + .6f * std::exp(-t * 8)))) * std::exp(-t * 1.5f) * std::min(1.f, t * 500); send = .9f; end(3.f); break; }
    default: v.type = -1;
  }
  return s * v.amp;
}

}  // namespace

float audioNote(int n) {
  static const float P[5] = {293.66f, 329.63f, 369.99f, 440.f, 493.88f};  // Re pentatonica maggiore
  if (n < 0) n = 0;
  return P[n % 5] * (float)(1 << (n / 5 > 3 ? 3 : n / 5));
}

void audioInit(float sr) {
  SR = sr;
  std::memset(combs, 0, sizeof combs);
  std::memset(allps, 0, sizeof allps);
  const int cl[4] = {1687, 1931, 2203, 2539}, al[2] = {347, 613};
  for (int c = 0; c < 2; c++) {
    for (int i = 0; i < 4; i++) combs[c][i].n = std::min(2999, (int)(cl[i] * sr / 48000.f) + c * 37);
    for (int i = 0; i < 2; i++) allps[c][i].n = std::min(899, (int)(al[i] * sr / 48000.f) + c * 19);
  }
  for (int i = 0; i < 5; i++) padF[i] = CH[0][i];
}

void audioEvent(Sfx type, float freq, float amp, float pan) {
  unsigned w = qw.load(std::memory_order_relaxed);
  if (w - qr.load(std::memory_order_acquire) >= QN) return;  // coda piena: evento perso, mai bloccare
  ring[w % QN] = {type, freq, amp, pan};
  qw.store(w + 1, std::memory_order_release);
}

void audioLevels(float rain, float rainPan, float meteor, float meteorPan, float rumble, float life, float villages) {
  aRain = rain; aRainPan = rainPan; aMet = meteor; aMetPan = meteorPan; aRum = rumble; aLife = life; aVill = villages;
}

void audioMode(float galaxy) { aGal = galaxy; }

void audioRender(float* out, int frames) {
  unsigned r = qr.load(std::memory_order_relaxed);
  while (r != qw.load(std::memory_order_acquire)) {
    const Ev& e = ring[r % QN];
    startVoice(e.type, e.freq, e.amp, e.pan);
    qr.store(++r, std::memory_order_release);
  }
  const float k = 1.f / (SR * .12f);
  const float tR = aRain, tRP = aRainPan, tM = aMet, tMP = aMetPan, tU = aRum, tL = aLife, tV = aVill, tG = aGal;

  for (int n = 0; n < frames; n++) {
    songT += 1.0 / SR;
    smoothTo(master, 1.f, 1.f / (SR * 1.5f));
    smoothTo(sRain, tR, k); smoothTo(sRainPan, tRP, k); smoothTo(sMet, tM, k); smoothTo(sMetPan, tMP, k);
    smoothTo(sRum, tU, k); smoothTo(sLife, tL, k * .1f); smoothTo(sVill, tV, k * .1f);
    smoothTo(sGal, tG, k * .2f);

    // Carillon: piu' il pianeta e' vivo, piu' la musica si riempie di note.
    const int chord = (int)(songT / 11.0) & 3;
    const int step = (int)(songT / .34375);
    if (step != lastStep) {
      lastStep = step;
      float dens = (.06f + sLife * .62f) * (1 - .6f * sGal);
      if ((noise() * .5f + .5f) < dens) {
        int note = (int)((noise() * .5f + .5f) * 4.99f);
        float f = CH[chord][note] * (((noise() > .2f) && note < 3) ? 4.f : 2.f);
        startVoice(SFX_PLUCK, f, .05f + .05f * (noise() * .5f + .5f), noise() * .8f);
      }
      if (sVill > .5f && step % 8 == 0) startVoice(SFX_PLUCK, CH[chord][0], .11f, -.15f);
      if (sVill > 2.5f && step % 8 == 5) startVoice(SFX_PLUCK, CH[chord][2], .07f, .25f);
    }

    float L = 0, R = 0, sl = 0, sr = 0;
    if (sGal > .002f) {  // il fondo della galassia: due voci basse che battono piano
      const float a = osc(galPh[0], 55.f), b = osc(galPh[1], 55.6f), c = osc(galPh[2], 82.5f), sw = .6f + .4f * std::sin((float)songT * .35f); galLp += (noise() - galLp) * .006f;
      const float x = (a + b + c * .6f * sw) * .030f * sGal + galLp * .30f * sGal; L += x; R += x * .94f; sl += x * .5f; sr += x * .5f;
    }

    // Tappeto: 5 note, 3 oscillatori leggermente scordati.
    float pl = 0, pr = 0;
    for (int i = 0; i < 5; i++) {
      padF[i] += (CH[chord][i] - padF[i]) * (1.f / (SR * .5f));
      float trem = .72f + .28f * std::sin((float)songT * (.23f + .07f * i) + i * 1.7f);
      float a = osc(padPh[i][0], padF[i]), b = osc(padPh[i][1], padF[i] * 1.0035f), c = osc(padPh[i][2], padF[i] * .4988f);
      pl += (a + c * .5f) * trem; pr += (b + c * .5f) * trem;
    }
    float padAmp = .020f + .014f * sLife;
    padLp[0] += (pl - padLp[0]) * .2f; padLp[1] += (pr - padLp[1]) * .2f;
    L += padLp[0] * padAmp; R += padLp[1] * padAmp;
    sl += padLp[0] * padAmp * .6f; sr += padLp[1] * padAmp * .6f;

    if (sRain > .001f) {
      float w = noise();
      rainLp += (w - rainLp) * .34f; rainHp += (rainLp - rainHp) * .06f;
      float drop = noise() > .9975f ? noise() * .7f : 0;
      float x = ((rainLp - rainHp) * .16f + drop * .25f) * sRain;
      L += x * (1 - .5f * sRainPan) ; R += x * (1 + .5f * sRainPan); sl += x * .2f; sr += x * .2f;
    }
    if (sMet > .001f) {
      metLp += (noise() - metLp) * (.05f + .16f * sMet);
      float x = (metLp * .55f + osc(metPh, 1500 - 1050 * sMet) * .035f) * sMet;
      L += x * (1 - .8f * sMetPan) * .6f; R += x * (1 + .8f * sMetPan) * .6f; sl += x * .25f; sr += x * .25f;
    }
    if (sRum > .001f) {
      rumLp += (noise() - rumLp) * .03f;
      float x = rumLp * 2.2f * sRum;
      L += x; R += x;
    }
    for (Voice& v : voices) {
      if (v.type < 0) continue;
      float send = 0, x = voiceSample(v, send);
      L += x * v.l; R += x * v.r; sl += x * v.l * send; sr += x * v.r * send;
    }
    float wl = 0, wr = 0;
    for (int i = 0; i < 4; i++) { wl += combs[0][i].run(sl, .84f); wr += combs[1][i].run(sr, .84f); }
    for (int i = 0; i < 2; i++) { wl = allps[0][i].run(wl); wr = allps[1][i].run(wr); }
    L += wl * .22f; R += wr * .22f;
    out[n * 2] = std::tanh(L * 1.5f * master) * .9f;
    out[n * 2 + 1] = std::tanh(R * 1.5f * master) * .9f;
  }
}

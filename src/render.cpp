#include "render.h"

#include <GLES3/gl3.h>

#include <cstddef>
#include <cstdio>
#include <map>
#include <string>

#include "builder.h"

// ---------------------------------------------------------------- shader

// ss() e' smoothstep che accetta anche i bordi rovesciati: la specifica GLSL non lo garantisce per quello di serie.
#define GLSL_HEAD "#version 300 es\nprecision highp float;\nfloat ss(float a, float b, float x){ float t = clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }\n"

static const char* LIGHT_GLSL = R"(
uniform vec3 u_eye, u_sun, u_C, u_atmo;
uniform float u_R, u_sunK, u_time, u_room, u_flash;
uniform vec4 u_cloud[3];
uniform vec3 u_star, u_glow;          // colore della stella, luce propria del bosco
uniform float u_temp;                 // clima del mondo (0 temperato)
uniform vec4 u_tide, u_cov[2];        // marea: verso della luna e ampiezza; mani che fanno buio
// Temperatura in un punto: piu' freddo ai poli e in quota. Identica a localTemp() in game.h.
uniform vec4 u_oas[4];                // oasi: dove una mano ha scaldato o rinfrescato
float climate(vec3 p, float h){ float t = u_temp + 0.18 - 0.55 * p.y * p.y - 0.5 * max(0.0, h); for (int i = 0; i < 4; i++) if (u_oas[i].w != 0.0) t += u_oas[i].w * ss(0.34, 0.12, length(p - u_oas[i].xyz)); return t; }
float coverAt(vec3 n){ return max(u_cov[0].w * ss(0.05, 0.70, dot(n, u_cov[0].xyz)), u_cov[1].w * ss(0.05, 0.70, dot(n, u_cov[1].xyz))); }
// Ombra del pianeta su un punto qualunque del sistema.
float planetShadow(vec3 p, vec3 L){
  vec3 oc = u_C - p; float t = dot(oc, L);
  if (t <= 0.0) return 1.0;
  return ss(u_R * 0.90, u_R * 1.05, length(oc - L * t));
}
float cloudShadow(vec3 p, vec3 L){
  float s = 1.0;
  for (int i = 0; i < 3; i++) {
    vec3 oc = u_cloud[i].xyz - p; float t = dot(oc, L);
    if (t > 0.0 && u_cloud[i].w > 0.0) s *= 1.0 - 0.6 * (1.0 - ss(u_cloud[i].w * 0.35, u_cloud[i].w * 1.15, length(oc - L * t)));
  }
  return s;
}
vec3 ambient(vec3 N){
  vec3 cosmo = mix(vec3(0.030, 0.030, 0.070), vec3(0.075, 0.095, 0.180), N.y * 0.5 + 0.5);
  return mix(cosmo, vec3(0.20, 0.20, 0.22), u_room);
}
#define SUNCOL (vec3(1.55, 1.36, 1.10) * u_star)
vec3 tone(vec3 c){ c += vec3(1.0, 0.93, 0.85) * u_flash; return 1.0 - exp(-c * 1.35); }
)";

static const char* PLANET_VS = R"(
uniform vec4 u_tide;
uniform vec4 u_dip[2];
// Il mare aperto dalle dita: 0 = acqua, 1 = fondo.
float openAt(vec3 p){ float o = 0.0; for (int i = 0; i < 2; i++) if (u_dip[i].w > 0.004) { vec3 e = p - u_dip[i].xyz; float a = length(e) * (1.0 + 0.05 * sin(e.x * 60.0 + e.z * 47.0 + float(i) * 2.0)); o = max(o, ss(u_dip[i].w, u_dip[i].w * 0.74, a)); } return o; }
layout(location=0) in vec4 a_nh;
layout(location=1) in vec4 a_dyn;
uniform mat4 u_vp, u_model;
out vec3 v_w, v_n, v_p; out vec4 v_d; out float v_h;
void main(){
  float c = dot(a_nh.xyz, u_tide.xyz), h = a_nh.w - u_tide.w * (1.5 * c * c - 0.5) * (1.0 - ss(0.05, 0.25, abs(a_nh.w)));  // la marea sposta la riva
  float r = 1.0 + (h > 0.0 ? 0.010 * min(1.0, h * 25.0) + 0.15 * pow(h, 1.35) : 0.0);
  if (h <= 0.0) r -= openAt(a_nh.xyz) * (0.022 + 0.10 * pow(-h, 0.8));
  vec4 w = u_model * vec4(a_nh.xyz * r, 1.0);
  v_w = w.xyz; v_n = normalize(mat3(u_model) * a_nh.xyz); v_p = a_nh.xyz; v_d = a_dyn; v_h = h;
  gl_Position = u_vp * w;
})";

static const char* PLANET_FS = R"(
in vec3 v_w, v_n, v_p; in vec4 v_d; in float v_h;
uniform vec3 u_soil, u_rock, u_grass, u_lush, u_deep, u_shallow;
uniform float u_life;
uniform mat4 u_model;
out vec4 o;
uniform vec4 u_dip[2];
// Il mare aperto dalle dita: 0 = acqua, 1 = fondo.
float openAt(vec3 p){ float o = 0.0; for (int i = 0; i < 2; i++) if (u_dip[i].w > 0.004) { vec3 e = p - u_dip[i].xyz; float a = length(e) * (1.0 + 0.05 * sin(e.x * 60.0 + e.z * 47.0 + float(i) * 2.0)); o = max(o, ss(u_dip[i].w, u_dip[i].w * 0.74, a)); } return o; }
uniform vec4 u_rip[4]; uniform float u_rk[4];
float hash(vec3 p){ return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
void main(){
  vec3 V = normalize(u_eye - v_w), L = u_sun - v_w; float d = length(L); L /= d;
  float up = dot(v_n, L), cov = coverAt(v_n);
  float shade = planetShadow(v_w + v_n * u_R * 0.01, L) * cloudShadow(v_w, L) * (1.0 - 0.95 * cov);
  float att = clamp(u_sunK * u_sunK / (d * d), 0.0, 1.9);
  float night = 1.0 - ss(-0.12, 0.16, up);
  float life = v_d.x, moist = v_d.y, burn = v_d.z, glow = v_d.w;
  vec3 col;
  if (v_h > 0.0) {
    vec3 N = normalize(cross(dFdx(v_w), dFdy(v_w)));
    if (dot(N, V) < 0.0) N = -N;
    N = normalize(mix(N, v_n, 0.35));
    float g = hash(floor(v_p * 46.0));
    float hh = v_h + (g - 0.5) * 0.05;
    vec3 base = mix(u_soil, u_rock, ss(0.22, 0.55, hh));
    base = mix(base, u_soil * vec3(1.18, 1.10, 0.92), 1.0 - ss(0.015, 0.05, v_h));
    base *= mix(1.0, 0.58, moist * (1.0 - life));
    float T = climate(v_p, v_h) + (vn(v_p * 9.0) - 0.5) * 0.16;
    base = mix(base, u_soil * vec3(1.42, 1.16, 0.74), ss(0.34, 0.62, T) * (1.0 - 0.6 * life));                 // sabbia
    vec3 green = mix(u_grass, u_lush, ss(0.35, 0.95, life + (g - 0.5) * 0.35));
    green = mix(green, u_lush * vec3(0.72, 0.95, 1.05), ss(-0.05, -0.30, T) * 0.7);                           // taiga
    green = mix(green, mix(u_lush, u_grass, 0.25) * vec3(0.80, 1.22, 0.72), ss(0.18, 0.34, T) * 0.8);          // giungla
    float cover = ss(0.06, 0.42, life + (g - 0.5) * 0.12) * (1.0 - ss(0.50, 0.72, hh));
    base = mix(base, green, cover * (1.0 - 0.45 * ss(0.50, 0.75, T)));
    float white = ss(-0.36, -0.52, T);
    base = mix(base, vec3(0.84, 0.90, 0.98), white * 0.93);
    base = mix(base, vec3(0.86, 0.90, 0.97), ss(0.62, 0.74, hh) * (0.35 + 0.65 * moist));
    base = mix(base, vec3(0.045, 0.030, 0.028), burn * 0.92);
    base *= 0.93 + 0.14 * g;
    float dif = max(0.0, dot(N, L) * 0.85 + 0.15) * ss(-0.10, 0.12, up);
    col = base * (SUNCOL * dif * shade * att + ambient(N) * (1.0 - 0.7 * cov));
    float lava = ss(0.80, 1.15, T) * ss(0.10, 0.0, abs(vn(v_p * 7.0 + 3.0) - 0.5));
    col = mix(col, col * 0.35, ss(0.80, 1.15, T)) + vec3(1.6, 0.42, 0.06) * lava * (1.1 + 0.4 * sin(u_time * 1.7 + g * 9.0));
    float dark = max(night * 0.09, cov);                                                                             // il bosco si accende quando fa buio
    col += u_glow * life * dark * (0.16 + 1.5 * ss(0.50, 0.78, vn(v_p * 19.0)) + 2.6 * step(0.955, hash(floor(v_p * 74.0))) * (0.6 + 0.4 * sin(u_time * 2.0 + g * 30.0)));
    float moonlit = ss(0.55, 0.90, dot(v_p, u_tide.xyz)) * step(0.004, u_tide.w);                                // fiori che si aprono solo sotto la luna
    col += vec3(0.75, 0.90, 1.35) * life * moonlit * max(night, cov) * step(0.955, hash(floor(v_p * 95.0) + 5.0)) * 1.1;
    col += vec3(1.0, 0.28, 0.05) * burn * burn * ss(0.55, 1.0, g) * (0.7 + 0.3 * sin(u_time * 5.0 + g * 40.0));
    col += vec3(1.0, 0.62, 0.22) * glow * night * 0.55;
    for (int i = 0; i < 4; i++) if (u_rk[i] < 0.0) { float a = length(v_p - u_rip[i].xyz), f = u_rip[i].w * 0.62, w = (a - f) / 0.075; col += mix(u_glow, vec3(1.0, 0.86, 0.45), 0.45) * (0.25 + life) * exp(-w * w) * -u_rk[i] * exp(-u_rip[i].w * 0.55) * 1.5; }   // l'onda di luce
    float dawn = (up - 0.10) / 0.15, mist = ss(0.28, 0.03, v_h) * exp(-dawn * dawn) * ss(0.34, 0.70, vn(v_p * 6.5 + vec3(u_time * 0.035, 0.0, u_time * 0.02))) * ss(0.15, 0.5, u_life) * (1.0 - cov);
    col = mix(col, vec3(0.94, 0.90, 0.98) * (0.34 + 0.80 * min(att, 1.2) * ss(-0.14, 0.20, up)) * u_star, mist * 0.50);                                                          // nebbia nelle valli, all'alba e al tramonto
  } else {
    vec3 q = v_p * 26.0; float t = u_time * 0.9;
    vec3 w = vec3(sin(q.y * 1.3 + t) + sin(q.z * 2.1 - t * 1.3), sin(q.z * 1.1 - t * 0.8) + sin(q.x * 1.9 + t), sin(q.x * 1.4 + t * 1.1) + sin(q.y * 2.3 - t));
    vec3 N = normalize(v_n + mat3(u_model) * w / u_R * 0.013); float crest = 0.0;
    for (int i = 0; i < 4; i++) if (u_rk[i] > 0.0) { vec3 e = v_p - u_rip[i].xyz; float a = length(e), f = u_rip[i].w * 0.26, z = (a - f) / (0.045 + 0.03 * u_rip[i].w), k = exp(-z * z) * u_rk[i] * exp(-u_rip[i].w * 0.75), s = sin((a - f) * 105.0); N = normalize(N + mat3(u_model) * (e / max(a, 1e-4)) / u_R * s * k * 0.9); crest += k * ss(0.35, 1.0, s); }  // cerchi sull'acqua
    float depth = ss(0.0, 0.42, -v_h);
    vec3 base = mix(u_shallow, u_deep, depth);
    base = mix(vec3(dot(base, vec3(0.33))) * vec3(0.80, 0.86, 0.95), base, 0.45 + 0.55 * u_life);
    float dif = max(0.0, dot(N, L) * 0.8 + 0.2) * ss(-0.12, 0.12, up);
    float fres = pow(1.0 - max(0.0, dot(N, V)), 4.0);
    vec3 H = normalize(L + V);
    float nh = max(0.0, dot(N, H));
    float glint = step(0.93, hash(floor(v_p * 60.0) + floor(u_time * 3.0 + hash(floor(v_p * 60.0)) * 7.0))) * pow(nh, 40.0);
    float spec = pow(nh, 420.0) * 1.5 + pow(nh, 50.0) * 0.16 + glint * 0.32;
    float T = climate(v_p, 0.0) + (vn(v_p * 8.0) - 0.5) * 0.22, ice = ss(-0.34, -0.50, T);
    base = mix(base, u_soil * vec3(0.75, 0.50, 0.36), ss(0.95, 1.25, T));                                      // mare evaporato
    base = mix(base, vec3(0.62, 0.78, 0.90) * (0.86 + 0.2 * vn(v_p * 24.0)) * (1.0 - 0.45 * ss(0.05, 0.0, abs(vn(v_p * 11.0) - 0.5))), ice);
    spec *= 1.0 - 0.8 * ice;
    col = base * (SUNCOL * dif * shade * att + ambient(N) * 1.2 * (1.0 - 0.6 * cov));
    col += u_glow * u_life * max(night * 0.06, cov) * ss(0.62, 0.86, vn(v_p * 13.0 + vec3(0.0, u_time * 0.05, 0.0))) * (1.0 - depth) * 0.9;  // plancton
    col += SUNCOL * spec * shade * min(att, 1.3) * ss(-0.05, 0.1, up);
    col += u_atmo * fres * (0.05 + 0.35 * dif * shade);
    col += (SUNCOL * dif * shade * min(att, 1.2) * 0.55 + u_glow * night * 0.35 + 0.05) * min(crest, 1.2);
    float foam = ss(0.80, 1.0, sin(v_h * 95.0 + u_time * 1.4 + hash(floor(v_p * 14.0)) * 2.0)) * (1.0 - ss(0.0, 0.10, -v_h));
    foam = max(foam * 0.55, 1.0 - ss(0.0, 0.012, -v_h)) * (1.0 - ice);
    col = mix(col, vec3(0.9) * (SUNCOL * dif * shade * att * 0.75 + ambient(N)), foam * 0.65);
    col += vec3(1.0, 0.62, 0.22) * glow * night * 0.30;
    col += u_glow * life * (1.0 - depth) * (0.035 + 0.5 * max(night * 0.4, cov)) * ss(0.50, 0.80, vn(v_p * 21.0));        // la barriera si intuisce anche da sopra
    float op = openAt(v_p);
    if (op > 0.001) {  // le dita hanno aperto il mare: il fondo, con la sua vita
      vec3 F = normalize(cross(dFdx(v_w), dFdy(v_w))); if (dot(F, V) < 0.0) F = -F; F = normalize(mix(F, v_n, 0.45));
      float g = hash(floor(v_p * 60.0)), moss = ss(0.10, 0.50, life + (vn(v_p * 26.0) - 0.5) * 0.45);
      vec3 bed = mix(u_soil * vec3(1.28, 1.12, 0.86), u_rock, ss(0.25, 0.70, -v_h)) * (0.90 + 0.2 * g);
      bed = mix(bed, mix(u_glow, vec3(0.95, 0.42, 0.50), step(0.55, vn(v_p * 15.0 + 9.0))) * 0.55 + u_shallow * 0.12, moss * 0.62);
      float caus = pow(1.0 - abs(2.0 * vn(v_p * 30.0 + vec3(u_time * 0.35, -u_time * 0.28, 0.0)) - 1.0), 7.0);
      float df = max(0.0, dot(F, L) * 0.7 + 0.3) * ss(-0.10, 0.12, up);
      vec3 b = bed * (SUNCOL * df * shade * att * (0.95 + 0.9 * caus) + ambient(F) * 1.6 + vec3(0.05, 0.08, 0.09));
      b += u_glow * moss * (0.10 + 0.9 * max(night * 0.5, cov)) * ss(0.55, 0.85, vn(v_p * 40.0 + vec3(0.0, u_time * 0.2, 0.0)));
      vec3 wall = mix(u_shallow, vec3(0.75, 0.95, 1.0), 0.35) * (SUNCOL * dif * shade * att + ambient(N) * 1.6);
      col = mix(col, wall, ss(0.0, 0.18, op)); col = mix(col, b, ss(0.42, 0.80, op));
      col += vec3(0.55, 0.62, 0.66) * (SUNCOL * dif * shade * min(att, 1.0) * 0.6 + 0.12) * ss(0.02, 0.12, op) * ss(0.36, 0.18, op) * (0.55 + 0.45 * sin(v_p.x * 90.0 + u_time * 3.0));
    }
  }
  o = vec4(tone(col), 1.0);
})";

static const char* LIT_VS = R"(
layout(location=0) in vec3 a_p; layout(location=1) in vec3 a_n; layout(location=2) in vec4 a_c;
layout(location=3) in vec4 i_0; layout(location=4) in vec4 i_1; layout(location=5) in vec4 i_2;
layout(location=6) in vec4 i_c; layout(location=7) in vec4 i_e;
uniform mat4 u_vp, u_model; uniform float u_flora, u_time, u_R; uniform vec3 u_C; uniform vec4 u_touch[4];
out vec3 v_w, v_n, v_c, v_l; out vec4 v_e; out float v_win;
void main(){
  vec4 p = vec4(a_p, 1.0);
  vec4 w = u_model * vec4(dot(i_0, p), dot(i_1, p), dot(i_2, p), 1.0);
  if (u_flora > 0.5 && a_p.y > 0.05) {  // il bosco respira, e si piega sotto la mano
    vec3 n = normalize(w.xyz - u_C); float y = min(a_p.y, 1.2);
    vec3 b = cross(n, vec3(0.3, 0.8, 0.5)) * (sin(u_time * 1.6 + dot(i_e.xyz, vec3(9.0, 5.0, 7.0))) * 0.0022 * u_R);
    for (int i = 0; i < 4; i++) if (u_touch[i].w > 0.0) { vec3 d = w.xyz - u_touch[i].xyz; d -= n * dot(d, n); float l = length(d); b += d / max(l, 1e-4) * ss(0.034, 0.004, length(w.xyz - u_touch[i].xyz)) * u_touch[i].w * 0.034 * u_R; b -= n * ss(0.030, 0.0, length(w.xyz - u_touch[i].xyz)) * u_touch[i].w * 0.018 * u_R; }
    w.xyz += b * y;
  }
  v_w = w.xyz; v_l = a_p;
  v_n = mat3(u_model) * vec3(dot(i_0.xyz, a_n), dot(i_1.xyz, a_n), dot(i_2.xyz, a_n));
  v_c = a_c.rgb * mix(i_c.rgb, vec3(1.0), step(0.25, a_c.a));  // alpha 0 = colorabile, .5 = fisso, 1 = finestra
  v_win = step(0.75, a_c.a);
  v_e = i_e;
  gl_Position = u_vp * w;
})";

static const char* LIT_FS = R"(
in vec3 v_w, v_n, v_c, v_l; in vec4 v_e; in float v_win;
uniform float u_flora; out vec4 o;
void main(){
  vec4 E = u_flora > 0.5 ? vec4(0.0) : v_e;  // per le piante quei numeri sono la posizione sul mondo
  vec3 N = normalize(v_n), V = normalize(u_eye - v_w), L = u_sun - v_w; float d = length(L); L /= max(d, 1e-4);
  if (E.w > 0.5 && u_flora < 0.5) { vec4 cl = u_cloud[int(E.w + 0.5) - 1]; vec3 o = (v_w - cl.xyz) / cl.w; N = normalize(N * 0.75 + o * 1.25); }
  float s = planetShadow(v_w, L), att = clamp(u_sunK * u_sunK / (d * d), 0.0, 1.7);
  float wrap = mix(0.18, 0.75, E.y);
  float dif = max(0.0, (dot(N, L) + wrap) / (1.0 + wrap));
  vec3 base = mix(v_c, vec3(dot(v_c, vec3(0.33))), E.z), G = vec3(0.0);
  if (u_flora > 0.5) {  // piante del mondo in mano: neve sulle chiome, luce propria al buio
    vec3 n = normalize(v_w - u_C), p = v_e.xyz; float cov = coverAt(n), nt = 1.0 - ss(-0.12, 0.16, dot(n, L));
    base = mix(base, vec3(0.86, 0.92, 1.0), ss(-0.30, -0.46, climate(normalize(p), 0.1)) * ss(0.1, 0.6, dot(N, n)));
    s *= 1.0 - 0.95 * cov; G = u_glow * max(nt * 0.05, cov) * (0.25 + 0.9 * clamp(v_l.y, 0.0, 1.2)) * (1.0 - v_win);
  }
  vec3 col = base * (SUNCOL * dif * s * att + ambient(N) * (1.0 + E.y * 1.6));
  if (E.w < -0.5 && u_flora < 0.5) {  // cose tenute tra le dita: una lampada morbida le segue ovunque
    vec3 K = normalize(vec3(0.35, 0.90, 0.45));
    float k = max(0.0, dot(N, K) * 0.7 + 0.3), sp = pow(max(0.0, dot(N, normalize(K + V))), 40.0);
    col = base * (SUNCOL * (k * 0.62 + dif * min(att, 0.5) * 0.5) + vec3(0.15, 0.15, 0.20)) + vec3(0.22) * sp;
  }
  float rim = pow(1.0 - max(0.0, dot(N, V)), 3.0);
  col += rim * mix(vec3(0.02, 0.025, 0.05), u_atmo * 0.16 * (0.25 + s), E.y);
  float night = 1.0 - s * ss(-0.1, 0.25, dot(normalize(v_w - u_C), L));
  col = mix(col, mix(vec3(0.05, 0.06, 0.09), vec3(1.7, 0.82, 0.22), night), v_win);
  col += G;
  if (E.x > 0.0 && u_flora < 0.5) {
    float n = sin(v_l.x * 7.0 + u_time * 1.3) * sin(v_l.y * 8.0 - u_time) * sin(v_l.z * 6.0 + u_time * 0.7);
    col = mix(col, v_c * (0.85 + 0.25 * n + 0.5 * (1.0 - rim)) * E.x, min(1.0, E.x));
  }
  o = vec4(tone(col), 1.0);
})";

// Fiumi: la corrente scorre lungo il nastro, bianca dove cade.
static const char* WATER_VS = R"(
layout(location=0) in vec3 a_p; layout(location=1) in vec3 a_n; layout(location=2) in vec4 a_u; layout(location=3) in vec3 a_c;
uniform mat4 u_vp; out vec3 v_w, v_n, v_c; out vec4 v_u;
void main(){ v_w = a_p; v_n = a_n; v_c = a_c; v_u = a_u; gl_Position = u_vp * vec4(a_p, 1.0); gl_Position.z -= 0.00025 * gl_Position.w; })";

static const char* WATER_FS = R"(
in vec3 v_w, v_n, v_c; in vec4 v_u; out vec4 o;
void main(){
  float s = v_u.y, x = v_u.x, fall = v_u.z;
  if (v_u.w < 1.5 && abs(s) > 0.80 + 0.20 * vn(vec3(x * 60.0, s > 0.0 ? 3.0 : 8.0, 1.0))) discard;
  vec3 N = normalize(v_n), V = normalize(u_eye - v_w), L = u_sun - v_w; float d = length(L); L /= d;
  float dif = ss(-0.12, 0.55, dot(N, L)), att = clamp(u_sunK * u_sunK / (d * d), 0.0, 1.7);
  if (v_u.w > 1.5) {   // un lago: acqua ferma, che specchia il cielo
    float w1 = vn(v_w * 260.0 + vec3(u_time * 0.5, 0.0, -u_time * 0.4)), r = abs(s); vec3 H2 = normalize(L + V), N2 = normalize(N + (vec3(w1, vn(v_w * 230.0 - u_time * 0.4), 0.5) - 0.5) * 0.22);
    vec3 cc = mix(v_c * 0.62, v_c * 1.12, ss(0.45, 1.0, r)) * (SUNCOL * dif * att + ambient(N) * 1.5); cc += u_atmo * pow(1.0 - max(0.0, dot(N, V)), 3.0) * 0.5 * (0.2 + dif) + SUNCOL * pow(max(0.0, dot(N2, H2)), 90.0) * dif * 0.9 + u_glow * (1.0 - dif) * 0.06;
    cc = mix(cc, vec3(0.9) * (SUNCOL * dif * att * 0.7 + ambient(N)), ss(0.90, 0.99, r) * 0.55); o = vec4(tone(cc), 1.0); return;
  }
  float a = vn(vec3(s * 1.8, x * 46.0 - u_time * 2.4, 1.0)), b = vn(vec3(s * 3.4 + 5.0, x * 95.0 - u_time * (4.0 + 6.0 * fall), 4.0));
  vec3 base = v_c * (0.72 + 0.62 * a);
  float foam = max(fall * ss(0.28, 0.62, b), ss(0.45, 0.95, abs(s)) * ss(0.52, 0.80, b) * 0.6);
  base = mix(base, vec3(0.92, 0.97, 1.0), foam);
  vec3 H = normalize(L + V);
  vec3 c = base * (SUNCOL * dif * att + ambient(N) * 1.4) + SUNCOL * pow(max(0.0, dot(N, H)), 40.0) * step(0.62, b) * dif * 0.5 + u_glow * (1.0 - dif) * 0.05;
  o = vec4(tone(c), 1.0);
})";

static const char* ATMO_VS = R"(
layout(location=0) in vec4 a_nh;
uniform mat4 u_vp; uniform vec3 u_C; uniform float u_shell;
out vec3 v_w;
void main(){ v_w = u_C + a_nh.xyz * u_shell; gl_Position = u_vp * vec4(v_w, 1.0); })";

static const char* ATMO_FS = R"(
in vec3 v_w; uniform float u_shell, u_life; out vec4 o;
void main(){
  vec3 D = normalize(v_w - u_eye), oc = u_C - u_eye; float t = dot(oc, D);
  vec3 cp = u_eye + D * t; float b = length(cp - u_C);           // distanza minima raggio-centro
  float inside = step(b, u_R);
  vec3 p = inside > 0.5 ? cp - D * sqrt(max(0.0, u_R * u_R - b * b)) : cp;
  float x = (u_shell - b) / (u_shell - u_R);
  float dens = inside > 0.5 ? pow(b / u_R, 7.0) * 0.52 : 0.52 * pow(clamp(x, 0.0, 1.0), 2.0);
  vec3 N = normalize(p - u_C), L = normalize(u_sun - p);
  float sunl = ss(-0.35, 0.55, dot(N, L));
  vec3 c = mix(u_atmo, vec3(1.0, 0.45, 0.20), (1.0 - ss(0.0, 0.45, abs(dot(N, L)))) * 0.45);
  float k = dens * (sunl * 0.95 + 0.05) * (0.40 + 0.60 * u_life);
  o = vec4(c * k, k * 0.35 * u_room);
})";

static const char* NOISE_GLSL = R"(
float h3(vec3 p){ p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float vn(vec3 p){ vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(h3(i), h3(i + vec3(1,0,0)), f.x), mix(h3(i + vec3(0,1,0)), h3(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(h3(i + vec3(0,0,1)), h3(i + vec3(1,0,1)), f.x), mix(h3(i + vec3(0,1,1)), h3(i + vec3(1,1,1)), f.x), f.y), f.z); }
)";

// Dischi: finestre sul cosmo aperte nella stanza, anelli di polvere, vortici.
static const char* DISC_VS = R"(
layout(location=0) in vec2 a_q; layout(location=1) in vec4 i_c; layout(location=2) in vec4 i_n; layout(location=3) in vec4 i_a; layout(location=4) in vec4 i_b;
uniform mat4 u_vp; out vec2 v_q; out vec3 v_w; flat out vec4 v_n, v_a, v_b, v_o;
void main(){
  vec3 n = normalize(i_n.xyz), t = normalize(cross(abs(n.y) < 0.9 ? vec3(0,1,0) : vec3(1,0,0), n)), b = cross(n, t);
  v_q = a_q; v_n = vec4(n, i_n.w); v_a = i_a; v_b = i_b; v_o = i_c; v_w = i_c.xyz + (t * a_q.x + b * a_q.y) * i_c.w; gl_Position = u_vp * vec4(v_w, 1.0);
})";

static const char* DISC_FS = R"(
in vec2 v_q; in vec3 v_w; flat in vec4 v_n, v_a, v_b, v_o;   // n.w = stile, a = colore + apertura, b = colore 2 + seme
uniform samplerCube u_sky; out vec4 o;
vec3 space(vec3 D){
  vec3 c = texture(u_sky, D).rgb * 5.0 + vec3(0.004, 0.005, 0.016);
  for (int i = 0; i < 2; i++) { vec3 g = D * (i == 0 ? 42.0 : 85.0), k = floor(g); float h = h3(k + 7.0); vec3 f = fract(g) - 0.5 - (vec3(h3(k + 1.0), h3(k + 2.0), h3(k + 3.0)) - 0.5) * 0.6;
    if (h > 0.90) c += mix(vec3(0.7, 0.85, 1.0), vec3(1.0, 0.85, 0.6), h3(k + 5.0)) * ss(0.20, 0.0, length(f)) * (h - 0.88) * 9.0 * (0.7 + 0.3 * sin(u_time * 2.0 + h * 90.0)); }
  return c;
}
void main(){
  float r = length(v_q), a = atan(v_q.y, v_q.x); int st = int(v_n.w + 0.5); vec3 E = v_w - u_eye, D = normalize(E); vec2 dir = v_q / max(r, 1e-4);
  if (st == 0) {        // portale
    float w = 0.90 * v_a.w + 0.022 * sin(a * 5.0 + u_time * 2.3) + 0.016 * sin(a * 9.0 - u_time * 3.1 + v_b.w);
    if (r > w) discard;
    float x = r / max(w, 1e-3), sw = vn(vec3(dir * 2.2, x * 3.5 - u_time * 0.9 + v_b.w)), arms = pow(vn(vec3(dir * 1.7 + 4.0, log(x + 0.05) * 2.2 + u_time * 0.55)), 2.0);
    vec3 c = space(D); c += v_b.rgb * arms * ss(0.15, 0.95, x) * 0.55; c += v_a.rgb * (pow(x, 7.0) * (0.8 + 0.9 * sw) + pow(x, 40.0) * 2.0);
    o = vec4(tone(c), 1.0);
  } else if (st == 1) { // anelli di polvere attorno a un pianeta
    if (r > 0.99 || r < 0.56) discard;
    float x = (r - 0.56) / 0.43, bnd = 0.35 + 0.65 * vn(vec3(r * 46.0, v_b.w, 0.0)); bnd *= ss(0.0, 0.08, x) * ss(1.0, 0.88, x) * (1.0 - 0.85 * ss(0.035, 0.0, abs(x - 0.62)));
    vec3 L = normalize(u_sun - v_w), oc = v_o.xyz - v_w; float t = dot(oc, L), sh = t > 0.0 ? ss(0.42, 0.50, length(oc - L * t) / v_o.w) : 1.0; float att = clamp(u_sunK * u_sunK / dot(u_sun - v_w, u_sun - v_w), 0.25, 1.4);
    vec3 c = mix(v_a.rgb, v_b.rgb, vn(vec3(r * 21.0, 3.0, v_b.w))) * (0.16 + 1.15 * sh * att); float al = bnd * v_a.w; o = vec4(tone(c) * al, al);
  } else if (st == 3) { // arcobaleno
    if (r > 0.995 || r < 0.74) discard; float x = (r - 0.74) / 0.255, y = sin(a);
    vec3 c = clamp(vec3(1.5 - abs(4.0 * (1.0 - x) - 0.4), 1.5 - abs(4.0 * (1.0 - x) - 1.8), 1.6 - abs(4.0 * (1.0 - x) - 3.1)), 0.0, 1.0); c.r += 0.45 * ss(0.10, 0.0, x);
    float k = ss(0.0, 0.16, x) * ss(1.0, 0.84, x) * ss(0.02, 0.50, y) * v_a.w; o = vec4(c * k * 0.85, k * 0.10);
  } else {              // disco di accrescimento
    if (r > 0.99 || r < 0.20) discard;
    // Il centro gira piu' in fretta del bordo: due disegni sfasati si danno il cambio prima di attorcigliarsi troppo.
    float x = (r - 0.20) / 0.79, f = 0.0;
    for (int i = 0; i < 2; i++) { float ph = fract(u_time / 5.0 + 0.5 * float(i)), sp = ph * 7.5 / (0.30 + r) + float(i) * 2.0;
      f += (vn(vec3(cos(a + sp) * 3.0, sin(a + sp) * 3.0, r * 9.0)) * 0.7 + vn(vec3(cos(a + sp * 1.2) * 7.0, sin(a + sp * 1.2) * 7.0, r * 15.0)) * 0.3) * (1.0 - abs(2.0 * ph - 1.0)); }
    float k = ss(0.0, 0.07, x) * pow(1.0 - x, 1.7) * (0.35 + 1.3 * f) * v_a.w; vec3 c = mix(vec3(1.0, 0.95, 0.85), mix(v_a.rgb, v_b.rgb, x), ss(0.0, 0.30, x)) * k * 1.6; o = vec4(tone(c), min(1.0, k * 0.5));
  }
})";

static const char* POINT_VS = R"(
layout(location=0) in vec2 a_q; layout(location=1) in vec4 i_p; layout(location=2) in vec4 i_c;
uniform mat4 u_vp; uniform vec3 u_right, u_up; uniform float u_gain;
out vec2 v_q; out vec4 v_c; flat out float v_gas;   // misura negativa = sbuffo di gas, senza nucleo
void main(){ v_q = a_q; v_c = i_c * u_gain; v_gas = step(i_p.w, 0.0); gl_Position = u_vp * vec4(i_p.xyz + (u_right * a_q.x + u_up * a_q.y) * abs(i_p.w), 1.0); })";

static const char* POINT_FS = R"(
in vec2 v_q; in vec4 v_c; flat in float v_gas; out vec4 o;
void main(){ float r2 = dot(v_q, v_q); if (r2 > 1.0) discard; float e = 1.0 - r2;
  float g = v_gas > 0.5 ? e * e * 0.55 : e * e * e * 0.40 + exp(-r2 * 22.0); o = vec4(v_c.rgb * v_c.a * g, 0.0); })";

static const char* LINE_VS = R"(
layout(location=0) in vec2 a_q; layout(location=1) in vec4 i_a; layout(location=2) in vec4 i_b; layout(location=3) in vec4 i_c;
uniform mat4 u_vp; uniform vec3 u_eye;
out float v_x; out vec4 v_c;
void main(){
  vec3 p = mix(i_a.xyz, i_b.xyz, a_q.y); vec3 d = i_b.xyz - i_a.xyz;
  vec3 s = cross(d, u_eye - p); float l = length(s); s = l > 1e-9 ? s / l : vec3(0.0);
  v_x = a_q.x; v_c = i_c;
  if (abs(i_a.w - i_b.w) > 0.02 * max(i_a.w, i_b.w)) v_c.a *= 1.0 - a_q.y;  // i raggi conici svaniscono in punta
  gl_Position = u_vp * vec4(p + s * a_q.x * mix(i_a.w, i_b.w, a_q.y), 1.0);
})";

static const char* LINE_FS = R"(
in float v_x; in vec4 v_c; out vec4 o;
void main(){ float x2 = v_x * v_x; float g = (1.0 - x2) * 0.30 + exp(-x2 * 14.0); o = vec4(v_c.rgb * v_c.a * g, 0.0); })";

static const char* SKYBAKE_VS = R"(
layout(location=0) in vec2 a_q; uniform mat3 u_face; out vec3 v_d;
void main(){ v_d = u_face * vec3(a_q, 1.0); gl_Position = vec4(a_q, 0.0, 1.0); })";

static const char* SKYBAKE_FS = R"(
in vec3 v_d; out vec4 o;
float h3(vec3 p){ p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float vn(vec3 p){ vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(h3(i), h3(i + vec3(1,0,0)), f.x), mix(h3(i + vec3(0,1,0)), h3(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(h3(i + vec3(0,0,1)), h3(i + vec3(1,0,1)), f.x), mix(h3(i + vec3(0,1,1)), h3(i + vec3(1,1,1)), f.x), f.y), f.z); }
float fbm(vec3 p){ float a = 0.5, s = 0.0; for (int i = 0; i < 6; i++) { s += a * vn(p); p = p * 2.03 + 17.1; a *= 0.5; } return s; }
void main(){
  vec3 d = normalize(v_d);
  vec3 w = vec3(fbm(d * 2.2 + 4.0), fbm(d * 2.2 + 11.0), fbm(d * 2.2 + 23.0));
  float n = fbm(d * 2.6 + w * 1.9), m = fbm(d * 3.4 - w * 1.4 + 9.0);
  float band = exp(-pow(dot(d, normalize(vec3(0.35, 0.86, -0.36))) * 2.1, 2.0));
  vec3 c = mix(vec3(0.0030, 0.0035, 0.0110), vec3(0.0100, 0.0070, 0.0260), d.y * 0.5 + 0.5);
  c += vec3(0.046, 0.018, 0.084) * ss(0.42, 0.80, n) * (0.18 + band);
  c += vec3(0.012, 0.060, 0.090) * ss(0.45, 0.82, m) * (0.20 + band * 0.9);
  c += vec3(0.130, 0.050, 0.045) * pow(ss(0.50, 0.86, n * 0.6 + m * 0.5), 2.0) * band;
  o = vec4(c, 1.0);
})";

static const char* SKY_VS = R"(
layout(location=0) in vec2 a_q; uniform vec4 u_tan; uniform mat3 u_rot; out vec3 v_d;
void main(){ vec2 t = a_q * 0.5 + 0.5; v_d = u_rot * vec3(mix(u_tan.x, u_tan.y, t.x), mix(u_tan.z, u_tan.w, t.y), -1.0); gl_Position = vec4(a_q, 0.99999, 1.0); })";

static const char* SKY_FS = R"(
in vec3 v_d; uniform samplerCube u_sky; uniform float u_room, u_flash; uniform vec4 u_tint; out vec4 o;
void main(){
  vec3 c = texture(u_sky, v_d).rgb; c = mix(c, u_tint.rgb * dot(c, vec3(0.45, 0.35, 0.40)) * 1.9, u_tint.w);
  float dn = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
  c = max(vec3(0.0), c + dn * 0.0012) + vec3(1.0, 0.93, 0.85) * u_flash * 0.9;
  float k = 1.0 - u_room; o = vec4(min(c, vec3(1.0)) * k + vec3(1.0, 0.93, 0.85) * u_flash * u_room * 0.5, k);
})";

// ---------------------------------------------------------------- stato GL

static std::string g_err;
const char* rendererError() { return g_err.c_str(); }

namespace {

struct Prog {
  GLuint id = 0;
  std::map<std::string, GLint> loc;
  GLint u(const char* n) {
    auto it = loc.find(n);
    if (it != loc.end()) return it->second;
    return loc[n] = glGetUniformLocation(id, n);
  }
  void m4(const char* n, const M4& m) { glUniformMatrix4fv(u(n), 1, GL_FALSE, m.m); }
  void v3(const char* n, V3 v) { glUniform3f(u(n), v.x, v.y, v.z); }
  void f(const char* n, float v) { glUniform1f(u(n), v); }
};

GLuint compile(GLenum type, const std::string& src) {
  GLuint s = glCreateShader(type);
  const char* p = src.c_str();
  glShaderSource(s, 1, &p, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048] = {0};
    glGetShaderInfoLog(s, sizeof log - 1, nullptr, log);
    g_err += std::string("shader: ") + log + "\n";
  }
  return s;
}

Prog link(const char* vs, const char* fs, bool light) {
  Prog p;
  p.id = glCreateProgram();
  std::string head = GLSL_HEAD;
  GLuint a = compile(GL_VERTEX_SHADER, head + vs), b = compile(GL_FRAGMENT_SHADER, head + (light ? std::string(LIGHT_GLSL) + NOISE_GLSL : std::string()) + fs);
  glAttachShader(p.id, a);
  glAttachShader(p.id, b);
  glLinkProgram(p.id);
  GLint ok = 0;
  glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048] = {0};
    glGetProgramInfoLog(p.id, sizeof log - 1, nullptr, log);
    g_err += std::string("link: ") + log + "\n";
  }
  glDeleteShader(a);
  glDeleteShader(b);
  return p;
}

struct Mesh { GLuint vbo = 0; GLsizei n = 0; };
Mesh meshes[MESH_COUNT];
GLuint planetVbo, planetDyn, planetIbo, quadVbo, ptsVbo, linesVbo, starsVbo, instVbo[2][MESH_COUNT], atmoVbo, atmoIbo, vao, skyTex;
GLsizei planetIdx, atmoIdx, starsN;
size_t planetVerts;
size_t nPts, nLines, nInst[2][MESH_COUNT];
Prog pPlanet, pLit, pAtmo, pPoint, pLine, pSky, pBake, pDisc, pWater;
GLuint waterVbo; size_t nWater;
GLuint discVbo, miniIbo, miniGeo[MINI_SLOTS], miniDyn[MINI_SLOTS];
GLsizei miniIdx;
size_t nDiscs, nWindows, miniVerts;

void buildMeshes() {
  Builder b[MESH_COUNT];
  buildMeshList(b);
  for (int i = 0; i < MESH_COUNT; i++) {
    glGenBuffers(1, &meshes[i].vbo);
    glBindBuffer(GL_ARRAY_BUFFER, meshes[i].vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(b[i].v.size() * sizeof(MV)), b[i].v.data(), GL_STATIC_DRAW);
    meshes[i].n = (GLsizei)b[i].v.size();
  }
}

void bakeSky() {
  const int S = 512;
  GLint prevFbo = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
  glGenTextures(1, &skyTex);
  glBindTexture(GL_TEXTURE_CUBE_MAP, skyTex);
  glTexStorage2D(GL_TEXTURE_CUBE_MAP, 1, GL_SRGB8_ALPHA8, S, S);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  GLuint fbo;
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(0, 0, S, S);
  glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
  glUseProgram(pBake.id);
  glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  // Basi delle sei facce (s, t, asse maggiore) secondo la convenzione GL.
  const float F[6][9] = {{0, 0, -1, 0, -1, 0, 1, 0, 0}, {0, 0, 1, 0, -1, 0, -1, 0, 0}, {1, 0, 0, 0, 0, 1, 0, 1, 0},
                         {1, 0, 0, 0, 0, -1, 0, -1, 0}, {1, 0, 0, 0, -1, 0, 0, 0, 1}, {-1, 0, 0, 0, -1, 0, 0, 0, -1}};
  for (int i = 0; i < 6; i++) {
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + (GLenum)i, skyTex, 0);
    glUniformMatrix3fv(pBake.u("u_face"), 1, GL_FALSE, F[i]);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }
  glDisableVertexAttribArray(0);
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
  glDeleteFramebuffers(1, &fbo);
}

void attr(GLuint i, GLint n, GLenum type, bool normd, size_t stride, size_t off, int div) {
  glEnableVertexAttribArray(i);
  glVertexAttribPointer(i, n, type, normd ? GL_TRUE : GL_FALSE, (GLsizei)stride, (const void*)off);
  glVertexAttribDivisor(i, (GLuint)div);
}
void attrOff(int n) { for (int i = 0; i < n; i++) { glVertexAttribDivisor((GLuint)i, 0); glDisableVertexAttribArray((GLuint)i); } }

void common(Prog& p, const DrawList& d, const M4& vp, V3 eye) {
  glUseProgram(p.id);
  p.m4("u_vp", vp);
  p.v3("u_eye", eye); p.v3("u_sun", d.sun); p.v3("u_C", d.C);
  p.v3("u_star", d.starCol); p.f("u_R", d.R); p.f("u_sunK", d.sunK); p.f("u_time", d.time); p.f("u_room", d.room); p.f("u_flash", d.flash);
  float c[12];
  for (int i = 0; i < 3; i++) { c[i * 4] = d.clouds[i].x; c[i * 4 + 1] = d.clouds[i].y; c[i * 4 + 2] = d.clouds[i].z; c[i * 4 + 3] = d.cloudR[i]; }
  glUniform4fv(p.u("u_cloud"), 3, c);
}

void skin(Prog& p, const PlanetSkin& k) {
  p.v3("u_atmo", k.pal.atmo); p.v3("u_glow", k.glow); p.f("u_temp", k.temp); p.f("u_life", k.life);
  glUniform4f(p.u("u_tide"), k.tide.x, k.tide.y, k.tide.z, k.tideAmp);
  const float c[8] = {k.cov[0].x, k.cov[0].y, k.cov[0].z, k.covK[0], k.cov[1].x, k.cov[1].y, k.cov[1].z, k.covK[1]};
  glUniform4fv(p.u("u_cov"), 2, c);
  float o[16]; for (int i = 0; i < 4; i++) { o[i * 4] = k.oasis[i].x; o[i * 4 + 1] = k.oasis[i].y; o[i * 4 + 2] = k.oasis[i].z; o[i * 4 + 3] = k.oasisK[i]; }
  glUniform4fv(p.u("u_oas"), 4, o);
}

void drawInst(int space) {
  for (int i = 0; i < MESH_COUNT; i++) {
    if (!nInst[space][i]) continue;
    glBindBuffer(GL_ARRAY_BUFFER, meshes[i].vbo);
    attr(0, 3, GL_FLOAT, false, sizeof(MV), 0, 0);
    attr(1, 3, GL_FLOAT, false, sizeof(MV), offsetof(MV, n), 0);
    attr(2, 4, GL_UNSIGNED_BYTE, true, sizeof(MV), offsetof(MV, c), 0);
    glBindBuffer(GL_ARRAY_BUFFER, instVbo[space][i]);
    for (int k = 0; k < 5; k++) attr((GLuint)(3 + k), 4, GL_FLOAT, false, sizeof(Inst), (size_t)k * 16, 1);
    glDrawArraysInstanced(GL_TRIANGLES, 0, meshes[i].n, (GLsizei)nInst[space][i]);
  }
  attrOff(8);
}

}  // namespace


bool rendererInit(const IcoMesh& planet) {
  g_err.clear();
  pPlanet = link(PLANET_VS, PLANET_FS, true);
  pLit = link(LIT_VS, LIT_FS, true);
  pAtmo = link(ATMO_VS, ATMO_FS, true);
  pPoint = link(POINT_VS, POINT_FS, false);
  pLine = link(LINE_VS, LINE_FS, false);
  pSky = link(SKY_VS, SKY_FS, false);
  pBake = link(SKYBAKE_VS, SKYBAKE_FS, false);
  pDisc = link(DISC_VS, DISC_FS, true);
  pWater = link(WATER_VS, WATER_FS, true);
  if (!g_err.empty()) return false;

  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  const float q[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
  const float lq[8] = {-1, 0, 1, 0, -1, 1, 1, 1};
  glGenBuffers(1, &quadVbo);
  glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
  float both[16];
  std::copy(q, q + 8, both);
  std::copy(lq, lq + 8, both + 8);
  glBufferData(GL_ARRAY_BUFFER, sizeof both, both, GL_STATIC_DRAW);

  planetVerts = planet.v.size();
  planetIdx = (GLsizei)planet.idx.size();
  glGenBuffers(1, &planetVbo);
  glGenBuffers(1, &planetDyn);
  glGenBuffers(1, &planetIbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, planetIbo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(planet.idx.size() * 4), planet.idx.data(), GL_STATIC_DRAW);

  IcoMesh a = makeIco(4);  // serve all'atmosfera e ai mondi piccoli della galassia
  miniVerts = a.v.size(); miniIdx = (GLsizei)a.idx.size();
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
  std::vector<float> av;
  for (V3 p : a.v) { av.push_back(p.x); av.push_back(p.y); av.push_back(p.z); av.push_back(0); }
  glGenBuffers(1, &atmoVbo);
  glBindBuffer(GL_ARRAY_BUFFER, atmoVbo);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(av.size() * 4), av.data(), GL_STATIC_DRAW);
  glGenBuffers(1, &atmoIbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, atmoIbo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(a.idx.size() * 4), a.idx.data(), GL_STATIC_DRAW);
  atmoIdx = (GLsizei)a.idx.size();

  std::vector<GPoint> st;
  Rng g(77);
  for (int i = 0; i < 1700; i++) {
    float mag = std::pow(g.f(), 7.f), t = g.f();
    V3 c = t < .25f ? V3{1, .78f, .6f} : t < .6f ? V3{1, 1, 1} : V3{.65f, .80f, 1};
    st.push_back({g.dir() * 40.f, .055f + .20f * mag, c.x, c.y, c.z, .22f + .9f * mag + .25f * g.f()});
  }
  starsN = (GLsizei)st.size();
  glGenBuffers(1, &starsVbo);
  glBindBuffer(GL_ARRAY_BUFFER, starsVbo);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(st.size() * sizeof(GPoint)), st.data(), GL_STATIC_DRAW);

  glGenBuffers(1, &ptsVbo);
  glGenBuffers(1, &linesVbo);
  glGenBuffers(1, &waterVbo);
  glGenBuffers(MINI_SLOTS, miniGeo);
  glGenBuffers(MINI_SLOTS, miniDyn);
  glGenBuffers(1, &miniIbo);
  glGenBuffers(1, &discVbo);
  for (auto& s : instVbo) glGenBuffers(MESH_COUNT, s);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, miniIbo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(a.idx.size() * 4), a.idx.data(), GL_STATIC_DRAW);
  buildMeshes();
  bakeSky();
  GLenum e = glGetError();
  if (e) { g_err = "GL error in init: " + std::to_string(e); return false; }
  return true;
}

void rendererUpload(DrawList& d) {
  glBindVertexArray(vao);
  auto up = [](GLuint b, const void* p, size_t n, GLenum use) { glBindBuffer(GL_ARRAY_BUFFER, b); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)n, p, use); };
  if (d.geoDirty && d.geo) { up(planetVbo, d.geo, planetVerts * 16, GL_STATIC_DRAW); d.geoDirty = false; }
  if (d.dynDirty && d.dyn) { up(planetDyn, d.dyn, planetVerts * 4, GL_DYNAMIC_DRAW); d.dynDirty = false; }
  nPts = d.pts.size();
  nLines = d.lines.size();
  if (nPts) up(ptsVbo, d.pts.data(), nPts * sizeof(GPoint), GL_STREAM_DRAW);
  // Le finestre opache prima, gli anelli trasparenti dopo.
  std::stable_partition(d.discs.begin(), d.discs.end(), [](const Disc& k) { return !k.soft(); });
  nWindows = 0; for (const Disc& k : d.discs) nWindows += !k.soft();
  nDiscs = d.discs.size();
  if (nDiscs) up(discVbo, d.discs.data(), nDiscs * sizeof(Disc), GL_STREAM_DRAW);
  for (const Mini& m : d.minis) {
    if (*m.newGeo) { up(miniGeo[m.slot], m.geo, miniVerts * 16, GL_STATIC_DRAW); *m.newGeo = false; }
    if (*m.newDyn) { up(miniDyn[m.slot], m.dyn, miniVerts * 4, GL_DYNAMIC_DRAW); *m.newDyn = false; }
  }
  nWater = d.water.size();
  if (nWater) up(waterVbo, d.water.data(), nWater * sizeof(WaterV), GL_STREAM_DRAW);
  if (nLines) up(linesVbo, d.lines.data(), nLines * sizeof(GLine), GL_STREAM_DRAW);
  for (int i = 0; i < MESH_COUNT; i++) {
    nInst[0][i] = d.world[i].size();
    if (nInst[0][i]) up(instVbo[0][i], d.world[i].data(), nInst[0][i] * sizeof(Inst), GL_STREAM_DRAW);
    if (d.planetDirty) {
      nInst[1][i] = d.planet[i].size();
      if (nInst[1][i]) up(instVbo[1][i], d.planet[i].data(), nInst[1][i] * sizeof(Inst), GL_DYNAMIC_DRAW);
    }
  }
  d.planetDirty = false;
}

void rendererDraw(const DrawList& d, const M4& view, const M4& proj, V3 eye) {
  const M4 vp = proj * view;
  const V3 right{view.m[0], view.m[4], view.m[8]}, up{view.m[1], view.m[5], view.m[9]};
  glBindVertexArray(vao);
  glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
  glDisable(GL_BLEND); glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  // Pianeti: quello in mano, dettagliato, e quelli della galassia, con la stessa pelle
  common(pPlanet, d, vp, eye);
  const float dip[8] = {d.dip[0].x, d.dip[0].y, d.dip[0].z, d.dipR[0], d.dip[1].x, d.dip[1].y, d.dip[1].z, d.dipR[1]}, none[12] = {0};
  glUniform4fv(pPlanet.u("u_dip"), 2, dip);
  float rp[16]; for (int i = 0; i < 4; i++) { rp[i * 4] = d.rip[i].x; rp[i * 4 + 1] = d.rip[i].y; rp[i * 4 + 2] = d.rip[i].z; rp[i * 4 + 3] = d.ripT[i]; }
  glUniform4fv(pPlanet.u("u_rip"), 4, rp); glUniform1fv(pPlanet.u("u_rk"), 4, d.ripK);
  auto planet = [&](const PlanetSkin& k, const M4& model, GLuint geo, GLuint dyn, GLuint ibo, GLsizei n) {
    skin(pPlanet, k);
    pPlanet.m4("u_model", model);
    pPlanet.v3("u_soil", k.pal.soil); pPlanet.v3("u_rock", k.pal.rock); pPlanet.v3("u_grass", k.pal.grass);
    pPlanet.v3("u_lush", k.pal.lush); pPlanet.v3("u_deep", k.pal.deep); pPlanet.v3("u_shallow", k.pal.shallow);
    glBindBuffer(GL_ARRAY_BUFFER, geo); attr(0, 4, GL_FLOAT, false, 16, 0, 0);
    glBindBuffer(GL_ARRAY_BUFFER, dyn); attr(1, 4, GL_UNSIGNED_BYTE, true, 4, 0, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glDrawElements(GL_TRIANGLES, n, GL_UNSIGNED_INT, nullptr);
  };
  if (d.showMain) planet(d.skin, d.planetM, planetVbo, planetDyn, planetIbo, planetIdx);
  if (!d.minis.empty()) { glUniform4fv(pPlanet.u("u_cloud"), 3, none); glUniform4fv(pPlanet.u("u_dip"), 2, none); glUniform1fv(pPlanet.u("u_rk"), 4, none); }  // ombre delle nuvole e mare aperto sono solo del mondo in mano
  for (const Mini& m : d.minis) { pPlanet.v3("u_C", m.C); pPlanet.f("u_R", m.R); planet(m.skin, m.model, miniGeo[m.slot], miniDyn[m.slot], miniIbo, miniIdx); }
  attrOff(2);

  // Mesh istanziate
  common(pLit, d, vp, eye);
  skin(pLit, d.skin);
  float tc[16]; for (int i = 0; i < 4; i++) { tc[i * 4] = d.touch[i].x; tc[i * 4 + 1] = d.touch[i].y; tc[i * 4 + 2] = d.touch[i].z; tc[i * 4 + 3] = d.touchK[i]; }
  glUniform4fv(pLit.u("u_touch"), 4, tc);
  if (d.showMain) { pLit.f("u_flora", 1); pLit.m4("u_model", d.planetM); drawInst(1); }
  pLit.f("u_flora", 0); pLit.m4("u_model", M4{});
  drawInst(0);

  auto discs = [&](size_t from, size_t n) {
    if (!n) return;
    common(pDisc, d, vp, eye);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_CUBE_MAP, skyTex); glUniform1i(pDisc.u("u_sky"), 0);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo); attr(0, 2, GL_FLOAT, false, 0, 0, 0);
    glBindBuffer(GL_ARRAY_BUFFER, discVbo);
    for (int k = 0; k < 4; k++) attr((GLuint)(1 + k), 4, GL_FLOAT, false, sizeof(Disc), from * sizeof(Disc) + (size_t)k * 16, 1);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)n);
    attrOff(5);
  };
  glDisable(GL_CULL_FACE);
  if (nWater) {
    common(pWater, d, vp, eye); skin(pWater, d.skin);
    glBindBuffer(GL_ARRAY_BUFFER, waterVbo);
    attr(0, 3, GL_FLOAT, false, sizeof(WaterV), offsetof(WaterV, p), 0); attr(1, 3, GL_FLOAT, false, sizeof(WaterV), offsetof(WaterV, n), 0);
    attr(2, 4, GL_FLOAT, false, sizeof(WaterV), offsetof(WaterV, u), 0); attr(3, 3, GL_FLOAT, false, sizeof(WaterV), offsetof(WaterV, c), 0);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)nWater);
    attrOff(4);
  }
  discs(0, nWindows);

  // Cielo, solo dove non c'e' altro
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glUseProgram(pSky.id);
  const float* p = proj.m;
  glUniform4f(pSky.u("u_tan"), (p[8] - 1) / p[0], (p[8] + 1) / p[0], (p[9] - 1) / p[5], (p[9] + 1) / p[5]);
  const float r3[9] = {view.m[0], view.m[4], view.m[8], view.m[1], view.m[5], view.m[9], view.m[2], view.m[6], view.m[10]};
  glUniformMatrix3fv(pSky.u("u_rot"), 1, GL_FALSE, r3);
  pSky.f("u_room", d.room); pSky.f("u_flash", d.flash); glUniform4f(pSky.u("u_tint"), d.skyTint.x, d.skyTint.y, d.skyTint.z, d.skyK);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_CUBE_MAP, skyTex);
  glUniform1i(pSky.u("u_sky"), 0);
  glBindBuffer(GL_ARRAY_BUFFER, quadVbo); attr(0, 2, GL_FLOAT, false, 0, 0, 0);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  // Tutto cio' che e' luce si somma
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  discs(nWindows, nDiscs - nWindows);
  glBlendFunc(GL_ONE, GL_ONE);
  auto points = [&](GLuint vbo, GLsizei n, const M4& m, float gain) {
    if (!n || gain <= .003f) return;
    glUseProgram(pPoint.id);
    pPoint.m4("u_vp", m); pPoint.v3("u_right", right); pPoint.v3("u_up", up); pPoint.f("u_gain", gain);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo); attr(0, 2, GL_FLOAT, false, 0, 0, 0);
    glBindBuffer(GL_ARRAY_BUFFER, vbo); attr(1, 4, GL_FLOAT, false, sizeof(GPoint), 0, 1); attr(2, 4, GL_FLOAT, false, sizeof(GPoint), 16, 1);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, n);
    attrOff(3);
  };
  M4 vr = view;
  vr.m[12] = vr.m[13] = vr.m[14] = 0;
  points(starsVbo, starsN, proj * vr, 1 - d.room);

  glEnable(GL_CULL_FACE);
  common(pAtmo, d, vp, eye);
  glBindBuffer(GL_ARRAY_BUFFER, atmoVbo); attr(0, 4, GL_FLOAT, false, 16, 0, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, atmoIbo);
  if (d.showMain) { skin(pAtmo, d.skin); pAtmo.f("u_shell", d.R * 1.20f); glDrawElements(GL_TRIANGLES, atmoIdx, GL_UNSIGNED_INT, nullptr); }
  for (const Mini& m : d.minis) { skin(pAtmo, m.skin); pAtmo.v3("u_C", m.C); pAtmo.f("u_R", m.R); pAtmo.f("u_shell", m.R * 1.22f); glDrawElements(GL_TRIANGLES, atmoIdx, GL_UNSIGNED_INT, nullptr); }
  attrOff(1);
  glDisable(GL_CULL_FACE);

  points(ptsVbo, (GLsizei)nPts, vp, 1);
  if (nLines) {
    glUseProgram(pLine.id);
    pLine.m4("u_vp", vp); pLine.v3("u_eye", eye);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo); attr(0, 2, GL_FLOAT, false, 0, 32, 0);
    glBindBuffer(GL_ARRAY_BUFFER, linesVbo);
    for (int k = 0; k < 3; k++) attr((GLuint)(1 + k), 4, GL_FLOAT, false, sizeof(GLine), (size_t)k * 16, 1);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)nLines);
    attrOff(4);
  }
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

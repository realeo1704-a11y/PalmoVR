#include "render.h"

#include <GLES3/gl3.h>

#include <cstddef>
#include <cstdio>
#include <map>
#include <string>

// ---------------------------------------------------------------- shader

#define GLSL_HEAD "#version 300 es\nprecision highp float;\n"

static const char* LIGHT_GLSL = R"(
uniform vec3 u_eye, u_sun, u_C, u_atmo;
uniform float u_R, u_sunK, u_time, u_room, u_flash;
uniform vec4 u_cloud[3];
// Ombra del pianeta su un punto qualunque del sistema.
float planetShadow(vec3 p, vec3 L){
  vec3 oc = u_C - p; float t = dot(oc, L);
  if (t <= 0.0) return 1.0;
  return smoothstep(u_R * 0.90, u_R * 1.05, length(oc - L * t));
}
float cloudShadow(vec3 p, vec3 L){
  float s = 1.0;
  for (int i = 0; i < 3; i++) {
    vec3 oc = u_cloud[i].xyz - p; float t = dot(oc, L);
    if (t > 0.0 && u_cloud[i].w > 0.0) s *= 1.0 - 0.6 * (1.0 - smoothstep(u_cloud[i].w * 0.35, u_cloud[i].w * 1.15, length(oc - L * t)));
  }
  return s;
}
vec3 ambient(vec3 N){
  vec3 cosmo = mix(vec3(0.030, 0.030, 0.070), vec3(0.075, 0.095, 0.180), N.y * 0.5 + 0.5);
  return mix(cosmo, vec3(0.20, 0.20, 0.22), u_room);
}
const vec3 SUNCOL = vec3(1.55, 1.36, 1.10);
vec3 tone(vec3 c){ c += vec3(1.0, 0.93, 0.85) * u_flash; return 1.0 - exp(-c * 1.35); }
)";

static const char* PLANET_VS = R"(
layout(location=0) in vec4 a_nh;
layout(location=1) in vec4 a_dyn;
uniform mat4 u_vp, u_model;
out vec3 v_w, v_n, v_p; out vec4 v_d; out float v_h;
void main(){
  float h = a_nh.w;
  float r = 1.0 + (h > 0.0 ? 0.010 * min(1.0, h * 25.0) + 0.15 * pow(h, 1.35) : 0.0);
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
float hash(vec3 p){ return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
void main(){
  vec3 V = normalize(u_eye - v_w), L = u_sun - v_w; float d = length(L); L /= d;
  float up = dot(v_n, L);
  float shade = planetShadow(v_w + v_n * u_R * 0.01, L) * cloudShadow(v_w, L);
  float att = clamp(u_sunK * u_sunK / (d * d), 0.0, 1.9);
  float night = 1.0 - smoothstep(-0.12, 0.16, up);
  float life = v_d.x, moist = v_d.y, burn = v_d.z, glow = v_d.w;
  vec3 col;
  if (v_h > 0.0) {
    vec3 N = normalize(cross(dFdx(v_w), dFdy(v_w)));
    if (dot(N, V) < 0.0) N = -N;
    N = normalize(mix(N, v_n, 0.35));
    float g = hash(floor(v_p * 46.0));
    float hh = v_h + (g - 0.5) * 0.05;
    vec3 base = mix(u_soil, u_rock, smoothstep(0.22, 0.55, hh));
    base = mix(base, u_soil * vec3(1.18, 1.10, 0.92), 1.0 - smoothstep(0.015, 0.05, v_h));
    base *= mix(1.0, 0.58, moist * (1.0 - life));
    vec3 green = mix(u_grass, u_lush, smoothstep(0.35, 0.95, life + (g - 0.5) * 0.35));
    float cover = smoothstep(0.06, 0.42, life + (g - 0.5) * 0.12) * (1.0 - smoothstep(0.50, 0.72, hh));
    base = mix(base, green, cover);
    base = mix(base, vec3(0.86, 0.90, 0.97), smoothstep(0.62, 0.74, hh) * (0.35 + 0.65 * moist));
    base = mix(base, vec3(0.045, 0.030, 0.028), burn * 0.92);
    base *= 0.93 + 0.14 * g;
    float dif = max(0.0, dot(N, L) * 0.85 + 0.15) * smoothstep(-0.10, 0.12, up);
    col = base * (SUNCOL * dif * shade * att + ambient(N));
    col += vec3(1.0, 0.28, 0.05) * burn * burn * smoothstep(0.55, 1.0, g) * (0.7 + 0.3 * sin(u_time * 5.0 + g * 40.0));
    col += vec3(1.0, 0.62, 0.22) * glow * night * 0.55;
  } else {
    vec3 q = v_p * 26.0; float t = u_time * 0.9;
    vec3 w = vec3(sin(q.y * 1.3 + t) + sin(q.z * 2.1 - t * 1.3), sin(q.z * 1.1 - t * 0.8) + sin(q.x * 1.9 + t), sin(q.x * 1.4 + t * 1.1) + sin(q.y * 2.3 - t));
    vec3 N = normalize(v_n + mat3(u_model) * w / u_R * 0.013);
    float depth = smoothstep(0.0, 0.42, -v_h);
    vec3 base = mix(u_shallow, u_deep, depth);
    base = mix(vec3(dot(base, vec3(0.33))) * vec3(0.80, 0.86, 0.95), base, 0.45 + 0.55 * u_life);
    float dif = max(0.0, dot(N, L) * 0.8 + 0.2) * smoothstep(-0.12, 0.12, up);
    float fres = pow(1.0 - max(0.0, dot(N, V)), 4.0);
    vec3 H = normalize(L + V);
    float nh = max(0.0, dot(N, H));
    float glint = step(0.93, hash(floor(v_p * 60.0) + floor(u_time * 3.0 + hash(floor(v_p * 60.0)) * 7.0))) * pow(nh, 40.0);
    float spec = pow(nh, 420.0) * 1.5 + pow(nh, 50.0) * 0.16 + glint * 0.32;
    col = base * (SUNCOL * dif * shade * att + ambient(N) * 1.2);
    col += SUNCOL * spec * shade * min(att, 1.3) * smoothstep(-0.05, 0.1, up);
    col += u_atmo * fres * (0.05 + 0.35 * dif * shade);
    float foam = smoothstep(0.80, 1.0, sin(v_h * 95.0 + u_time * 1.4 + hash(floor(v_p * 14.0)) * 2.0)) * (1.0 - smoothstep(0.0, 0.10, -v_h));
    foam = max(foam * 0.55, 1.0 - smoothstep(0.0, 0.012, -v_h));
    col = mix(col, vec3(0.9) * (SUNCOL * dif * shade * att * 0.75 + ambient(N)), foam * 0.65);
    col += vec3(1.0, 0.62, 0.22) * glow * night * 0.30;
  }
  o = vec4(tone(col), 1.0);
})";

static const char* LIT_VS = R"(
layout(location=0) in vec3 a_p; layout(location=1) in vec3 a_n; layout(location=2) in vec4 a_c;
layout(location=3) in vec4 i_0; layout(location=4) in vec4 i_1; layout(location=5) in vec4 i_2;
layout(location=6) in vec4 i_c; layout(location=7) in vec4 i_e;
uniform mat4 u_vp, u_model;
out vec3 v_w, v_n, v_c, v_l; out vec4 v_e; out float v_win;
void main(){
  vec4 p = vec4(a_p, 1.0);
  vec4 w = u_model * vec4(dot(i_0, p), dot(i_1, p), dot(i_2, p), 1.0);
  v_w = w.xyz; v_l = a_p;
  v_n = mat3(u_model) * vec3(dot(i_0.xyz, a_n), dot(i_1.xyz, a_n), dot(i_2.xyz, a_n));
  v_c = a_c.rgb * mix(i_c.rgb, vec3(1.0), step(0.25, a_c.a));  // alpha 0 = colorabile, .5 = fisso, 1 = finestra
  v_win = step(0.75, a_c.a);
  v_e = i_e;
  gl_Position = u_vp * w;
})";

static const char* LIT_FS = R"(
in vec3 v_w, v_n, v_c, v_l; in vec4 v_e; in float v_win;
out vec4 o;
void main(){
  vec3 N = normalize(v_n), V = normalize(u_eye - v_w), L = u_sun - v_w; float d = length(L); L /= max(d, 1e-4);
  if (v_e.w > 0.5) { vec4 cl = u_cloud[int(v_e.w + 0.5) - 1]; vec3 o = (v_w - cl.xyz) / cl.w; N = normalize(N * 0.75 + o * 1.25); }
  float s = planetShadow(v_w, L), att = clamp(u_sunK * u_sunK / (d * d), 0.0, 1.7);
  float wrap = mix(0.18, 0.75, v_e.y);
  float dif = max(0.0, (dot(N, L) + wrap) / (1.0 + wrap));
  vec3 base = mix(v_c, vec3(dot(v_c, vec3(0.33))), v_e.z);
  vec3 col = base * (SUNCOL * dif * s * att + ambient(N) * (1.0 + v_e.y * 1.6));
  float rim = pow(1.0 - max(0.0, dot(N, V)), 3.0);
  col += rim * mix(vec3(0.02, 0.025, 0.05), u_atmo * 0.16 * (0.25 + s), v_e.y);
  float night = 1.0 - s * smoothstep(-0.1, 0.25, dot(normalize(v_w - u_C), L));
  col = mix(col, mix(vec3(0.05, 0.06, 0.09), vec3(1.7, 0.82, 0.22), night), v_win);
  if (v_e.x > 0.0) {
    float n = sin(v_l.x * 7.0 + u_time * 1.3) * sin(v_l.y * 8.0 - u_time) * sin(v_l.z * 6.0 + u_time * 0.7);
    col = mix(col, v_c * (0.85 + 0.25 * n + 0.5 * (1.0 - rim)) * v_e.x, min(1.0, v_e.x));
  }
  o = vec4(tone(col), 1.0);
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
  float sunl = smoothstep(-0.35, 0.55, dot(N, L));
  vec3 c = mix(u_atmo, vec3(1.0, 0.45, 0.20), (1.0 - smoothstep(0.0, 0.45, abs(dot(N, L)))) * 0.45);
  float k = dens * (sunl * 0.95 + 0.05) * (0.40 + 0.60 * u_life);
  o = vec4(c * k, k * 0.35 * u_room);
})";

static const char* POINT_VS = R"(
layout(location=0) in vec2 a_q; layout(location=1) in vec4 i_p; layout(location=2) in vec4 i_c;
uniform mat4 u_vp; uniform vec3 u_right, u_up; uniform float u_gain;
out vec2 v_q; out vec4 v_c;
void main(){ v_q = a_q; v_c = i_c * u_gain; gl_Position = u_vp * vec4(i_p.xyz + (u_right * a_q.x + u_up * a_q.y) * i_p.w, 1.0); })";

static const char* POINT_FS = R"(
in vec2 v_q; in vec4 v_c; out vec4 o;
void main(){ float r2 = dot(v_q, v_q); if (r2 > 1.0) discard; float e = 1.0 - r2;
  float g = e * e * 0.35 + exp(-r2 * 22.0); o = vec4(v_c.rgb * v_c.a * g, 0.0); })";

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
  c += vec3(0.046, 0.018, 0.084) * smoothstep(0.42, 0.80, n) * (0.18 + band);
  c += vec3(0.012, 0.060, 0.090) * smoothstep(0.45, 0.82, m) * (0.20 + band * 0.9);
  c += vec3(0.130, 0.050, 0.045) * pow(smoothstep(0.50, 0.86, n * 0.6 + m * 0.5), 2.0) * band;
  o = vec4(c, 1.0);
})";

static const char* SKY_VS = R"(
layout(location=0) in vec2 a_q; uniform vec4 u_tan; uniform mat3 u_rot; out vec3 v_d;
void main(){ vec2 t = a_q * 0.5 + 0.5; v_d = u_rot * vec3(mix(u_tan.x, u_tan.y, t.x), mix(u_tan.z, u_tan.w, t.y), -1.0); gl_Position = vec4(a_q, 0.99999, 1.0); })";

static const char* SKY_FS = R"(
in vec3 v_d; uniform samplerCube u_sky; uniform float u_room, u_flash; out vec4 o;
void main(){
  vec3 c = texture(u_sky, v_d).rgb;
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
  GLuint a = compile(GL_VERTEX_SHADER, head + vs), b = compile(GL_FRAGMENT_SHADER, head + (light ? LIGHT_GLSL : "") + fs);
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

struct MV { V3 p, n; uint8_t c[4]; };

struct Builder {
  std::vector<MV> v;
  M4 xf;          // trasformazione corrente
  V3 col{1, 1, 1};
  float mask = 0; // 0 colorabile, .5 fisso, 1 finestra
  V3 T(V3 p) const { return {xf.m[0] * p.x + xf.m[4] * p.y + xf.m[8] * p.z + xf.m[12], xf.m[1] * p.x + xf.m[5] * p.y + xf.m[9] * p.z + xf.m[13], xf.m[2] * p.x + xf.m[6] * p.y + xf.m[10] * p.z + xf.m[14]}; }
  void put(V3 p, V3 n) {
    MV m{p, n, {}};
    float c[4] = {col.x, col.y, col.z, mask};
    for (int i = 0; i < 4; i++) m.c[i] = (uint8_t)(sat(c[i]) * 255.f + .5f);
    v.push_back(m);
  }
  void tri(V3 a, V3 b, V3 c) { a = T(a); b = T(b); c = T(c); V3 n = norm(cross(b - a, c - a)); put(a, n); put(b, n); put(c, n); }
  void quad(V3 a, V3 b, V3 c, V3 d) { tri(a, b, c); tri(a, c, d); }
  void color(float r, float g, float b, float m = .5f) { col = lin(r, g, b); mask = m; }
  // Tronco di cono lungo y; r1 = 0 -> cono.
  void frustum(float r0, float r1, float y0, float y1, int n, bool cap = true) {
    for (int i = 0; i < n; i++) {
      float a = 2 * PI * i / n, b = 2 * PI * (i + 1) / n;
      V3 p0{std::cos(a) * r0, y0, -std::sin(a) * r0}, p1{std::cos(b) * r0, y0, -std::sin(b) * r0};
      V3 q0{std::cos(a) * r1, y1, -std::sin(a) * r1}, q1{std::cos(b) * r1, y1, -std::sin(b) * r1};
      if (r1 > 0) quad(p0, p1, q1, q0); else tri(p0, p1, {0, y1, 0});
      if (cap) { tri({0, y0, 0}, p1, p0); if (r1 > 0) tri({0, y1, 0}, q0, q1); }
    }
  }
  void box(V3 a, V3 b) {
    V3 p[8];
    for (int i = 0; i < 8; i++) p[i] = {i & 1 ? b.x : a.x, i & 2 ? b.y : a.y, i & 4 ? b.z : a.z};
    quad(p[4], p[5], p[7], p[6]); quad(p[1], p[0], p[2], p[3]); quad(p[5], p[1], p[3], p[7]);
    quad(p[0], p[4], p[6], p[2]); quad(p[6], p[7], p[3], p[2]); quad(p[0], p[1], p[5], p[4]);
  }
  void ball(int sub, V3 c, V3 r, float jitter = 0, bool smoothN = false, uint32_t seed = 3) {
    IcoMesh m = makeIco(sub);
    Rng g(seed);
    std::vector<float> k(m.v.size());
    for (float& x : k) x = 1 + g.f(-jitter, jitter);
    auto P = [&](uint32_t i) { return c + m.v[i] * r * k[i]; };
    for (size_t i = 0; i < m.idx.size(); i += 3) {
      uint32_t a = m.idx[i], b = m.idx[i + 1], d = m.idx[i + 2];
      if (smoothN) { put(T(P(a)), m.v[a]); put(T(P(b)), m.v[b]); put(T(P(d)), m.v[d]); }
      else tri(P(a), P(b), P(d));
    }
  }
};

struct Mesh { GLuint vbo = 0; GLsizei n = 0; };
Mesh meshes[MESH_COUNT];
GLuint planetVbo, planetDyn, planetIbo, quadVbo, ptsVbo, linesVbo, starsVbo, instVbo[2][MESH_COUNT], atmoVbo, atmoIbo, vao, skyTex;
GLsizei planetIdx, atmoIdx, starsN;
size_t planetVerts;
size_t nPts, nLines, nInst[2][MESH_COUNT];
Prog pPlanet, pLit, pAtmo, pPoint, pLine, pSky, pBake;

void buildMeshes() {
  Builder b[MESH_COUNT];
  { Builder& m = b[M_CONIFER]; m.color(.42f, .30f, .22f); m.frustum(.09f, .07f, 0, .3f, 5, false);
    m.color(.95f, .95f, .95f, 0); m.frustum(.42f, .10f, .22f, .62f, 7); m.color(1, 1, 1, 0); m.frustum(.33f, 0, .50f, 1.15f, 7); }
  { Builder& m = b[M_ROUND]; m.color(.45f, .32f, .24f); m.frustum(.09f, .07f, 0, .45f, 5, false);
    m.color(1, 1, 1, 0); m.ball(1, {0, .70f, 0}, {.40f, .36f, .40f}, .10f); }
  { Builder& m = b[M_PALM]; m.color(.60f, .46f, .32f); m.frustum(.07f, .045f, 0, .85f, 5, false); m.color(1, 1, 1, 0);
    for (int i = 0; i < 6; i++) { float a = 2 * PI * i / 6; V3 d{std::cos(a), 0, std::sin(a)}, s{-std::sin(a), 0, std::cos(a)}; V3 o{0, .85f, 0}, k = d * .32f + V3{0, .98f, 0}, t = d * .58f + V3{0, .74f, 0};
      m.tri(o, k + s * .10f, k - s * .10f); m.tri(o, k - s * .10f, k + s * .10f); m.tri(k - s * .10f, k + s * .10f, t); m.tri(k + s * .10f, k - s * .10f, t); } }
  { Builder& m = b[M_HOUSE]; m.color(.96f, .92f, .84f); m.box({-.34f, -.2f, -.28f}, {.34f, .42f, .28f});
    m.color(1, 1, 1, 0);
    V3 A{-.42f, .40f, -.36f}, B{.42f, .40f, -.36f}, C{.42f, .40f, .36f}, D{-.42f, .40f, .36f}, E{-.42f, .78f, 0}, F{.42f, .78f, 0};
    m.quad(D, C, F, E); m.quad(B, A, E, F); m.tri(A, D, E); m.tri(C, B, F); m.quad(A, B, C, D);
    m.color(1, .8f, .4f, 1);
    for (float s : {-1.f, 1.f}) for (float x : {-.17f, .17f}) { float z = s * .285f; V3 p{x - .07f, .10f, z}, q{x + .07f, .10f, z}, r{x + .07f, .28f, z}, t{x - .07f, .28f, z}; if (s > 0) m.quad(p, q, r, t); else m.quad(q, p, t, r); }
    for (float s : {-1.f, 1.f}) { float x = s * .345f; V3 p{x, .10f, .08f}, q{x, .10f, -.08f}, r{x, .28f, -.08f}, t{x, .28f, .08f}; if (s > 0) m.quad(p, q, r, t); else m.quad(q, p, t, r); } }
  { Builder& m = b[M_LIGHTHOUSE]; for (int i = 0; i < 4; i++) { if (i & 1) m.color(.86f, .22f, .20f); else m.color(.96f, .95f, .92f); m.frustum(.24f - .03f * i, .21f - .03f * i, i * .36f, (i + 1) * .36f, 8, false); }
    m.color(1, .85f, .5f, 1); m.frustum(.10f, .10f, 1.44f, 1.62f, 8); m.color(.30f, .28f, .32f); m.frustum(.17f, 0, 1.62f, 1.82f, 8); }
  { Builder& m = b[M_BOAT]; m.color(.55f, .33f, .22f); V3 f{0, .10f, .55f}, k{0, .10f, -.40f};
    V3 l{.17f, .12f, -.05f}, r{-.17f, .12f, -.05f}, d{0, -.10f, .02f};
    m.tri(f, l, r); m.tri(k, r, l); m.tri(f, d, l); m.tri(f, r, d); m.tri(k, l, d); m.tri(k, d, r);
    m.color(1, 1, 1, 0); V3 t{0, .92f, .02f}, s0{0, .18f, .02f}, s1{.10f, .20f, -.36f}, j{-.04f, .20f, .42f};
    m.tri(t, s0, s1); m.tri(t, s1, s0); m.tri(t, j, s0); m.tri(t, s0, j); }
  { Builder& m = b[M_WHALE];
    const int NR = 9, NS = 8; const float zs[NR] = {.50f, .44f, .30f, .12f, -.06f, -.22f, -.34f, -.44f, -.50f}, rs[NR] = {.02f, .11f, .17f, .185f, .165f, .12f, .075f, .040f, .02f};
    auto P = [&](int i, int j) { float a = 2 * PI * j / NS; return V3{std::cos(a) * rs[i], std::sin(a) * rs[i] * .92f + (zs[i] < 0 ? zs[i] * zs[i] * .25f : 0), zs[i]}; };
    for (int i = 0; i + 1 < NR; i++) for (int j = 0; j < NS; j++) { if (j >= NS / 2 && zs[i] > -.3f) m.color(.90f, .94f, .97f); else m.color(.22f, .36f, .54f); m.quad(P(i, j), P(i, j + 1), P(i + 1, j + 1), P(i + 1, j)); }
    m.color(.18f, .30f, .47f);
    for (float s : {-1.f, 1.f}) { V3 a{0, .06f, -.46f}, c{s * .24f, .09f, -.62f}, e{0, .07f, -.56f}; m.tri(a, c, e); m.tri(a, e, c); V3 p{s * .14f, -.05f, .20f}, q{s * .36f, -.14f, .02f}, r{s * .13f, -.05f, .06f}; m.tri(p, q, r); m.tri(p, r, q); } }
  { Builder& m = b[M_BALLOON]; m.color(1, 1, 1, 0); m.ball(1, {0, .75f, 0}, {.36f, .40f, .36f}); m.frustum(.09f, .26f, .28f, .50f, 7, false); m.color(.55f, .38f, .24f); m.box({-.08f, 0, -.08f}, {.08f, .13f, .08f});
    m.color(1, .7f, .3f, 1); m.frustum(.045f, 0, .15f, .30f, 5); }
  { Builder& m = b[M_ROCKET]; m.color(.95f, .95f, .97f); m.frustum(.14f, .20f, .12f, .40f, 10); m.frustum(.20f, .17f, .40f, .80f, 10, false); m.color(.90f, .26f, .24f); m.frustum(.17f, 0, .80f, 1.15f, 10, false);
    for (int i = 0; i < 3; i++) { float a = 2 * PI * i / 3; V3 d{std::cos(a), 0, std::sin(a)}; V3 p = d * .15f + V3{0, .42f, 0}, q = d * .36f, r = d * .14f + V3{0, .14f, 0}; m.tri(p, q, r); m.tri(p, r, q); }
    m.color(.6f, .9f, 1, 1); for (float s : {-1.f, 1.f}) { float z = s * .205f; V3 p{-.06f, .54f, z}, q{.06f, .54f, z}, r{.06f, .66f, z}, t{-.06f, .66f, z}; if (s > 0) m.quad(p, q, r, t); else m.quad(q, p, t, r); } }
  { Builder& m = b[M_BALL]; m.color(1, 1, 1, 0); m.ball(3, {0, 0, 0}, {1, 1, 1}, 0, true); }
  { Builder& m = b[M_ROCK]; m.color(.55f, .42f, .40f); m.ball(1, {0, 0, 0}, {1, .86f, .92f}, .20f, false, 11); }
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
  p.v3("u_eye", eye); p.v3("u_sun", d.sun); p.v3("u_C", d.C); p.v3("u_atmo", d.pal.atmo);
  p.f("u_R", d.R); p.f("u_sunK", d.sunK); p.f("u_time", d.time); p.f("u_room", d.room); p.f("u_flash", d.flash); p.f("u_life", d.life);
  float c[12];
  for (int i = 0; i < 3; i++) { c[i * 4] = d.clouds[i].x; c[i * 4 + 1] = d.clouds[i].y; c[i * 4 + 2] = d.clouds[i].z; c[i * 4 + 3] = d.cloudR[i]; }
  glUniform4fv(p.u("u_cloud"), 3, c);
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

  IcoMesh a = makeIco(4);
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
  for (auto& s : instVbo) glGenBuffers(MESH_COUNT, s);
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

  // Pianeta
  common(pPlanet, d, vp, eye);
  pPlanet.m4("u_model", d.planetM);
  pPlanet.v3("u_soil", d.pal.soil); pPlanet.v3("u_rock", d.pal.rock); pPlanet.v3("u_grass", d.pal.grass);
  pPlanet.v3("u_lush", d.pal.lush); pPlanet.v3("u_deep", d.pal.deep); pPlanet.v3("u_shallow", d.pal.shallow);
  glBindBuffer(GL_ARRAY_BUFFER, planetVbo); attr(0, 4, GL_FLOAT, false, 16, 0, 0);
  glBindBuffer(GL_ARRAY_BUFFER, planetDyn); attr(1, 4, GL_UNSIGNED_BYTE, true, 4, 0, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, planetIbo);
  glDrawElements(GL_TRIANGLES, planetIdx, GL_UNSIGNED_INT, nullptr);
  attrOff(2);

  // Mesh istanziate
  common(pLit, d, vp, eye);
  pLit.m4("u_model", d.planetM);
  drawInst(1);
  pLit.m4("u_model", M4{});
  drawInst(0);

  // Cielo, solo dove non c'e' altro
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glUseProgram(pSky.id);
  const float* p = proj.m;
  glUniform4f(pSky.u("u_tan"), (p[8] - 1) / p[0], (p[8] + 1) / p[0], (p[9] - 1) / p[5], (p[9] + 1) / p[5]);
  const float r3[9] = {view.m[0], view.m[4], view.m[8], view.m[1], view.m[5], view.m[9], view.m[2], view.m[6], view.m[10]};
  glUniformMatrix3fv(pSky.u("u_rot"), 1, GL_FALSE, r3);
  pSky.f("u_room", d.room); pSky.f("u_flash", d.flash);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_CUBE_MAP, skyTex);
  glUniform1i(pSky.u("u_sky"), 0);
  glBindBuffer(GL_ARRAY_BUFFER, quadVbo); attr(0, 2, GL_FLOAT, false, 0, 0, 0);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  // Tutto cio' che e' luce si somma
  glEnable(GL_BLEND);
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
  pAtmo.f("u_shell", d.R * 1.20f);
  glBindBuffer(GL_ARRAY_BUFFER, atmoVbo); attr(0, 4, GL_FLOAT, false, 16, 0, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, atmoIbo);
  glDrawElements(GL_TRIANGLES, atmoIdx, GL_UNSIGNED_INT, nullptr);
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

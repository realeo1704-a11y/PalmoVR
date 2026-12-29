#include "flat.h"

#include <GLES3/gl3.h>

V3 flatEye{0, 0, 0};
Q flatRot = axisAngle({1, 0, 0}, -.11f);
float flatHalf = 27.f, flatAlpha = 0;  // mezzo campo visivo in gradi; 1 = lascia trasparente la stanza (servono al video)

namespace {

GLuint fboMs, rbColor, rbDepth, fboRes, tex, post, vbo, vaoPost;
int W = 0, H = 0;

void tangents(int w, int h, float& tx, float& ty) {
  ty = std::tan(flatHalf * PI / 180);
  float a = (float)w / (float)std::max(1, h);
  tx = ty * a;
  const float minX = std::tan(std::min(24.f, flatHalf) * PI / 180);  // in verticale allarga, cosi' il sistema resta visibile
  if (tx < minX) { tx = minX; ty = tx / a; }
}

void resize(int w, int h) {
  if (w == W && h == H) return;
  W = w; H = h;
  if (!fboMs) { glGenFramebuffers(1, &fboMs); glGenFramebuffers(1, &fboRes); glGenRenderbuffers(1, &rbColor); glGenRenderbuffers(1, &rbDepth); }
  if (tex) glDeleteTextures(1, &tex);
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexStorage2D(GL_TEXTURE_2D, 1, GL_SRGB8_ALPHA8, w, h);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindRenderbuffer(GL_RENDERBUFFER, rbColor);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_SRGB8_ALPHA8, w, h);
  glBindRenderbuffer(GL_RENDERBUFFER, rbDepth);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, w, h);
  glBindFramebuffer(GL_FRAMEBUFFER, fboMs);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rbColor);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rbDepth);
  glBindFramebuffer(GL_FRAMEBUFFER, fboRes);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
}

GLuint sh(GLenum t, const char* s) { GLuint i = glCreateShader(t); glShaderSource(i, 1, &s, nullptr); glCompileShader(i); return i; }

}  // namespace

bool flatInit() {
  post = glCreateProgram();
  glAttachShader(post, sh(GL_VERTEX_SHADER, "#version 300 es\nlayout(location=0) in vec2 q; out vec2 t; void main(){ t = q * 0.5 + 0.5; gl_Position = vec4(q, 0.0, 1.0); }"));
  glAttachShader(post, sh(GL_FRAGMENT_SHADER,
      "#version 300 es\nprecision highp float; in vec2 t; uniform sampler2D s; uniform float a; out vec4 o;"
      "void main(){ vec4 q = texture(s, t); vec3 c = q.rgb; c = mix(c * 12.92, 1.055 * pow(max(c, vec3(1e-5)), vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c)); o = vec4(c, mix(1.0, q.a, a)); }"));
  glLinkProgram(post);
  GLint ok = 0;
  glGetProgramiv(post, GL_LINK_STATUS, &ok);
  const float q[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
  glGenVertexArrays(1, &vaoPost);
  glBindVertexArray(vaoPost);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  W = H = 0; fboMs = 0; tex = 0;
  return ok != 0;
}

void flatDraw(Game& g, int w, int h) {
  if (w < 1 || h < 1) return;
  resize(w, h);
  rendererUpload(g.draw);
  glBindFramebuffer(GL_FRAMEBUFFER, fboMs);
  glViewport(0, 0, w, h);
  float tx, ty;
  tangents(w, h, tx, ty);
  rendererDraw(g.draw, viewFromPose(flatEye, flatRot), projTan(-tx, tx, ty, -ty, .02f, 100.f), flatEye);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, fboMs);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fboRes);
  glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, w, h);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glUseProgram(post);
  glUniform1f(glGetUniformLocation(post, "a"), flatAlpha);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, tex);
  glBindVertexArray(vaoPost);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glBindVertexArray(0);
}

void flatFrame(Game& g, int w, int h, float dt, const FlatInput& fi) {
  FrameInput in;
  in.dt = dt;
  in.flat = true;
  in.headPos = flatEye;
  in.headRot = flatRot;
  float tx, ty;
  tangents(w, h, tx, ty);
  in.rayO = flatEye;
  in.rayD = norm(rot(flatRot, {(2 * fi.x / std::max(1, w) - 1) * tx, (1 - 2 * fi.y / std::max(1, h)) * ty, -1}));
  in.press = fi.down;
  in.wheel = fi.wheel;
  g.update(in);
  flatDraw(g, w, h);
}

#include "fx/bloom_pass.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

namespace breakout::fx {

void BloomPass::set_intensity(float intensity) noexcept {
  if (!std::isfinite(intensity)) {
    return;
  }
  intensity_ = std::clamp(intensity, 0.0f, 2.5f);
}

void BloomPass::set_threshold(float threshold) noexcept {
  if (!std::isfinite(threshold)) {
    return;
  }
  threshold_ = std::clamp(threshold, 0.0f, 1.0f);
}

#ifdef __EMSCRIPTEN__

namespace {

constexpr const char* kFullscreenVertexShader = R"(#version 300 es
precision highp float;

out vec2 v_uv;

void main() {
  vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                  (gl_VertexID == 2) ? 3.0 : -1.0);
  v_uv = pos * 0.5 + 0.5;
  gl_Position = vec4(pos, 0.0, 1.0);
}
)";

constexpr const char* kBrightExtractFragmentShader = R"(#version 300 es
precision highp float;

in vec2 v_uv;
uniform sampler2D u_scene;
uniform float u_threshold;

out vec4 frag_color;

void main() {
  vec3 color = texture(u_scene, v_uv).rgb;
  // Max-channel brightness preserves saturated neon hues (magenta, cobalt, orange)
  // while keeping dark arena backgrounds strictly below threshold.
  float brightness = max(max(color.r, color.g), color.b);
  float knee = 0.18;
  float rq = clamp(brightness - u_threshold + knee, 0.0, 2.0 * knee);
  rq = (rq * rq) / max(4.0 * knee, 0.0001);
  float contrib = max(rq, brightness - u_threshold) / max(brightness, 0.0001);
  frag_color = vec4(color * max(contrib, 0.0), 1.0);
}
)";

constexpr const char* kGaussianBlurFragmentShader = R"(#version 300 es
precision highp float;

in vec2 v_uv;
uniform sampler2D u_source;
uniform vec2 u_texel_dir;

out vec4 frag_color;

void main() {
  // Normalized 9-tap separable Gaussian kernel (sigma ~= 2.2).
  vec3 sum = texture(u_source, v_uv).rgb * 0.22702703;
  sum += texture(u_source, v_uv + u_texel_dir * 1.0).rgb * 0.19459459;
  sum += texture(u_source, v_uv - u_texel_dir * 1.0).rgb * 0.19459459;
  sum += texture(u_source, v_uv + u_texel_dir * 2.0).rgb * 0.12162162;
  sum += texture(u_source, v_uv - u_texel_dir * 2.0).rgb * 0.12162162;
  sum += texture(u_source, v_uv + u_texel_dir * 3.0).rgb * 0.05405405;
  sum += texture(u_source, v_uv - u_texel_dir * 3.0).rgb * 0.05405405;
  sum += texture(u_source, v_uv + u_texel_dir * 4.0).rgb * 0.01621622;
  sum += texture(u_source, v_uv - u_texel_dir * 4.0).rgb * 0.01621622;
  frag_color = vec4(sum, 1.0);
}
)";

constexpr const char* kCompositeFragmentShader = R"(#version 300 es
precision highp float;

in vec2 v_uv;
uniform sampler2D u_scene;
uniform sampler2D u_bloom;
uniform float u_intensity;

out vec4 frag_color;

void main() {
  vec3 scene = texture(u_scene, v_uv).rgb;
  vec3 bloom = texture(u_bloom, v_uv).rgb * u_intensity;
  vec3 hdr = scene + bloom;
  // Soft highlight compression above 0.85 preserves midtone contrast and neon saturation.
  vec3 mapped = hdr / (vec3(1.0) + max(hdr - vec3(0.85), vec3(0.0)) * 0.45);
  frag_color = vec4(clamp(mapped, 0.0, 1.0), 1.0);
}
)";

[[nodiscard]] bool create_color_fbo(int width, int height, GLuint& out_fbo, GLuint& out_tex) {
  glGenTextures(1, &out_tex);
  glGenFramebuffers(1, &out_fbo);
  if (out_tex == 0 || out_fbo == 0) {
    return false;
  }

  glBindTexture(GL_TEXTURE_2D, out_tex);
  glTexImage2D(GL_TEXTURE_2D,
               0,
               GL_RGBA8,
               width,
               height,
               0,
               GL_RGBA,
               GL_UNSIGNED_BYTE,
               nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);

  glBindFramebuffer(GL_FRAMEBUFFER, out_fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out_tex, 0);

  const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glBindTexture(GL_TEXTURE_2D, 0);

  return status == GL_FRAMEBUFFER_COMPLETE;
}

}  // namespace

BloomPass::~BloomPass() {
  shutdown();
}

bool BloomPass::init(int width, int height) {
  shutdown();

  std::string err;
  if (!bright_shader_.build(kFullscreenVertexShader, kBrightExtractFragmentShader, &err)) {
    std::fprintf(stderr, "BloomPass: bright-extract shader failed: %s\n", err.c_str());
    shutdown();
    return false;
  }
  if (!blur_shader_.build(kFullscreenVertexShader, kGaussianBlurFragmentShader, &err)) {
    std::fprintf(stderr, "BloomPass: Gaussian blur shader failed: %s\n", err.c_str());
    shutdown();
    return false;
  }
  if (!composite_shader_.build(kFullscreenVertexShader, kCompositeFragmentShader, &err)) {
    std::fprintf(stderr, "BloomPass: composite shader failed: %s\n", err.c_str());
    shutdown();
    return false;
  }

  u_bright_scene_loc_ = bright_shader_.uniform_location("u_scene");
  u_bright_threshold_loc_ = bright_shader_.uniform_location("u_threshold");
  u_blur_source_loc_ = blur_shader_.uniform_location("u_source");
  u_blur_texel_dir_loc_ = blur_shader_.uniform_location("u_texel_dir");
  u_comp_scene_loc_ = composite_shader_.uniform_location("u_scene");
  u_comp_bloom_loc_ = composite_shader_.uniform_location("u_bloom");
  u_comp_intensity_loc_ = composite_shader_.uniform_location("u_intensity");

  if (u_bright_scene_loc_ < 0 || u_bright_threshold_loc_ < 0 || u_blur_source_loc_ < 0 ||
      u_blur_texel_dir_loc_ < 0 || u_comp_scene_loc_ < 0 || u_comp_bloom_loc_ < 0 ||
      u_comp_intensity_loc_ < 0) {
    std::fprintf(stderr, "BloomPass: missing required shader uniform location\n");
    shutdown();
    return false;
  }

  glGenVertexArrays(1, &fullscreen_vao_);
  if (fullscreen_vao_ == 0) {
    std::fprintf(stderr, "BloomPass: failed to allocate fullscreen VAO\n");
    shutdown();
    return false;
  }

  shaders_ready_ = true;
  if (!create_framebuffers(width, height)) {
    std::fprintf(stderr,
                 "BloomPass: offscreen FBO incomplete (%dx%d); falling back to direct rendering\n",
                 width,
                 height);
    return false;
  }

  return true;
}

bool BloomPass::resize(int width, int height) {
  const int safe_w = std::max(1, width);
  const int safe_h = std::max(1, height);
  if (!shaders_ready_) {
    return false;
  }
  if (fbos_ready_ && safe_w == width_ && safe_h == height_) {
    return true;
  }
  if (!fbos_ready_ && safe_w == failed_width_ && safe_h == failed_height_) {
    return false;
  }
  return create_framebuffers(safe_w, safe_h);
}

void BloomPass::shutdown() noexcept {
  destroy_framebuffers(true);
  if (fullscreen_vao_ != 0) {
    glDeleteVertexArrays(1, &fullscreen_vao_);
    fullscreen_vao_ = 0;
  }
  bright_shader_.reset(true);
  blur_shader_.reset(true);
  composite_shader_.reset(true);

  u_bright_scene_loc_ = -1;
  u_bright_threshold_loc_ = -1;
  u_blur_source_loc_ = -1;
  u_blur_texel_dir_loc_ = -1;
  u_comp_scene_loc_ = -1;
  u_comp_bloom_loc_ = -1;
  u_comp_intensity_loc_ = -1;
  shaders_ready_ = false;
  capturing_ = false;
  failed_width_ = 0;
  failed_height_ = 0;
}

void BloomPass::on_context_lost() noexcept {
  destroy_framebuffers(false);
  fullscreen_vao_ = 0;
  bright_shader_.reset(false);
  blur_shader_.reset(false);
  composite_shader_.reset(false);

  u_bright_scene_loc_ = -1;
  u_bright_threshold_loc_ = -1;
  u_blur_source_loc_ = -1;
  u_blur_texel_dir_loc_ = -1;
  u_comp_scene_loc_ = -1;
  u_comp_bloom_loc_ = -1;
  u_comp_intensity_loc_ = -1;
  shaders_ready_ = false;
  capturing_ = false;
  failed_width_ = 0;
  failed_height_ = 0;
}

bool BloomPass::on_context_restored(int width, int height) {
  return init(width, height);
}

bool BloomPass::is_ready() const noexcept {
  return shaders_ready_ && fbos_ready_ && fullscreen_vao_ != 0;
}

bool BloomPass::create_framebuffers(int width, int height) {
  destroy_framebuffers(true);

  const int safe_w = std::max(1, width);
  const int safe_h = std::max(1, height);
  const int half_w = std::max(1, safe_w / 2);
  const int half_h = std::max(1, safe_h / 2);

  const bool scene_ok = create_color_fbo(safe_w, safe_h, scene_fbo_, scene_tex_);
  const bool ping0_ok = scene_ok && create_color_fbo(half_w, half_h, ping_fbo_[0], ping_tex_[0]);
  const bool ping1_ok = ping0_ok && create_color_fbo(half_w, half_h, ping_fbo_[1], ping_tex_[1]);

  if (!ping1_ok) {
    destroy_framebuffers(true);
    failed_width_ = safe_w;
    failed_height_ = safe_h;
    return false;
  }

  width_ = safe_w;
  height_ = safe_h;
  half_width_ = half_w;
  half_height_ = half_h;
  failed_width_ = 0;
  failed_height_ = 0;
  fbos_ready_ = true;
  return true;
}

void BloomPass::destroy_framebuffers(bool delete_gl_objects) noexcept {
  if (delete_gl_objects) {
    if (scene_fbo_ != 0) {
      glDeleteFramebuffers(1, &scene_fbo_);
    }
    if (scene_tex_ != 0) {
      glDeleteTextures(1, &scene_tex_);
    }
    for (std::size_t i = 0; i < ping_fbo_.size(); ++i) {
      if (ping_fbo_[i] != 0) {
        glDeleteFramebuffers(1, &ping_fbo_[i]);
      }
      if (ping_tex_[i] != 0) {
        glDeleteTextures(1, &ping_tex_[i]);
      }
    }
  }
  scene_fbo_ = 0;
  scene_tex_ = 0;
  ping_fbo_ = {{0, 0}};
  ping_tex_ = {{0, 0}};
  width_ = 0;
  height_ = 0;
  half_width_ = 0;
  half_height_ = 0;
  fbos_ready_ = false;
}

bool BloomPass::begin_scene_capture(int fb_width, int fb_height) {
  capturing_ = false;
  if (!enabled_ || !shaders_ready_) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return false;
  }

  if (!resize(fb_width, fb_height) || !is_ready()) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return false;
  }

  glBindFramebuffer(GL_FRAMEBUFFER, scene_fbo_);
  capturing_ = true;
  return true;
}

void BloomPass::end_scene_and_present(int fb_width, int fb_height) {
  if (!capturing_) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return;
  }
  capturing_ = false;

  if (!is_ready()) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return;
  }

  const int out_w = std::max(1, fb_width);
  const int out_h = std::max(1, fb_height);

  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glBindVertexArray(fullscreen_vao_);

  // 1. Bright-extract pass: scene_tex_ -> ping_fbo_[0] (half resolution).
  glBindFramebuffer(GL_FRAMEBUFFER, ping_fbo_[0]);
  glViewport(0, 0, half_width_, half_height_);
  bright_shader_.use();
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, scene_tex_);
  glUniform1i(u_bright_scene_loc_, 0);
  glUniform1f(u_bright_threshold_loc_, threshold_);
  glDrawArrays(GL_TRIANGLES, 0, 3);

  // 2. Ping-pong 9-tap separable Gaussian blur (2 H+V passes for soft neon halo).
  blur_shader_.use();
  glUniform1i(u_blur_source_loc_, 0);
  const float inv_w = 1.0f / static_cast<float>(half_width_);
  const float inv_h = 1.0f / static_cast<float>(half_height_);

  for (int iter = 0; iter < 2; ++iter) {
    // Horizontal blur: ping_tex_[0] -> ping_fbo_[1]
    glBindFramebuffer(GL_FRAMEBUFFER, ping_fbo_[1]);
    glBindTexture(GL_TEXTURE_2D, ping_tex_[0]);
    glUniform2f(u_blur_texel_dir_loc_, inv_w, 0.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Vertical blur: ping_tex_[1] -> ping_fbo_[0]
    glBindFramebuffer(GL_FRAMEBUFFER, ping_fbo_[0]);
    glBindTexture(GL_TEXTURE_2D, ping_tex_[1]);
    glUniform2f(u_blur_texel_dir_loc_, 0.0f, inv_h);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }

  // 3. Final composite pass: scene_tex_ + ping_tex_[0] -> default FBO 0.
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, out_w, out_h);
  composite_shader_.use();
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, scene_tex_);
  glUniform1i(u_comp_scene_loc_, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, ping_tex_[0]);
  glUniform1i(u_comp_bloom_loc_, 1);
  glUniform1f(u_comp_intensity_loc_, intensity_);
  glDrawArrays(GL_TRIANGLES, 0, 3);

  // Restore clean GL state.
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glBindVertexArray(0);
  glUseProgram(0);
}

#else

BloomPass::~BloomPass() {
  shutdown();
}

bool BloomPass::init(int width, int height) {
  width_ = std::max(1, width);
  height_ = std::max(1, height);
  half_width_ = std::max(1, width_ / 2);
  half_height_ = std::max(1, height_ / 2);
  return false;
}

bool BloomPass::resize(int width, int height) {
  width_ = std::max(1, width);
  height_ = std::max(1, height);
  half_width_ = std::max(1, width_ / 2);
  half_height_ = std::max(1, height_ / 2);
  return false;
}

void BloomPass::shutdown() noexcept {
  width_ = 0;
  height_ = 0;
  half_width_ = 0;
  half_height_ = 0;
  capturing_ = false;
}

void BloomPass::on_context_lost() noexcept {
  shutdown();
}

bool BloomPass::on_context_restored(int width, int height) {
  return init(width, height);
}

bool BloomPass::is_ready() const noexcept {
  return false;
}

bool BloomPass::begin_scene_capture(int /*fb_width*/, int /*fb_height*/) {
  capturing_ = false;
  return false;
}

void BloomPass::end_scene_and_present(int /*fb_width*/, int /*fb_height*/) {
  capturing_ = false;
}

#endif

}  // namespace breakout::fx

#pragma once

#include <array>

#ifdef __EMSCRIPTEN__
#include "engine/shader.hpp"

#include <GLES3/gl3.h>
#endif

namespace breakout::fx {

// WebGL2 / GLES 3.00 offscreen FBO + half-resolution separable 9-tap Gaussian bloom pass.
// Falls back cleanly to direct default-FBO rendering when disabled or if FBOs are unsupported.
class BloomPass {
 public:
  BloomPass() = default;
  ~BloomPass();

  BloomPass(const BloomPass&) = delete;
  BloomPass& operator=(const BloomPass&) = delete;

  [[nodiscard]] bool init(int width, int height);
  [[nodiscard]] bool resize(int width, int height);
  void shutdown() noexcept;

  // Drops GL handles without calling glDelete* after WebGL context loss.
  void on_context_lost() noexcept;
  [[nodiscard]] bool on_context_restored(int width, int height);

  void set_enabled(bool enabled) noexcept { enabled_ = enabled; }
  [[nodiscard]] bool enabled() const noexcept { return enabled_; }

  void set_intensity(float intensity) noexcept;
  [[nodiscard]] float intensity() const noexcept { return intensity_; }

  void set_threshold(float threshold) noexcept;
  [[nodiscard]] float threshold() const noexcept { return threshold_; }

  [[nodiscard]] bool is_ready() const noexcept;

  // Binds the offscreen scene FBO if bloom is enabled and ready; returns true when capturing.
  // Falls back gracefully to default FBO 0 (returning false) if disabled or FBO incomplete.
  bool begin_scene_capture(int fb_width, int fb_height);

  // Executes bright-extract, ping-pong Gaussian blur passes, and composites onto default FBO 0.
  void end_scene_and_present(int fb_width, int fb_height);

 private:
  bool enabled_ = true;
  bool capturing_ = false;
  float intensity_ = 0.85f;
  float threshold_ = 0.45f;
  int width_ = 0;
  int height_ = 0;
  int half_width_ = 0;
  int half_height_ = 0;
  int failed_width_ = 0;
  int failed_height_ = 0;

#ifdef __EMSCRIPTEN__
  bool create_framebuffers(int width, int height);
  void destroy_framebuffers(bool delete_gl_objects) noexcept;

  engine::ShaderProgram bright_shader_;
  engine::ShaderProgram blur_shader_;
  engine::ShaderProgram composite_shader_;

  GLint u_bright_scene_loc_ = -1;
  GLint u_bright_threshold_loc_ = -1;
  GLint u_blur_source_loc_ = -1;
  GLint u_blur_texel_dir_loc_ = -1;
  GLint u_comp_scene_loc_ = -1;
  GLint u_comp_bloom_loc_ = -1;
  GLint u_comp_intensity_loc_ = -1;

  GLuint fullscreen_vao_ = 0;
  GLuint scene_fbo_ = 0;
  GLuint scene_tex_ = 0;
  std::array<GLuint, 2> ping_fbo_{{0, 0}};
  std::array<GLuint, 2> ping_tex_{{0, 0}};
  bool shaders_ready_ = false;
  bool fbos_ready_ = false;
#endif
};

}  // namespace breakout::fx

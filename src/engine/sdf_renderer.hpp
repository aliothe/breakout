#pragma once

#include "engine/math.hpp"
#include "engine/render_types.hpp"
#include "engine/shader.hpp"

#include <GLES3/gl3.h>
#include <cstddef>

namespace breakout::engine {

class SdfRenderer {
 public:
  SdfRenderer() = default;
  ~SdfRenderer();

  SdfRenderer(const SdfRenderer&) = delete;
  SdfRenderer& operator=(const SdfRenderer&) = delete;

  [[nodiscard]] bool init(std::size_t initial_instance_capacity = 1024);
  void shutdown() noexcept;

  // Drops GL handles without calling glDelete* after context loss.
  void on_context_lost() noexcept;
  [[nodiscard]] bool on_context_restored();

  void begin_frame(Color letterbox_clear,
                   Color playfield_clear,
                   int framebuffer_width,
                   int framebuffer_height,
                   const LetterboxViewport& viewport) const noexcept;

  void render(const ShapeBatch& batch, const Mat4& projection);

  [[nodiscard]] bool is_ready() const noexcept { return vao_ != 0 && shader_.valid(); }

 private:
  bool ensure_instance_capacity(std::size_t required_count);

  ShaderProgram shader_;
  GLuint vao_ = 0;
  GLuint quad_vbo_ = 0;
  GLuint instance_vbo_ = 0;
  GLint u_projection_loc_ = -1;
  std::size_t instance_capacity_ = 0;
};

}  // namespace breakout::engine

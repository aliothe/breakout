#pragma once

#include <array>
#include <cstdint>

namespace breakout::engine {

struct Vec2 {
  float x = 0.0f;
  float y = 0.0f;
};

struct Color {
  float r = 1.0f;
  float g = 1.0f;
  float b = 1.0f;
  float a = 1.0f;
};

// Column-major 4x4 matrix matching OpenGL / WebGL2 uniform layout.
struct Mat4 {
  std::array<float, 16> m{};

  [[nodiscard]] const float* data() const noexcept { return m.data(); }
};

struct LetterboxViewport {
  int x = 0;
  int y = 0;
  int width = 1;
  int height = 1;
  float scale = 1.0f;
  float virtual_width = 800.0f;
  float virtual_height = 600.0f;
};

[[nodiscard]] Mat4 make_orthographic(float left,
                                     float right,
                                     float bottom,
                                     float top,
                                     float near_z = -1.0f,
                                     float far_z = 1.0f) noexcept;

[[nodiscard]] Vec2 transform_point_2d(const Mat4& mat, Vec2 p) noexcept;

[[nodiscard]] LetterboxViewport compute_letterbox_viewport(int framebuffer_width,
                                                           int framebuffer_height,
                                                           float virtual_width,
                                                           float virtual_height) noexcept;

[[nodiscard]] Vec2 screen_to_virtual(float css_x,
                                     float css_y,
                                     float css_width,
                                     float css_height,
                                     float virtual_width,
                                     float virtual_height) noexcept;

}  // namespace breakout::engine

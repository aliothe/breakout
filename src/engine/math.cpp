#include "engine/math.hpp"

#include <algorithm>
#include <cmath>

namespace breakout::engine {

Mat4 make_orthographic(float left,
                       float right,
                       float bottom,
                       float top,
                       float near_z,
                       float far_z) noexcept {
  Mat4 out{};
  const float rl = right - left;
  const float tb = top - bottom;
  const float fn = far_z - near_z;

  if (std::fabs(rl) < 1e-6f || std::fabs(tb) < 1e-6f || std::fabs(fn) < 1e-6f) {
    out.m[0] = 1.0f;
    out.m[5] = 1.0f;
    out.m[10] = 1.0f;
    out.m[15] = 1.0f;
    return out;
  }

  // Column 0
  out.m[0] = 2.0f / rl;
  // Column 1
  out.m[5] = 2.0f / tb;
  // Column 2
  out.m[10] = -2.0f / fn;
  // Column 3 (translation)
  out.m[12] = -(right + left) / rl;
  out.m[13] = -(top + bottom) / tb;
  out.m[14] = -(far_z + near_z) / fn;
  out.m[15] = 1.0f;
  return out;
}

Vec2 transform_point_2d(const Mat4& mat, Vec2 p) noexcept {
  return Vec2{
      mat.m[0] * p.x + mat.m[4] * p.y + mat.m[12],
      mat.m[1] * p.x + mat.m[5] * p.y + mat.m[13],
  };
}

LetterboxViewport compute_letterbox_viewport(int framebuffer_width,
                                             int framebuffer_height,
                                             float virtual_width,
                                             float virtual_height) noexcept {
  LetterboxViewport vp{};
  vp.virtual_width = std::max(1.0f, virtual_width);
  vp.virtual_height = std::max(1.0f, virtual_height);

  if (framebuffer_width <= 0 || framebuffer_height <= 0) {
    vp.x = 0;
    vp.y = 0;
    vp.width = 1;
    vp.height = 1;
    vp.scale = 1.0f / vp.virtual_width;
    return vp;
  }

  const float fb_w = static_cast<float>(framebuffer_width);
  const float fb_h = static_cast<float>(framebuffer_height);
  const float scale_x = fb_w / vp.virtual_width;
  const float scale_y = fb_h / vp.virtual_height;
  const float scale = std::min(scale_x, scale_y);

  const int view_w = std::max(1, static_cast<int>(std::lround(vp.virtual_width * scale)));
  const int view_h = std::max(1, static_cast<int>(std::lround(vp.virtual_height * scale)));
  const int offset_x = std::max(0, (framebuffer_width - view_w) / 2);
  const int offset_y = std::max(0, (framebuffer_height - view_h) / 2);

  vp.x = offset_x;
  vp.y = offset_y;
  vp.width = std::min(view_w, framebuffer_width);
  vp.height = std::min(view_h, framebuffer_height);
  vp.scale = scale;
  return vp;
}

Vec2 screen_to_virtual(float css_x,
                       float css_y,
                       float css_width,
                       float css_height,
                       float virtual_width,
                       float virtual_height) noexcept {
  const float safe_vw = std::max(1.0f, virtual_width);
  const float safe_vh = std::max(1.0f, virtual_height);
  if (css_width <= 0.0f || css_height <= 0.0f) {
    return Vec2{0.0f, 0.0f};
  }

  const float scale = std::min(css_width / safe_vw, css_height / safe_vh);
  const float view_w = safe_vw * scale;
  const float view_h = safe_vh * scale;
  const float offset_x = (css_width - view_w) * 0.5f;
  const float offset_y = (css_height - view_h) * 0.5f;

  return Vec2{
      (css_x - offset_x) / scale,
      (css_y - offset_y) / scale,
  };
}

}  // namespace breakout::engine

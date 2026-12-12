#include "engine/render_types.hpp"

#include <algorithm>

namespace breakout::engine {

ShapeBatch::ShapeBatch(std::size_t initial_capacity) {
  instances_.reserve(initial_capacity);
}

void ShapeBatch::clear() noexcept {
  instances_.clear();
}

void ShapeBatch::reserve(std::size_t capacity) {
  instances_.reserve(capacity);
}

void ShapeBatch::push_rounded_rect(Vec2 center,
                                   Vec2 size,
                                   Color color,
                                   float corner_radius,
                                   float glow,
                                   float rotation_rad) {
  const float w = std::max(0.0f, size.x);
  const float h = std::max(0.0f, size.y);
  if (w <= 0.0f || h <= 0.0f) {
    return;
  }

  const float max_radius = std::min(w, h) * 0.5f;
  const float clamped_radius = std::clamp(corner_radius, 0.0f, max_radius);

  instances_.push_back(ShapeInstance{
      center.x,
      center.y,
      w,
      h,
      color.r,
      color.g,
      color.b,
      color.a,
      clamped_radius,
      std::max(0.0f, glow),
      rotation_rad,
      static_cast<float>(ShapeKind::RoundedRect),
  });
}

void ShapeBatch::push_circle(Vec2 center, float radius, Color color, float glow) {
  if (radius <= 0.0f) {
    return;
  }

  const float diameter = radius * 2.0f;
  instances_.push_back(ShapeInstance{
      center.x,
      center.y,
      diameter,
      diameter,
      color.r,
      color.g,
      color.b,
      color.a,
      radius,
      std::max(0.0f, glow),
      0.0f,
      static_cast<float>(ShapeKind::Circle),
  });
}

}  // namespace breakout::engine

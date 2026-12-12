#pragma once

#include "engine/math.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace breakout::engine {

enum class ShapeKind : std::uint8_t {
  RoundedRect = 0,
  Circle = 1,
};

// Tightly packed per-instance vertex attributes (3 x vec4 = 48 bytes):
//   location 1 (a_rect):   x, y (center), width, height
//   location 2 (a_color):  r, g, b, a
//   location 3 (a_params): corner_radius, glow, rotation_rad, kind (0=rect, 1=circle)
struct ShapeInstance {
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;

  float r = 1.0f;
  float g = 1.0f;
  float b = 1.0f;
  float a = 1.0f;

  float corner_radius = 0.0f;
  float glow = 0.0f;
  float rotation = 0.0f;
  float kind = 0.0f;
};

static_assert(sizeof(ShapeInstance) == 48, "ShapeInstance must be tightly packed (12 floats)");
static_assert(offsetof(ShapeInstance, x) == 0);
static_assert(offsetof(ShapeInstance, r) == 16);
static_assert(offsetof(ShapeInstance, corner_radius) == 32);

class ShapeBatch {
 public:
  explicit ShapeBatch(std::size_t initial_capacity = 512);

  void clear() noexcept;
  void reserve(std::size_t capacity);

  void push_rounded_rect(Vec2 center,
                         Vec2 size,
                         Color color,
                         float corner_radius = 0.0f,
                         float glow = 0.0f,
                         float rotation_rad = 0.0f);

  void push_circle(Vec2 center,
                   float radius,
                   Color color,
                   float glow = 0.0f);

  [[nodiscard]] const ShapeInstance* data() const noexcept { return instances_.data(); }
  [[nodiscard]] std::size_t count() const noexcept { return instances_.size(); }
  [[nodiscard]] std::size_t byte_size() const noexcept {
    return instances_.size() * sizeof(ShapeInstance);
  }
  [[nodiscard]] bool empty() const noexcept { return instances_.empty(); }

 private:
  std::vector<ShapeInstance> instances_;
};

}  // namespace breakout::engine

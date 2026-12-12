#pragma once

#include "engine/math.hpp"
#include "engine/render_types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace breakout::fx {

enum class ParticleShape : std::uint8_t {
  Circle = 0,
  Shard = 1,
};

struct Particle {
  engine::Vec2 position{};
  engine::Vec2 prev_position{};
  engine::Vec2 velocity{};
  engine::Vec2 size{};  // Circle: x = radius; Shard: x = width, y = height
  engine::Color color{};
  float rotation = 0.0f;
  float angular_velocity = 0.0f;
  float age = 0.0f;
  float lifetime = 0.0f;
  float drag = 0.0f;
  float gravity = 0.0f;
  float glow = 0.6f;
  ParticleShape shape = ParticleShape::Circle;
  bool active = false;
};

// Fixed-capacity, zero-allocation particle pool for neon shatter/spark/ember effects.
class ParticleSystem {
 public:
  static constexpr std::size_t kMaxParticles = 512;

  explicit ParticleSystem(std::uint32_t seed = 0x5EED1234u) noexcept;

  void set_seed(std::uint32_t seed) noexcept;
  void set_reduced_motion(bool enabled) noexcept { reduced_motion_ = enabled; }
  [[nodiscard]] bool reduced_motion() const noexcept { return reduced_motion_; }

  void emit_brick_shatter(engine::Vec2 pos,
                          engine::Color base_color,
                          int count = 16,
                          bool explosive = false) noexcept;
  void emit_paddle_sparks(engine::Vec2 pos, engine::Color color, int count = 10) noexcept;
  void emit_ball_ember(engine::Vec2 pos, engine::Vec2 ball_vel, engine::Color color) noexcept;
  void emit_powerup_pickup(engine::Vec2 pos, engine::Color color, int count = 14) noexcept;

  void update(float dt) noexcept;
  void snap_interpolation() noexcept;
  void clear() noexcept;

  void render(engine::ShapeBatch& batch, float alpha = 1.0f) const;

  [[nodiscard]] std::size_t active_count() const noexcept { return active_count_; }
  [[nodiscard]] static constexpr std::size_t capacity() noexcept { return kMaxParticles; }

 private:
  [[nodiscard]] Particle& acquire_slot() noexcept;
  [[nodiscard]] std::uint32_t next_u32() noexcept;
  [[nodiscard]] float next_unit_float() noexcept;
  [[nodiscard]] float next_range(float lo, float hi) noexcept;
  [[nodiscard]] int scaled_count(int requested) const noexcept;

  std::array<Particle, kMaxParticles> particles_{};
  std::size_t active_count_ = 0;
  std::size_t next_slot_ = 0;
  std::uint32_t rng_state_ = 0x5EED1234u;
  bool reduced_motion_ = false;
};

}  // namespace breakout::fx

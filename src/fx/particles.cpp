#include "fx/particles.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace breakout::fx {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr std::uint32_t kFallbackSeed = 0x9E3779B9u;

[[nodiscard]] engine::Color brighten(engine::Color c, float amount) noexcept {
  const float t = std::clamp(amount, 0.0f, 1.0f);
  return engine::Color{
      std::clamp(c.r + (1.0f - c.r) * t, 0.0f, 1.0f),
      std::clamp(c.g + (1.0f - c.g) * t, 0.0f, 1.0f),
      std::clamp(c.b + (1.0f - c.b) * t, 0.0f, 1.0f),
      std::clamp(c.a, 0.0f, 1.0f),
  };
}

}  // namespace

ParticleSystem::ParticleSystem(std::uint32_t seed) noexcept {
  set_seed(seed);
}

void ParticleSystem::set_seed(std::uint32_t seed) noexcept {
  rng_state_ = (seed != 0u) ? seed : kFallbackSeed;
}

std::uint32_t ParticleSystem::next_u32() noexcept {
  std::uint32_t x = rng_state_;
  x ^= x << 13u;
  x ^= x >> 17u;
  x ^= x << 5u;
  rng_state_ = x;
  return x;
}

float ParticleSystem::next_unit_float() noexcept {
  // 24-bit mantissa precision in [0.0f, 1.0f).
  const std::uint32_t bits = next_u32() >> 8u;
  return static_cast<float>(bits) * (1.0f / 16777216.0f);
}

float ParticleSystem::next_range(float lo, float hi) noexcept {
  return lo + (hi - lo) * next_unit_float();
}

int ParticleSystem::scaled_count(int requested) const noexcept {
  if (requested <= 0) {
    return 0;
  }
  if (!reduced_motion_) {
    return requested;
  }
  return std::max(1, requested / 4);
}

Particle& ParticleSystem::acquire_slot() noexcept {
  if (active_count_ < kMaxParticles) {
    for (std::size_t step = 0; step < kMaxParticles; ++step) {
      const std::size_t idx = (next_slot_ + step) % kMaxParticles;
      if (!particles_[idx].active) {
        particles_[idx].active = true;
        ++active_count_;
        next_slot_ = (idx + 1) % kMaxParticles;
        return particles_[idx];
      }
    }
  }

  // Pool is saturated: recycle the oldest particle (highest normalized age),
  // tie-breaking round-robin from next_slot_ so fresh same-frame bursts rotate evenly.
  std::size_t best_idx = next_slot_;
  float best_progress = -1.0f;
  for (std::size_t step = 0; step < kMaxParticles; ++step) {
    const std::size_t idx = (next_slot_ + step) % kMaxParticles;
    const Particle& candidate = particles_[idx];
    const float denom = std::max(candidate.lifetime, 1e-4f);
    const float progress = candidate.age / denom;
    if (progress > best_progress) {
      best_progress = progress;
      best_idx = idx;
    }
  }

  next_slot_ = (best_idx + 1) % kMaxParticles;
  particles_[best_idx].active = true;
  return particles_[best_idx];
}

void ParticleSystem::emit_brick_shatter(engine::Vec2 pos,
                                        engine::Color base_color,
                                        int count,
                                        bool explosive) noexcept {
  if (count <= 0) {
    return;
  }
  const int raw_count = explosive ? (count + count / 2) : count;
  const int spawn_count = scaled_count(raw_count);
  const float motion_scale = reduced_motion_ ? 0.65f : 1.0f;

  for (int i = 0; i < spawn_count; ++i) {
    Particle& p = acquire_slot();
    const float angle = next_range(0.0f, kTwoPi);
    const float min_speed = explosive ? 110.0f : 70.0f;
    const float max_speed = explosive ? 340.0f : 230.0f;
    const float speed = next_range(min_speed, max_speed) * motion_scale;
    const float jitter_x = next_range(-12.0f, 12.0f);
    const float jitter_y = next_range(-5.0f, 5.0f);

    p.position = engine::Vec2{pos.x + jitter_x, pos.y + jitter_y};
    p.prev_position = p.position;
    p.velocity = engine::Vec2{std::cos(angle) * speed, std::sin(angle) * speed - 35.0f};
    p.age = 0.0f;
    p.lifetime = next_range(explosive ? 0.30f : 0.24f, explosive ? 0.64f : 0.52f);
    p.drag = explosive ? 2.1f : 2.5f;
    p.gravity = explosive ? 240.0f : 290.0f;

    const bool is_shard = (i % 5) < 3;
    if (is_shard) {
      p.shape = ParticleShape::Shard;
      p.size = engine::Vec2{next_range(5.0f, explosive ? 12.0f : 10.0f),
                            next_range(3.0f, explosive ? 7.0f : 6.0f)};
      p.rotation = next_range(0.0f, kTwoPi);
      p.angular_velocity = next_range(-11.0f, 11.0f) * motion_scale;
      p.color = explosive && (i % 3 == 0) ? engine::Color{1.0f, 0.72f, 0.22f, 1.0f}
                                          : brighten(base_color, next_range(0.05f, 0.28f));
      p.glow = explosive ? 0.95f : 0.65f;
    } else {
      p.shape = ParticleShape::Circle;
      p.size = engine::Vec2{next_range(2.2f, explosive ? 5.2f : 4.0f), 0.0f};
      p.rotation = 0.0f;
      p.angular_velocity = 0.0f;
      p.color = explosive ? brighten(engine::Color{1.0f, 0.45f, 0.14f, 1.0f}, next_range(0.2f, 0.8f))
                          : brighten(base_color, next_range(0.35f, 0.85f));
      p.glow = explosive ? 1.25f : 0.90f;
    }
  }
}

void ParticleSystem::emit_paddle_sparks(engine::Vec2 pos,
                                        engine::Color color,
                                        int count) noexcept {
  const int spawn_count = scaled_count(count);
  const float motion_scale = reduced_motion_ ? 0.65f : 1.0f;

  for (int i = 0; i < spawn_count; ++i) {
    Particle& p = acquire_slot();
    // Upward fan (-155 deg to -25 deg in virtual coordinates where -Y is up).
    const float angle = next_range(-2.70f, -0.44f);
    const float speed = next_range(95.0f, 240.0f) * motion_scale;

    p.position = engine::Vec2{pos.x + next_range(-6.0f, 6.0f), pos.y};
    p.prev_position = p.position;
    p.velocity = engine::Vec2{std::cos(angle) * speed, std::sin(angle) * speed};
    p.age = 0.0f;
    p.lifetime = next_range(0.16f, 0.34f);
    p.drag = 3.2f;
    p.gravity = 210.0f;

    if ((i % 3) == 0) {
      p.shape = ParticleShape::Shard;
      p.size = engine::Vec2{next_range(4.0f, 7.5f), next_range(2.0f, 3.2f)};
      p.rotation = angle;
      p.angular_velocity = next_range(-8.0f, 8.0f) * motion_scale;
      p.color = brighten(color, 0.45f);
      p.glow = 0.85f;
    } else {
      p.shape = ParticleShape::Circle;
      p.size = engine::Vec2{next_range(1.8f, 3.4f), 0.0f};
      p.rotation = 0.0f;
      p.angular_velocity = 0.0f;
      p.color = brighten(color, next_range(0.35f, 0.80f));
      p.glow = 1.0f;
    }
  }
}

void ParticleSystem::emit_ball_ember(engine::Vec2 pos,
                                     engine::Vec2 ball_vel,
                                     engine::Color color) noexcept {
  if (reduced_motion_) {
    return;
  }

  Particle& p = acquire_slot();
  const float vx = std::isfinite(ball_vel.x) ? ball_vel.x : 0.0f;
  const float vy = std::isfinite(ball_vel.y) ? ball_vel.y : 0.0f;

  p.position = engine::Vec2{pos.x + next_range(-2.5f, 2.5f), pos.y + next_range(-2.5f, 2.5f)};
  p.prev_position = p.position;
  p.velocity = engine::Vec2{
      -vx * 0.14f + next_range(-28.0f, 28.0f),
      -vy * 0.14f + next_range(-28.0f, 28.0f),
  };
  p.size = engine::Vec2{next_range(1.6f, 3.0f), 0.0f};
  p.color = brighten(color, next_range(0.15f, 0.55f));
  p.color.a = 0.85f;
  p.rotation = 0.0f;
  p.angular_velocity = 0.0f;
  p.age = 0.0f;
  p.lifetime = next_range(0.14f, 0.24f);
  p.drag = 4.0f;
  p.gravity = 0.0f;
  p.glow = 0.85f;
  p.shape = ParticleShape::Circle;
}

void ParticleSystem::emit_powerup_pickup(engine::Vec2 pos,
                                         engine::Color color,
                                         int count) noexcept {
  const int spawn_count = scaled_count(count);
  const float motion_scale = reduced_motion_ ? 0.65f : 1.0f;
  const float denom = static_cast<float>(std::max(1, spawn_count));

  for (int i = 0; i < spawn_count; ++i) {
    Particle& p = acquire_slot();
    const float base_angle = (static_cast<float>(i) / denom) * kTwoPi;
    const float angle = base_angle + next_range(-0.18f, 0.18f);
    const float speed = next_range(80.0f, 195.0f) * motion_scale;

    p.position = pos;
    p.prev_position = pos;
    p.velocity = engine::Vec2{std::cos(angle) * speed, std::sin(angle) * speed - 40.0f};
    p.age = 0.0f;
    p.lifetime = next_range(0.30f, 0.58f);
    p.drag = 2.8f;
    p.gravity = -60.0f;  // Gentle upward float for celebratory pickup feel.

    if ((i % 2) == 0) {
      p.shape = ParticleShape::Circle;
      p.size = engine::Vec2{next_range(2.2f, 4.4f), 0.0f};
      p.rotation = 0.0f;
      p.angular_velocity = 0.0f;
      p.color = brighten(color, next_range(0.25f, 0.75f));
      p.glow = 1.15f;
    } else {
      p.shape = ParticleShape::Shard;
      p.size = engine::Vec2{next_range(4.5f, 8.0f), next_range(2.2f, 3.8f)};
      p.rotation = angle;
      p.angular_velocity = next_range(-9.0f, 9.0f) * motion_scale;
      p.color = brighten(color, 0.40f);
      p.glow = 0.90f;
    }
  }
}

void ParticleSystem::update(float dt) noexcept {
  if (!std::isfinite(dt) || dt <= 0.0f || active_count_ == 0) {
    return;
  }

  for (Particle& p : particles_) {
    if (!p.active) {
      continue;
    }

    p.prev_position = p.position;
    p.age += dt;
    if (p.age >= p.lifetime) {
      p.active = false;
      if (active_count_ > 0) {
        --active_count_;
      }
      continue;
    }

    p.velocity.y += p.gravity * dt;
    if (p.drag > 0.0f) {
      const float damping = std::exp(-p.drag * dt);
      p.velocity.x *= damping;
      p.velocity.y *= damping;
    }

    p.position.x += p.velocity.x * dt;
    p.position.y += p.velocity.y * dt;
    p.rotation += p.angular_velocity * dt;
  }
}

void ParticleSystem::snap_interpolation() noexcept {
  for (Particle& p : particles_) {
    if (p.active) {
      p.prev_position = p.position;
    }
  }
}

void ParticleSystem::clear() noexcept {
  for (Particle& p : particles_) {
    p.active = false;
  }
  active_count_ = 0;
  next_slot_ = 0;
}

void ParticleSystem::render(engine::ShapeBatch& batch, float alpha) const {
  if (active_count_ == 0) {
    return;
  }

  const float t = std::clamp(std::isfinite(alpha) ? alpha : 1.0f, 0.0f, 1.0f);
  for (const Particle& p : particles_) {
    if (!p.active || p.lifetime <= 0.0f) {
      continue;
    }

    const float life_ratio = std::clamp(1.0f - (p.age / p.lifetime), 0.0f, 1.0f);
    const float fade = life_ratio * life_ratio;
    const float scale = 0.35f + 0.65f * life_ratio;

    const engine::Vec2 pos{
        p.prev_position.x + (p.position.x - p.prev_position.x) * t,
        p.prev_position.y + (p.position.y - p.prev_position.y) * t,
    };

    engine::Color c = p.color;
    c.a = std::clamp(p.color.a * fade, 0.0f, 1.0f);
    if (c.a <= 0.002f) {
      continue;
    }

    const float glow = p.glow * life_ratio;
    if (p.shape == ParticleShape::Circle) {
      const float radius = std::max(0.75f, p.size.x * scale);
      batch.push_circle(pos, radius, c, glow);
    } else {
      const engine::Vec2 sz{
          std::max(1.5f, p.size.x * scale),
          std::max(1.5f, p.size.y * scale),
      };
      const float corner_radius = std::min(sz.x, sz.y) * 0.25f;
      batch.push_rounded_rect(pos, sz, c, corner_radius, glow, p.rotation);
    }
  }
}

}  // namespace breakout::fx

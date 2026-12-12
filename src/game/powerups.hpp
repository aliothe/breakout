#pragma once

#include "engine/math.hpp"
#include "engine/render_types.hpp"
#include "game/physics.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

namespace breakout::game {

enum class PowerUpKind : std::uint8_t {
  MultiBall = 0,
  WidePaddle = 1,
  StickyPaddle = 2,
  SlowMo = 3,
  PiercingBall = 4,
};

inline constexpr std::size_t kPowerUpKindCount = 5;

inline constexpr float kPowerUpFallSpeed = 145.0f;
inline constexpr float kPowerUpCapsuleWidth = 34.0f;
inline constexpr float kPowerUpCapsuleHeight = 16.0f;
inline constexpr std::size_t kMaxActiveCapsules = 12;
inline constexpr std::size_t kMaxActiveBalls = 6;

inline constexpr float kWidePaddleDurationSeconds = 14.0f;
inline constexpr float kStickyPaddleDurationSeconds = 15.0f;
inline constexpr float kSlowMoDurationSeconds = 10.0f;
inline constexpr float kPiercingBallDurationSeconds = 10.0f;
inline constexpr float kPowerUpExpiringSoonSeconds = 3.0f;

inline constexpr float kWidePaddleWidthMultiplier = 1.45f;
inline constexpr float kSlowMoBallSpeedMultiplier = 0.68f;
inline constexpr float kMultiBallSplitAngleRad =
    25.0f * (std::numbers::pi_v<float> / 180.0f);

[[nodiscard]] constexpr std::size_t powerup_index(PowerUpKind kind) noexcept {
  return static_cast<std::size_t>(kind);
}

[[nodiscard]] constexpr std::string_view powerup_kind_name(PowerUpKind kind) noexcept {
  switch (kind) {
    case PowerUpKind::MultiBall:
      return "Multi-Ball";
    case PowerUpKind::WidePaddle:
      return "Wide Paddle";
    case PowerUpKind::StickyPaddle:
      return "Sticky Paddle";
    case PowerUpKind::SlowMo:
      return "Slow-Mo";
    case PowerUpKind::PiercingBall:
      return "Piercing Ball";
  }
  return "Unknown";
}

[[nodiscard]] constexpr float powerup_default_duration(PowerUpKind kind) noexcept {
  switch (kind) {
    case PowerUpKind::MultiBall:
      return 0.0f;
    case PowerUpKind::WidePaddle:
      return kWidePaddleDurationSeconds;
    case PowerUpKind::StickyPaddle:
      return kStickyPaddleDurationSeconds;
    case PowerUpKind::SlowMo:
      return kSlowMoDurationSeconds;
    case PowerUpKind::PiercingBall:
      return kPiercingBallDurationSeconds;
  }
  return 0.0f;
}

[[nodiscard]] constexpr bool is_timed_powerup(PowerUpKind kind) noexcept {
  return powerup_default_duration(kind) > 0.0f;
}

[[nodiscard]] constexpr engine::Color powerup_color(PowerUpKind kind) noexcept {
  switch (kind) {
    case PowerUpKind::MultiBall:
      return engine::Color{0.16f, 0.94f, 1.00f, 1.0f};  // Electric Cyan
    case PowerUpKind::WidePaddle:
      return engine::Color{0.20f, 0.96f, 0.56f, 1.0f};  // Neon Mint
    case PowerUpKind::StickyPaddle:
      return engine::Color{0.78f, 0.34f, 1.00f, 1.0f};  // Ultraviolet
    case PowerUpKind::SlowMo:
      return engine::Color{1.00f, 0.80f, 0.16f, 1.0f};  // Solar Amber
    case PowerUpKind::PiercingBall:
      return engine::Color{1.00f, 0.30f, 0.22f, 1.0f};  // Fiery Coral
  }
  return engine::Color{1.0f, 1.0f, 1.0f, 1.0f};
}

struct PowerUpCapsule {
  engine::Vec2 position{0.0f, 0.0f};
  engine::Vec2 prev_position{0.0f, 0.0f};
  float velocity_y = kPowerUpFallSpeed;
  engine::Vec2 size{kPowerUpCapsuleWidth, kPowerUpCapsuleHeight};
  PowerUpKind kind = PowerUpKind::MultiBall;
  bool active = false;
  float age = 0.0f;

  [[nodiscard]] constexpr Aabb aabb() const noexcept {
    return Aabb::from_center_size(position, size);
  }

  void snap_prev() noexcept { prev_position = position; }

  [[nodiscard]] engine::Vec2 interpolated_position(float alpha) const noexcept {
    const float clamped = std::clamp(alpha, 0.0f, 1.0f);
    return engine::Vec2{
        prev_position.x + (position.x - prev_position.x) * clamped,
        prev_position.y + (position.y - prev_position.y) * clamped,
    };
  }
};

struct ActiveEffect {
  float remaining = 0.0f;
  float duration = 0.0f;

  [[nodiscard]] constexpr bool active() const noexcept { return remaining > 0.0f; }

  [[nodiscard]] constexpr bool expiring_soon(
      float threshold = kPowerUpExpiringSoonSeconds) const noexcept {
    return remaining > 0.0f && remaining <= threshold;
  }

  [[nodiscard]] constexpr float progress() const noexcept {
    return (duration > 0.0f && remaining > 0.0f)
               ? std::clamp(remaining / duration, 0.0f, 1.0f)
               : 0.0f;
  }
};

struct PowerUpDropConfig {
  float normal_drop_chance = 0.20f;
  float bonus_drop_chance = 1.00f;
  std::array<std::uint32_t, kPowerUpKindCount> weights{{22u, 24u, 18u, 18u, 18u}};
  std::size_t max_active_capsules = kMaxActiveCapsules;
};

// Spawns up to 2 additional balls from an active ball at +/- angle_offset_rad,
// capped at max_total_balls (default 6). Returns the number of newly spawned balls.
std::size_t spawn_multiball(std::vector<Ball>& balls,
                            std::size_t max_total_balls = kMaxActiveBalls,
                            float angle_offset_rad = kMultiBallSplitAngleRad);

class PowerUpSystem {
 public:
  explicit PowerUpSystem(std::uint32_t seed = 0x5EED1234u,
                         PowerUpDropConfig config = PowerUpDropConfig{}) noexcept;

  void reseed(std::uint32_t seed) noexcept;

  // Deterministic drop roll when a brick is destroyed. Returns spawned PowerUpKind if dropped.
  [[nodiscard]] std::optional<PowerUpKind> maybe_spawn_on_brick_destroyed(engine::Vec2 pos,
                                                                          bool bonus_brick);

  // Directly spawns a capsule of the given kind (returns false if at capacity or non-finite pos).
  bool spawn_capsule(engine::Vec2 pos, PowerUpKind kind);

  // Advances timers and falling capsules, detects paddle catches, and despawns off-bottom capsules.
  // Returns all PowerUpKinds collected during this step.
  [[nodiscard]] std::vector<PowerUpKind> update(float dt,
                                                const Paddle& paddle,
                                                float arena_bottom_y = 600.0f);

  // Activates or refreshes a timed effect (no-op for instant MultiBall).
  void activate_effect(PowerUpKind kind) noexcept;

  // Clears all active capsules and timed effects.
  void clear_all() noexcept;

  // Clears only falling capsules.
  void clear_capsules() noexcept;

  // Snaps capsule prev_position = position to prevent visual snaps on pause/restore.
  void snap_interpolation() noexcept;

  [[nodiscard]] float remaining_seconds(PowerUpKind kind) const noexcept;
  [[nodiscard]] float duration_seconds(PowerUpKind kind) const noexcept;
  [[nodiscard]] bool is_active(PowerUpKind kind) const noexcept;
  [[nodiscard]] bool is_expiring_soon(PowerUpKind kind) const noexcept;

  [[nodiscard]] float paddle_width_multiplier() const noexcept;
  [[nodiscard]] float ball_speed_multiplier() const noexcept;
  [[nodiscard]] bool is_sticky() const noexcept;
  [[nodiscard]] bool is_piercing() const noexcept;

  [[nodiscard]] const std::vector<PowerUpCapsule>& capsules() const noexcept { return capsules_; }
  [[nodiscard]] std::size_t active_capsule_count() const noexcept { return capsules_.size(); }
  [[nodiscard]] const PowerUpDropConfig& drop_config() const noexcept { return config_; }

  // Emits falling color-coded capsules with inner icon glyphs and optional canvas timer bars.
  void render(engine::ShapeBatch& batch,
              float alpha,
              float elapsed_time,
              bool draw_timer_bars = true) const;

 private:
  static PowerUpDropConfig sanitize_config(PowerUpDropConfig config) noexcept;
  [[nodiscard]] std::uint32_t next_u32() noexcept;
  [[nodiscard]] float next_unit_float() noexcept;
  [[nodiscard]] PowerUpKind roll_weighted_kind() noexcept;

  std::uint32_t rng_state_ = 0x5EED1234u;
  PowerUpDropConfig config_{};
  std::array<ActiveEffect, kPowerUpKindCount> effects_{};
  std::vector<PowerUpCapsule> capsules_{};
};

}  // namespace breakout::game

#include "game/powerups.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

namespace breakout::game {

namespace {

using engine::Color;
using engine::ShapeBatch;
using engine::Vec2;

constexpr std::uint32_t kDefaultSeedFallback = 0x9E3779B9u;

[[nodiscard]] Color with_alpha(Color c, float a) noexcept {
  c.a = std::clamp(a, 0.0f, 1.0f);
  return c;
}

[[nodiscard]] Vec2 rotate_vec2(Vec2 v, float angle_rad) noexcept {
  const float c = std::cos(angle_rad);
  const float s = std::sin(angle_rad);
  return Vec2{
      v.x * c - v.y * s,
      v.x * s + v.y * c,
  };
}

void render_capsule_icon(ShapeBatch& batch,
                         Vec2 center,
                         PowerUpKind kind,
                         float pulse) {
  const Color icon_bright{1.0f, 1.0f, 1.0f, 0.94f};
  switch (kind) {
    case PowerUpKind::MultiBall: {
      // Three glowing mini balls horizontally aligned.
      batch.push_circle(Vec2{center.x - 8.0f, center.y}, 2.4f, icon_bright, 0.25f);
      batch.push_circle(Vec2{center.x, center.y}, 2.8f, icon_bright, 0.35f);
      batch.push_circle(Vec2{center.x + 8.0f, center.y}, 2.4f, icon_bright, 0.25f);
      break;
    }

    case PowerUpKind::WidePaddle: {
      // Expanding horizontal paddle bar with outward end caps.
      batch.push_rounded_rect(center, Vec2{18.0f, 3.6f}, icon_bright, 1.8f, 0.15f);
      batch.push_rounded_rect(
          Vec2{center.x - 10.0f, center.y}, Vec2{3.0f, 7.5f}, icon_bright, 1.5f, 0.15f);
      batch.push_rounded_rect(
          Vec2{center.x + 10.0f, center.y}, Vec2{3.0f, 7.5f}, icon_bright, 1.5f, 0.15f);
      break;
    }

    case PowerUpKind::StickyPaddle: {
      // Magnet dock bar with a ball clinging on top.
      batch.push_rounded_rect(
          Vec2{center.x, center.y + 3.0f}, Vec2{16.0f, 3.5f}, icon_bright, 1.75f, 0.15f);
      batch.push_circle(Vec2{center.x, center.y - 2.0f}, 3.0f, icon_bright, 0.30f);
      break;
    }

    case PowerUpKind::SlowMo: {
      // Twin vertical time-dilation bars.
      batch.push_rounded_rect(
          Vec2{center.x - 4.0f, center.y}, Vec2{3.4f, 8.5f}, icon_bright, 1.5f, 0.15f);
      batch.push_rounded_rect(
          Vec2{center.x + 4.0f, center.y}, Vec2{3.4f, 8.5f}, icon_bright, 1.5f, 0.15f);
      break;
    }

    case PowerUpKind::PiercingBall: {
      // Sharp rotated diamond spearhead.
      const float dim = 7.4f + 0.8f * pulse;
      batch.push_rounded_rect(center,
                              Vec2{dim, dim},
                              icon_bright,
                              1.4f,
                              0.35f,
                              std::numbers::pi_v<float> * 0.25f);
      break;
    }
  }
}

}  // namespace

std::size_t spawn_multiball(std::vector<Ball>& balls,
                            std::size_t max_total_balls,
                            float angle_offset_rad) {
  if (balls.empty() || balls.size() >= max_total_balls) {
    return 0;
  }

  // Prefer an active airborne ball as the split source; fall back to any active ball.
  std::size_t source_idx = balls.size();
  for (std::size_t i = 0; i < balls.size(); ++i) {
    if (balls[i].active && !balls[i].docked) {
      source_idx = i;
      break;
    }
  }
  if (source_idx == balls.size()) {
    for (std::size_t i = 0; i < balls.size(); ++i) {
      if (balls[i].active) {
        source_idx = i;
        break;
      }
    }
  }
  if (source_idx == balls.size()) {
    return 0;
  }

  const Ball source = balls[source_idx];
  const float angle_mag =
      std::isfinite(angle_offset_rad) ? std::clamp(std::fabs(angle_offset_rad), 0.05f, 1.0f)
                                      : kMultiBallSplitAngleRad;
  const float source_speed = std::hypot(source.velocity.x, source.velocity.y);
  const float fallback_speed =
      (std::isfinite(source.base_speed) && source.base_speed > 0.0f) ? source.base_speed
                                                                     : kDefaultBallBaseSpeed;

  const std::array<float, 2> offsets = {angle_mag, -angle_mag};
  std::size_t spawned = 0;
  for (const float delta_angle : offsets) {
    if (balls.size() >= max_total_balls) {
      break;
    }

    Ball extra = source;
    extra.docked = false;
    extra.active = true;
    extra.trail.clear();

    if (source_speed > 1e-4f) {
      extra.velocity = enforce_min_vertical_velocity(rotate_vec2(source.velocity, delta_angle));
    } else {
      extra.velocity = enforce_min_vertical_velocity(Vec2{
          fallback_speed * std::sin(delta_angle),
          -fallback_speed * std::cos(delta_angle),
      });
    }

    extra.snap_prev();
    extra.trail.push(extra.position);
    balls.push_back(extra);
    ++spawned;
  }

  return spawned;
}

PowerUpDropConfig PowerUpSystem::sanitize_config(PowerUpDropConfig config) noexcept {
  config.normal_drop_chance =
      std::isfinite(config.normal_drop_chance)
          ? std::clamp(config.normal_drop_chance, 0.0f, 1.0f)
          : 0.20f;
  config.bonus_drop_chance =
      std::isfinite(config.bonus_drop_chance)
          ? std::clamp(config.bonus_drop_chance, 0.0f, 1.0f)
          : 1.00f;
  config.max_active_capsules = std::max<std::size_t>(std::size_t{1}, config.max_active_capsules);
  return config;
}

PowerUpSystem::PowerUpSystem(std::uint32_t seed, PowerUpDropConfig config) noexcept
    : rng_state_(seed != 0u ? seed : kDefaultSeedFallback),
      config_(sanitize_config(config)) {}

void PowerUpSystem::reseed(std::uint32_t seed) noexcept {
  rng_state_ = (seed != 0u) ? seed : kDefaultSeedFallback;
}

std::uint32_t PowerUpSystem::next_u32() noexcept {
  std::uint32_t x = rng_state_;
  x ^= x << 13u;
  x ^= x >> 17u;
  x ^= x << 5u;
  rng_state_ = (x != 0u) ? x : kDefaultSeedFallback;
  return rng_state_;
}

float PowerUpSystem::next_unit_float() noexcept {
  constexpr float kInv2Pow24 = 1.0f / 16777216.0f;
  return static_cast<float>(next_u32() >> 8u) * kInv2Pow24;
}

PowerUpKind PowerUpSystem::roll_weighted_kind() noexcept {
  std::uint64_t total_weight = 0u;
  for (const std::uint32_t w : config_.weights) {
    total_weight += static_cast<std::uint64_t>(w);
  }

  if (total_weight == 0u) {
    const std::size_t idx =
        static_cast<std::size_t>(next_u32()) % kPowerUpKindCount;
    return static_cast<PowerUpKind>(idx);
  }

  const std::uint64_t pick = static_cast<std::uint64_t>(next_u32()) % total_weight;
  std::uint64_t running = 0u;
  for (std::size_t i = 0; i < kPowerUpKindCount; ++i) {
    running += static_cast<std::uint64_t>(config_.weights[i]);
    if (pick < running) {
      return static_cast<PowerUpKind>(i);
    }
  }
  return PowerUpKind::MultiBall;
}

std::optional<PowerUpKind> PowerUpSystem::maybe_spawn_on_brick_destroyed(Vec2 pos,
                                                                         bool bonus_brick) {
  if (capsules_.size() >= config_.max_active_capsules) {
    return std::nullopt;
  }
  if (!std::isfinite(pos.x) || !std::isfinite(pos.y)) {
    return std::nullopt;
  }

  const float chance = bonus_brick ? config_.bonus_drop_chance : config_.normal_drop_chance;
  if (chance <= 0.0f) {
    return std::nullopt;
  }
  if (chance < 1.0f && next_unit_float() >= chance) {
    return std::nullopt;
  }

  const PowerUpKind kind = roll_weighted_kind();
  if (!spawn_capsule(pos, kind)) {
    return std::nullopt;
  }
  return kind;
}

bool PowerUpSystem::spawn_capsule(Vec2 pos, PowerUpKind kind) {
  if (capsules_.size() >= config_.max_active_capsules) {
    return false;
  }
  if (!std::isfinite(pos.x) || !std::isfinite(pos.y)) {
    return false;
  }

  PowerUpCapsule cap{};
  cap.position = pos;
  cap.prev_position = pos;
  cap.velocity_y = kPowerUpFallSpeed;
  cap.size = Vec2{kPowerUpCapsuleWidth, kPowerUpCapsuleHeight};
  cap.kind = kind;
  cap.active = true;
  cap.age = 0.0f;
  capsules_.push_back(cap);
  return true;
}

void PowerUpSystem::activate_effect(PowerUpKind kind) noexcept {
  const float duration = powerup_default_duration(kind);
  if (duration <= 0.0f) {
    return;  // Instant effect (e.g. MultiBall) has no active timer.
  }
  const std::size_t idx = powerup_index(kind);
  if (idx < kPowerUpKindCount) {
    effects_[idx].duration = duration;
    effects_[idx].remaining = duration;
  }
}

std::vector<PowerUpKind> PowerUpSystem::update(float dt,
                                               const Paddle& paddle,
                                               float arena_bottom_y) {
  std::vector<PowerUpKind> collected;
  if (!std::isfinite(dt) || dt <= 0.0f) {
    return collected;
  }

  // Advance timed power-up countdowns.
  for (auto& effect : effects_) {
    if (effect.remaining > 0.0f) {
      effect.remaining = std::max(0.0f, effect.remaining - dt);
      if (effect.remaining <= 0.0f) {
        effect.duration = 0.0f;
      }
    }
  }

  const Aabb pad_box = paddle.aabb();
  for (auto& cap : capsules_) {
    if (!cap.active) {
      continue;
    }

    cap.prev_position = cap.position;
    cap.position.y += cap.velocity_y * dt;
    cap.age += dt;

    const float half_w = cap.size.x * 0.5f;
    const float half_h = cap.size.y * 0.5f;
    const bool overlap_x =
        (cap.position.x + half_w >= pad_box.min_x) && (cap.position.x - half_w <= pad_box.max_x);
    const float sweep_min_y = std::min(cap.prev_position.y, cap.position.y) - half_h;
    const float sweep_max_y = std::max(cap.prev_position.y, cap.position.y) + half_h;
    const bool overlap_y = (sweep_max_y >= pad_box.min_y) && (sweep_min_y <= pad_box.max_y);

    if (overlap_x && overlap_y) {
      cap.active = false;
      activate_effect(cap.kind);
      collected.push_back(cap.kind);
      continue;
    }

    if (cap.position.y - half_h > arena_bottom_y) {
      cap.active = false;
    }
  }

  std::erase_if(capsules_, [](const PowerUpCapsule& c) noexcept { return !c.active; });
  return collected;
}

void PowerUpSystem::clear_all() noexcept {
  capsules_.clear();
  for (auto& effect : effects_) {
    effect = ActiveEffect{};
  }
}

void PowerUpSystem::clear_capsules() noexcept {
  capsules_.clear();
}

void PowerUpSystem::snap_interpolation() noexcept {
  for (auto& cap : capsules_) {
    cap.snap_prev();
  }
}

float PowerUpSystem::remaining_seconds(PowerUpKind kind) const noexcept {
  const std::size_t idx = powerup_index(kind);
  return (idx < kPowerUpKindCount) ? effects_[idx].remaining : 0.0f;
}

float PowerUpSystem::duration_seconds(PowerUpKind kind) const noexcept {
  const std::size_t idx = powerup_index(kind);
  return (idx < kPowerUpKindCount) ? effects_[idx].duration : 0.0f;
}

bool PowerUpSystem::is_active(PowerUpKind kind) const noexcept {
  const std::size_t idx = powerup_index(kind);
  return (idx < kPowerUpKindCount) && effects_[idx].active();
}

bool PowerUpSystem::is_expiring_soon(PowerUpKind kind) const noexcept {
  const std::size_t idx = powerup_index(kind);
  return (idx < kPowerUpKindCount) && effects_[idx].expiring_soon();
}

float PowerUpSystem::paddle_width_multiplier() const noexcept {
  return is_active(PowerUpKind::WidePaddle) ? kWidePaddleWidthMultiplier : 1.0f;
}

float PowerUpSystem::ball_speed_multiplier() const noexcept {
  return is_active(PowerUpKind::SlowMo) ? kSlowMoBallSpeedMultiplier : 1.0f;
}

bool PowerUpSystem::is_sticky() const noexcept {
  return is_active(PowerUpKind::StickyPaddle);
}

bool PowerUpSystem::is_piercing() const noexcept {
  return is_active(PowerUpKind::PiercingBall);
}

void PowerUpSystem::render(ShapeBatch& batch,
                           float alpha,
                           float elapsed_time,
                           bool draw_timer_bars) const {
  const float pulse = 0.5f + 0.5f * std::sin(elapsed_time * 7.0f);

  // 1. Falling neon capsules with distinct inner glyphs.
  for (const auto& cap : capsules_) {
    if (!cap.active) {
      continue;
    }

    const Vec2 pos = cap.interpolated_position(alpha);
    const Color base = powerup_color(cap.kind);
    const float corner_r = cap.size.y * 0.5f;

    // Outer neon capsule pill.
    batch.push_rounded_rect(pos, cap.size, base, corner_r, 0.72f + 0.25f * pulse);

    // Subtle dark inner well so white glyph reads cleanly against bright neon.
    batch.push_rounded_rect(pos,
                            Vec2{cap.size.x - 5.0f, cap.size.y - 4.5f},
                            Color{0.05f, 0.07f, 0.14f, 0.55f},
                            (cap.size.y - 4.5f) * 0.5f,
                            0.0f);

    render_capsule_icon(batch, pos, cap.kind, pulse);
  }

  if (!draw_timer_bars) {
    return;
  }

  // 2. Active timed effect indicator bars centered in the top HUD margin (y = 32).
  constexpr std::array<PowerUpKind, 4> kTimedKinds = {
      PowerUpKind::WidePaddle,
      PowerUpKind::StickyPaddle,
      PowerUpKind::SlowMo,
      PowerUpKind::PiercingBall,
  };

  std::array<PowerUpKind, 4> active_kinds{};
  std::size_t active_count = 0;
  for (const PowerUpKind kind : kTimedKinds) {
    if (is_active(kind)) {
      active_kinds[active_count++] = kind;
    }
  }

  if (active_count == 0) {
    return;
  }

  constexpr float kBarWidth = 82.0f;
  constexpr float kBarHeight = 8.0f;
  constexpr float kBarGap = 14.0f;
  constexpr float kBarY = 32.0f;

  const float total_w =
      static_cast<float>(active_count) * kBarWidth +
      static_cast<float>(active_count - std::size_t{1}) * kBarGap;
  const float start_x = 400.0f - total_w * 0.5f + kBarWidth * 0.5f;
  const float blink = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(elapsed_time * 18.0f));

  for (std::size_t i = 0; i < active_count; ++i) {
    const PowerUpKind kind = active_kinds[i];
    const ActiveEffect& eff = effects_[powerup_index(kind)];
    const float cx = start_x + static_cast<float>(i) * (kBarWidth + kBarGap);
    const Color color = powerup_color(kind);
    const float fill_frac = eff.progress();
    const bool warn = eff.expiring_soon();
    const float alpha_mod = warn ? blink : 0.92f;
    const float glow_mod = warn ? (0.35f + 0.65f * blink) : 0.55f;

    // Track background pill.
    batch.push_rounded_rect(Vec2{cx, kBarY},
                            Vec2{kBarWidth, kBarHeight},
                            Color{0.08f, 0.11f, 0.20f, 0.78f},
                            kBarHeight * 0.5f,
                            0.0f);

    // Remaining-time foreground fill bar (left-aligned inside track).
    const float fill_w = std::max(4.0f, (kBarWidth - 4.0f) * fill_frac);
    const float fill_cx = (cx - (kBarWidth - 4.0f) * 0.5f) + fill_w * 0.5f;
    batch.push_rounded_rect(Vec2{fill_cx, kBarY},
                            Vec2{fill_w, kBarHeight - 2.5f},
                            with_alpha(color, alpha_mod),
                            (kBarHeight - 2.5f) * 0.5f,
                            glow_mod);
  }
}

}  // namespace breakout::game

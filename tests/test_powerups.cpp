#include "engine/render_types.hpp"
#include "game/levels.hpp"
#include "game/physics.hpp"
#include "game/powerups.hpp"
#include "test_framework.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using breakout::engine::ShapeBatch;
using breakout::engine::Vec2;
using breakout::game::Aabb;
using breakout::game::ArenaBounds;
using breakout::game::Ball;
using breakout::game::BrickGrid;
using breakout::game::LevelDefinition;
using breakout::game::Paddle;
using breakout::game::PowerUpKind;
using breakout::game::PowerUpSystem;
using breakout::game::kMaxActiveBalls;
using breakout::game::kMaxActiveCapsules;
using breakout::game::kMinVerticalVelocityRatio;
using breakout::game::kPowerUpKindCount;
using breakout::game::kSlowMoBallSpeedMultiplier;
using breakout::game::kSlowMoDurationSeconds;
using breakout::game::kWidePaddleDurationSeconds;
using breakout::game::kWidePaddleWidthMultiplier;
using breakout::game::powerup_index;
using breakout::game::spawn_multiball;
using breakout::game::step_ball_against_aabbs;

TEST_CASE(powerups_deterministic_seeded_drops_bonus_guarantee_and_cap) {
  PowerUpSystem sys_a{0x12345678u};
  PowerUpSystem sys_b{0x12345678u};

  // Identical seeds yield identical drop outcomes over 40 normal-brick rolls.
  std::size_t normal_drops = 0;
  for (int i = 0; i < 40; ++i) {
    const auto a = sys_a.maybe_spawn_on_brick_destroyed(Vec2{200.0f, 150.0f}, false);
    const auto b = sys_b.maybe_spawn_on_brick_destroyed(Vec2{200.0f, 150.0f}, false);
    EXPECT_EQ(a.has_value(), b.has_value());
    if (a.has_value() && b.has_value()) {
      EXPECT_TRUE(*a == *b);
      ++normal_drops;
    }
    sys_a.clear_capsules();
    sys_b.clear_capsules();
  }
  EXPECT_TRUE(normal_drops > static_cast<std::size_t>(0));
  EXPECT_TRUE(normal_drops < static_cast<std::size_t>(40));

  // Bonus bricks guarantee drops up to kMaxActiveCapsules and cover all 5 kinds.
  PowerUpSystem bonus_sys{0xCAFEBABEu};
  std::array<bool, kPowerUpKindCount> seen{};
  for (std::size_t round = 0; round < 5; ++round) {
    bonus_sys.clear_capsules();
    for (std::size_t i = 0; i < kMaxActiveCapsules; ++i) {
      const auto dropped = bonus_sys.maybe_spawn_on_brick_destroyed(Vec2{300.0f, 180.0f}, true);
      EXPECT_TRUE(dropped.has_value());
      seen[powerup_index(*dropped)] = true;
    }
    EXPECT_EQ(bonus_sys.active_capsule_count(), kMaxActiveCapsules);
    // At capacity, additional drops are rejected cleanly.
    EXPECT_TRUE(!bonus_sys.maybe_spawn_on_brick_destroyed(Vec2{300.0f, 180.0f}, true).has_value());
    EXPECT_TRUE(!bonus_sys.spawn_capsule(Vec2{300.0f, 180.0f}, PowerUpKind::MultiBall));
  }

  for (std::size_t k = 0; k < kPowerUpKindCount; ++k) {
    EXPECT_TRUE(seen[k]);
  }
}

TEST_CASE(powerups_capsule_fall_paddle_catch_and_off_bottom_despawn) {
  PowerUpSystem sys{0x42u};
  Paddle paddle{};
  paddle.position = Vec2{400.0f, 548.0f};

  // Capsule aligned with paddle falls and gets caught.
  EXPECT_TRUE(sys.spawn_capsule(Vec2{400.0f, 515.0f}, PowerUpKind::WidePaddle));
  // Capsule far left misses paddle and falls past arena bottom.
  EXPECT_TRUE(sys.spawn_capsule(Vec2{100.0f, 575.0f}, PowerUpKind::SlowMo));
  EXPECT_EQ(sys.active_capsule_count(), static_cast<std::size_t>(2));

  std::vector<PowerUpKind> total_collected;
  for (int i = 0; i < 60; ++i) {
    const auto caught = sys.update(1.0f / 120.0f, paddle, 600.0f);
    for (const auto k : caught) {
      total_collected.push_back(k);
    }
  }

  EXPECT_EQ(total_collected.size(), static_cast<std::size_t>(1));
  EXPECT_TRUE(total_collected[0] == PowerUpKind::WidePaddle);
  EXPECT_EQ(sys.active_capsule_count(), static_cast<std::size_t>(0));
  EXPECT_TRUE(sys.is_active(PowerUpKind::WidePaddle));
  EXPECT_TRUE(!sys.is_active(PowerUpKind::SlowMo));
  EXPECT_NEAR(sys.paddle_width_multiplier(), kWidePaddleWidthMultiplier, 1e-5f);
  EXPECT_NEAR(sys.ball_speed_multiplier(), 1.0f, 1e-5f);
}

TEST_CASE(powerups_timed_expiration_expiring_soon_refresh_and_clear) {
  PowerUpSystem sys{0x99u};
  Paddle paddle{};

  sys.activate_effect(PowerUpKind::SlowMo);
  sys.activate_effect(PowerUpKind::PiercingBall);
  sys.activate_effect(PowerUpKind::StickyPaddle);

  EXPECT_TRUE(sys.is_active(PowerUpKind::SlowMo));
  EXPECT_TRUE(sys.is_active(PowerUpKind::PiercingBall));
  EXPECT_TRUE(sys.is_sticky());
  EXPECT_TRUE(sys.is_piercing());
  EXPECT_NEAR(sys.ball_speed_multiplier(), kSlowMoBallSpeedMultiplier, 1e-5f);
  EXPECT_NEAR(sys.duration_seconds(PowerUpKind::SlowMo), kSlowMoDurationSeconds, 1e-5f);
  EXPECT_TRUE(!sys.is_expiring_soon(PowerUpKind::SlowMo));

  // Advance 7.5s -> SlowMo & PiercingBall have 2.5s left (inside <= 3.0s warning window).
  (void)sys.update(7.5f, paddle, 600.0f);
  EXPECT_TRUE(sys.is_active(PowerUpKind::SlowMo));
  EXPECT_TRUE(sys.is_expiring_soon(PowerUpKind::SlowMo));
  EXPECT_TRUE(sys.is_expiring_soon(PowerUpKind::PiercingBall));
  EXPECT_NEAR(sys.remaining_seconds(PowerUpKind::SlowMo), 2.5f, 1e-4f);

  // Re-pickup SlowMo refreshes its timer back to full duration.
  sys.activate_effect(PowerUpKind::SlowMo);
  EXPECT_NEAR(sys.remaining_seconds(PowerUpKind::SlowMo), kSlowMoDurationSeconds, 1e-4f);
  EXPECT_TRUE(!sys.is_expiring_soon(PowerUpKind::SlowMo));

  // Advance 3.0s -> PiercingBall expires, SlowMo stays active at 7.0s.
  (void)sys.update(3.0f, paddle, 600.0f);
  EXPECT_TRUE(!sys.is_active(PowerUpKind::PiercingBall));
  EXPECT_TRUE(!sys.is_expiring_soon(PowerUpKind::PiercingBall));
  EXPECT_TRUE(!sys.is_piercing());
  EXPECT_TRUE(sys.is_active(PowerUpKind::SlowMo));
  EXPECT_NEAR(sys.remaining_seconds(PowerUpKind::SlowMo), 7.0f, 1e-4f);

  // clear_all resets both active effects and falling capsules.
  EXPECT_TRUE(sys.spawn_capsule(Vec2{300.0f, 200.0f}, PowerUpKind::WidePaddle));
  sys.clear_all();
  EXPECT_EQ(sys.active_capsule_count(), static_cast<std::size_t>(0));
  EXPECT_TRUE(!sys.is_active(PowerUpKind::SlowMo));
  EXPECT_TRUE(!sys.is_sticky());
  EXPECT_NEAR(sys.paddle_width_multiplier(), 1.0f, 1e-5f);
  EXPECT_NEAR(sys.ball_speed_multiplier(), 1.0f, 1e-5f);
}

TEST_CASE(powerups_multiball_spawns_two_angled_balls_capped_at_max) {
  std::vector<Ball> balls;
  Ball primary{};
  primary.docked = false;
  primary.active = true;
  primary.position = Vec2{400.0f, 320.0f};
  primary.velocity = Vec2{0.0f, -440.0f};
  balls.push_back(primary);

  const std::size_t added1 = spawn_multiball(balls);
  EXPECT_EQ(added1, static_cast<std::size_t>(2));
  EXPECT_EQ(balls.size(), static_cast<std::size_t>(3));

  // Newly spawned balls split symmetrically (+/-25 deg) at the same speed.
  EXPECT_NEAR(balls[1].velocity.x, -balls[2].velocity.x, 1e-3f);
  EXPECT_NEAR(balls[1].velocity.y, balls[2].velocity.y, 1e-3f);
  EXPECT_NEAR(std::hypot(balls[1].velocity.x, balls[1].velocity.y), 440.0f, 1e-2f);
  EXPECT_TRUE(std::fabs(balls[1].velocity.y) >= 440.0f * kMinVerticalVelocityRatio - 1e-3f);

  // Subsequent triggers cap cleanly at kMaxActiveBalls (6).
  EXPECT_EQ(spawn_multiball(balls), static_cast<std::size_t>(2));
  EXPECT_EQ(balls.size(), static_cast<std::size_t>(5));
  EXPECT_EQ(spawn_multiball(balls), static_cast<std::size_t>(1));
  EXPECT_EQ(balls.size(), kMaxActiveBalls);
  EXPECT_EQ(spawn_multiball(balls), static_cast<std::size_t>(0));
  EXPECT_EQ(balls.size(), kMaxActiveBalls);
}

TEST_CASE(powerups_render_emits_capsules_and_active_timer_bars) {
  PowerUpSystem sys{0x77u};
  EXPECT_TRUE(sys.spawn_capsule(Vec2{200.0f, 200.0f}, PowerUpKind::MultiBall));
  EXPECT_TRUE(sys.spawn_capsule(Vec2{260.0f, 200.0f}, PowerUpKind::WidePaddle));
  EXPECT_TRUE(sys.spawn_capsule(Vec2{320.0f, 200.0f}, PowerUpKind::StickyPaddle));
  EXPECT_TRUE(sys.spawn_capsule(Vec2{380.0f, 200.0f}, PowerUpKind::SlowMo));
  EXPECT_TRUE(sys.spawn_capsule(Vec2{440.0f, 200.0f}, PowerUpKind::PiercingBall));
  sys.activate_effect(PowerUpKind::WidePaddle);
  sys.activate_effect(PowerUpKind::PiercingBall);
  EXPECT_NEAR(sys.duration_seconds(PowerUpKind::WidePaddle), kWidePaddleDurationSeconds, 1e-5f);

  ShapeBatch batch{128};
  sys.render(batch, 0.5f, 1.25f);
  EXPECT_TRUE(!batch.empty());
  // 5 capsules (pill + well + icon >= 3 shapes each) + 2 active bars (2 shapes each).
  EXPECT_TRUE(batch.count() >= static_cast<std::size_t>(19));

  sys.clear_all();
  batch.clear();
  sys.render(batch, 1.0f, 2.0f);
  EXPECT_TRUE(batch.empty());
}

TEST_CASE(piercing_ball_damages_heavy_brick_once_per_pass_and_sticky_catches) {
  constexpr ArenaBounds bounds{};
  Paddle paddle{};
  paddle.position = Vec2{400.0f, 548.0f};

  // Single 3-HP Heavy brick loaded through BrickGrid.
  LevelDefinition def{};
  def.name = "HeavySingle";
  def.base_ball_speed = 420.0f;
  def.rows = {"H"};

  BrickGrid grid{};
  EXPECT_TRUE(grid.load(def));
  EXPECT_EQ(grid.brick_count(), static_cast<std::size_t>(1));
  EXPECT_EQ(grid.bricks()[0].hp, 3);

  const auto& brick = grid.bricks()[0];
  const std::array<Aabb, 1> brick_aabbs{Aabb::from_center_size(brick.center, brick.size)};
  const std::array<std::uint8_t, 1> solid_flags{0};
  const std::array<std::size_t, 1> brick_ids{42};

  Ball ball{};
  ball.docked = false;
  ball.active = true;
  ball.piercing = true;
  ball.position = Vec2{brick.center.x, brick.max_y() + ball.radius + 4.0f};
  ball.velocity = Vec2{0.0f, -420.0f};

  // Step 20 consecutive 120Hz frames straight up through the Heavy brick.
  std::size_t hits_pass_1 = 0;
  for (int step = 0; step < 20; ++step) {
    const auto res = step_ball_against_aabbs(
        ball, paddle, brick_aabbs, 1.0f / 120.0f, bounds, solid_flags, brick_ids, false);
    for (const auto& ev : res.aabb_hits) {
      if (ev.aabb_index == 0) {
        (void)grid.apply_hit(0, 1);
        ++hits_pass_1;
      }
    }
  }

  // Must damage the 3-HP brick EXACTLY ONCE during the entire overlapping pass!
  EXPECT_EQ(hits_pass_1, static_cast<std::size_t>(1));
  EXPECT_EQ(grid.bricks()[0].hp, 2);
  EXPECT_TRUE(ball.position.y < brick.min_y() - ball.radius);

  // Reverse downward for a second separate pass -> damages once more (HP 2 -> 1).
  ball.velocity = Vec2{0.0f, 420.0f};
  std::size_t hits_pass_2 = 0;
  for (int step = 0; step < 20; ++step) {
    const auto res = step_ball_against_aabbs(
        ball, paddle, brick_aabbs, 1.0f / 120.0f, bounds, solid_flags, brick_ids, false);
    for (const auto& ev : res.aabb_hits) {
      if (ev.aabb_index == 0) {
        (void)grid.apply_hit(0, 1);
        ++hits_pass_2;
      }
    }
  }
  EXPECT_EQ(hits_pass_2, static_cast<std::size_t>(1));
  EXPECT_EQ(grid.bricks()[0].hp, 1);

  // Verify sticky_paddle catches descending ball at its impact offset.
  Ball sticky_ball{};
  sticky_ball.docked = false;
  sticky_ball.active = true;
  sticky_ball.position = Vec2{paddle.position.x + 24.0f, 522.0f};
  sticky_ball.velocity = Vec2{0.0f, 420.0f};

  const auto catch_res =
      step_ball_against_aabbs(sticky_ball, paddle, {}, 0.05f, bounds, {}, {}, true);
  EXPECT_TRUE(catch_res.paddle_hit);
  EXPECT_TRUE(catch_res.ball_caught);
  EXPECT_TRUE(sticky_ball.docked);
  EXPECT_NEAR(sticky_ball.dock_offset_x, 24.0f, 1e-3f);
  EXPECT_NEAR(sticky_ball.velocity.y, 0.0f, 1e-6f);
}

}  // namespace

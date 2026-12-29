#include "game/physics.hpp"
#include "test_framework.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace {

using breakout::engine::InputSnapshot;
using breakout::engine::Vec2;
using breakout::game::Aabb;
using breakout::game::ArenaBounds;
using breakout::game::Ball;
using breakout::game::BallTrail;
using breakout::game::Paddle;
using breakout::game::WallSide;
using breakout::game::compute_paddle_bounce_velocity;
using breakout::game::compute_serve_angle;
using breakout::game::dock_ball_on_paddle;
using breakout::game::enforce_min_vertical_velocity;
using breakout::game::kBallDockGap;
using breakout::game::kBallTrailCapacity;
using breakout::game::kMaxPaddleBounceAngleRad;
using breakout::game::kMinVerticalVelocityRatio;
using breakout::game::launch_ball;
using breakout::game::step_ball_against_aabbs;
using breakout::game::swept_circle_vs_aabb;
using breakout::game::update_paddle;

TEST_CASE(paddle_keyboard_pointer_clamping_and_interpolation) {
  constexpr ArenaBounds bounds{};
  Paddle paddle{};
  const float min_x = bounds.left + paddle.half_width();
  const float max_x = bounds.right - paddle.half_width();

  // Keyboard movement right and interpolation between prev_x and position.x.
  InputSnapshot right_input{};
  right_input.move_axis = 1.0f;
  update_paddle(paddle, right_input, 0.1f, bounds);
  EXPECT_NEAR(paddle.prev_x, 400.0f, 1e-4f);
  EXPECT_NEAR(paddle.position.x, 458.0f, 1e-4f);
  EXPECT_NEAR(paddle.interpolated_x(0.5f), 429.0f, 1e-4f);

  // Far-left pointer clamps to left inner wall + half_width.
  InputSnapshot left_pointer{};
  left_pointer.pointer_active = true;
  left_pointer.pointer_virtual = Vec2{-200.0f, 548.0f};
  update_paddle(paddle, left_pointer, 1.0f / 120.0f, bounds);
  EXPECT_NEAR(paddle.position.x, min_x, 1e-4f);

  // Far-right pointer clamps to right inner wall - half_width.
  InputSnapshot right_pointer{};
  right_pointer.pointer_active = true;
  right_pointer.pointer_virtual = Vec2{1200.0f, 548.0f};
  update_paddle(paddle, right_pointer, 1.0f / 120.0f, bounds);
  EXPECT_NEAR(paddle.position.x, max_x, 1e-4f);

  // snap_prev eliminates visual snap after pause/reset.
  paddle.snap_prev();
  EXPECT_NEAR(paddle.interpolated_x(0.0f), max_x, 1e-4f);

  // Relative touch delta moves paddle smoothly from current position and clamps at arena walls.
  paddle.position.x = 400.0f;
  paddle.snap_prev();
  InputSnapshot delta_input{};
  delta_input.pointer_delta_x = 65.0f;
  update_paddle(paddle, delta_input, 1.0f / 120.0f, bounds);
  EXPECT_NEAR(paddle.position.x, 465.0f, 1e-4f);

  delta_input.pointer_delta_x = -2000.0f;
  update_paddle(paddle, delta_input, 1.0f / 120.0f, bounds);
  EXPECT_NEAR(paddle.position.x, min_x, 1e-4f);

  // Fractional analog tilt axis scales paddle speed proportionally.
  paddle.position.x = 400.0f;
  InputSnapshot tilt_input{};
  tilt_input.move_axis = 0.5f;
  update_paddle(paddle, tilt_input, 0.1f, bounds);
  EXPECT_NEAR(paddle.position.x, 429.0f, 1e-4f);
}

TEST_CASE(ball_docking_follows_paddle_and_serves_upward) {
  constexpr ArenaBounds bounds{};
  Paddle paddle{};
  Ball ball{};

  dock_ball_on_paddle(ball, paddle, 15.0f, bounds);
  EXPECT_TRUE(ball.docked);
  EXPECT_TRUE(ball.active);
  EXPECT_NEAR(ball.position.x, 415.0f, 1e-4f);
  EXPECT_NEAR(ball.position.y,
              paddle.position.y - paddle.half_height() - ball.radius - kBallDockGap,
              1e-4f);

  // Move paddle and step while docked: ball rides paddle cleanly.
  InputSnapshot input{};
  input.move_axis = -1.0f;
  update_paddle(paddle, input, 0.1f, bounds);
  const auto docked_step = step_ball_against_aabbs(ball, paddle, {}, 0.1f, bounds);
  EXPECT_TRUE(!docked_step.ball_lost);
  EXPECT_TRUE(!docked_step.paddle_hit);
  EXPECT_NEAR(ball.position.x, paddle.position.x + 15.0f, 1e-4f);

  // Serve angle reflects paddle movement left.
  EXPECT_TRUE(compute_serve_angle(paddle, ball.dock_offset_x) < 0.0f);

  // Launch transitions docked -> flying upward at base_speed.
  EXPECT_TRUE(launch_ball(ball, 0.25f));
  EXPECT_TRUE(!ball.docked);
  EXPECT_TRUE(ball.velocity.y < 0.0f);
  EXPECT_TRUE(ball.velocity.x > 0.0f);
  EXPECT_NEAR(std::hypot(ball.velocity.x, ball.velocity.y), ball.base_speed, 1e-3f);

  // Launching an already-launched ball returns false.
  EXPECT_TRUE(!launch_ball(ball, 0.0f));
}

TEST_CASE(ball_bounces_off_left_right_top_walls_and_triggers_bottom_loss) {
  constexpr ArenaBounds bounds{};
  Paddle paddle{};
  paddle.position.x = 700.0f;  // Move paddle away from left/bottom path.

  // Left wall bounce.
  {
    Ball ball{};
    ball.docked = false;
    ball.position = Vec2{bounds.left + ball.radius + 10.0f, 300.0f};
    ball.velocity = Vec2{-400.0f, -200.0f};

    const auto res = step_ball_against_aabbs(ball, paddle, {}, 0.05f, bounds);
    EXPECT_TRUE(res.wall_hit);
    EXPECT_TRUE(res.last_wall == WallSide::Left);
    EXPECT_TRUE(!res.ball_lost);
    EXPECT_TRUE(ball.velocity.x > 0.0f);
    EXPECT_TRUE(ball.position.x >= bounds.left + ball.radius);
  }

  // Right wall bounce.
  {
    Ball ball{};
    ball.docked = false;
    ball.position = Vec2{bounds.right - ball.radius - 10.0f, 300.0f};
    ball.velocity = Vec2{400.0f, -200.0f};

    const auto res = step_ball_against_aabbs(ball, paddle, {}, 0.05f, bounds);
    EXPECT_TRUE(res.wall_hit);
    EXPECT_TRUE(res.last_wall == WallSide::Right);
    EXPECT_TRUE(ball.velocity.x < 0.0f);
    EXPECT_TRUE(ball.position.x <= bounds.right - ball.radius);
  }

  // Top wall bounce.
  {
    Ball ball{};
    ball.docked = false;
    ball.position = Vec2{400.0f, bounds.top + ball.radius + 8.0f};
    ball.velocity = Vec2{180.0f, -400.0f};

    const auto res = step_ball_against_aabbs(ball, paddle, {}, 0.05f, bounds);
    EXPECT_TRUE(res.wall_hit);
    EXPECT_TRUE(res.last_wall == WallSide::Top);
    EXPECT_TRUE(ball.velocity.y > 0.0f);
    EXPECT_TRUE(ball.position.y >= bounds.top + ball.radius);
  }

  // Simultaneous top-left arena corner bounce reflects both axes.
  {
    Ball ball{};
    ball.docked = false;
    ball.position = Vec2{bounds.left + ball.radius + 15.0f, bounds.top + ball.radius + 15.0f};
    ball.velocity = Vec2{-300.0f, -300.0f};

    const auto res = step_ball_against_aabbs(ball, paddle, {}, 0.1f, bounds);
    EXPECT_TRUE(res.wall_hit);
    EXPECT_TRUE(ball.velocity.x > 0.0f);
    EXPECT_TRUE(ball.velocity.y > 0.0f);
    EXPECT_TRUE(ball.position.x >= bounds.left + ball.radius);
    EXPECT_TRUE(ball.position.y >= bounds.top + ball.radius);
  }

  // Bottom pit loss.
  {
    Ball ball{};
    ball.docked = false;
    ball.position = Vec2{200.0f, bounds.bottom - 5.0f};
    ball.velocity = Vec2{0.0f, 420.0f};

    const auto res = step_ball_against_aabbs(ball, paddle, {}, 0.05f, bounds);
    EXPECT_TRUE(res.ball_lost);
    EXPECT_TRUE(!ball.active);
  }
}

TEST_CASE(paddle_bounce_modulates_angle_and_enforces_min_vertical_velocity) {
  constexpr ArenaBounds bounds{};
  Paddle paddle{};
  paddle.position = Vec2{400.0f, 548.0f};

  // Direct center hit bounces straight upward.
  const Vec2 center_v = compute_paddle_bounce_velocity(400.0f, paddle, 420.0f);
  EXPECT_NEAR(center_v.x, 0.0f, 1e-4f);
  EXPECT_NEAR(center_v.y, -420.0f, 1e-4f);

  // Right edge hit bounces up-right at ~65 degrees from vertical.
  const Vec2 right_v =
      compute_paddle_bounce_velocity(paddle.position.x + paddle.half_width(), paddle, 420.0f);
  EXPECT_NEAR(right_v.x, 420.0f * std::sin(kMaxPaddleBounceAngleRad), 1e-3f);
  EXPECT_NEAR(right_v.y, -420.0f * std::cos(kMaxPaddleBounceAngleRad), 1e-3f);
  EXPECT_NEAR(std::hypot(right_v.x, right_v.y), 420.0f, 1e-3f);

  // Left edge hit bounces symmetrically up-left at ~65 degrees from vertical.
  const Vec2 left_v =
      compute_paddle_bounce_velocity(paddle.position.x - paddle.half_width(), paddle, 420.0f);
  EXPECT_NEAR(left_v.x, -right_v.x, 1e-4f);
  EXPECT_NEAR(left_v.y, right_v.y, 1e-4f);

  // Live swept bounce near right edge of paddle during step_ball_against_aabbs.
  Ball ball{};
  ball.docked = false;
  ball.position = Vec2{paddle.position.x + paddle.half_width() * 0.75f, 520.0f};
  ball.velocity = Vec2{0.0f, 450.0f};

  const auto res = step_ball_against_aabbs(ball, paddle, {}, 0.05f, bounds);
  EXPECT_TRUE(res.paddle_hit);
  EXPECT_TRUE(!res.ball_lost);
  EXPECT_NEAR(res.paddle_hit_offset, 0.75f, 1e-3f);
  EXPECT_TRUE(ball.velocity.x > 0.0f);
  EXPECT_TRUE(ball.velocity.y < 0.0f);
  EXPECT_NEAR(std::hypot(ball.velocity.x, ball.velocity.y), 450.0f, 1e-3f);

  // Minimum vertical velocity clamp prevents horizontal soft-locks while preserving speed.
  const Vec2 nearly_flat = enforce_min_vertical_velocity(Vec2{500.0f, -10.0f});
  EXPECT_NEAR(std::hypot(nearly_flat.x, nearly_flat.y), std::hypot(500.0f, -10.0f), 1e-3f);
  EXPECT_TRUE(nearly_flat.y < 0.0f);
  EXPECT_TRUE(std::fabs(nearly_flat.y) >=
              kMinVerticalVelocityRatio * std::hypot(nearly_flat.x, nearly_flat.y) - 1e-3f);

  // Purely horizontal velocity (vy == 0) gets clamped upward.
  const Vec2 zero_vy = enforce_min_vertical_velocity(Vec2{-400.0f, 0.0f});
  EXPECT_NEAR(std::hypot(zero_vy.x, zero_vy.y), 400.0f, 1e-3f);
  EXPECT_TRUE(zero_vy.x < 0.0f);
  EXPECT_NEAR(zero_vy.y, -400.0f * kMinVerticalVelocityRatio, 1e-3f);
}

TEST_CASE(swept_circle_vs_aabb_exact_corner_hit_and_reflection) {
  const Aabb brick{200.0f, 200.0f, 260.0f, 222.0f};
  constexpr float radius = 8.5f;

  // Approach top-left corner (200, 200) directly along the 45-degree diagonal.
  const Vec2 start{180.0f, 180.0f};
  const Vec2 delta{40.0f, 40.0f};
  const auto hit = swept_circle_vs_aabb(start, delta, radius, brick);

  EXPECT_TRUE(hit.hit);
  EXPECT_TRUE(!hit.started_overlapping);
  EXPECT_TRUE(hit.t > 0.0f && hit.t < 1.0f);

  // Exact impact position must be at distance == radius from corner (200, 200).
  const Vec2 hit_center{start.x + delta.x * hit.t, start.y + delta.y * hit.t};
  const float dist_to_corner = std::hypot(hit_center.x - 200.0f, hit_center.y - 200.0f);
  EXPECT_NEAR(dist_to_corner, radius, 1e-4f);

  const float inv_sqrt2 = 1.0f / std::sqrt(2.0f);
  EXPECT_NEAR(hit.normal.x, -inv_sqrt2, 1e-4f);
  EXPECT_NEAR(hit.normal.y, -inv_sqrt2, 1e-4f);
  EXPECT_NEAR(hit.contact_point.x, 200.0f, 1e-4f);
  EXPECT_NEAR(hit.contact_point.y, 200.0f, 1e-4f);

  // Verify stepped ball reverses symmetrically off the 45-degree corner.
  constexpr ArenaBounds bounds{};
  Paddle paddle{};
  Ball ball{};
  ball.docked = false;
  ball.position = start;
  ball.velocity = Vec2{300.0f, 300.0f};

  const std::array<Aabb, 1> bricks{brick};
  const auto res = step_ball_against_aabbs(ball, paddle, bricks, 0.1f, bounds);
  EXPECT_EQ(res.aabb_hits.size(), static_cast<std::size_t>(1));
  EXPECT_EQ(res.aabb_hits[0].aabb_index, static_cast<std::size_t>(0));
  EXPECT_NEAR(ball.velocity.x, -300.0f, 1e-2f);
  EXPECT_NEAR(ball.velocity.y, -300.0f, 1e-2f);
}

TEST_CASE(simultaneous_adjacent_brick_seam_hit_prevents_double_inversion_tunneling) {
  constexpr ArenaBounds bounds{};
  Paddle paddle{};

  // Case 1: Two directly touching bricks sharing a vertical seam at x = 400.
  {
    const std::array<Aabb, 2> bricks{
        Aabb{338.0f, 200.0f, 400.0f, 222.0f},
        Aabb{400.0f, 200.0f, 462.0f, 222.0f},
    };

    Ball ball{};
    ball.docked = false;
    ball.position = Vec2{400.0f, 250.0f};
    ball.velocity = Vec2{0.0f, -450.0f};

    const auto res = step_ball_against_aabbs(ball, paddle, bricks, 0.1f, bounds);
    EXPECT_EQ(res.aabb_hits.size(), static_cast<std::size_t>(2));
    // Must reflect downward ONCE (no double-inversion back to negative vy).
    EXPECT_TRUE(ball.velocity.y > 0.0f);
    EXPECT_NEAR(ball.velocity.x, 0.0f, 1e-3f);
    EXPECT_NEAR(ball.velocity.y, 450.0f, 1e-2f);
    EXPECT_TRUE(ball.position.y >= bricks[0].max_y + ball.radius);
  }

  // Case 2: Two adjacent bricks with a 4px gap (< ball diameter 17px) centered at x = 400.
  {
    const std::array<Aabb, 2> bricks{
        Aabb{336.0f, 200.0f, 398.0f, 222.0f},
        Aabb{402.0f, 200.0f, 464.0f, 222.0f},
    };

    Ball ball{};
    ball.docked = false;
    ball.position = Vec2{400.0f, 250.0f};
    ball.velocity = Vec2{0.0f, -450.0f};

    const auto res = step_ball_against_aabbs(ball, paddle, bricks, 0.1f, bounds);
    EXPECT_EQ(res.aabb_hits.size(), static_cast<std::size_t>(2));
    // Opposing horizontal corner normal components cancel -> clean straight downward bounce.
    EXPECT_NEAR(ball.velocity.x, 0.0f, 1e-2f);
    EXPECT_NEAR(ball.velocity.y, 450.0f, 1e-2f);
    EXPECT_TRUE(ball.position.y > bricks[0].max_y);
  }
}

TEST_CASE(high_speed_ball_does_not_tunnel_through_thin_brick) {
  constexpr ArenaBounds bounds{};
  Paddle paddle{};

  // Thin brick: height = 16px.
  const std::array<Aabb, 1> bricks{
      Aabb{350.0f, 200.0f, 450.0f, 216.0f},
  };

  Ball ball{};
  ball.docked = false;
  ball.max_speed = 4000.0f;
  ball.position = Vec2{400.0f, 260.0f};
  // Travels 120px in one step (7.5x the 16px brick thickness!).
  ball.velocity = Vec2{0.0f, -1200.0f};

  const auto res = step_ball_against_aabbs(ball, paddle, bricks, 0.1f, bounds);
  EXPECT_EQ(res.aabb_hits.size(), static_cast<std::size_t>(1));
  EXPECT_EQ(res.aabb_hits[0].aabb_index, static_cast<std::size_t>(0));
  EXPECT_TRUE(ball.velocity.y > 0.0f);
  EXPECT_NEAR(ball.velocity.y, 1200.0f, 1e-2f);
  // Ball bounced off y = 216 + 8.5 = 224.5 and travelled remaining distance downward.
  EXPECT_TRUE(ball.position.y > 224.5f);
}

TEST_CASE(piercing_ball_passes_through_breakable_bricks_and_bounces_off_steel) {
  constexpr ArenaBounds bounds{};
  Paddle paddle{};

  // Brick 0 (bottom, breakable), Brick 1 (middle, breakable), Brick 2 (top, solid Steel).
  const std::array<Aabb, 3> bricks{
      Aabb{360.0f, 260.0f, 440.0f, 280.0f},
      Aabb{360.0f, 220.0f, 440.0f, 240.0f},
      Aabb{360.0f, 180.0f, 440.0f, 200.0f},
  };
  const std::array<std::uint8_t, 3> solid_on_pierce{0, 0, 1};

  Ball ball{};
  ball.docked = false;
  ball.piercing = true;
  ball.max_speed = 2000.0f;
  ball.position = Vec2{400.0f, 310.0f};
  // Travels 140px upward in one step -> pierces bricks 0 and 1, then bounces off Steel brick 2.
  ball.velocity = Vec2{0.0f, -1400.0f};

  const auto res = step_ball_against_aabbs(ball, paddle, bricks, 0.1f, bounds, solid_on_pierce);
  EXPECT_EQ(res.aabb_hits.size(), static_cast<std::size_t>(3));
  EXPECT_EQ(res.aabb_hits[0].aabb_index, static_cast<std::size_t>(0));
  EXPECT_EQ(res.aabb_hits[1].aabb_index, static_cast<std::size_t>(1));
  EXPECT_EQ(res.aabb_hits[2].aabb_index, static_cast<std::size_t>(2));
  // Reflected downward by Steel brick 2.
  EXPECT_TRUE(ball.velocity.y > 0.0f);
  EXPECT_TRUE(ball.position.y >= bricks[2].max_y + ball.radius);
}

TEST_CASE(ball_trail_ring_buffer_preserves_order_across_wraparound) {
  BallTrail trail{};
  EXPECT_EQ(trail.count, static_cast<std::size_t>(0));

  for (std::size_t i = 0; i < kBallTrailCapacity + 5; ++i) {
    trail.push(Vec2{static_cast<float>(i), static_cast<float>(i) * 2.0f});
  }

  EXPECT_EQ(trail.count, kBallTrailCapacity);
  // Oldest point should be i = 5; newest point should be i = kBallTrailCapacity + 4.
  EXPECT_NEAR(trail.at(0).x, 5.0f, 1e-6f);
  EXPECT_NEAR(trail.at(kBallTrailCapacity - 1).x,
              static_cast<float>(kBallTrailCapacity + 4),
              1e-6f);
  EXPECT_NEAR(trail.newest(0).x, static_cast<float>(kBallTrailCapacity + 4), 1e-6f);
  EXPECT_NEAR(trail.newest(kBallTrailCapacity - 1).x, 5.0f, 1e-6f);

  trail.clear();
  EXPECT_EQ(trail.count, static_cast<std::size_t>(0));
}

}  // namespace

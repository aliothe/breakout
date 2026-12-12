#pragma once

#include "engine/input.hpp"
#include "engine/math.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

namespace breakout::game {

inline constexpr float kDefaultPaddleWidth = 116.0f;
inline constexpr float kDefaultPaddleHeight = 16.0f;
inline constexpr float kDefaultPaddleSpeed = 580.0f;
inline constexpr float kDefaultPaddleY = 548.0f;

inline constexpr float kDefaultBallRadius = 8.5f;
inline constexpr float kDefaultBallBaseSpeed = 420.0f;
inline constexpr float kDefaultBallMaxSpeed = 720.0f;

inline constexpr float kMaxPaddleBounceAngleRad =
    65.0f * (std::numbers::pi_v<float> / 180.0f);
inline constexpr float kMinVerticalVelocityRatio = 0.22f;
inline constexpr float kBallDockGap = 0.5f;
inline constexpr std::size_t kBallTrailCapacity = 12;
inline constexpr std::size_t kMaxTrackedPiercedIds = 16;

struct ArenaBounds {
  float left = 16.0f;
  float right = 784.0f;
  float top = 16.0f;
  float bottom = 600.0f;

  [[nodiscard]] constexpr float width() const noexcept { return right - left; }
  [[nodiscard]] constexpr float height() const noexcept { return bottom - top; }
};

struct Aabb {
  float min_x = 0.0f;
  float min_y = 0.0f;
  float max_x = 0.0f;
  float max_y = 0.0f;

  [[nodiscard]] static constexpr Aabb from_center_size(engine::Vec2 center,
                                                       engine::Vec2 size) noexcept {
    const float hw = size.x * 0.5f;
    const float hh = size.y * 0.5f;
    return Aabb{center.x - hw, center.y - hh, center.x + hw, center.y + hh};
  }

  [[nodiscard]] constexpr float width() const noexcept { return max_x - min_x; }
  [[nodiscard]] constexpr float height() const noexcept { return max_y - min_y; }
  [[nodiscard]] constexpr engine::Vec2 center() const noexcept {
    return engine::Vec2{(min_x + max_x) * 0.5f, (min_y + max_y) * 0.5f};
  }
};

struct Paddle {
  engine::Vec2 position{400.0f, kDefaultPaddleY};
  float prev_x = 400.0f;
  float width = kDefaultPaddleWidth;
  float height = kDefaultPaddleHeight;
  float speed = kDefaultPaddleSpeed;

  [[nodiscard]] constexpr float half_width() const noexcept { return width * 0.5f; }
  [[nodiscard]] constexpr float half_height() const noexcept { return height * 0.5f; }

  [[nodiscard]] constexpr Aabb aabb() const noexcept {
    return Aabb::from_center_size(position, engine::Vec2{width, height});
  }

  void snap_prev() noexcept { prev_x = position.x; }

  [[nodiscard]] float interpolated_x(float alpha) const noexcept {
    const float clamped = std::clamp(alpha, 0.0f, 1.0f);
    return prev_x + (position.x - prev_x) * clamped;
  }
};

struct BallTrail {
  std::array<engine::Vec2, kBallTrailCapacity> points{};
  std::size_t head = 0;
  std::size_t count = 0;

  void clear() noexcept {
    head = 0;
    count = 0;
  }

  void push(engine::Vec2 point) noexcept {
    points[head] = point;
    head = (head + std::size_t{1}) % kBallTrailCapacity;
    if (count < kBallTrailCapacity) {
      ++count;
    }
  }

  // index 0 = oldest point, index count - 1 = newest point.
  [[nodiscard]] engine::Vec2 at(std::size_t index) const noexcept {
    if (count == 0 || index >= count) {
      return engine::Vec2{};
    }
    const std::size_t start = (head + kBallTrailCapacity - count) % kBallTrailCapacity;
    return points[(start + index) % kBallTrailCapacity];
  }

  // age 0 = newest point, age count - 1 = oldest point.
  [[nodiscard]] engine::Vec2 newest(std::size_t age = 0) const noexcept {
    if (count == 0 || age >= count) {
      return engine::Vec2{};
    }
    const std::size_t idx =
        (head + kBallTrailCapacity - std::size_t{1} - age) % kBallTrailCapacity;
    return points[idx];
  }
};

struct PiercedIdSet {
  std::array<std::size_t, kMaxTrackedPiercedIds> ids{};
  std::size_t count = 0;

  void clear() noexcept { count = 0; }

  [[nodiscard]] bool contains(std::size_t id) const noexcept {
    for (std::size_t i = 0; i < count; ++i) {
      if (ids[i] == id) {
        return true;
      }
    }
    return false;
  }

  void insert(std::size_t id) noexcept {
    if (contains(id)) {
      return;
    }
    if (count < kMaxTrackedPiercedIds) {
      ids[count++] = id;
    }
  }
};

struct Ball {
  engine::Vec2 position{400.0f,
                        kDefaultPaddleY - kDefaultPaddleHeight * 0.5f - kDefaultBallRadius -
                            kBallDockGap};
  engine::Vec2 prev_position{400.0f,
                             kDefaultPaddleY - kDefaultPaddleHeight * 0.5f - kDefaultBallRadius -
                                 kBallDockGap};
  engine::Vec2 velocity{0.0f, 0.0f};
  float radius = kDefaultBallRadius;
  float base_speed = kDefaultBallBaseSpeed;
  float max_speed = kDefaultBallMaxSpeed;
  bool docked = true;
  float dock_offset_x = 0.0f;
  bool piercing = false;
  bool active = true;
  BallTrail trail{};
  PiercedIdSet pierced_ids{};

  void snap_prev() noexcept { prev_position = position; }

  [[nodiscard]] engine::Vec2 interpolated_position(float alpha) const noexcept {
    const float clamped = std::clamp(alpha, 0.0f, 1.0f);
    return engine::Vec2{
        prev_position.x + (position.x - prev_position.x) * clamped,
        prev_position.y + (position.y - prev_position.y) * clamped,
    };
  }
};

struct SweepHit {
  bool hit = false;
  float t = 1.0f;
  engine::Vec2 normal{0.0f, 0.0f};
  engine::Vec2 contact_point{0.0f, 0.0f};
  bool started_overlapping = false;
  float penetration = 0.0f;
};

enum class WallSide : std::uint8_t {
  Left,
  Right,
  Top,
};

struct WallSweepHit {
  bool hit = false;
  float t = 1.0f;
  WallSide side = WallSide::Top;
  engine::Vec2 normal{0.0f, 0.0f};
  engine::Vec2 contact_point{0.0f, 0.0f};
};

struct AabbHitEvent {
  std::size_t aabb_index = 0;
  engine::Vec2 contact_point{0.0f, 0.0f};
  engine::Vec2 normal{0.0f, 0.0f};
};

struct BallStepResult {
  bool wall_hit = false;
  WallSide last_wall = WallSide::Top;
  bool paddle_hit = false;
  float paddle_hit_offset = 0.0f;
  bool ball_caught = false;
  bool ball_lost = false;
  std::vector<AabbHitEvent> aabb_hits{};
};

// Exact continuous swept circle vs AABB using ray vs Minkowski-expanded rounded box.
[[nodiscard]] SweepHit swept_circle_vs_aabb(engine::Vec2 start,
                                            engine::Vec2 delta,
                                            float radius,
                                            const Aabb& box) noexcept;

// Continuous swept circle vs arena left/right/top inner walls.
[[nodiscard]] WallSweepHit swept_circle_vs_walls(engine::Vec2 start,
                                                 engine::Vec2 delta,
                                                 float radius,
                                                 const ArenaBounds& bounds = ArenaBounds{}) noexcept;

// Enforces |vy| >= min_ratio * speed while preserving total speed.
[[nodiscard]] engine::Vec2 enforce_min_vertical_velocity(
    engine::Vec2 velocity,
    float min_ratio = kMinVerticalVelocityRatio) noexcept;

// Computes upward bounce velocity off the paddle based on hit x-offset from paddle center.
[[nodiscard]] engine::Vec2 compute_paddle_bounce_velocity(
    float hit_x,
    const Paddle& paddle,
    float speed,
    float max_angle_rad = kMaxPaddleBounceAngleRad) noexcept;

// Updates paddle center from pointer or keyboard input and clamps within arena bounds.
void update_paddle(Paddle& paddle,
                   const engine::InputSnapshot& input,
                   float dt,
                   const ArenaBounds& bounds = ArenaBounds{}) noexcept;

// Docks a ball onto the paddle, clearing velocity and trail.
void dock_ball_on_paddle(Ball& ball,
                         const Paddle& paddle,
                         float dock_offset_x = 0.0f,
                         const ArenaBounds& bounds = ArenaBounds{}) noexcept;

// Keeps a docked ball aligned with the paddle while clamping inside arena bounds.
void sync_docked_ball(Ball& ball,
                      const Paddle& paddle,
                      const ArenaBounds& bounds = ArenaBounds{}) noexcept;

// Computes a deterministic slight serve angle from paddle motion or dock offset.
[[nodiscard]] float compute_serve_angle(const Paddle& paddle, float dock_offset_x = 0.0f) noexcept;

// Launches a docked active ball upward at angle_from_vertical_radians (0 = straight up).
bool launch_ball(Ball& ball, float angle_from_vertical_radians = 0.22f) noexcept;

// Steps a ball for dt seconds against arena walls, paddle, and candidate AABBs.
// - When ball.piercing is true, the ball passes through AABBs unless solid_on_pierce[i] != 0
//   (e.g., unbreakable Steel bricks). Per-ball pierced_ids tracks overlapped collider IDs
//   (from aabb_ids[i], or i if aabb_ids is empty) across consecutive fixed steps so a
//   multi-HP brick is damaged once per pass rather than every fixed step.
// - When sticky_paddle is true, top/upper paddle hits dock the ball onto the paddle at its
//   impact offset and set result.ball_caught = true.
[[nodiscard]] BallStepResult step_ball_against_aabbs(
    Ball& ball,
    const Paddle& paddle,
    std::span<const Aabb> aabbs,
    float dt,
    const ArenaBounds& bounds = ArenaBounds{},
    std::span<const std::uint8_t> solid_on_pierce = {},
    std::span<const std::size_t> aabb_ids = {},
    bool sticky_paddle = false);

}  // namespace breakout::game

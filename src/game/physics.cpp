#include "game/physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace breakout::game {

namespace {

using engine::InputSnapshot;
using engine::Vec2;

constexpr float kSkinEpsilon = 1e-3f;
constexpr float kSimultaneousTimeEps = 1e-4f;
constexpr float kOverlapIgnoreEps = 1e-5f;
constexpr int kMaxSubsteps = 8;

[[nodiscard]] constexpr float dot(Vec2 a, Vec2 b) noexcept {
  return a.x * b.x + a.y * b.y;
}

[[nodiscard]] constexpr float length_sq(Vec2 v) noexcept {
  return v.x * v.x + v.y * v.y;
}

[[nodiscard]] float length(Vec2 v) noexcept {
  return std::hypot(v.x, v.y);
}

[[nodiscard]] bool is_finite_vec2(Vec2 v) noexcept {
  return std::isfinite(v.x) && std::isfinite(v.y);
}

[[nodiscard]] bool circle_overlaps_aabb(Vec2 center, float radius, const Aabb& box) noexcept {
  const float cx = std::clamp(center.x, box.min_x, box.max_x);
  const float cy = std::clamp(center.y, box.min_y, box.max_y);
  const float dx = center.x - cx;
  const float dy = center.y - cy;
  return (dx * dx + dy * dy) <= (radius * radius);
}

[[nodiscard]] Vec2 reflect_velocity(Vec2 v, Vec2 unit_normal) noexcept {
  const float vn = dot(v, unit_normal);
  return Vec2{
      v.x - 2.0f * vn * unit_normal.x,
      v.y - 2.0f * vn * unit_normal.y,
  };
}

[[nodiscard]] Vec2 clamp_speed(Vec2 velocity, float max_speed) noexcept {
  if (max_speed <= 0.0f || !std::isfinite(max_speed)) {
    return velocity;
  }
  const float spd = length(velocity);
  if (spd > max_speed && spd > 1e-6f) {
    const float scale = max_speed / spd;
    return Vec2{velocity.x * scale, velocity.y * scale};
  }
  return velocity;
}

void clamp_paddle_position(Paddle& paddle, const ArenaBounds& bounds) noexcept {
  const float half_w = std::max(0.0f, paddle.half_width());
  const float min_x = bounds.left + half_w;
  const float max_x = bounds.right - half_w;
  if (min_x <= max_x) {
    paddle.position.x = std::clamp(paddle.position.x, min_x, max_x);
  } else {
    paddle.position.x = (bounds.left + bounds.right) * 0.5f;
  }
}

[[nodiscard]] float clamp_dock_offset(float offset_x,
                                      const Paddle& paddle,
                                      float ball_radius) noexcept {
  const float max_offset = std::max(0.0f, paddle.half_width() - std::max(0.0f, ball_radius));
  if (!std::isfinite(offset_x)) {
    return 0.0f;
  }
  return std::clamp(offset_x, -max_offset, max_offset);
}

[[nodiscard]] std::array<WallSweepHit, 3> sweep_individual_walls(
    Vec2 start,
    Vec2 delta,
    float radius,
    const ArenaBounds& bounds) noexcept {
  std::array<WallSweepHit, 3> hits{};
  if (!is_finite_vec2(start) || !is_finite_vec2(delta) || !std::isfinite(radius) ||
      radius <= 0.0f) {
    return hits;
  }

  // Left wall: x = bounds.left + radius
  if (delta.x < 0.0f) {
    const float target_x = bounds.left + radius;
    if (start.x <= target_x) {
      hits[0] = WallSweepHit{true, 0.0f, WallSide::Left, Vec2{1.0f, 0.0f},
                             Vec2{bounds.left, start.y}};
    } else if (start.x + delta.x <= target_x) {
      const float t = std::clamp((target_x - start.x) / delta.x, 0.0f, 1.0f);
      hits[0] = WallSweepHit{true, t, WallSide::Left, Vec2{1.0f, 0.0f},
                             Vec2{bounds.left, start.y + t * delta.y}};
    }
  }

  // Right wall: x = bounds.right - radius
  if (delta.x > 0.0f) {
    const float target_x = bounds.right - radius;
    if (start.x >= target_x) {
      hits[1] = WallSweepHit{true, 0.0f, WallSide::Right, Vec2{-1.0f, 0.0f},
                             Vec2{bounds.right, start.y}};
    } else if (start.x + delta.x >= target_x) {
      const float t = std::clamp((target_x - start.x) / delta.x, 0.0f, 1.0f);
      hits[1] = WallSweepHit{true, t, WallSide::Right, Vec2{-1.0f, 0.0f},
                             Vec2{bounds.right, start.y + t * delta.y}};
    }
  }

  // Top wall: y = bounds.top + radius
  if (delta.y < 0.0f) {
    const float target_y = bounds.top + radius;
    if (start.y <= target_y) {
      hits[2] = WallSweepHit{true, 0.0f, WallSide::Top, Vec2{0.0f, 1.0f},
                             Vec2{start.x, bounds.top}};
    } else if (start.y + delta.y <= target_y) {
      const float t = std::clamp((target_y - start.y) / delta.y, 0.0f, 1.0f);
      hits[2] = WallSweepHit{true, t, WallSide::Top, Vec2{0.0f, 1.0f},
                             Vec2{start.x + t * delta.x, bounds.top}};
    }
  }

  return hits;
}

struct IndexedSweepHit {
  std::size_t index = 0;
  SweepHit hit{};
};

}  // namespace

SweepHit swept_circle_vs_aabb(Vec2 start, Vec2 delta, float radius, const Aabb& box) noexcept {
  SweepHit result{};
  if (!is_finite_vec2(start) || !is_finite_vec2(delta) || !std::isfinite(radius) ||
      radius <= 0.0f || box.min_x > box.max_x || box.min_y > box.max_y) {
    return result;
  }

  // 1. Check for initial overlap against the unexpanded AABB.
  const Vec2 closest{
      std::clamp(start.x, box.min_x, box.max_x),
      std::clamp(start.y, box.min_y, box.max_y),
  };
  const Vec2 diff{start.x - closest.x, start.y - closest.y};
  const float dist_sq = length_sq(diff);
  const float r_sq = radius * radius;

  if (dist_sq < r_sq) {
    if (dist_sq <= 1e-12f) {
      // Circle center is inside the AABB: resolve along the shallowest axis.
      const float d_left = start.x - box.min_x;
      const float d_right = box.max_x - start.x;
      const float d_top = start.y - box.min_y;
      const float d_bottom = box.max_y - start.y;

      float min_d = d_left;
      Vec2 normal{-1.0f, 0.0f};
      Vec2 contact{box.min_x, start.y};

      if (d_right < min_d) {
        min_d = d_right;
        normal = Vec2{1.0f, 0.0f};
        contact = Vec2{box.max_x, start.y};
      }
      if (d_top < min_d) {
        min_d = d_top;
        normal = Vec2{0.0f, -1.0f};
        contact = Vec2{start.x, box.min_y};
      }
      if (d_bottom < min_d) {
        min_d = d_bottom;
        normal = Vec2{0.0f, 1.0f};
        contact = Vec2{start.x, box.max_y};
      }

      result.hit = true;
      result.t = 0.0f;
      result.normal = normal;
      result.contact_point = contact;
      result.started_overlapping = true;
      result.penetration = min_d + radius;
      return result;
    }

    const float dist = std::sqrt(dist_sq);
    const Vec2 normal{diff.x / dist, diff.y / dist};
    const float penetration = radius - dist;
    if (dot(delta, normal) < 0.0f || penetration > kOverlapIgnoreEps) {
      result.hit = true;
      result.t = 0.0f;
      result.normal = normal;
      result.contact_point = closest;
      result.started_overlapping = penetration > kOverlapIgnoreEps;
      result.penetration = penetration;
      return result;
    }
  }

  // Zero displacement and not overlapping -> no hit.
  const float a = length_sq(delta);
  if (a <= 1e-12f) {
    return result;
  }

  // 2. Fast broadphase reject against the outer Minkowski-expanded AABB.
  const float seg_min_x = std::min(start.x, start.x + delta.x);
  const float seg_max_x = std::max(start.x, start.x + delta.x);
  const float seg_min_y = std::min(start.y, start.y + delta.y);
  const float seg_max_y = std::max(start.y, start.y + delta.y);
  if (seg_max_x < box.min_x - radius || seg_min_x > box.max_x + radius ||
      seg_max_y < box.min_y - radius || seg_min_y > box.max_y + radius) {
    return result;
  }

  auto consider_flat = [&](float t, Vec2 normal, Vec2 contact) noexcept {
    if (t >= 0.0f && t <= 1.0f && (!result.hit || t < result.t)) {
      result.hit = true;
      result.t = t;
      result.normal = normal;
      result.contact_point = contact;
      result.started_overlapping = false;
      result.penetration = 0.0f;
    }
  };

  // 3. Test the 4 Minkowski-shifted flat faces.
  if (delta.x > 0.0f) {
    const float t = (box.min_x - radius - start.x) / delta.x;
    if (t >= -1e-6f && t <= 1.0f) {
      const float tc = std::max(0.0f, t);
      const float y = start.y + tc * delta.y;
      if (y >= box.min_y && y <= box.max_y) {
        consider_flat(tc, Vec2{-1.0f, 0.0f}, Vec2{box.min_x, y});
      }
    }
  } else if (delta.x < 0.0f) {
    const float t = (box.max_x + radius - start.x) / delta.x;
    if (t >= -1e-6f && t <= 1.0f) {
      const float tc = std::max(0.0f, t);
      const float y = start.y + tc * delta.y;
      if (y >= box.min_y && y <= box.max_y) {
        consider_flat(tc, Vec2{1.0f, 0.0f}, Vec2{box.max_x, y});
      }
    }
  }

  if (delta.y > 0.0f) {
    const float t = (box.min_y - radius - start.y) / delta.y;
    if (t >= -1e-6f && t <= 1.0f) {
      const float tc = std::max(0.0f, t);
      const float x = start.x + tc * delta.x;
      if (x >= box.min_x && x <= box.max_x) {
        consider_flat(tc, Vec2{0.0f, -1.0f}, Vec2{x, box.min_y});
      }
    }
  } else if (delta.y < 0.0f) {
    const float t = (box.max_y + radius - start.y) / delta.y;
    if (t >= -1e-6f && t <= 1.0f) {
      const float tc = std::max(0.0f, t);
      const float x = start.x + tc * delta.x;
      if (x >= box.min_x && x <= box.max_x) {
        consider_flat(tc, Vec2{0.0f, 1.0f}, Vec2{x, box.max_y});
      }
    }
  }

  // 4. Test the 4 Minkowski corner circles of radius r for exact corner normals.
  const std::array<Vec2, 4> corners = {
      Vec2{box.min_x, box.min_y},
      Vec2{box.max_x, box.min_y},
      Vec2{box.min_x, box.max_y},
      Vec2{box.max_x, box.max_y},
  };

  for (const Vec2& corner : corners) {
    const float mx = start.x - corner.x;
    const float my = start.y - corner.y;
    const float b = mx * delta.x + my * delta.y;
    if (b >= 0.0f) {
      continue;  // Moving away from or tangent to this corner.
    }

    const float c = mx * mx + my * my - r_sq;
    if (c <= 0.0f) {
      const float m_len = std::hypot(mx, my);
      if (m_len > 1e-6f && (!result.hit || 0.0f < result.t - 1e-6f)) {
        result.hit = true;
        result.t = 0.0f;
        result.normal = Vec2{mx / m_len, my / m_len};
        result.contact_point = corner;
        result.started_overlapping = false;
        result.penetration = 0.0f;
      }
      continue;
    }

    const float disc = b * b - a * c;
    if (disc < 0.0f) {
      continue;
    }

    const float sqrt_disc = std::sqrt(disc);
    // Cancellation-free smaller positive root of a*t^2 + 2*b*t + c = 0.
    const float t = c / (-b + sqrt_disc);
    if (t >= 0.0f && t <= 1.0f && (!result.hit || t < result.t - 1e-6f)) {
      const float hx = start.x + t * delta.x - corner.x;
      const float hy = start.y + t * delta.y - corner.y;
      const float h_len = std::hypot(hx, hy);
      if (h_len > 1e-6f) {
        result.hit = true;
        result.t = t;
        result.normal = Vec2{hx / h_len, hy / h_len};
        result.contact_point = corner;
        result.started_overlapping = false;
        result.penetration = 0.0f;
      }
    }
  }

  return result;
}

WallSweepHit swept_circle_vs_walls(Vec2 start,
                                   Vec2 delta,
                                   float radius,
                                   const ArenaBounds& bounds) noexcept {
  const auto hits = sweep_individual_walls(start, delta, radius, bounds);
  WallSweepHit best{};
  for (const auto& candidate : hits) {
    if (candidate.hit && (!best.hit || candidate.t < best.t)) {
      best = candidate;
    }
  }
  return best;
}

Vec2 enforce_min_vertical_velocity(Vec2 velocity, float min_ratio) noexcept {
  if (!is_finite_vec2(velocity)) {
    return Vec2{0.0f, 0.0f};
  }
  const float spd = length(velocity);
  if (spd <= 1e-6f) {
    return velocity;
  }

  const float clamped_ratio =
      std::isfinite(min_ratio) ? std::clamp(min_ratio, 0.0f, 0.99f) : kMinVerticalVelocityRatio;
  const float min_vy = spd * clamped_ratio;
  if (std::fabs(velocity.y) >= min_vy) {
    return velocity;
  }

  // If vy == 0, bias upward (-1) to steer away from the bottom pit.
  const float sign_y = (velocity.y > 0.0f) ? 1.0f : -1.0f;
  const float sign_x = (velocity.x < 0.0f) ? -1.0f : 1.0f;
  const float new_vy = sign_y * min_vy;
  const float new_vx = sign_x * std::sqrt(std::max(0.0f, spd * spd - new_vy * new_vy));
  return Vec2{new_vx, new_vy};
}

Vec2 compute_paddle_bounce_velocity(float hit_x,
                                    const Paddle& paddle,
                                    float speed,
                                    float max_angle_rad) noexcept {
  const float safe_speed = (std::isfinite(speed) && speed > 0.0f) ? speed : kDefaultBallBaseSpeed;
  const float half_w = std::max(1.0f, paddle.half_width());
  const float safe_hit_x = std::isfinite(hit_x) ? hit_x : paddle.position.x;
  const float offset = std::clamp((safe_hit_x - paddle.position.x) / half_w, -1.0f, 1.0f);
  const float clamped_max_angle = std::isfinite(max_angle_rad)
                                      ? std::clamp(max_angle_rad, 0.0f, 1.45f)
                                      : kMaxPaddleBounceAngleRad;
  const float angle = offset * clamped_max_angle;

  const Vec2 reflected{
      safe_speed * std::sin(angle),
      -safe_speed * std::cos(angle),
  };
  return enforce_min_vertical_velocity(reflected);
}

void update_paddle(Paddle& paddle,
                   const InputSnapshot& input,
                   float dt,
                   const ArenaBounds& bounds) noexcept {
  paddle.prev_x = paddle.position.x;
  if (!std::isfinite(dt) || dt <= 0.0f) {
    clamp_paddle_position(paddle, bounds);
    return;
  }

  if (input.pointer_active && std::isfinite(input.pointer_virtual.x)) {
    paddle.position.x = input.pointer_virtual.x;
  } else {
    if (std::isfinite(input.pointer_delta_x) && input.pointer_delta_x != 0.0f) {
      paddle.position.x += input.pointer_delta_x;
    }
    if (std::isfinite(input.move_axis) && input.move_axis != 0.0f) {
      const float axis = std::clamp(input.move_axis, -1.0f, 1.0f);
      paddle.position.x += axis * paddle.speed * dt;
    }
  }

  clamp_paddle_position(paddle, bounds);
}

void dock_ball_on_paddle(Ball& ball,
                         const Paddle& paddle,
                         float dock_offset_x,
                         const ArenaBounds& bounds) noexcept {
  ball.docked = true;
  ball.active = true;
  ball.velocity = Vec2{0.0f, 0.0f};
  ball.dock_offset_x = clamp_dock_offset(dock_offset_x, paddle, ball.radius);
  sync_docked_ball(ball, paddle, bounds);
  ball.snap_prev();
  ball.trail.clear();
  ball.pierced_ids.clear();
}

void sync_docked_ball(Ball& ball, const Paddle& paddle, const ArenaBounds& bounds) noexcept {
  ball.prev_position = ball.position;
  ball.dock_offset_x = clamp_dock_offset(ball.dock_offset_x, paddle, ball.radius);

  const float min_x = bounds.left + ball.radius;
  const float max_x = bounds.right - ball.radius;
  float target_x = paddle.position.x + ball.dock_offset_x;
  if (min_x <= max_x) {
    target_x = std::clamp(target_x, min_x, max_x);
  }

  ball.position.x = target_x;
  ball.position.y = paddle.position.y - paddle.half_height() - ball.radius - kBallDockGap;
}

float compute_serve_angle(const Paddle& paddle, float dock_offset_x) noexcept {
  const float dx = paddle.position.x - paddle.prev_x;
  if (std::fabs(dx) > 1e-3f) {
    return (dx > 0.0f) ? 0.28f : -0.28f;
  }
  if (std::fabs(dock_offset_x) > 1e-3f && paddle.half_width() > 1.0f) {
    const float norm = std::clamp(dock_offset_x / paddle.half_width(), -1.0f, 1.0f);
    return norm * 0.45f;
  }
  return 0.22f;
}

bool launch_ball(Ball& ball, float angle_from_vertical_radians) noexcept {
  if (!ball.active || !ball.docked) {
    return false;
  }

  const float speed =
      (std::isfinite(ball.base_speed) && ball.base_speed > 0.0f)
          ? ((ball.max_speed > 0.0f) ? std::min(ball.base_speed, ball.max_speed) : ball.base_speed)
          : kDefaultBallBaseSpeed;

  const float safe_angle = std::isfinite(angle_from_vertical_radians)
                               ? std::clamp(angle_from_vertical_radians,
                                            -kMaxPaddleBounceAngleRad,
                                            kMaxPaddleBounceAngleRad)
                               : 0.22f;

  ball.docked = false;
  ball.velocity = enforce_min_vertical_velocity(Vec2{
      speed * std::sin(safe_angle),
      -speed * std::cos(safe_angle),
  });
  ball.snap_prev();
  ball.trail.clear();
  ball.pierced_ids.clear();
  ball.trail.push(ball.position);
  return true;
}

BallStepResult step_ball_against_aabbs(Ball& ball,
                                       const Paddle& paddle,
                                       std::span<const Aabb> aabbs,
                                       float dt,
                                       const ArenaBounds& bounds,
                                       std::span<const std::uint8_t> solid_on_pierce,
                                       std::span<const std::size_t> aabb_ids,
                                       bool sticky_paddle) {
  BallStepResult result{};
  if (!ball.active || !std::isfinite(dt) || dt <= 0.0f) {
    return result;
  }

  if (ball.docked) {
    sync_docked_ball(ball, paddle, bounds);
    return result;
  }

  if (!is_finite_vec2(ball.position) || !is_finite_vec2(ball.velocity) ||
      !std::isfinite(ball.radius) || ball.radius <= 0.0f) {
    return result;
  }

  ball.prev_position = ball.position;
  const PiercedIdSet prev_pierced_ids = ball.piercing ? ball.pierced_ids : PiercedIdSet{};

  std::vector<std::uint8_t> pierced_this_step;
  if (ball.piercing && !aabbs.empty()) {
    pierced_this_step.assign(aabbs.size(), std::uint8_t{0});
  }

  std::vector<IndexedSweepHit> solid_aabb_candidates;
  std::vector<IndexedSweepHit> pierce_candidates;
  std::vector<WallSweepHit> sim_walls;
  std::vector<IndexedSweepHit> sim_aabbs;

  float remaining_dt = dt;
  for (int substep = 0; substep < kMaxSubsteps && remaining_dt > 1e-6f; ++substep) {
    const Vec2 delta{ball.velocity.x * remaining_dt, ball.velocity.y * remaining_dt};
    if (length_sq(delta) <= 1e-12f) {
      break;
    }

    solid_aabb_candidates.clear();
    pierce_candidates.clear();

    bool has_solid = false;
    float earliest_solid_t = 1.0f;

    // 1. Arena walls (left, right, top).
    const auto wall_hits = sweep_individual_walls(ball.position, delta, ball.radius, bounds);
    for (const auto& wh : wall_hits) {
      if (wh.hit && (!has_solid || wh.t < earliest_solid_t)) {
        has_solid = true;
        earliest_solid_t = wh.t;
      }
    }

    // 2. Paddle (only collide while ball is descending).
    SweepHit paddle_hit{};
    if (ball.velocity.y > 0.0f) {
      paddle_hit = swept_circle_vs_aabb(ball.position, delta, ball.radius, paddle.aabb());
      if (paddle_hit.hit && (!has_solid || paddle_hit.t < earliest_solid_t)) {
        has_solid = true;
        earliest_solid_t = paddle_hit.t;
      }
    }

    // 3. Candidate brick/obstacle AABBs.
    for (std::size_t i = 0; i < aabbs.size(); ++i) {
      const bool is_solid =
          !ball.piercing || (i < solid_on_pierce.size() && solid_on_pierce[i] != 0);
      const std::size_t collider_id = (i < aabb_ids.size()) ? aabb_ids[i] : i;
      if (!is_solid && (pierced_this_step[i] != 0 || prev_pierced_ids.contains(collider_id))) {
        continue;
      }

      const SweepHit hit = swept_circle_vs_aabb(ball.position, delta, ball.radius, aabbs[i]);
      if (!hit.hit) {
        continue;
      }

      if (is_solid) {
        if (!has_solid || hit.t < earliest_solid_t) {
          has_solid = true;
          earliest_solid_t = hit.t;
        }
        solid_aabb_candidates.push_back(IndexedSweepHit{i, hit});
      } else {
        pierce_candidates.push_back(IndexedSweepHit{i, hit});
      }
    }

    // Record any non-solid pierced AABBs encountered up to earliest_solid_t.
    if (!pierce_candidates.empty()) {
      std::sort(pierce_candidates.begin(),
                pierce_candidates.end(),
                [](const IndexedSweepHit& lhs, const IndexedSweepHit& rhs) noexcept {
                  if (lhs.hit.t != rhs.hit.t) {
                    return lhs.hit.t < rhs.hit.t;
                  }
                  return lhs.index < rhs.index;
                });

      for (const auto& ph : pierce_candidates) {
        if (!has_solid || ph.hit.t <= earliest_solid_t + kSimultaneousTimeEps) {
          pierced_this_step[ph.index] = std::uint8_t{1};
          result.aabb_hits.push_back(
              AabbHitEvent{ph.index, ph.hit.contact_point, ph.hit.normal});
        }
      }
    }

    if (!has_solid) {
      ball.position.x += delta.x;
      ball.position.y += delta.y;
      break;
    }

    // Advance ball to the earliest solid impact time.
    const float clamped_t = std::clamp(earliest_solid_t, 0.0f, 1.0f);
    ball.position.x += delta.x * clamped_t;
    ball.position.y += delta.y * clamped_t;

    const float sim_cutoff = earliest_solid_t + kSimultaneousTimeEps;
    const bool sim_paddle = paddle_hit.hit && paddle_hit.t <= sim_cutoff;

    sim_walls.clear();
    for (const auto& wh : wall_hits) {
      if (wh.hit && wh.t <= sim_cutoff) {
        sim_walls.push_back(wh);
      }
    }

    sim_aabbs.clear();
    for (const auto& sh : solid_aabb_candidates) {
      if (sh.hit.t <= sim_cutoff) {
        sim_aabbs.push_back(sh);
      }
    }

    if (sim_paddle) {
      result.paddle_hit = true;
      const float half_w = std::max(1.0f, paddle.half_width());
      result.paddle_hit_offset =
          std::clamp((ball.position.x - paddle.position.x) / half_w, -1.0f, 1.0f);

      if (sticky_paddle && (paddle_hit.normal.y <= -0.15f || ball.position.y <= paddle.position.y)) {
        result.ball_caught = true;
        const Vec2 step_start_prev = ball.prev_position;
        dock_ball_on_paddle(ball, paddle, ball.position.x - paddle.position.x, bounds);
        ball.prev_position = step_start_prev;
        return result;
      }

      float spd = length(ball.velocity);
      if (spd <= 1e-4f) {
        spd = ball.base_speed;
      }
      if (ball.max_speed > 0.0f) {
        spd = std::min(spd, ball.max_speed);
      }

      if (paddle_hit.normal.y <= -0.15f || ball.position.y <= paddle.position.y) {
        ball.velocity = compute_paddle_bounce_velocity(ball.position.x, paddle, spd);
        const float top_clearance =
            paddle.position.y - paddle.half_height() - ball.radius - kSkinEpsilon;
        if (ball.position.y > top_clearance) {
          ball.position.y = top_clearance;
        }
      } else {
        const float push = paddle_hit.penetration + kSkinEpsilon;
        ball.position.x += paddle_hit.normal.x * push;
        ball.position.y += paddle_hit.normal.y * push;
        if (dot(ball.velocity, paddle_hit.normal) < 0.0f) {
          ball.velocity = reflect_velocity(ball.velocity, paddle_hit.normal);
        }
        ball.velocity = clamp_speed(ball.velocity, ball.max_speed);
        ball.velocity = enforce_min_vertical_velocity(ball.velocity);
      }

      for (const auto& wh : sim_walls) {
        result.wall_hit = true;
        result.last_wall = wh.side;
        if (wh.side == WallSide::Left) {
          ball.position.x = std::max(ball.position.x, bounds.left + ball.radius) + kSkinEpsilon;
          ball.velocity.x = std::fabs(ball.velocity.x);
        } else if (wh.side == WallSide::Right) {
          ball.position.x = std::min(ball.position.x, bounds.right - ball.radius) - kSkinEpsilon;
          ball.velocity.x = -std::fabs(ball.velocity.x);
        } else {
          ball.position.y = std::max(ball.position.y, bounds.top + ball.radius) + kSkinEpsilon;
          ball.velocity.y = std::fabs(ball.velocity.y);
        }
      }
    } else if (sim_aabbs.empty() && !sim_walls.empty()) {
      for (const auto& wh : sim_walls) {
        result.wall_hit = true;
        result.last_wall = wh.side;
        if (wh.side == WallSide::Left) {
          ball.position.x = std::max(ball.position.x, bounds.left + ball.radius) + kSkinEpsilon;
          if (ball.velocity.x < 0.0f) {
            ball.velocity.x = -ball.velocity.x;
          }
        } else if (wh.side == WallSide::Right) {
          ball.position.x = std::min(ball.position.x, bounds.right - ball.radius) - kSkinEpsilon;
          if (ball.velocity.x > 0.0f) {
            ball.velocity.x = -ball.velocity.x;
          }
        } else {
          ball.position.y = std::max(ball.position.y, bounds.top + ball.radius) + kSkinEpsilon;
          if (ball.velocity.y < 0.0f) {
            ball.velocity.y = -ball.velocity.y;
          }
        }
      }
      ball.velocity = clamp_speed(ball.velocity, ball.max_speed);
      ball.velocity = enforce_min_vertical_velocity(ball.velocity);
    } else if (!sim_aabbs.empty()) {
      // Combine normals of all simultaneous solid contacts so brick seams reflect once.
      Vec2 normal_sum{0.0f, 0.0f};
      float max_penetration = 0.0f;
      for (const auto& sh : sim_aabbs) {
        normal_sum.x += sh.hit.normal.x;
        normal_sum.y += sh.hit.normal.y;
        max_penetration = std::max(max_penetration, sh.hit.penetration);
        result.aabb_hits.push_back(
            AabbHitEvent{sh.index, sh.hit.contact_point, sh.hit.normal});
      }
      for (const auto& wh : sim_walls) {
        result.wall_hit = true;
        result.last_wall = wh.side;
        normal_sum.x += wh.normal.x;
        normal_sum.y += wh.normal.y;
      }

      Vec2 combined_normal{};
      const float n_len = length(normal_sum);
      if (n_len > 1e-5f) {
        combined_normal = Vec2{normal_sum.x / n_len, normal_sum.y / n_len};
      } else {
        const float v_len = length(ball.velocity);
        if (v_len > 1e-5f) {
          combined_normal = Vec2{-ball.velocity.x / v_len, -ball.velocity.y / v_len};
        } else {
          combined_normal = sim_aabbs[0].hit.normal;
        }
      }

      const float push = max_penetration + kSkinEpsilon;
      ball.position.x += combined_normal.x * push;
      ball.position.y += combined_normal.y * push;

      if (dot(ball.velocity, combined_normal) < 0.0f) {
        ball.velocity = reflect_velocity(ball.velocity, combined_normal);
      }
      ball.velocity = clamp_speed(ball.velocity, ball.max_speed);
      ball.velocity = enforce_min_vertical_velocity(ball.velocity);
    }

    remaining_dt *= (1.0f - clamped_t);
  }

  // Keep ball safely inside left/right/top walls after any corner depenetration.
  const float min_x = bounds.left + ball.radius;
  const float max_x = bounds.right - ball.radius;
  if (min_x <= max_x) {
    ball.position.x = std::clamp(ball.position.x, min_x, max_x);
  }
  if (ball.position.y < bounds.top + ball.radius) {
    ball.position.y = bounds.top + ball.radius;
  }

  // Refresh per-ball pierced overlap set so multi-HP bricks are damaged once per pass.
  ball.pierced_ids.clear();
  if (ball.piercing) {
    for (std::size_t i = 0; i < aabbs.size(); ++i) {
      const bool is_solid = (i < solid_on_pierce.size() && solid_on_pierce[i] != 0);
      if (!is_solid && circle_overlaps_aabb(ball.position, ball.radius, aabbs[i])) {
        const std::size_t collider_id = (i < aabb_ids.size()) ? aabb_ids[i] : i;
        ball.pierced_ids.insert(collider_id);
      }
    }
  }

  // Bottom boundary loss check.
  if (ball.position.y - ball.radius > bounds.bottom) {
    result.ball_lost = true;
    ball.active = false;
  }

  ball.trail.push(ball.position);
  return result;
}

}  // namespace breakout::game

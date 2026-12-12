#include "game/breakout_session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

namespace breakout::game {

namespace {

using engine::Color;
using engine::InputSnapshot;
using engine::ShapeBatch;
using engine::Vec2;

constexpr float kElapsedTimeWrapPeriod = 2.0f * std::numbers::pi_v<float> * 1000.0f;
constexpr float kBallEmberIntervalSeconds = 0.028f;
constexpr float kExplosiveHitStopSeconds = 0.045f;

[[nodiscard]] Color with_alpha(Color c, float a) noexcept {
  c.a = std::clamp(a, 0.0f, 1.0f);
  return c;
}

[[nodiscard]] Color mix_color(Color a, Color b, float t) noexcept {
  const float u = std::clamp(t, 0.0f, 1.0f);
  return Color{
      a.r + (b.r - a.r) * u,
      a.g + (b.g - a.g) * u,
      a.b + (b.b - a.b) * u,
      a.a + (b.a - a.a) * u,
  };
}

}  // namespace

std::vector<LevelDefinition> BreakoutSession::resolve_levels(std::vector<LevelDefinition> levels) {
  if (!levels.empty()) {
    return levels;
  }
  return starter_campaign();
}

GameConfig BreakoutSession::align_config_to_levels(GameConfig config,
                                                   std::size_t level_count) noexcept {
  config.total_levels = std::max<std::size_t>(std::size_t{1}, level_count);
  return config;
}

BreakoutSession::BreakoutSession(HighScoreStorage* storage,
                                 GameConfig config,
                                 std::vector<LevelDefinition> levels,
                                 fx::AudioBackend* audio_backend,
                                 std::uint32_t rng_seed)
    : levels_(resolve_levels(std::move(levels))),
      state_(storage, align_config_to_levels(config, levels_.size())),
      powerups_(rng_seed),
      particles_(rng_seed ^ 0xA5A55A5Au),
      audio_(audio_backend) {
  load_level(0);
  reset_paddle_and_dock_ball(true);
}

void BreakoutSession::load_level(std::size_t level_index) {
  if (levels_.empty()) {
    return;
  }
  const std::size_t clamped_index = std::min(level_index, levels_.size() - std::size_t{1});
  (void)grid_.load(levels_[clamped_index]);
}

void BreakoutSession::spawn_docked_ball() {
  balls_.clear();
  Ball ball{};
  ball.base_speed = grid_.base_ball_speed();
  ball.max_speed = std::max(kDefaultBallMaxSpeed, ball.base_speed * 1.6f);
  dock_ball_on_paddle(ball, paddle_, 0.0f, bounds_);
  balls_.push_back(ball);
}

void BreakoutSession::apply_paddle_width_modifier() noexcept {
  const float target_width = base_paddle_width_ * powerups_.paddle_width_multiplier();
  if (std::fabs(paddle_.width - target_width) > 1e-3f) {
    paddle_.width = target_width;
    const float half_w = paddle_.half_width();
    const float min_x = bounds_.left + half_w;
    const float max_x = bounds_.right - half_w;
    if (min_x <= max_x) {
      paddle_.position.x = std::clamp(paddle_.position.x, min_x, max_x);
    }
  }
}

void BreakoutSession::reset_paddle_and_dock_ball(bool center_paddle) {
  if (center_paddle) {
    paddle_ = Paddle{};
    paddle_.width = base_paddle_width_;
    paddle_.position = Vec2{(bounds_.left + bounds_.right) * 0.5f, kDefaultPaddleY};
    paddle_.snap_prev();
  } else {
    paddle_.width = base_paddle_width_;
    apply_paddle_width_modifier();
  }
  spawn_docked_ball();
}

void BreakoutSession::start_new_game(std::size_t starting_level) {
  state_.start_new_game(starting_level);
  powerups_.clear_all();
  particles_.clear();
  camera_fx_.reset();
  ember_accumulator_ = 0.0f;
  phase_lockout_remaining_ = 0.0f;
  load_level(state_.level_index());
  reset_paddle_and_dock_ball(true);
}

void BreakoutSession::start_at_level(std::size_t level_index) {
  start_new_game(level_index);
}

bool BreakoutSession::resume_from_pause() noexcept {
  if (!state_.is_paused()) {
    return false;
  }
  return toggle_pause();
}

void BreakoutSession::restart_current_level() {
  start_new_game(state_.level_index());
}

void BreakoutSession::return_to_title() {
  state_.return_to_title();
  powerups_.clear_all();
  particles_.clear();
  camera_fx_.reset();
  ember_accumulator_ = 0.0f;
  phase_lockout_remaining_ = 0.0f;
  load_level(0);
  reset_paddle_and_dock_ball(true);
}

bool BreakoutSession::advance_or_restart() {
  switch (state_.phase()) {
    case GamePhase::Title:
    case GamePhase::GameOver:
    case GamePhase::Victory:
      start_new_game(0);
      return true;

    case GamePhase::LevelClear:
      if (state_.advance_to_next_level()) {
        if (state_.phase() == GamePhase::Serve) {
          powerups_.clear_all();
          particles_.clear();
          camera_fx_.reset();
          ember_accumulator_ = 0.0f;
          phase_lockout_remaining_ = 0.0f;
          load_level(state_.level_index());
          reset_paddle_and_dock_ball(true);
        }
        return true;
      }
      return false;

    case GamePhase::Serve:
      if (state_.launch_ball()) {
        (void)release_docked_balls(true);
        return true;
      }
      return false;

    case GamePhase::Paused:
      return resume_from_pause();

    case GamePhase::Playing:
      return false;
  }
  return false;
}

std::string_view BreakoutSession::level_name_at(std::size_t index) const noexcept {
  if (index >= levels_.size()) {
    return std::string_view{};
  }
  return levels_[index].name;
}

bool BreakoutSession::toggle_pause() noexcept {
  const bool was_paused = state_.is_paused();
  if (!state_.toggle_pause()) {
    return false;
  }
  if (was_paused && !state_.is_paused()) {
    snap_interpolation();
  }
  return true;
}

void BreakoutSession::snap_gameplay_interpolation() noexcept {
  paddle_.snap_prev();
  for (auto& ball : balls_) {
    ball.snap_prev();
  }
  powerups_.snap_interpolation();
}

void BreakoutSession::snap_interpolation() noexcept {
  snap_gameplay_interpolation();
  particles_.snap_interpolation();
}

bool BreakoutSession::release_docked_balls(bool play_sound) {
  bool released_any = false;
  for (auto& ball : balls_) {
    if (ball.active && ball.docked) {
      const float angle = compute_serve_angle(paddle_, ball.dock_offset_x);
      if (launch_ball(ball, angle)) {
        released_any = true;
      }
    }
  }
  if (released_any && play_sound) {
    audio_.play_paddle_bounce(0.0f);
  }
  return released_any;
}

void BreakoutSession::set_reduced_motion(bool enabled) noexcept {
  particles_.set_reduced_motion(enabled);
  camera_fx_.set_reduced_motion(enabled);
}

void BreakoutSession::set_phase_lockout_duration(float seconds) noexcept {
  if (std::isfinite(seconds)) {
    phase_lockout_duration_ = std::clamp(seconds, 0.0f, 3.0f);
  }
}

void BreakoutSession::handle_brick_hit_result(const BrickHitResult& bhr,
                                              SessionStepEvents& events) {
  const auto& bricks = grid_.bricks();

  if (bhr.steel_clank) {
    events.steel_clank = true;
    audio_.play_steel_clank();
    camera_fx_.trigger_shake(0.10f);
    if (!bhr.hit_brick_indices.empty() && bhr.hit_brick_indices[0] < bricks.size()) {
      particles_.emit_paddle_sparks(
          bricks[bhr.hit_brick_indices[0]].center, Color{0.84f, 0.90f, 1.0f, 1.0f}, 6);
    }
  }
  if (bhr.bonus_triggered) {
    events.bonus_triggered = true;
  }

  bool any_scored_hit = false;
  bool any_destroyed = false;
  bool any_explosive = false;

  for (const std::size_t idx : bhr.destroyed_brick_indices) {
    if (idx >= bricks.size()) {
      continue;
    }
    const Brick& brick = bricks[idx];
    any_scored_hit = true;
    any_destroyed = true;
    events.brick_hit = true;
    events.brick_destroyed = true;

    const auto pts = static_cast<std::uint32_t>(std::max(0, brick.score_value));
    const ScoreEvent se = state_.on_brick_hit(pts, true);
    events.points_awarded += se.points_awarded;
    if (se.extra_life_awarded) {
      events.extra_life_awarded = true;
    }

    const bool is_explosive = (brick.kind == BrickKind::Explosive);
    if (is_explosive) {
      any_explosive = true;
      events.explosive_destroyed = true;
      camera_fx_.trigger_shake(0.45f);
      camera_fx_.trigger_hit_stop(kExplosiveHitStopSeconds);
    } else {
      camera_fx_.trigger_shake(0.14f);
    }

    particles_.emit_brick_shatter(
        brick.center, brick.base_color, is_explosive ? 26 : 16, is_explosive);

    const bool is_bonus = (brick.kind == BrickKind::Bonus);
    (void)powerups_.maybe_spawn_on_brick_destroyed(brick.center, is_bonus);
  }

  for (const std::size_t idx : bhr.hit_brick_indices) {
    if (idx >= bricks.size()) {
      continue;
    }
    const Brick& brick = bricks[idx];
    if (brick.alive && brick.is_breakable()) {
      any_scored_hit = true;
      events.brick_hit = true;
      const auto chip_pts = static_cast<std::uint32_t>(std::max(0, kChipHitPoints));
      const ScoreEvent se = state_.on_brick_hit(chip_pts, false);
      events.points_awarded += se.points_awarded;
      if (se.extra_life_awarded) {
        events.extra_life_awarded = true;
      }
      particles_.emit_paddle_sparks(brick.center, brick.base_color, 6);
      camera_fx_.trigger_shake(0.08f);
    }
  }

  if (any_scored_hit) {
    audio_.play_brick_hit(state_.combo(), any_destroyed, any_explosive);
  }
}

SessionStepEvents BreakoutSession::update(const InputSnapshot& input, float dt) {
  SessionStepEvents events{};
  const float safe_dt = (std::isfinite(dt) && dt > 0.0f) ? dt : 0.0f;

  if (input.launch_pressed || input.pointer_active || input.pause_pressed) {
    audio_.unlock_on_user_gesture();
  }

  if (input.pause_pressed && toggle_pause()) {
    events.pause_toggled = true;
  }

  if (state_.is_paused()) {
    return events;
  }

  elapsed_time_ = std::fmod(elapsed_time_ + safe_dt, kElapsedTimeWrapPeriod);
  if (phase_lockout_remaining_ > 0.0f) {
    phase_lockout_remaining_ = std::max(0.0f, phase_lockout_remaining_ - safe_dt);
  }

  (void)camera_fx_.update_shake(safe_dt);
  particles_.update(safe_dt);
  grid_.update_timers(safe_dt);

  // Brief punchy hit-stop freezes simulation ticks during explosive breaks while FX keep updating.
  // Snap frozen gameplay entities so alpha interpolation never micro-jitters during hit-stop.
  if (state_.phase() == GamePhase::Playing && camera_fx_.update_hit_stop(safe_dt)) {
    snap_gameplay_interpolation();
    return events;
  }

  switch (state_.phase()) {
    case GamePhase::Title: {
      paddle_.width = base_paddle_width_;
      update_paddle(paddle_, input, safe_dt, bounds_);
      for (auto& ball : balls_) {
        if (ball.docked) {
          sync_docked_ball(ball, paddle_, bounds_);
        }
      }
      if (input.launch_pressed) {
        start_new_game(0);
        events.game_started = true;
      }
      break;
    }

    case GamePhase::Serve: {
      apply_paddle_width_modifier();
      update_paddle(paddle_, input, safe_dt, bounds_);
      if (balls_.empty()) {
        spawn_docked_ball();
      }
      for (auto& ball : balls_) {
        if (ball.docked) {
          sync_docked_ball(ball, paddle_, bounds_);
        }
      }
      if (input.launch_pressed && state_.launch_ball()) {
        (void)release_docked_balls(true);
        events.ball_launched = true;
      }
      break;
    }

    case GamePhase::Playing: {
      apply_paddle_width_modifier();
      update_paddle(paddle_, input, safe_dt, bounds_);

      const bool sticky_now = powerups_.is_sticky();
      if (input.launch_pressed && release_docked_balls(true)) {
        events.ball_launched = true;
      }

      const float effective_ball_dt = safe_dt * powerups_.ball_speed_multiplier();
      const bool piercing_now = powerups_.is_piercing();

      for (auto& ball : balls_) {
        if (!ball.active) {
          continue;
        }
        ball.piercing = piercing_now;
        if (ball.docked) {
          sync_docked_ball(ball, paddle_, bounds_);
          continue;
        }

        const float travel_dist = std::hypot(ball.velocity.x * effective_ball_dt,
                                             ball.velocity.y * effective_ball_dt);
        const float query_pad = ball.radius + travel_dist + 4.0f;
        const std::vector<std::size_t> candidate_indices = grid_.query_candidates(
            ball.position.x - query_pad,
            ball.position.y - query_pad,
            ball.position.x + query_pad,
            ball.position.y + query_pad);

        candidate_aabbs_.clear();
        candidate_solid_on_pierce_.clear();
        candidate_aabbs_.reserve(candidate_indices.size());
        candidate_solid_on_pierce_.reserve(candidate_indices.size());

        const auto& all_bricks = grid_.bricks();
        for (const std::size_t brick_idx : candidate_indices) {
          const Brick& brick = all_bricks[brick_idx];
          candidate_aabbs_.push_back(Aabb::from_center_size(brick.center, brick.size));
          candidate_solid_on_pierce_.push_back(
              brick.kind == BrickKind::Steel ? std::uint8_t{1} : std::uint8_t{0});
        }

        const BallStepResult step = step_ball_against_aabbs(ball,
                                                            paddle_,
                                                            candidate_aabbs_,
                                                            effective_ball_dt,
                                                            bounds_,
                                                            candidate_solid_on_pierce_,
                                                            candidate_indices,
                                                            sticky_now);

        if (step.wall_hit) {
          events.wall_hit = true;
        }
        if (step.paddle_hit) {
          events.paddle_hit = true;
          state_.on_paddle_bounce();
          audio_.play_paddle_bounce(step.paddle_hit_offset);
          const Color spark_color =
              sticky_now ? powerup_color(PowerUpKind::StickyPaddle)
                         : Color{0.45f, 0.96f, 1.0f, 1.0f};
          particles_.emit_paddle_sparks(
              Vec2{ball.position.x, paddle_.position.y - paddle_.half_height()}, spark_color, 10);
        }
        for (const auto& hit_ev : step.aabb_hits) {
          if (hit_ev.aabb_index < candidate_indices.size()) {
            const std::size_t brick_idx = candidate_indices[hit_ev.aabb_index];
            const BrickHitResult bhr = grid_.apply_hit(brick_idx, 1);
            handle_brick_hit_result(bhr, events);
          }
        }
      }

      // Periodic subtle embers trailing behind active airborne balls.
      ember_accumulator_ += safe_dt;
      if (ember_accumulator_ >= kBallEmberIntervalSeconds) {
        ember_accumulator_ = std::fmod(ember_accumulator_, kBallEmberIntervalSeconds);
        for (const Ball& ball : balls_) {
          if (ball.active && !ball.docked) {
            const Color ember_color = ball.piercing ? Color{1.0f, 0.44f, 0.16f, 1.0f}
                                                    : Color{0.42f, 0.92f, 1.0f, 1.0f};
            particles_.emit_ball_ember(ball.position, ball.velocity, ember_color);
          }
        }
      }

      // Erase lost balls before power-up update so a simultaneous MultiBall catch
      // does not count an already-lost ball toward kMaxActiveBalls.
      std::erase_if(balls_, [](const Ball& b) noexcept { return !b.active; });

      // Advance falling power-up capsules & timed effect durations.
      const bool was_sticky = powerups_.is_sticky();
      const std::vector<PowerUpKind> collected =
          powerups_.update(safe_dt, paddle_, bounds_.bottom);
      for (const PowerUpKind kind : collected) {
        events.powerup_collected = true;
        audio_.play_powerup_pickup();
        particles_.emit_powerup_pickup(
            Vec2{paddle_.position.x, paddle_.position.y - paddle_.half_height()},
            powerup_color(kind),
            14);
        camera_fx_.trigger_shake(0.12f);

        if (kind == PowerUpKind::MultiBall) {
          (void)spawn_multiball(balls_);
        } else if (kind == PowerUpKind::WidePaddle) {
          apply_paddle_width_modifier();
        } else if (kind == PowerUpKind::PiercingBall) {
          for (auto& ball : balls_) {
            ball.piercing = true;
          }
        }
      }

      // Auto-release any sticky-caught balls immediately on the tick StickyPaddle expires.
      if (was_sticky && !powerups_.is_sticky() && release_docked_balls(false)) {
        events.ball_launched = true;
      }

      if (grid_.is_cleared()) {
        const ScoreEvent clear_ev = state_.on_level_cleared();
        events.points_awarded += clear_ev.points_awarded;
        if (clear_ev.extra_life_awarded) {
          events.extra_life_awarded = true;
        }
        events.level_cleared = true;
        powerups_.clear_all();
        paddle_.width = base_paddle_width_;
        phase_lockout_remaining_ = phase_lockout_duration_;
        if (state_.phase() == GamePhase::Victory) {
          events.victory = true;
          audio_.play_victory();
        } else {
          audio_.play_level_clear();
        }
        break;
      }

      if (balls_.empty()) {
        events.life_lost = true;
        powerups_.clear_all();
        paddle_.width = base_paddle_width_;
        camera_fx_.trigger_shake(0.55f);
        (void)state_.on_all_balls_lost();
        if (state_.phase() == GamePhase::Serve) {
          audio_.play_life_lost();
          reset_paddle_and_dock_ball(false);
        } else if (state_.phase() == GamePhase::GameOver) {
          events.game_over = true;
          phase_lockout_remaining_ = phase_lockout_duration_;
          audio_.play_game_over();
        }
      }
      break;
    }

    case GamePhase::LevelClear: {
      if (input.launch_pressed && phase_lockout_remaining_ <= 0.0f &&
          state_.advance_to_next_level()) {
        if (state_.phase() == GamePhase::Serve) {
          powerups_.clear_all();
          particles_.clear();
          camera_fx_.reset();
          load_level(state_.level_index());
          reset_paddle_and_dock_ball(true);
        }
      }
      break;
    }

    case GamePhase::GameOver:
    case GamePhase::Victory: {
      if (input.launch_pressed && phase_lockout_remaining_ <= 0.0f) {
        start_new_game(0);
        events.game_started = true;
      }
      break;
    }

    case GamePhase::Paused:
      break;
  }

  return events;
}

void BreakoutSession::render_background_grid(ShapeBatch& batch) const {
  const Color accent = grid_.palette().accent_color;
  const float center_x = (bounds_.left + bounds_.right) * 0.5f;
  const float center_y = (bounds_.top + bounds_.bottom) * 0.5f;
  const float inner_w = bounds_.width();
  const float inner_h = bounds_.height();

  constexpr int kVerticalLines = 11;
  for (int i = 1; i <= kVerticalLines; ++i) {
    const float frac = static_cast<float>(i) / static_cast<float>(kVerticalLines + 1);
    const float x = bounds_.left + frac * inner_w;
    const float pulse =
        0.045f + 0.022f * std::sin(elapsed_time_ * 1.35f + static_cast<float>(i) * 0.55f);
    batch.push_rounded_rect(
        Vec2{x, center_y}, Vec2{1.5f, inner_h}, with_alpha(accent, pulse), 0.5f, 0.0f);
  }

  constexpr int kHorizontalLines = 8;
  for (int i = 1; i <= kHorizontalLines; ++i) {
    const float frac = static_cast<float>(i) / static_cast<float>(kHorizontalLines + 1);
    const float y = bounds_.top + frac * inner_h;
    const float pulse =
        0.045f + 0.022f * std::sin(elapsed_time_ * 1.15f - static_cast<float>(i) * 0.65f);
    batch.push_rounded_rect(
        Vec2{center_x, y}, Vec2{inner_w, 1.5f}, with_alpha(accent, pulse), 0.5f, 0.0f);
  }
}

void BreakoutSession::render_arena_walls(ShapeBatch& batch) const {
  const Color accent = grid_.palette().accent_color;
  const Color wall_color =
      mix_color(Color{0.18f, 0.55f, 0.95f, 0.90f}, with_alpha(accent, 0.90f), 0.35f);
  const float wall_glow = state_.is_paused() ? 0.20f : 0.45f;

  // Top, left, and right neon border rails framing [16, 784] x [16, 600].
  batch.push_rounded_rect(Vec2{400.0f, 8.0f}, Vec2{784.0f, 8.0f}, wall_color, 4.0f, wall_glow);
  batch.push_rounded_rect(Vec2{8.0f, 300.0f}, Vec2{8.0f, 584.0f}, wall_color, 4.0f, wall_glow);
  batch.push_rounded_rect(Vec2{792.0f, 300.0f}, Vec2{8.0f, 584.0f}, wall_color, 4.0f, wall_glow);
}

void BreakoutSession::render_bricks(ShapeBatch& batch) const {
  const float pulse_fast = 0.5f + 0.5f * std::sin(elapsed_time_ * 6.0f);

  for (const Brick& brick : grid_.bricks()) {
    if (!brick.alive) {
      continue;
    }

    const Color fill = effective_color(brick);
    const float flash_boost =
        (brick.hit_flash_timer > 0.0f && kHitFlashDurationSeconds > 0.0f)
            ? std::clamp(brick.hit_flash_timer / kHitFlashDurationSeconds, 0.0f, 1.0f) * 0.65f
            : 0.0f;

    float glow = 0.50f + flash_boost;
    if (brick.kind == BrickKind::Steel) {
      glow = 0.22f + flash_boost * 0.8f;
    } else if (brick.kind == BrickKind::Explosive) {
      glow = 0.65f + 0.35f * pulse_fast + flash_boost;
    } else if (brick.kind == BrickKind::Bonus) {
      glow = 0.60f + 0.30f * pulse_fast + flash_boost;
    }

    const float corner_r = std::min(5.0f, std::min(brick.size.x, brick.size.y) * 0.25f);
    batch.push_rounded_rect(brick.center, brick.size, fill, corner_r, glow);

    const float inner_w = std::max(4.0f, brick.size.x - 10.0f);
    const float top_y = brick.center.y - brick.size.y * 0.26f;

    switch (brick.kind) {
      case BrickKind::Normal: {
        batch.push_rounded_rect(Vec2{brick.center.x, top_y},
                                Vec2{inner_w, 2.5f},
                                Color{1.0f, 1.0f, 1.0f, 0.24f},
                                1.25f,
                                0.0f);
        break;
      }

      case BrickKind::Armored:
      case BrickKind::Heavy: {
        batch.push_rounded_rect(Vec2{brick.center.x, top_y},
                                Vec2{inner_w, 2.8f},
                                Color{0.92f, 0.96f, 1.0f, 0.42f},
                                1.4f,
                                0.0f);

        const int max_pips = std::clamp(brick.max_hp, 1, 3);
        const int active_pips = std::clamp(brick.hp, 0, max_pips);
        const float pip_gap = 4.0f;
        const float pip_w = std::min(12.0f, (inner_w - pip_gap * 2.0f) / 3.0f);
        const float pip_h = 3.2f;
        const float total_w =
            static_cast<float>(max_pips) * pip_w + static_cast<float>(max_pips - 1) * pip_gap;
        const float start_x = brick.center.x - total_w * 0.5f + pip_w * 0.5f;
        const float pip_y = brick.center.y + brick.size.y * 0.20f;

        for (int p = 0; p < max_pips; ++p) {
          const float px = start_x + static_cast<float>(p) * (pip_w + pip_gap);
          const Color pip_color = (p < active_pips) ? Color{1.0f, 1.0f, 1.0f, 0.88f}
                                                    : Color{0.08f, 0.10f, 0.18f, 0.55f};
          batch.push_rounded_rect(Vec2{px, pip_y}, Vec2{pip_w, pip_h}, pip_color, 1.5f, 0.0f);
        }
        break;
      }

      case BrickKind::Steel: {
        const float trim_offset_y = brick.size.y * 0.28f;
        batch.push_rounded_rect(Vec2{brick.center.x, brick.center.y - trim_offset_y},
                                Vec2{inner_w, 2.5f},
                                Color{0.92f, 0.96f, 1.0f, 0.62f},
                                1.0f,
                                0.0f);
        batch.push_rounded_rect(Vec2{brick.center.x, brick.center.y + trim_offset_y},
                                Vec2{inner_w, 2.5f},
                                Color{0.18f, 0.22f, 0.30f, 0.72f},
                                1.0f,
                                0.0f);
        const float rivet_dx = std::max(4.0f, brick.size.x * 0.36f);
        batch.push_circle(Vec2{brick.center.x - rivet_dx, brick.center.y},
                          2.0f,
                          Color{0.95f, 0.98f, 1.0f, 0.80f},
                          0.0f);
        batch.push_circle(Vec2{brick.center.x + rivet_dx, brick.center.y},
                          2.0f,
                          Color{0.95f, 0.98f, 1.0f, 0.80f},
                          0.0f);
        break;
      }

      case BrickKind::Explosive: {
        const float core_size = std::min(brick.size.y * 0.56f, 10.0f) + 1.5f * pulse_fast;
        batch.push_rounded_rect(brick.center,
                                Vec2{core_size, core_size},
                                Color{1.0f, 0.92f, 0.45f, 0.92f},
                                2.0f,
                                0.45f,
                                std::numbers::pi_v<float> * 0.25f);
        break;
      }

      case BrickKind::Bonus: {
        batch.push_rounded_rect(brick.center,
                                Vec2{inner_w * 0.55f, 4.5f},
                                Color{1.0f, 0.99f, 0.82f, 0.85f + 0.15f * pulse_fast},
                                2.25f,
                                0.35f);
        break;
      }
    }
  }
}

void BreakoutSession::render_paddle(ShapeBatch& batch, float alpha) const {
  const float px = paddle_.interpolated_x(alpha);
  const float py = paddle_.position.y;
  const float glow = state_.is_paused() ? 0.30f : 0.85f;

  Color body_color{0.32f, 0.92f, 1.0f, 1.0f};
  if (powerups_.is_active(PowerUpKind::WidePaddle)) {
    const float blink = powerups_.is_expiring_soon(PowerUpKind::WidePaddle)
                            ? (0.35f + 0.45f * (0.5f + 0.5f * std::sin(elapsed_time_ * 18.0f)))
                            : 0.65f;
    body_color = mix_color(body_color, powerup_color(PowerUpKind::WidePaddle), blink);
  }

  // Main paddle body.
  batch.push_rounded_rect(
      Vec2{px, py}, Vec2{paddle_.width, paddle_.height}, body_color, paddle_.half_height(), glow);

  // Specular top edge highlight bar (turns luminous purple when StickyPaddle is active).
  const float highlight_w = std::max(12.0f, paddle_.width - 18.0f);
  Color top_highlight{0.92f, 0.99f, 1.0f, 0.78f};
  float top_glow = 0.15f;
  if (powerups_.is_sticky()) {
    const float sticky_alpha =
        powerups_.is_expiring_soon(PowerUpKind::StickyPaddle)
            ? (0.45f + 0.50f * (0.5f + 0.5f * std::sin(elapsed_time_ * 18.0f)))
            : 0.95f;
    top_highlight = with_alpha(powerup_color(PowerUpKind::StickyPaddle), sticky_alpha);
    top_glow = 0.65f;
  }
  batch.push_rounded_rect(Vec2{px, py - paddle_.height * 0.24f},
                          Vec2{highlight_w, 3.6f},
                          top_highlight,
                          1.8f,
                          top_glow);

  // Subtle side neon bumper accents.
  const float cap_offset = std::max(4.0f, paddle_.half_width() - 9.0f);
  const Color cap_color{1.0f, 0.32f, 0.72f, 0.90f};
  batch.push_rounded_rect(
      Vec2{px - cap_offset, py}, Vec2{6.0f, paddle_.height - 6.0f}, cap_color, 3.0f, 0.35f);
  batch.push_rounded_rect(
      Vec2{px + cap_offset, py}, Vec2{6.0f, paddle_.height - 6.0f}, cap_color, 3.0f, 0.35f);
}

void BreakoutSession::render_balls(ShapeBatch& batch, float alpha) const {
  for (const Ball& ball : balls_) {
    if (!ball.active) {
      continue;
    }

    const Color trail_tint = ball.piercing ? Color{1.0f, 0.42f, 0.18f, 1.0f}
                                           : Color{0.48f, 0.94f, 1.0f, 1.0f};

    // Fading motion trail circles behind moving balls.
    if (!ball.docked && ball.trail.count > 1) {
      const std::size_t trail_samples = ball.trail.count - std::size_t{1};
      for (std::size_t i = 0; i < trail_samples; ++i) {
        const float frac = static_cast<float>(i + std::size_t{1}) /
                           static_cast<float>(trail_samples + std::size_t{1});
        const float trail_r = ball.radius * (0.28f + 0.58f * frac);
        const float trail_a = 0.05f + 0.30f * frac * frac;
        batch.push_circle(ball.trail.at(i), trail_r, with_alpha(trail_tint, trail_a), 0.25f * frac);
      }
    }

    // Main ball body.
    const Vec2 pos = ball.interpolated_position(alpha);
    const Color ball_color = ball.piercing ? Color{1.0f, 0.78f, 0.30f, 1.0f}
                                           : Color{1.0f, 0.97f, 0.84f, 1.0f};
    const float ball_glow = state_.is_paused() ? 0.45f : (ball.piercing ? 1.35f : 1.15f);
    batch.push_circle(pos, ball.radius, ball_color, ball_glow);
  }
}

void BreakoutSession::render_serve_aim_cue(ShapeBatch& batch, float alpha) const {
  if (state_.phase() != GamePhase::Serve && state_.phase() != GamePhase::Playing) {
    return;
  }
  const float pulse = 0.5f + 0.5f * std::sin(elapsed_time_ * 4.5f);
  for (const Ball& ball : balls_) {
    if (!ball.active || !ball.docked) {
      continue;
    }
    const Vec2 origin = ball.interpolated_position(alpha);
    const float angle = compute_serve_angle(paddle_, ball.dock_offset_x);
    const float dir_x = std::sin(angle);
    const float dir_y = -std::cos(angle);
    for (int step = 1; step <= 4; ++step) {
      const float dist = 16.0f + static_cast<float>(step) * 14.0f + pulse * 3.0f;
      const float dot_a = 0.65f - static_cast<float>(step) * 0.12f;
      batch.push_circle(Vec2{origin.x + dir_x * dist, origin.y + dir_y * dist},
                        3.0f - static_cast<float>(step) * 0.35f,
                        Color{0.50f, 0.96f, 1.0f, dot_a},
                        0.35f);
    }
  }
}

void BreakoutSession::render_hud_indicators_and_phase_cue(ShapeBatch& batch, float alpha) const {
  (void)alpha;
  const float pulse = 0.5f + 0.5f * std::sin(elapsed_time_ * 4.5f);

  // Subtle top-left life indicator pips.
  const std::uint32_t max_lives = std::min<std::uint32_t>(state_.max_lives(), 8u);
  for (std::uint32_t i = 0u; i < max_lives; ++i) {
    const float cx = 32.0f + static_cast<float>(i) * 16.0f;
    const bool filled = i < state_.lives();
    const Color pip_color = filled ? Color{0.35f, 0.95f, 1.0f, 0.90f}
                                   : Color{0.25f, 0.35f, 0.50f, 0.32f};
    batch.push_circle(Vec2{cx, 32.0f}, filled ? 4.5f : 3.5f, pip_color, filled ? 0.45f : 0.0f);
  }

  // Subtle top-right level progress pips.
  const std::size_t total_levels = std::min<std::size_t>(state_.total_levels(), std::size_t{10});
  for (std::size_t i = 0; i < total_levels; ++i) {
    const float offset_from_right = static_cast<float>(total_levels - std::size_t{1} - i) * 16.0f;
    const float cx = 768.0f - offset_from_right;
    const bool current = i == state_.level_index();
    const bool cleared = i < state_.level_index();
    const Color pip_color = current ? Color{1.0f, 0.86f, 0.25f, 0.95f}
                                    : (cleared ? Color{0.22f, 0.94f, 0.64f, 0.85f}
                                               : Color{0.30f, 0.40f, 0.55f, 0.35f});
    batch.push_rounded_rect(Vec2{cx, 32.0f},
                            Vec2{10.0f, current ? 5.5f : 4.0f},
                            pip_color,
                            2.0f,
                            current ? 0.45f : 0.0f);
  }

  switch (state_.phase()) {
    case GamePhase::Title: {
      batch.push_rounded_rect(
          Vec2{400.0f, 430.0f}, Vec2{320.0f, 44.0f}, Color{0.03f, 0.05f, 0.12f, 0.72f}, 12.0f, 0.0f);
      batch.push_rounded_rect(Vec2{400.0f, 430.0f},
                              Vec2{220.0f + 24.0f * pulse, 8.0f},
                              Color{0.20f, 0.92f, 1.0f, 0.75f + 0.25f * pulse},
                              4.0f,
                              0.75f);
      break;
    }

    case GamePhase::Serve:
      break;

    case GamePhase::Paused: {
      batch.push_rounded_rect(
          Vec2{400.0f, 300.0f}, Vec2{768.0f, 584.0f}, Color{0.02f, 0.03f, 0.08f, 0.52f}, 0.0f, 0.0f);
      batch.push_rounded_rect(
          Vec2{382.0f, 300.0f}, Vec2{16.0f, 56.0f}, Color{0.45f, 0.96f, 1.0f, 0.95f}, 5.0f, 0.85f);
      batch.push_rounded_rect(
          Vec2{418.0f, 300.0f}, Vec2{16.0f, 56.0f}, Color{0.45f, 0.96f, 1.0f, 0.95f}, 5.0f, 0.85f);
      break;
    }

    case GamePhase::LevelClear: {
      batch.push_rounded_rect(
          Vec2{400.0f, 300.0f}, Vec2{340.0f, 52.0f}, Color{0.02f, 0.08f, 0.10f, 0.72f}, 12.0f, 0.0f);
      batch.push_rounded_rect(Vec2{400.0f, 300.0f},
                              Vec2{260.0f + 20.0f * pulse, 10.0f},
                              Color{0.20f, 0.96f, 0.64f, 0.85f + 0.15f * pulse},
                              5.0f,
                              0.95f);
      break;
    }

    case GamePhase::GameOver: {
      batch.push_rounded_rect(
          Vec2{400.0f, 300.0f}, Vec2{768.0f, 584.0f}, Color{0.09f, 0.02f, 0.05f, 0.56f}, 0.0f, 0.0f);
      const Color cross_color{1.0f, 0.24f, 0.44f, 0.92f};
      const float angle = std::numbers::pi_v<float> * 0.25f;
      batch.push_rounded_rect(Vec2{400.0f, 300.0f}, Vec2{76.0f, 12.0f}, cross_color, 5.0f, 0.90f, angle);
      batch.push_rounded_rect(Vec2{400.0f, 300.0f}, Vec2{76.0f, 12.0f}, cross_color, 5.0f, 0.90f, -angle);
      break;
    }

    case GamePhase::Victory: {
      batch.push_rounded_rect(
          Vec2{400.0f, 300.0f}, Vec2{380.0f, 68.0f}, Color{0.04f, 0.06f, 0.12f, 0.75f}, 14.0f, 0.0f);
      batch.push_rounded_rect(Vec2{400.0f, 290.0f},
                              Vec2{280.0f + 26.0f * pulse, 10.0f},
                              Color{1.0f, 0.88f, 0.24f, 0.95f},
                              5.0f,
                              1.05f);
      batch.push_rounded_rect(Vec2{400.0f, 312.0f},
                              Vec2{200.0f + 18.0f * pulse, 7.0f},
                              Color{0.25f, 0.95f, 1.0f, 0.90f},
                              3.5f,
                              0.85f);
      break;
    }

    case GamePhase::Playing:
      break;
  }
}

void BreakoutSession::render(ShapeBatch& batch,
                             float alpha,
                             bool draw_canvas_hud_cues) const {
  batch.clear();
  render_background_grid(batch);
  render_arena_walls(batch);
  render_bricks(batch);
  powerups_.render(batch, alpha, elapsed_time_, draw_canvas_hud_cues);
  render_paddle(batch, alpha);
  render_balls(batch, alpha);
  render_serve_aim_cue(batch, alpha);
  particles_.render(batch, alpha);
  if (draw_canvas_hud_cues) {
    render_hud_indicators_and_phase_cue(batch, alpha);
  }
}

}  // namespace breakout::game

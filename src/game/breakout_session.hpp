#pragma once

#include "engine/input.hpp"
#include "engine/math.hpp"
#include "engine/render_types.hpp"
#include "fx/audio.hpp"
#include "fx/camera_fx.hpp"
#include "fx/particles.hpp"
#include "game/game_state.hpp"
#include "game/levels.hpp"
#include "game/physics.hpp"
#include "game/powerups.hpp"
#include "game/storage.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace breakout::game {

inline constexpr float kDefaultPhaseLockoutSeconds = 0.45f;

struct SessionStepEvents {
  bool game_started = false;
  bool ball_launched = false;
  bool pause_toggled = false;
  bool wall_hit = false;
  bool paddle_hit = false;
  bool brick_hit = false;
  bool brick_destroyed = false;
  bool explosive_destroyed = false;
  bool steel_clank = false;
  bool bonus_triggered = false;
  bool powerup_collected = false;
  bool life_lost = false;
  bool extra_life_awarded = false;
  bool level_cleared = false;
  bool victory = false;
  bool game_over = false;
  std::uint32_t points_awarded = 0;
};

class BreakoutSession {
 public:
  // Non-owning storage and audio_backend pointers (when non-null) must outlive BreakoutSession.
  explicit BreakoutSession(HighScoreStorage* storage = nullptr,
                           GameConfig config = {},
                           std::vector<LevelDefinition> levels = {},
                           fx::AudioBackend* audio_backend = nullptr,
                           std::uint32_t rng_seed = 0x5EED1234u);

  // Starts a new game at starting_level, loads its BrickGrid, centers paddle, and docks ball.
  void start_new_game(std::size_t starting_level = 0);

  // UI control helpers (used by DOM HUD/menus and native tests).
  void start_at_level(std::size_t level_index);
  bool resume_from_pause() noexcept;
  void restart_current_level();
  void return_to_title();
  bool advance_or_restart();

  // Toggles pause when in Serve or Playing; snaps interpolation on resume.
  bool toggle_pause() noexcept;

  // Advances fixed-step simulation by dt seconds and returns events generated on this step.
  SessionStepEvents update(const engine::InputSnapshot& input, float dt);

  // Emits background grid, walls, bricks, power-ups, paddle, balls, particles, and cues.
  // When draw_canvas_hud_cues is false (DOM HUD active), skips duplicate canvas overlays/pips
  // while keeping in-world serve aim dots and falling capsules.
  void render(engine::ShapeBatch& batch,
              float alpha = 1.0f,
              bool draw_canvas_hud_cues = true) const;

  // Snaps prev positions to current positions to avoid single-frame snaps on unpause/restore.
  void snap_interpolation() noexcept;

  // Audio, accessibility, and visual post-processing controls (ready for P3 HUD bindings).
  void unlock_audio() { audio_.unlock_on_user_gesture(); }
  void set_muted(bool muted) noexcept { audio_.set_muted(muted); }
  bool toggle_mute() noexcept { return audio_.toggle_mute(); }
  [[nodiscard]] bool is_muted() const noexcept { return audio_.is_muted(); }
  void set_master_volume(float volume) noexcept { audio_.set_master_volume(volume); }
  [[nodiscard]] float master_volume() const noexcept { return audio_.master_volume(); }

  void set_reduced_motion(bool enabled) noexcept;
  [[nodiscard]] bool reduced_motion() const noexcept { return camera_fx_.reduced_motion(); }

  void set_bloom_enabled(bool enabled) noexcept { bloom_enabled_ = enabled; }
  bool toggle_bloom() noexcept {
    bloom_enabled_ = !bloom_enabled_;
    return bloom_enabled_;
  }
  [[nodiscard]] bool bloom_enabled() const noexcept { return bloom_enabled_; }
  [[nodiscard]] bool effective_bloom_enabled() const noexcept {
    return bloom_enabled_ && !reduced_motion();
  }

  void set_phase_lockout_duration(float seconds) noexcept;
  [[nodiscard]] float phase_lockout_remaining() const noexcept { return phase_lockout_remaining_; }

  [[nodiscard]] engine::Vec2 camera_shake_offset() const noexcept {
    return camera_fx_.current_offset();
  }

  [[nodiscard]] GamePhase phase() const noexcept { return state_.phase(); }
  [[nodiscard]] bool is_paused() const noexcept { return state_.is_paused(); }
  [[nodiscard]] const GameStateMachine& state() const noexcept { return state_; }
  [[nodiscard]] const BrickGrid& grid() const noexcept { return grid_; }
  [[nodiscard]] const Paddle& paddle() const noexcept { return paddle_; }
  [[nodiscard]] Paddle& mutable_paddle() noexcept { return paddle_; }
  [[nodiscard]] const std::vector<Ball>& balls() const noexcept { return balls_; }
  [[nodiscard]] std::vector<Ball>& mutable_balls() noexcept { return balls_; }
  [[nodiscard]] const PowerUpSystem& powerups() const noexcept { return powerups_; }
  [[nodiscard]] PowerUpSystem& mutable_powerups() noexcept { return powerups_; }
  [[nodiscard]] const fx::ParticleSystem& particles() const noexcept { return particles_; }
  [[nodiscard]] const fx::CameraFx& camera_fx() const noexcept { return camera_fx_; }
  [[nodiscard]] const fx::AudioEngine& audio() const noexcept { return audio_; }
  [[nodiscard]] fx::AudioEngine& mutable_audio() noexcept { return audio_; }
  [[nodiscard]] const ArenaBounds& bounds() const noexcept { return bounds_; }
  [[nodiscard]] float elapsed_time() const noexcept { return elapsed_time_; }
  [[nodiscard]] std::size_t level_count() const noexcept { return levels_.size(); }
  [[nodiscard]] std::string_view current_level_name() const noexcept { return grid_.level_name(); }
  [[nodiscard]] std::string_view level_name_at(std::size_t index) const noexcept;

 private:
  static std::vector<LevelDefinition> resolve_levels(std::vector<LevelDefinition> levels);
  static GameConfig align_config_to_levels(GameConfig config, std::size_t level_count) noexcept;

  void load_level(std::size_t level_index);
  void reset_paddle_and_dock_ball(bool center_paddle);
  void spawn_docked_ball();
  void apply_paddle_width_modifier() noexcept;
  void snap_gameplay_interpolation() noexcept;
  bool release_docked_balls(bool play_sound);
  void handle_brick_hit_result(const BrickHitResult& bhr, SessionStepEvents& events);

  void render_background_grid(engine::ShapeBatch& batch) const;
  void render_arena_walls(engine::ShapeBatch& batch) const;
  void render_bricks(engine::ShapeBatch& batch) const;
  void render_paddle(engine::ShapeBatch& batch, float alpha) const;
  void render_balls(engine::ShapeBatch& batch, float alpha) const;
  void render_serve_aim_cue(engine::ShapeBatch& batch, float alpha) const;
  void render_hud_indicators_and_phase_cue(engine::ShapeBatch& batch, float alpha) const;

  std::vector<LevelDefinition> levels_;
  GameStateMachine state_;
  BrickGrid grid_{};
  ArenaBounds bounds_{};
  Paddle paddle_{};
  std::vector<Ball> balls_{};
  PowerUpSystem powerups_;
  fx::ParticleSystem particles_;
  fx::CameraFx camera_fx_{};
  fx::AudioEngine audio_;

  float base_paddle_width_ = kDefaultPaddleWidth;
  float elapsed_time_ = 0.0f;
  float ember_accumulator_ = 0.0f;
  float phase_lockout_duration_ = kDefaultPhaseLockoutSeconds;
  float phase_lockout_remaining_ = 0.0f;
  bool bloom_enabled_ = true;

  // Scratch buffers reused across physics steps to avoid per-step heap churn.
  std::vector<Aabb> candidate_aabbs_;
  std::vector<std::uint8_t> candidate_solid_on_pierce_;
};

}  // namespace breakout::game

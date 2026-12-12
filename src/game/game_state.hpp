#pragma once

#include "game/storage.hpp"

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string_view>

namespace breakout::game {

enum class GamePhase {
  Title,
  Serve,
  Playing,
  Paused,
  LevelClear,
  GameOver,
  Victory,
};

[[nodiscard]] constexpr std::string_view to_string(GamePhase phase) noexcept {
  switch (phase) {
    case GamePhase::Title:
      return "Title";
    case GamePhase::Serve:
      return "Serve";
    case GamePhase::Playing:
      return "Playing";
    case GamePhase::Paused:
      return "Paused";
    case GamePhase::LevelClear:
      return "LevelClear";
    case GamePhase::GameOver:
      return "GameOver";
    case GamePhase::Victory:
      return "Victory";
  }
  return "Unknown";
}

std::ostream& operator<<(std::ostream& os, GamePhase phase);

struct GameConfig {
  std::size_t total_levels = 5;
  std::uint32_t starting_lives = 3;
  std::uint32_t max_lives = 5;
  std::uint32_t extra_life_step = 10000;
  std::uint32_t level_clear_bonus = 1000;
  std::uint32_t combo_hits_per_tier = 3;
  std::uint32_t max_combo_multiplier = 8;
};

struct ScoreEvent {
  std::uint32_t points_awarded = 0;
  std::uint32_t multiplier = 1;
  bool extra_life_awarded = false;
  bool new_high_score = false;
};

class GameStateMachine {
 public:
  explicit GameStateMachine(HighScoreStorage* storage = nullptr, GameConfig config = {});
  explicit GameStateMachine(GameConfig config, HighScoreStorage* storage = nullptr);

  void start_new_game(std::size_t starting_level = 0);
  bool launch_ball() noexcept;
  bool toggle_pause() noexcept;

  ScoreEvent on_brick_hit(std::uint32_t base_points, bool destroyed);
  void on_paddle_bounce() noexcept;
  bool on_all_balls_lost();
  ScoreEvent on_level_cleared();
  bool advance_to_next_level();
  void return_to_title() noexcept;

  [[nodiscard]] GamePhase phase() const noexcept { return phase_; }
  [[nodiscard]] GamePhase resume_phase() const noexcept { return resume_phase_; }
  [[nodiscard]] bool is_paused() const noexcept { return phase_ == GamePhase::Paused; }
  [[nodiscard]] std::uint32_t score() const noexcept { return score_; }
  [[nodiscard]] std::uint32_t high_score() const noexcept { return high_score_; }
  [[nodiscard]] std::uint32_t combo() const noexcept { return combo_; }
  [[nodiscard]] std::uint32_t max_combo() const noexcept { return max_combo_; }
  [[nodiscard]] std::uint32_t combo_multiplier() const noexcept;
  [[nodiscard]] std::uint32_t lives() const noexcept { return lives_; }
  [[nodiscard]] std::uint32_t max_lives() const noexcept { return config_.max_lives; }
  [[nodiscard]] std::uint32_t bricks_destroyed() const noexcept { return bricks_destroyed_; }
  [[nodiscard]] std::uint32_t next_extra_life_score() const noexcept {
    return next_extra_life_score_;
  }
  [[nodiscard]] std::size_t level_index() const noexcept { return level_index_; }
  [[nodiscard]] std::size_t total_levels() const noexcept { return config_.total_levels; }
  [[nodiscard]] const GameConfig& config() const noexcept { return config_; }

 private:
  [[nodiscard]] static GameConfig sanitize_config(GameConfig config) noexcept;
  void apply_score_delta(std::uint32_t points, bool& extra_life_awarded, bool& new_high_score);
  void persist_high_score();

  GameConfig config_{};
  HighScoreStorage* storage_ = nullptr;

  GamePhase phase_ = GamePhase::Title;
  GamePhase resume_phase_ = GamePhase::Serve;
  std::uint32_t score_ = 0;
  std::uint32_t high_score_ = 0;
  std::uint32_t combo_ = 0;
  std::uint32_t max_combo_ = 0;
  std::uint32_t bricks_destroyed_ = 0;
  std::uint32_t lives_ = 0;
  std::uint32_t next_extra_life_score_ = 0;
  std::size_t level_index_ = 0;
};

}  // namespace breakout::game

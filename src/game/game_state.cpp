#include "game/game_state.hpp"

#include <algorithm>
#include <limits>
#include <ostream>

namespace breakout::game {

std::ostream& operator<<(std::ostream& os, GamePhase phase) {
  return os << to_string(phase);
}

GameConfig GameStateMachine::sanitize_config(GameConfig config) noexcept {
  config.total_levels = std::max<std::size_t>(1, config.total_levels);
  config.max_lives = std::max<std::uint32_t>(1u, config.max_lives);
  config.starting_lives = std::clamp<std::uint32_t>(config.starting_lives, 1u, config.max_lives);
  config.combo_hits_per_tier = std::max<std::uint32_t>(1u, config.combo_hits_per_tier);
  config.max_combo_multiplier = std::max<std::uint32_t>(1u, config.max_combo_multiplier);
  return config;
}

GameStateMachine::GameStateMachine(HighScoreStorage* storage, GameConfig config)
    : config_(sanitize_config(config)),
      storage_(storage),
      lives_(config_.starting_lives),
      next_extra_life_score_(config_.extra_life_step) {
  if (storage_ != nullptr) {
    high_score_ = storage_->load_high_score();
  }
}

GameStateMachine::GameStateMachine(GameConfig config, HighScoreStorage* storage)
    : GameStateMachine(storage, config) {}

void GameStateMachine::start_new_game(std::size_t starting_level) {
  phase_ = GamePhase::Serve;
  resume_phase_ = GamePhase::Serve;
  score_ = 0u;
  combo_ = 0u;
  max_combo_ = 0u;
  bricks_destroyed_ = 0u;
  lives_ = config_.starting_lives;
  next_extra_life_score_ = config_.extra_life_step;
  level_index_ = std::min(starting_level, config_.total_levels - std::size_t{1});
}

bool GameStateMachine::launch_ball() noexcept {
  if (phase_ != GamePhase::Serve) {
    return false;
  }
  phase_ = GamePhase::Playing;
  resume_phase_ = GamePhase::Playing;
  return true;
}

bool GameStateMachine::toggle_pause() noexcept {
  if (phase_ == GamePhase::Playing || phase_ == GamePhase::Serve) {
    resume_phase_ = phase_;
    phase_ = GamePhase::Paused;
    return true;
  }
  if (phase_ == GamePhase::Paused) {
    phase_ = resume_phase_;
    return true;
  }
  return false;
}

std::uint32_t GameStateMachine::combo_multiplier() const noexcept {
  const std::uint32_t tier = combo_ / config_.combo_hits_per_tier;
  const std::uint32_t max_tier = config_.max_combo_multiplier - 1u;
  return 1u + std::min(tier, max_tier);
}

ScoreEvent GameStateMachine::on_brick_hit(std::uint32_t base_points, bool destroyed) {
  if (phase_ != GamePhase::Playing) {
    return ScoreEvent{0u, combo_multiplier(), false, false};
  }

  constexpr std::uint32_t kMaxUint32 = std::numeric_limits<std::uint32_t>::max();
  if (combo_ < kMaxUint32) {
    ++combo_;
  }
  if (combo_ > max_combo_) {
    max_combo_ = combo_;
  }
  if (destroyed && bricks_destroyed_ < kMaxUint32) {
    ++bricks_destroyed_;
  }

  const std::uint32_t multiplier = combo_multiplier();
  const std::uint64_t raw_points =
      static_cast<std::uint64_t>(base_points) * static_cast<std::uint64_t>(multiplier);
  const std::uint32_t points_awarded =
      raw_points > static_cast<std::uint64_t>(kMaxUint32)
          ? kMaxUint32
          : static_cast<std::uint32_t>(raw_points);

  bool extra_life_awarded = false;
  bool new_high_score = false;
  apply_score_delta(points_awarded, extra_life_awarded, new_high_score);

  return ScoreEvent{points_awarded, multiplier, extra_life_awarded, new_high_score};
}

void GameStateMachine::on_paddle_bounce() noexcept {
  if (phase_ != GamePhase::Playing) {
    return;
  }
  combo_ = 0u;
}

bool GameStateMachine::on_all_balls_lost() {
  if (phase_ != GamePhase::Playing) {
    return false;
  }

  combo_ = 0u;
  if (lives_ > 0u) {
    --lives_;
  }

  if (lives_ > 0u) {
    phase_ = GamePhase::Serve;
    resume_phase_ = GamePhase::Serve;
  } else {
    phase_ = GamePhase::GameOver;
    persist_high_score();
  }
  return true;
}

ScoreEvent GameStateMachine::on_level_cleared() {
  if (phase_ != GamePhase::Playing) {
    return ScoreEvent{0u, 1u, false, false};
  }

  const std::uint32_t bonus = config_.level_clear_bonus;
  bool extra_life_awarded = false;
  bool new_high_score = false;
  apply_score_delta(bonus, extra_life_awarded, new_high_score);

  if (level_index_ + std::size_t{1} >= config_.total_levels) {
    phase_ = GamePhase::Victory;
    persist_high_score();
  } else {
    phase_ = GamePhase::LevelClear;
  }

  return ScoreEvent{bonus, 1u, extra_life_awarded, new_high_score};
}

bool GameStateMachine::advance_to_next_level() {
  if (phase_ != GamePhase::LevelClear) {
    return false;
  }

  combo_ = 0u;
  if (level_index_ + std::size_t{1} >= config_.total_levels) {
    phase_ = GamePhase::Victory;
    persist_high_score();
    return true;
  }

  ++level_index_;
  phase_ = GamePhase::Serve;
  resume_phase_ = GamePhase::Serve;
  return true;
}

void GameStateMachine::return_to_title() noexcept {
  phase_ = GamePhase::Title;
  resume_phase_ = GamePhase::Serve;
  combo_ = 0u;
}

void GameStateMachine::apply_score_delta(std::uint32_t points,
                                         bool& extra_life_awarded,
                                         bool& new_high_score) {
  extra_life_awarded = false;
  new_high_score = false;

  if (points == 0u) {
    return;
  }

  constexpr std::uint32_t kMaxUint32 = std::numeric_limits<std::uint32_t>::max();
  if (kMaxUint32 - score_ < points) {
    score_ = kMaxUint32;
  } else {
    score_ += points;
  }

  if (config_.extra_life_step > 0u && next_extra_life_score_ > 0u) {
    while (score_ >= next_extra_life_score_) {
      if (lives_ < config_.max_lives) {
        ++lives_;
        extra_life_awarded = true;
      }
      if (kMaxUint32 - next_extra_life_score_ < config_.extra_life_step) {
        next_extra_life_score_ = 0u;
        break;
      }
      next_extra_life_score_ += config_.extra_life_step;
    }
  }

  if (score_ > high_score_) {
    high_score_ = score_;
    new_high_score = true;
    persist_high_score();
  }
}

void GameStateMachine::persist_high_score() {
  if (storage_ != nullptr) {
    storage_->save_high_score(high_score_);
  }
}

}  // namespace breakout::game

#include "game/game_state.hpp"
#include "game/storage.hpp"
#include "test_framework.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <vector>

namespace {

using breakout::game::GameConfig;
using breakout::game::GamePhase;
using breakout::game::GameStateMachine;
using breakout::game::HighScoreStorage;
using breakout::game::InMemoryStorage;
using breakout::game::ScoreEvent;
using breakout::game::WebLocalStorage;

class MockHighScoreStorage final : public HighScoreStorage {
 public:
  explicit MockHighScoreStorage(std::uint32_t initial_score = 0u) noexcept
      : stored_score_(initial_score) {}

  std::uint32_t load_high_score() override {
    ++load_calls;
    return stored_score_;
  }

  void save_high_score(std::uint32_t score) override {
    ++save_calls;
    stored_score_ = score;
    saved_history.push_back(score);
  }

  [[nodiscard]] std::uint32_t stored_score() const noexcept { return stored_score_; }

  std::uint32_t load_calls = 0u;
  std::uint32_t save_calls = 0u;
  std::vector<std::uint32_t> saved_history;

 private:
  std::uint32_t stored_score_ = 0u;
};

TEST_CASE(game_state_initial_defaults_and_title_invalid_transitions) {
  GameStateMachine sm;

  EXPECT_EQ(sm.phase(), GamePhase::Title);
  EXPECT_EQ(sm.score(), 0u);
  EXPECT_EQ(sm.high_score(), 0u);
  EXPECT_EQ(sm.combo(), 0u);
  EXPECT_EQ(sm.combo_multiplier(), 1u);
  EXPECT_EQ(sm.lives(), 3u);
  EXPECT_EQ(sm.max_lives(), 5u);
  EXPECT_EQ(sm.level_index(), std::size_t{0});
  EXPECT_EQ(sm.total_levels(), std::size_t{5});
  EXPECT_TRUE(!sm.is_paused());

  // Invalid actions while on Title screen are rejected without mutating state.
  EXPECT_TRUE(!sm.launch_ball());
  EXPECT_TRUE(!sm.toggle_pause());
  EXPECT_TRUE(!sm.on_all_balls_lost());
  EXPECT_TRUE(!sm.advance_to_next_level());

  const ScoreEvent hit = sm.on_brick_hit(100u, true);
  EXPECT_EQ(hit.points_awarded, 0u);
  EXPECT_TRUE(!hit.extra_life_awarded);
  EXPECT_TRUE(!hit.new_high_score);

  const ScoreEvent clear = sm.on_level_cleared();
  EXPECT_EQ(clear.points_awarded, 0u);

  sm.on_paddle_bounce();

  EXPECT_EQ(sm.phase(), GamePhase::Title);
  EXPECT_EQ(sm.score(), 0u);
  EXPECT_EQ(sm.combo(), 0u);
  EXPECT_EQ(sm.lives(), 3u);
}

TEST_CASE(game_state_valid_and_invalid_transitions_across_phases) {
  GameStateMachine sm;

  // Title -> Serve
  sm.start_new_game();
  EXPECT_EQ(sm.phase(), GamePhase::Serve);
  EXPECT_EQ(sm.level_index(), std::size_t{0});

  // Invalid events in Serve
  EXPECT_EQ(sm.on_brick_hit(100u, true).points_awarded, 0u);
  EXPECT_TRUE(!sm.on_all_balls_lost());
  EXPECT_EQ(sm.on_level_cleared().points_awarded, 0u);
  EXPECT_TRUE(!sm.advance_to_next_level());
  EXPECT_EQ(sm.phase(), GamePhase::Serve);

  // Serve -> Playing
  EXPECT_TRUE(sm.launch_ball());
  EXPECT_EQ(sm.phase(), GamePhase::Playing);

  // Invalid events in Playing
  EXPECT_TRUE(!sm.launch_ball());
  EXPECT_TRUE(!sm.advance_to_next_level());

  // Playing -> LevelClear
  const ScoreEvent clear_ev = sm.on_level_cleared();
  EXPECT_EQ(clear_ev.points_awarded, 1000u);
  EXPECT_EQ(sm.phase(), GamePhase::LevelClear);

  // Invalid events in LevelClear
  EXPECT_TRUE(!sm.launch_ball());
  EXPECT_TRUE(!sm.toggle_pause());
  EXPECT_EQ(sm.on_brick_hit(100u, true).points_awarded, 0u);
  EXPECT_TRUE(!sm.on_all_balls_lost());
  EXPECT_EQ(sm.on_level_cleared().points_awarded, 0u);
  EXPECT_EQ(sm.phase(), GamePhase::LevelClear);

  // LevelClear -> Serve (next level)
  EXPECT_TRUE(sm.advance_to_next_level());
  EXPECT_EQ(sm.phase(), GamePhase::Serve);
  EXPECT_EQ(sm.level_index(), std::size_t{1});

  // Return to title preserves high score
  sm.return_to_title();
  EXPECT_EQ(sm.phase(), GamePhase::Title);
  EXPECT_EQ(sm.high_score(), 1000u);

  // Starting level beyond total_levels clamps to final level index
  sm.start_new_game(std::size_t{99});
  EXPECT_EQ(sm.phase(), GamePhase::Serve);
  EXPECT_EQ(sm.level_index(), std::size_t{4});
  EXPECT_EQ(sm.score(), 0u);
  EXPECT_EQ(sm.high_score(), 1000u);
}

TEST_CASE(game_state_pause_and_resume_from_serve_and_playing) {
  GameStateMachine sm;
  sm.start_new_game();
  EXPECT_EQ(sm.phase(), GamePhase::Serve);

  // Pause & resume from Serve
  EXPECT_TRUE(sm.toggle_pause());
  EXPECT_EQ(sm.phase(), GamePhase::Paused);
  EXPECT_TRUE(sm.is_paused());
  EXPECT_EQ(sm.resume_phase(), GamePhase::Serve);
  EXPECT_TRUE(!sm.launch_ball());

  EXPECT_TRUE(sm.toggle_pause());
  EXPECT_EQ(sm.phase(), GamePhase::Serve);
  EXPECT_TRUE(!sm.is_paused());

  // Launch into Playing and build state before pausing
  EXPECT_TRUE(sm.launch_ball());
  (void)sm.on_brick_hit(100u, true);
  (void)sm.on_brick_hit(100u, true);
  (void)sm.on_brick_hit(100u, true);
  EXPECT_EQ(sm.combo(), 3u);
  EXPECT_EQ(sm.score(), 400u);

  // Pause from Playing
  EXPECT_TRUE(sm.toggle_pause());
  EXPECT_EQ(sm.phase(), GamePhase::Paused);
  EXPECT_EQ(sm.resume_phase(), GamePhase::Playing);

  // Gameplay mutations must be ignored while Paused
  EXPECT_TRUE(!sm.launch_ball());
  EXPECT_EQ(sm.on_brick_hit(200u, true).points_awarded, 0u);
  sm.on_paddle_bounce();
  EXPECT_TRUE(!sm.on_all_balls_lost());
  EXPECT_EQ(sm.on_level_cleared().points_awarded, 0u);
  EXPECT_TRUE(!sm.advance_to_next_level());

  EXPECT_EQ(sm.combo(), 3u);
  EXPECT_EQ(sm.score(), 400u);
  EXPECT_EQ(sm.lives(), 3u);

  // Resume returns directly to Playing with combo intact
  EXPECT_TRUE(sm.toggle_pause());
  EXPECT_EQ(sm.phase(), GamePhase::Playing);
  EXPECT_EQ(sm.combo(), 3u);
  EXPECT_EQ(sm.combo_multiplier(), 2u);
}

TEST_CASE(game_state_combo_escalation_cap_and_paddle_bounce_reset) {
  GameStateMachine sm;
  sm.start_new_game();
  EXPECT_TRUE(sm.launch_ball());

  // Default: multiplier = min(8, 1 + combo / 3)
  const ScoreEvent h1 = sm.on_brick_hit(100u, false);  // combo 1 -> 1x
  EXPECT_EQ(sm.combo(), 1u);
  EXPECT_EQ(h1.multiplier, 1u);
  EXPECT_EQ(h1.points_awarded, 100u);
  EXPECT_EQ(sm.bricks_destroyed(), 0u);

  const ScoreEvent h2 = sm.on_brick_hit(100u, true);  // combo 2 -> 1x
  EXPECT_EQ(sm.combo(), 2u);
  EXPECT_EQ(h2.multiplier, 1u);
  EXPECT_EQ(h2.points_awarded, 100u);
  EXPECT_EQ(sm.bricks_destroyed(), 1u);

  const ScoreEvent h3 = sm.on_brick_hit(100u, true);  // combo 3 -> 2x
  EXPECT_EQ(sm.combo(), 3u);
  EXPECT_EQ(h3.multiplier, 2u);
  EXPECT_EQ(h3.points_awarded, 200u);

  // Escalate to combo 21 (8x) and beyond to verify cap
  for (std::uint32_t i = 4u; i <= 20u; ++i) {
    const ScoreEvent ev = sm.on_brick_hit(50u, true);
    const std::uint32_t expected_mult = 1u + (i / 3u);
    EXPECT_EQ(sm.combo(), i);
    EXPECT_EQ(ev.multiplier, expected_mult);
    EXPECT_EQ(ev.points_awarded, 50u * expected_mult);
  }

  const ScoreEvent h21 = sm.on_brick_hit(100u, true);  // combo 21 -> 8x
  EXPECT_EQ(h21.multiplier, 8u);
  EXPECT_EQ(h21.points_awarded, 800u);

  const ScoreEvent h22 = sm.on_brick_hit(100u, true);  // combo 22 -> capped 8x
  const ScoreEvent h23 = sm.on_brick_hit(100u, true);  // combo 23 -> capped 8x
  const ScoreEvent h24 = sm.on_brick_hit(100u, true);  // combo 24 -> capped 8x
  EXPECT_EQ(h22.multiplier, 8u);
  EXPECT_EQ(h23.multiplier, 8u);
  EXPECT_EQ(h24.multiplier, 8u);
  EXPECT_EQ(sm.combo(), 24u);
  EXPECT_EQ(sm.max_combo(), 24u);

  // Paddle bounce resets consecutive combo to 0 (1x), preserving max_combo
  sm.on_paddle_bounce();
  EXPECT_EQ(sm.combo(), 0u);
  EXPECT_EQ(sm.combo_multiplier(), 1u);
  EXPECT_EQ(sm.max_combo(), 24u);

  const ScoreEvent after_reset = sm.on_brick_hit(100u, true);
  EXPECT_EQ(sm.combo(), 1u);
  EXPECT_EQ(after_reset.multiplier, 1u);
  EXPECT_EQ(after_reset.points_awarded, 100u);
}

TEST_CASE(game_state_extra_life_thresholds_and_max_lives_cap) {
  GameConfig cfg;
  cfg.starting_lives = 3u;
  cfg.max_lives = 5u;
  cfg.extra_life_step = 1000u;

  GameStateMachine sm(cfg);
  sm.start_new_game();
  EXPECT_TRUE(sm.launch_ball());

  // Below threshold
  const ScoreEvent e1 = sm.on_brick_hit(900u, true);
  EXPECT_TRUE(!e1.extra_life_awarded);
  EXPECT_EQ(sm.lives(), 3u);
  EXPECT_EQ(sm.next_extra_life_score(), 1000u);

  // Cross 1,000 -> lives 3 -> 4
  const ScoreEvent e2 = sm.on_brick_hit(200u, true);
  EXPECT_TRUE(e2.extra_life_awarded);
  EXPECT_EQ(sm.score(), 1100u);
  EXPECT_EQ(sm.lives(), 4u);
  EXPECT_EQ(sm.next_extra_life_score(), 2000u);

  // Reset combo so base points = awarded points for clarity
  sm.on_paddle_bounce();

  // Cross 2,000 -> lives 4 -> 5 (max_lives reached)
  const ScoreEvent e3 = sm.on_brick_hit(1100u, true);
  EXPECT_TRUE(e3.extra_life_awarded);
  EXPECT_EQ(sm.score(), 2200u);
  EXPECT_EQ(sm.lives(), 5u);
  EXPECT_EQ(sm.next_extra_life_score(), 3000u);

  // Cross 3,000 while capped at max_lives -> no extra life awarded, threshold advances to 4,000
  const ScoreEvent e4 = sm.on_brick_hit(1000u, true);
  EXPECT_TRUE(!e4.extra_life_awarded);
  EXPECT_EQ(sm.score(), 3200u);
  EXPECT_EQ(sm.lives(), 5u);
  EXPECT_EQ(sm.next_extra_life_score(), 4000u);

  // Lose a life (5 -> 4); must reach 4,000 for next extra life (no retroactive award)
  EXPECT_TRUE(sm.on_all_balls_lost());
  EXPECT_EQ(sm.lives(), 4u);
  EXPECT_TRUE(sm.launch_ball());

  const ScoreEvent e5 = sm.on_brick_hit(500u, true);  // score 3700
  EXPECT_TRUE(!e5.extra_life_awarded);
  EXPECT_EQ(sm.lives(), 4u);

  const ScoreEvent e6 = sm.on_brick_hit(400u, true);  // score 4100 -> crosses 4000
  EXPECT_TRUE(e6.extra_life_awarded);
  EXPECT_EQ(sm.lives(), 5u);

  // Multi-threshold crossing in a single hit
  GameConfig multi_cfg;
  multi_cfg.starting_lives = 2u;
  multi_cfg.max_lives = 5u;
  multi_cfg.extra_life_step = 1000u;
  GameStateMachine sm_multi(multi_cfg);
  sm_multi.start_new_game();
  EXPECT_TRUE(sm_multi.launch_ball());

  const ScoreEvent big_hit = sm_multi.on_brick_hit(2500u, true);
  EXPECT_TRUE(big_hit.extra_life_awarded);
  EXPECT_EQ(sm_multi.lives(), 4u);
  EXPECT_EQ(sm_multi.next_extra_life_score(), 3000u);

  // extra_life_step == 0 disables extra lives
  GameConfig disabled_cfg;
  disabled_cfg.starting_lives = 2u;
  disabled_cfg.max_lives = 5u;
  disabled_cfg.extra_life_step = 0u;
  GameStateMachine sm_no_extra(disabled_cfg);
  sm_no_extra.start_new_game();
  EXPECT_TRUE(sm_no_extra.launch_ball());
  const ScoreEvent no_extra = sm_no_extra.on_brick_hit(50000u, true);
  EXPECT_TRUE(!no_extra.extra_life_awarded);
  EXPECT_EQ(sm_no_extra.lives(), 2u);
}

TEST_CASE(game_state_life_loss_serve_vs_game_over) {
  MockHighScoreStorage storage(0u);
  GameStateMachine sm(&storage);

  sm.start_new_game();
  EXPECT_EQ(sm.lives(), 3u);

  // Life 1 lost: Playing -> Serve, combo reset
  EXPECT_TRUE(sm.launch_ball());
  (void)sm.on_brick_hit(150u, true);
  (void)sm.on_brick_hit(150u, true);
  EXPECT_EQ(sm.combo(), 2u);

  EXPECT_TRUE(sm.on_all_balls_lost());
  EXPECT_EQ(sm.lives(), 2u);
  EXPECT_EQ(sm.combo(), 0u);
  EXPECT_EQ(sm.phase(), GamePhase::Serve);

  // Life 2 lost: Playing -> Serve
  EXPECT_TRUE(sm.launch_ball());
  EXPECT_TRUE(sm.on_all_balls_lost());
  EXPECT_EQ(sm.lives(), 1u);
  EXPECT_EQ(sm.phase(), GamePhase::Serve);

  // Life 3 lost: Playing -> GameOver + high score persisted
  const std::uint32_t saves_before_game_over = storage.save_calls;
  EXPECT_TRUE(sm.launch_ball());
  EXPECT_TRUE(sm.on_all_balls_lost());
  EXPECT_EQ(sm.lives(), 0u);
  EXPECT_EQ(sm.phase(), GamePhase::GameOver);
  EXPECT_TRUE(storage.save_calls > saves_before_game_over);
  EXPECT_EQ(storage.stored_score(), 300u);

  // Invalid actions while in GameOver
  EXPECT_TRUE(!sm.launch_ball());
  EXPECT_TRUE(!sm.toggle_pause());
  EXPECT_TRUE(!sm.on_all_balls_lost());
  EXPECT_TRUE(!sm.advance_to_next_level());
  EXPECT_EQ(sm.on_brick_hit(100u, true).points_awarded, 0u);
  EXPECT_EQ(sm.on_level_cleared().points_awarded, 0u);
  EXPECT_EQ(sm.phase(), GamePhase::GameOver);

  // Restarting from GameOver resets run state but preserves high score
  sm.start_new_game();
  EXPECT_EQ(sm.phase(), GamePhase::Serve);
  EXPECT_EQ(sm.lives(), 3u);
  EXPECT_EQ(sm.score(), 0u);
  EXPECT_EQ(sm.combo(), 0u);
  EXPECT_EQ(sm.high_score(), 300u);
}

TEST_CASE(game_state_full_campaign_progression_and_victory) {
  MockHighScoreStorage storage(0u);
  GameConfig cfg;
  cfg.total_levels = std::size_t{5};
  cfg.level_clear_bonus = 1000u;

  GameStateMachine sm(&storage, cfg);
  sm.start_new_game();

  // Clear levels 0..3 -> LevelClear -> advance -> Serve
  for (std::size_t lvl = 0; lvl < 4; ++lvl) {
    EXPECT_EQ(sm.level_index(), lvl);
    EXPECT_EQ(sm.phase(), GamePhase::Serve);
    EXPECT_TRUE(sm.launch_ball());

    (void)sm.on_brick_hit(100u, true);
    EXPECT_EQ(sm.combo(), 1u);

    const ScoreEvent clear = sm.on_level_cleared();
    EXPECT_EQ(clear.points_awarded, 1000u);
    EXPECT_EQ(sm.phase(), GamePhase::LevelClear);

    EXPECT_TRUE(sm.advance_to_next_level());
    EXPECT_EQ(sm.phase(), GamePhase::Serve);
    EXPECT_EQ(sm.combo(), 0u);
    EXPECT_EQ(sm.level_index(), lvl + std::size_t{1});
  }

  // Final level (index 4) -> Victory directly
  EXPECT_EQ(sm.level_index(), std::size_t{4});
  EXPECT_TRUE(sm.launch_ball());
  (void)sm.on_brick_hit(250u, true);

  const std::uint32_t saves_before_victory = storage.save_calls;
  const ScoreEvent final_clear = sm.on_level_cleared();
  EXPECT_EQ(final_clear.points_awarded, 1000u);
  EXPECT_TRUE(final_clear.new_high_score);
  EXPECT_EQ(sm.phase(), GamePhase::Victory);
  EXPECT_EQ(sm.score(), 5650u);  // 4 * (100 + 1000) + (250 + 1000)
  EXPECT_EQ(sm.high_score(), 5650u);
  EXPECT_TRUE(storage.save_calls > saves_before_victory);
  EXPECT_EQ(storage.stored_score(), 5650u);

  // Invalid actions while in Victory
  EXPECT_TRUE(!sm.launch_ball());
  EXPECT_TRUE(!sm.toggle_pause());
  EXPECT_TRUE(!sm.on_all_balls_lost());
  EXPECT_TRUE(!sm.advance_to_next_level());
  EXPECT_EQ(sm.on_brick_hit(100u, true).points_awarded, 0u);
  EXPECT_EQ(sm.on_level_cleared().points_awarded, 0u);
  EXPECT_EQ(sm.phase(), GamePhase::Victory);
}

TEST_CASE(game_state_high_score_persistence_and_storage_implementations) {
  MockHighScoreStorage mock(500u);
  GameStateMachine sm(&mock);

  // Loaded initial high score on construction
  EXPECT_EQ(mock.load_calls, 1u);
  EXPECT_EQ(mock.save_calls, 0u);
  EXPECT_EQ(sm.high_score(), 500u);

  sm.start_new_game();
  EXPECT_TRUE(sm.launch_ball());

  // Equal to high score does NOT trigger new_high_score or save
  const ScoreEvent e1 = sm.on_brick_hit(300u, true);
  EXPECT_TRUE(!e1.new_high_score);
  EXPECT_EQ(mock.save_calls, 0u);

  const ScoreEvent e2 = sm.on_brick_hit(200u, true);
  EXPECT_EQ(sm.score(), 500u);
  EXPECT_TRUE(!e2.new_high_score);
  EXPECT_EQ(mock.save_calls, 0u);

  // Strictly beating high score persists immediately
  sm.on_paddle_bounce();
  const ScoreEvent e3 = sm.on_brick_hit(100u, true);
  EXPECT_EQ(sm.score(), 600u);
  EXPECT_EQ(sm.high_score(), 600u);
  EXPECT_TRUE(e3.new_high_score);
  EXPECT_EQ(mock.save_calls, 1u);
  EXPECT_EQ(mock.stored_score(), 600u);

  // New game keeps high score and does not overwrite with lower score
  sm.start_new_game();
  EXPECT_TRUE(sm.launch_ball());
  const ScoreEvent e4 = sm.on_brick_hit(50u, true);
  EXPECT_TRUE(!e4.new_high_score);
  EXPECT_EQ(sm.high_score(), 600u);
  EXPECT_EQ(mock.save_calls, 1u);

  // Verify InMemoryStorage
  InMemoryStorage mem(1200u);
  EXPECT_EQ(mem.load_high_score(), 1200u);
  mem.save_high_score(3400u);
  EXPECT_EQ(mem.load_high_score(), 3400u);
  EXPECT_EQ(mem.peek(), 3400u);

  // Verify WebLocalStorage native in-memory fallback and key defaulting
  WebLocalStorage web_default;
  EXPECT_EQ(web_default.storage_key(), WebLocalStorage::kDefaultStorageKey);
  EXPECT_EQ(web_default.load_high_score(), 0u);
  web_default.save_high_score(4200u);
  EXPECT_EQ(web_default.load_high_score(), 4200u);

  WebLocalStorage web_empty("");
  EXPECT_EQ(web_empty.storage_key(), WebLocalStorage::kDefaultStorageKey);

  WebLocalStorage web_custom("custom.breakout.hs");
  EXPECT_EQ(web_custom.storage_key(), std::string_view("custom.breakout.hs"));
  web_custom.save_high_score(9999u);
  EXPECT_EQ(web_custom.load_high_score(), 9999u);
}

TEST_CASE(game_state_config_sanitization_and_score_saturation) {
  GameConfig bad_cfg;
  bad_cfg.total_levels = std::size_t{0};
  bad_cfg.starting_lives = 10u;
  bad_cfg.max_lives = 2u;
  bad_cfg.combo_hits_per_tier = 0u;
  bad_cfg.max_combo_multiplier = 0u;
  bad_cfg.extra_life_step = 1000000000u;

  GameStateMachine sm(bad_cfg);
  EXPECT_EQ(sm.total_levels(), std::size_t{1});
  EXPECT_EQ(sm.max_lives(), 2u);
  EXPECT_EQ(sm.lives(), 2u);
  EXPECT_EQ(sm.combo_multiplier(), 1u);

  sm.start_new_game();
  EXPECT_TRUE(sm.launch_ball());

  constexpr std::uint32_t kMax = std::numeric_limits<std::uint32_t>::max();
  const ScoreEvent sat1 = sm.on_brick_hit(kMax - 10u, true);
  EXPECT_EQ(sat1.points_awarded, kMax - 10u);
  EXPECT_EQ(sm.score(), kMax - 10u);

  const ScoreEvent sat2 = sm.on_brick_hit(500u, true);
  EXPECT_EQ(sat2.points_awarded, 500u);
  EXPECT_EQ(sm.score(), kMax);
  EXPECT_EQ(sm.high_score(), kMax);
}

}  // namespace

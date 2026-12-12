#include "engine/input.hpp"
#include "engine/render_types.hpp"
#include "fx/audio.hpp"
#include "game/breakout_session.hpp"
#include "game/storage.hpp"
#include "test_framework.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

using breakout::engine::InputSnapshot;
using breakout::engine::ShapeBatch;
using breakout::engine::Vec2;
using breakout::fx::AudioBackend;
using breakout::fx::Waveform;
using breakout::game::BreakoutSession;
using breakout::game::GameConfig;
using breakout::game::GamePhase;
using breakout::game::InMemoryStorage;
using breakout::game::LevelDefinition;
using breakout::game::PowerUpKind;
using breakout::game::kDefaultPaddleWidth;
using breakout::game::kWidePaddleWidthMultiplier;

struct MockAudioBackend final : public AudioBackend {
  std::size_t unlock_count = 0;
  std::size_t tone_count = 0;
  bool saw_noise = false;

  void unlock() override { ++unlock_count; }

  void play_tone(Waveform waveform,
                 float /*freq_start_hz*/,
                 float /*freq_end_hz*/,
                 float /*duration_sec*/,
                 float /*gain*/,
                 float /*delay_sec*/) override {
    ++tone_count;
    if (waveform == Waveform::Noise) {
      saw_noise = true;
    }
  }
};

LevelDefinition make_simple_level(const std::string& name, std::vector<std::string> rows) {
  LevelDefinition def{};
  def.name = name;
  def.base_ball_speed = 420.0f;
  def.rows = std::move(rows);
  return def;
}

TEST_CASE(session_lifecycle_title_serve_playing_pause_and_resume) {
  InMemoryStorage storage{250u};
  BreakoutSession session{&storage};

  EXPECT_EQ(session.phase(), GamePhase::Title);
  EXPECT_EQ(session.state().total_levels(), static_cast<std::size_t>(5));
  EXPECT_EQ(session.state().high_score(), 250u);
  EXPECT_EQ(session.balls().size(), static_cast<std::size_t>(1));
  EXPECT_TRUE(session.balls()[0].docked);

  // First launch starts new game -> Serve (ball stays docked).
  InputSnapshot launch{};
  launch.launch_pressed = true;
  const auto start_ev = session.update(launch, 1.0f / 120.0f);
  EXPECT_TRUE(start_ev.game_started);
  EXPECT_EQ(session.phase(), GamePhase::Serve);
  EXPECT_TRUE(session.balls()[0].docked);

  // Second launch serves ball -> Playing.
  const auto serve_ev = session.update(launch, 1.0f / 120.0f);
  EXPECT_TRUE(serve_ev.ball_launched);
  EXPECT_EQ(session.phase(), GamePhase::Playing);
  EXPECT_TRUE(!session.balls()[0].docked);
  EXPECT_TRUE(session.balls()[0].velocity.y < 0.0f);

  // Move paddle, then pause & unpause -> snap_interpolation prevents alpha=0 snap.
  InputSnapshot move_right{};
  move_right.move_axis = 1.0f;
  (void)session.update(move_right, 0.05f);
  const float x_before_pause = session.paddle().position.x;

  InputSnapshot pause_input{};
  pause_input.pause_pressed = true;
  const auto pause_ev = session.update(pause_input, 1.0f / 120.0f);
  EXPECT_TRUE(pause_ev.pause_toggled);
  EXPECT_EQ(session.phase(), GamePhase::Paused);

  const float elapsed_while_paused = session.elapsed_time();
  (void)session.update(move_right, 0.2f);
  EXPECT_NEAR(session.elapsed_time(), elapsed_while_paused, 1e-6f);
  EXPECT_NEAR(session.paddle().position.x, x_before_pause, 1e-6f);

  const auto resume_ev = session.update(pause_input, 1.0f / 120.0f);
  EXPECT_TRUE(resume_ev.pause_toggled);
  EXPECT_EQ(session.phase(), GamePhase::Playing);
  EXPECT_NEAR(session.paddle().interpolated_x(0.0f), session.paddle().position.x, 1e-4f);
}

TEST_CASE(session_brick_scoring_combo_reset_level_clear_and_victory) {
  InMemoryStorage storage{0u};
  GameConfig config{};
  config.starting_lives = 3u;
  config.level_clear_bonus = 1000u;

  std::vector<LevelDefinition> levels;
  levels.push_back(make_simple_level("Stage 1", {"NN"}));
  levels.push_back(make_simple_level("Stage 2", {"NS"}));

  BreakoutSession session{&storage, config, std::move(levels)};
  session.start_new_game(0);
  EXPECT_EQ(session.phase(), GamePhase::Serve);
  EXPECT_EQ(session.grid().remaining_breakable_count(), static_cast<std::size_t>(2));

  InputSnapshot launch{};
  launch.launch_pressed = true;
  (void)session.update(launch, 1.0f / 120.0f);
  EXPECT_EQ(session.phase(), GamePhase::Playing);

  // Aim ball straight up into brick 0.
  const auto brick0 = session.grid().bricks()[0];
  session.mutable_balls()[0].position = Vec2{brick0.center.x, brick0.max_y() + 18.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -450.0f};

  const auto hit0 = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(hit0.brick_hit);
  EXPECT_TRUE(hit0.brick_destroyed);
  EXPECT_EQ(session.state().score(), 100u);
  EXPECT_EQ(session.state().combo(), 1u);
  EXPECT_EQ(session.grid().remaining_breakable_count(), static_cast<std::size_t>(1));

  // Bounce ball off paddle -> resets combo to 0.
  session.mutable_paddle().position.x = 400.0f;
  session.mutable_balls()[0].position = Vec2{400.0f, 520.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, 450.0f};

  const auto pad_ev = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(pad_ev.paddle_hit);
  EXPECT_EQ(session.state().combo(), 0u);

  // Destroy brick 1 -> clears level 0 and enters LevelClear with brief input lockout.
  const auto brick1 = session.grid().bricks()[1];
  session.mutable_balls()[0].position = Vec2{brick1.center.x, brick1.max_y() + 18.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -450.0f};

  const auto hit1 = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(hit1.brick_destroyed);
  EXPECT_TRUE(hit1.level_cleared);
  EXPECT_TRUE(!hit1.victory);
  EXPECT_EQ(session.phase(), GamePhase::LevelClear);
  EXPECT_EQ(session.state().score(), 1200u);

  // Immediate click during lockout does not accidentally skip LevelClear.
  (void)session.update(launch, 1.0f / 120.0f);
  EXPECT_EQ(session.phase(), GamePhase::LevelClear);

  // Once lockout elapses, launch advances to level 1 (1 Normal + 1 Steel) -> Serve.
  (void)session.update(InputSnapshot{}, 0.5f);
  (void)session.update(launch, 1.0f / 120.0f);
  EXPECT_EQ(session.phase(), GamePhase::Serve);
  EXPECT_EQ(session.state().level_index(), static_cast<std::size_t>(1));
  EXPECT_EQ(session.grid().remaining_breakable_count(), static_cast<std::size_t>(1));

  // Serve and destroy the single breakable brick -> Victory (Steel does not block clear).
  (void)session.update(launch, 1.0f / 120.0f);
  const auto stage2_brick0 = session.grid().bricks()[0];
  session.mutable_balls()[0].position = Vec2{stage2_brick0.center.x, stage2_brick0.max_y() + 18.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -450.0f};

  const auto win_ev = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(win_ev.level_cleared);
  EXPECT_TRUE(win_ev.victory);
  EXPECT_EQ(session.phase(), GamePhase::Victory);
  EXPECT_EQ(storage.peek(), session.state().high_score());
  EXPECT_TRUE(storage.peek() >= 2300u);
}

TEST_CASE(session_life_loss_respawns_then_reaches_game_over_and_restarts) {
  InMemoryStorage storage{0u};
  GameConfig config{};
  config.starting_lives = 2u;

  std::vector<LevelDefinition> levels;
  levels.push_back(make_simple_level("Test", {"NNN"}));

  BreakoutSession session{&storage, config, std::move(levels)};
  session.start_new_game(0);

  InputSnapshot launch{};
  launch.launch_pressed = true;
  (void)session.update(launch, 1.0f / 120.0f);
  EXPECT_EQ(session.phase(), GamePhase::Playing);

  // First ball loss -> 1 life left, respawns docked in Serve.
  session.mutable_paddle().position.x = 700.0f;
  session.mutable_balls()[0].position = Vec2{200.0f, 595.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, 450.0f};

  const auto loss1 = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(loss1.life_lost);
  EXPECT_TRUE(!loss1.game_over);
  EXPECT_EQ(session.state().lives(), 1u);
  EXPECT_EQ(session.phase(), GamePhase::Serve);
  EXPECT_EQ(session.balls().size(), static_cast<std::size_t>(1));
  EXPECT_TRUE(session.balls()[0].docked);

  // Second ball loss -> 0 lives left -> GameOver.
  (void)session.update(launch, 1.0f / 120.0f);
  session.mutable_paddle().position.x = 700.0f;
  session.mutable_balls()[0].position = Vec2{200.0f, 595.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, 450.0f};

  const auto loss2 = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(loss2.life_lost);
  EXPECT_TRUE(loss2.game_over);
  EXPECT_EQ(session.state().lives(), 0u);
  EXPECT_EQ(session.phase(), GamePhase::GameOver);

  // Immediate click during lockout stays on GameOver.
  (void)session.update(launch, 1.0f / 120.0f);
  EXPECT_EQ(session.phase(), GamePhase::GameOver);

  // After lockout elapses, pressing launch restarts cleanly in Serve with full lives.
  (void)session.update(InputSnapshot{}, 0.5f);
  const auto restart_ev = session.update(launch, 1.0f / 120.0f);
  EXPECT_TRUE(restart_ev.game_started);
  EXPECT_EQ(session.phase(), GamePhase::Serve);
  EXPECT_EQ(session.state().lives(), 2u);
  EXPECT_EQ(session.state().score(), 0u);
}

TEST_CASE(session_render_emits_non_empty_shape_batches_across_phases) {
  InMemoryStorage storage{0u};
  std::vector<LevelDefinition> levels;
  levels.push_back(make_simple_level("AllKinds", {"NAHSEB"}));

  BreakoutSession session{&storage, GameConfig{}, std::move(levels)};
  ShapeBatch batch{256};

  session.render(batch, 1.0f);
  EXPECT_TRUE(!batch.empty());
  const std::size_t title_count = batch.count();
  EXPECT_TRUE(title_count > static_cast<std::size_t>(40));

  InputSnapshot launch{};
  launch.launch_pressed = true;
  (void)session.update(launch, 1.0f / 120.0f);  // Title -> Serve
  session.render(batch, 0.5f);
  EXPECT_TRUE(!batch.empty());

  (void)session.update(launch, 1.0f / 120.0f);  // Serve -> Playing
  for (int i = 0; i < 6; ++i) {
    (void)session.update(InputSnapshot{}, 1.0f / 120.0f);
  }
  session.render(batch, 0.5f);
  const std::size_t playing_count = batch.count();
  EXPECT_TRUE(playing_count > static_cast<std::size_t>(40));

  InputSnapshot pause_input{};
  pause_input.pause_pressed = true;
  (void)session.update(pause_input, 1.0f / 120.0f);
  session.render(batch, 0.5f);
  EXPECT_TRUE(batch.count() > playing_count);
}

TEST_CASE(session_p2_powerup_pickup_multiball_wide_audio_particles_and_reset) {
  InMemoryStorage storage{0u};
  MockAudioBackend audio_backend{};
  std::vector<LevelDefinition> levels;
  levels.push_back(make_simple_level("PowerUpTest", {"NNNNNN"}));

  BreakoutSession session{&storage, GameConfig{}, std::move(levels), &audio_backend, 0x42u};
  session.start_new_game(0);

  InputSnapshot launch{};
  launch.launch_pressed = true;
  (void)session.update(launch, 1.0f / 120.0f);
  EXPECT_EQ(session.phase(), GamePhase::Playing);
  EXPECT_TRUE(audio_backend.unlock_count >= static_cast<std::size_t>(1));

  // Keep ball safely hovering upward in mid-arena while capsules drop onto paddle.
  session.mutable_paddle().position.x = 400.0f;
  session.mutable_balls()[0].position = Vec2{400.0f, 380.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -120.0f};

  EXPECT_TRUE(
      session.mutable_powerups().spawn_capsule(Vec2{400.0f, 525.0f}, PowerUpKind::WidePaddle));
  EXPECT_TRUE(
      session.mutable_powerups().spawn_capsule(Vec2{400.0f, 525.0f}, PowerUpKind::MultiBall));

  const std::size_t tones_before = audio_backend.tone_count;
  bool collected_any = false;
  for (int i = 0; i < 30; ++i) {
    const auto ev = session.update(InputSnapshot{}, 1.0f / 120.0f);
    if (ev.powerup_collected) {
      collected_any = true;
    }
  }

  EXPECT_TRUE(collected_any);
  EXPECT_EQ(session.balls().size(), static_cast<std::size_t>(3));
  EXPECT_TRUE(session.powerups().is_active(PowerUpKind::WidePaddle));
  EXPECT_NEAR(
      session.paddle().width, kDefaultPaddleWidth * kWidePaddleWidthMultiplier, 1e-3f);
  EXPECT_TRUE(session.particles().active_count() > static_cast<std::size_t>(0));
  EXPECT_TRUE(audio_backend.tone_count > tones_before);

  // Lose all 3 balls -> active power-ups clear and paddle width restores cleanly.
  session.mutable_paddle().position.x = 700.0f;
  for (auto& ball : session.mutable_balls()) {
    ball.position = Vec2{180.0f, 595.0f};
    ball.velocity = Vec2{0.0f, 450.0f};
  }
  const auto loss_ev = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(loss_ev.life_lost);
  EXPECT_TRUE(!session.powerups().is_active(PowerUpKind::WidePaddle));
  EXPECT_NEAR(session.paddle().width, kDefaultPaddleWidth, 1e-3f);
}

TEST_CASE(session_p2_explosive_triggers_hit_stop_shake_particles_audio_and_reduced_motion) {
  InMemoryStorage storage{0u};
  MockAudioBackend audio_backend{};
  std::vector<LevelDefinition> levels;
  levels.push_back(make_simple_level("ExplosiveTest", {"NE..N"}));

  BreakoutSession session{&storage, GameConfig{}, std::move(levels), &audio_backend, 0x77u};
  session.start_new_game(0);

  InputSnapshot launch{};
  launch.launch_pressed = true;
  (void)session.update(launch, 1.0f / 120.0f);

  // Brick 1 is the Explosive brick ('E'); adjacent Brick 0 ('N') should chain-destroy,
  // while Brick 2 ('N' across gap) remains alive so we stay in Playing.
  const auto exp_brick = session.grid().bricks()[1];
  session.mutable_balls()[0].position = Vec2{exp_brick.center.x, exp_brick.max_y() + 18.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -450.0f};

  const auto blast_ev = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(blast_ev.brick_destroyed);
  EXPECT_TRUE(blast_ev.explosive_destroyed);
  EXPECT_EQ(session.grid().remaining_breakable_count(), static_cast<std::size_t>(1));
  EXPECT_TRUE(session.camera_fx().is_hit_stopped());
  EXPECT_TRUE(session.camera_fx().trauma() > 0.0f);
  EXPECT_TRUE(session.particles().active_count() > static_cast<std::size_t>(0));
  EXPECT_TRUE(audio_backend.saw_noise);

  // During hit-stop, simulation freezes ball position while FX keep updating.
  const Vec2 frozen_pos = session.balls()[0].position;
  (void)session.update(InputSnapshot{}, 0.01f);
  EXPECT_NEAR(session.balls()[0].position.x, frozen_pos.x, 1e-6f);
  EXPECT_NEAR(session.balls()[0].position.y, frozen_pos.y, 1e-6f);

  // Enabling reduced_motion immediately suppresses hit-stop, shake offset, and bloom.
  session.set_reduced_motion(true);
  EXPECT_TRUE(!session.camera_fx().is_hit_stopped());
  EXPECT_NEAR(session.camera_shake_offset().x, 0.0f, 1e-6f);
  EXPECT_NEAR(session.camera_shake_offset().y, 0.0f, 1e-6f);
  EXPECT_TRUE(!session.effective_bloom_enabled());
}

TEST_CASE(session_p3_sticky_expiry_slowmo_piercing_and_level_select) {
  InMemoryStorage storage{0u};
  std::vector<LevelDefinition> levels;
  levels.push_back(make_simple_level("L1", {"N"}));
  levels.push_back(make_simple_level("L2", {"H"}));
  levels.push_back(make_simple_level("L3", {"NNN"}));

  BreakoutSession session{&storage, GameConfig{}, std::move(levels)};

  // Level-select starts directly at requested level index.
  session.start_at_level(1);
  EXPECT_EQ(session.phase(), GamePhase::Serve);
  EXPECT_EQ(session.state().level_index(), static_cast<std::size_t>(1));
  EXPECT_EQ(session.current_level_name(), std::string_view("L2"));

  InputSnapshot launch{};
  launch.launch_pressed = true;
  (void)session.update(launch, 1.0f / 120.0f);
  EXPECT_EQ(session.phase(), GamePhase::Playing);

  // 1. StickyPaddle catches descending ball and auto-releases immediately when timer expires.
  session.mutable_powerups().activate_effect(PowerUpKind::StickyPaddle);
  session.mutable_paddle().position.x = 400.0f;
  session.mutable_balls()[0].position = Vec2{420.0f, 520.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, 450.0f};

  const auto catch_ev = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(catch_ev.paddle_hit);
  EXPECT_TRUE(session.balls()[0].docked);

  // Advance StickyPaddle to ~0.03s remaining, then expire it on a single Playing tick.
  (void)session.mutable_powerups().update(14.92f, session.paddle(), 600.0f);
  EXPECT_TRUE(session.powerups().is_sticky());
  const auto expiry_ev = session.update(InputSnapshot{}, 0.05f);
  EXPECT_TRUE(!session.powerups().is_sticky());
  EXPECT_TRUE(expiry_ev.ball_launched);
  EXPECT_TRUE(!session.balls()[0].docked);
  EXPECT_TRUE(session.balls()[0].velocity.y < 0.0f);

  // 2. SlowMo scales ball travel speed by kSlowMoBallSpeedMultiplier (0.68x).
  session.mutable_balls()[0].position = Vec2{400.0f, 400.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -400.0f};
  session.mutable_powerups().activate_effect(PowerUpKind::SlowMo);
  (void)session.update(InputSnapshot{}, 0.1f);
  // 400 * 0.1 * 0.68 = 27.2px upward travel -> y = 372.8
  EXPECT_NEAR(session.balls()[0].position.y, 400.0f - 400.0f * 0.1f * 0.68f, 1e-2f);
  session.mutable_powerups().clear_all();

  // 3. PiercingBall in BreakoutSession damages the 3-HP Heavy brick exactly once per pass.
  const auto heavy = session.grid().bricks()[0];
  EXPECT_EQ(heavy.hp, 3);
  session.mutable_powerups().activate_effect(PowerUpKind::PiercingBall);
  session.mutable_balls()[0].position = Vec2{heavy.center.x, heavy.max_y() + 12.5f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -420.0f};

  for (int i = 0; i < 20; ++i) {
    (void)session.update(InputSnapshot{}, 1.0f / 120.0f);
  }
  EXPECT_EQ(session.grid().bricks()[0].hp, 2);
  EXPECT_TRUE(session.balls()[0].position.y < heavy.min_y() - session.balls()[0].radius);

  // 4. return_to_title resets phase cleanly to Title.
  session.return_to_title();
  EXPECT_EQ(session.phase(), GamePhase::Title);
}

}  // namespace

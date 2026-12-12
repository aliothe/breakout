#include "engine/input.hpp"
#include "game/breakout_session.hpp"
#include "game/storage.hpp"
#include "test_framework.hpp"
#include "ui/hud_bridge.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace {

using breakout::engine::InputSnapshot;
using breakout::engine::Vec2;
using breakout::game::BreakoutSession;
using breakout::game::GameConfig;
using breakout::game::GamePhase;
using breakout::game::InMemoryStorage;
using breakout::game::LevelDefinition;
using breakout::game::PowerUpKind;
using breakout::ui::HudBridge;
using breakout::ui::build_hud_snapshot;
using breakout::ui::serialize_hud_snapshot_json;

LevelDefinition make_hud_level(const std::string& name, std::vector<std::string> rows) {
  LevelDefinition def{};
  def.name = name;
  def.base_ball_speed = 420.0f;
  def.rows = std::move(rows);
  return def;
}

TEST_CASE(hud_snapshot_reflects_phases_scores_lives_and_level_metadata) {
  InMemoryStorage storage{500u};
  GameConfig config{};
  config.starting_lives = 2u;
  config.max_lives = 5u;

  std::vector<LevelDefinition> levels;
  levels.push_back(make_hud_level("Alpha Gate", {"NN"}));
  levels.push_back(make_hud_level("Omega Core", {"N"}));

  BreakoutSession session{&storage, config, std::move(levels)};

  // Title phase
  auto snap = build_hud_snapshot(session);
  EXPECT_EQ(snap.phase, GamePhase::Title);
  EXPECT_EQ(snap.high_score, 500u);
  EXPECT_EQ(snap.level_count, static_cast<std::size_t>(2));
  EXPECT_EQ(snap.level_name, std::string("Alpha Gate"));
  EXPECT_EQ(snap.level_names.size(), static_cast<std::size_t>(2));
  EXPECT_EQ(snap.level_names[1], std::string("Omega Core"));

  // Start -> Serve -> Playing -> Paused
  session.start_at_level(0);
  snap = build_hud_snapshot(session);
  EXPECT_EQ(snap.phase, GamePhase::Serve);
  EXPECT_EQ(snap.lives, 2u);
  EXPECT_EQ(snap.max_lives, 5u);

  EXPECT_TRUE(session.advance_or_restart());
  snap = build_hud_snapshot(session);
  EXPECT_EQ(snap.phase, GamePhase::Playing);

  EXPECT_TRUE(session.toggle_pause());
  EXPECT_EQ(build_hud_snapshot(session).phase, GamePhase::Paused);
  EXPECT_TRUE(session.resume_from_pause());
  EXPECT_EQ(build_hud_snapshot(session).phase, GamePhase::Playing);

  // Hit brick 0 -> score & combo reflected
  const auto brick0 = session.grid().bricks()[0];
  session.mutable_balls()[0].position = Vec2{brick0.center.x, brick0.max_y() + 18.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -450.0f};
  (void)session.update(InputSnapshot{}, 0.05f);

  snap = build_hud_snapshot(session);
  EXPECT_EQ(snap.score, 100u);
  EXPECT_EQ(snap.combo, 1u);
  EXPECT_EQ(snap.combo_multiplier, 1u);

  // Destroy brick 1 -> LevelClear
  const auto brick1 = session.grid().bricks()[1];
  session.mutable_balls()[0].position = Vec2{brick1.center.x, brick1.max_y() + 18.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -450.0f};
  (void)session.update(InputSnapshot{}, 0.05f);
  EXPECT_EQ(build_hud_snapshot(session).phase, GamePhase::LevelClear);

  // Advance to level 1 -> Serve with level_name = "Omega Core"
  EXPECT_TRUE(session.advance_or_restart());
  snap = build_hud_snapshot(session);
  EXPECT_EQ(snap.phase, GamePhase::Serve);
  EXPECT_EQ(snap.level_index, static_cast<std::size_t>(1));
  EXPECT_EQ(snap.level_name, std::string("Omega Core"));

  // Clear final level -> Victory
  EXPECT_TRUE(session.advance_or_restart());
  const auto final_brick = session.grid().bricks()[0];
  session.mutable_balls()[0].position = Vec2{final_brick.center.x, final_brick.max_y() + 18.0f};
  session.mutable_balls()[0].velocity = Vec2{0.0f, -450.0f};
  (void)session.update(InputSnapshot{}, 0.05f);
  EXPECT_EQ(build_hud_snapshot(session).phase, GamePhase::Victory);

  // Return to title cleanly
  session.return_to_title();
  EXPECT_EQ(build_hud_snapshot(session).phase, GamePhase::Title);
}

TEST_CASE(hud_snapshot_tracks_active_powerups_expiring_soon_and_toggles) {
  InMemoryStorage storage{0u};
  std::vector<LevelDefinition> levels;
  levels.push_back(make_hud_level("PowerHud", {"NNNN"}));

  BreakoutSession session{&storage, GameConfig{}, std::move(levels)};
  session.start_at_level(0);
  EXPECT_TRUE(session.advance_or_restart());

  session.mutable_powerups().activate_effect(PowerUpKind::WidePaddle);
  session.mutable_powerups().activate_effect(PowerUpKind::SlowMo);

  auto snap = build_hud_snapshot(session);
  EXPECT_EQ(snap.active_powerups.size(), static_cast<std::size_t>(2));
  EXPECT_TRUE(snap.active_powerups[0].kind == PowerUpKind::WidePaddle);
  EXPECT_TRUE(!snap.active_powerups[0].expiring_soon);
  EXPECT_TRUE(snap.active_powerups[1].kind == PowerUpKind::SlowMo);
  EXPECT_TRUE(!snap.active_powerups[1].expiring_soon);

  // Advance 7.5s -> SlowMo has 2.5s left (expiring_soon == true), WidePaddle has 6.5s left.
  (void)session.mutable_powerups().update(7.5f, session.paddle(), 600.0f);
  snap = build_hud_snapshot(session);
  EXPECT_EQ(snap.active_powerups.size(), static_cast<std::size_t>(2));
  EXPECT_TRUE(!snap.active_powerups[0].expiring_soon);
  EXPECT_EQ(snap.active_powerups[0].remaining_tenths, 65u);
  EXPECT_TRUE(snap.active_powerups[1].expiring_soon);
  EXPECT_EQ(snap.active_powerups[1].remaining_tenths, 25u);

  // Accessibility & audio toggles propagate into snapshot.
  EXPECT_TRUE(!snap.muted);
  EXPECT_TRUE(snap.bloom_enabled);
  EXPECT_TRUE(!snap.reduced_motion);

  (void)session.toggle_mute();
  session.set_reduced_motion(true);
  snap = build_hud_snapshot(session);
  EXPECT_TRUE(snap.muted);
  EXPECT_TRUE(snap.reduced_motion);
  EXPECT_TRUE(!snap.bloom_enabled);
}

TEST_CASE(hud_bridge_dirty_checks_and_serializes_json) {
  InMemoryStorage storage{120u};
  std::vector<LevelDefinition> levels;
  levels.push_back(make_hud_level("Bridge \"Test\"", {"NNNN"}));

  BreakoutSession session{&storage, GameConfig{}, std::move(levels)};
  HudBridge bridge{};

  EXPECT_TRUE(!bridge.has_synced());
  EXPECT_TRUE(bridge.sync(session));
  EXPECT_EQ(bridge.push_count(), static_cast<std::uint64_t>(1));

  // Unchanged frame does not push redundant DOM updates.
  EXPECT_TRUE(!bridge.sync(session));
  EXPECT_EQ(bridge.push_count(), static_cast<std::uint64_t>(1));

  // Stepping in Title with no state/timer change stays clean (zero DOM thrashing).
  (void)session.update(InputSnapshot{}, 1.0f / 120.0f);
  EXPECT_TRUE(!bridge.sync(session));
  EXPECT_EQ(bridge.push_count(), static_cast<std::uint64_t>(1));

  // Toggling mute dirties snapshot and triggers push.
  (void)session.toggle_mute();
  EXPECT_TRUE(bridge.sync(session));
  EXPECT_EQ(bridge.push_count(), static_cast<std::uint64_t>(2));

  // Power-up timer buckets update only on 0.1s boundary crossings.
  session.mutable_powerups().activate_effect(PowerUpKind::SlowMo);
  EXPECT_TRUE(bridge.sync(session));
  EXPECT_EQ(bridge.push_count(), static_cast<std::uint64_t>(3));

  (void)session.mutable_powerups().update(0.02f, session.paddle(), 600.0f);
  EXPECT_TRUE(!bridge.sync(session));  // Still 10.0s bucket (ceil(9.98*10) == 100)
  (void)session.mutable_powerups().update(0.12f, session.paddle(), 600.0f);
  EXPECT_TRUE(bridge.sync(session));   // Crossed into 9.9s bucket
  EXPECT_EQ(bridge.push_count(), static_cast<std::uint64_t>(4));

  // Verify JSON serialization escapes quotes and includes key fields.
  const std::string json = serialize_hud_snapshot_json(bridge.last_snapshot());
  EXPECT_TRUE(json.find("\"phase\":\"Title\"") != std::string::npos);
  EXPECT_TRUE(json.find("\"highScore\":120") != std::string::npos);
  EXPECT_TRUE(json.find("Bridge \\\"Test\\\"") != std::string::npos);
  EXPECT_TRUE(json.find("\"id\":\"slowmo\"") != std::string::npos);
  EXPECT_TRUE(json.find("\"muted\":true") != std::string::npos);
}

}  // namespace

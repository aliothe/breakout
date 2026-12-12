#pragma once

#include "game/breakout_session.hpp"
#include "game/game_state.hpp"
#include "game/powerups.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace breakout::ui {

struct ActivePowerUpHud {
  game::PowerUpKind kind = game::PowerUpKind::WidePaddle;
  std::string_view name{};
  float remaining_seconds = 0.0f;
  float duration_seconds = 0.0f;
  std::uint32_t remaining_tenths = 0u;
  bool expiring_soon = false;

  [[nodiscard]] bool operator==(const ActivePowerUpHud& other) const noexcept {
    return kind == other.kind && remaining_tenths == other.remaining_tenths &&
           expiring_soon == other.expiring_soon;
  }
};

struct HudSnapshot {
  game::GamePhase phase = game::GamePhase::Title;
  std::uint32_t score = 0u;
  std::uint32_t high_score = 0u;
  std::uint32_t combo = 0u;
  std::uint32_t combo_multiplier = 1u;
  std::uint32_t lives = 0u;
  std::uint32_t max_lives = 0u;
  std::size_t level_index = 0;
  std::size_t level_count = 0;
  std::string level_name{};
  std::vector<std::string> level_names{};
  std::vector<ActivePowerUpHud> active_powerups{};
  bool muted = false;
  bool bloom_enabled = true;
  bool reduced_motion = false;

  [[nodiscard]] bool operator==(const HudSnapshot& other) const noexcept {
    return phase == other.phase && score == other.score && high_score == other.high_score &&
           combo == other.combo && combo_multiplier == other.combo_multiplier &&
           lives == other.lives && max_lives == other.max_lives &&
           level_index == other.level_index && level_count == other.level_count &&
           level_name == other.level_name && level_names == other.level_names &&
           active_powerups == other.active_powerups && muted == other.muted &&
           bloom_enabled == other.bloom_enabled && reduced_motion == other.reduced_motion;
  }
};

// Builds a normalized, dirty-checkable HUD snapshot from the current session state.
[[nodiscard]] HudSnapshot build_hud_snapshot(const game::BreakoutSession& session);

// Serializes a HudSnapshot into a compact, properly escaped JSON string for DOM updates.
[[nodiscard]] std::string serialize_hud_snapshot_json(const HudSnapshot& snapshot);

// Dirty-checked bridge that pushes HUD updates to the browser DOM only when visible
// fields or 0.1s power-up timer buckets change (no-op DOM push on native builds).
class HudBridge {
 public:
  // Rebuilds snapshot and pushes to DOM only if changed since the last push.
  // Returns true when an update was pushed.
  bool sync(const game::BreakoutSession& session);

  // Unconditionally pushes the latest snapshot to the DOM.
  void force_sync(const game::BreakoutSession& session);

  void reset() noexcept {
    has_synced_ = false;
    last_snapshot_ = HudSnapshot{};
  }

  [[nodiscard]] bool has_synced() const noexcept { return has_synced_; }
  [[nodiscard]] const HudSnapshot& last_snapshot() const noexcept { return last_snapshot_; }
  [[nodiscard]] std::uint64_t push_count() const noexcept { return push_count_; }

 private:
  void push_snapshot(const HudSnapshot& snapshot);

  bool has_synced_ = false;
  HudSnapshot last_snapshot_{};
  std::uint64_t push_count_ = 0u;
};

}  // namespace breakout::ui

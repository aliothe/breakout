#pragma once

#include "engine/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace breakout::game {

inline constexpr float kBrickArenaMinX = 16.0f;
inline constexpr float kBrickArenaMaxX = 784.0f;
inline constexpr float kBrickArenaMinY = 56.0f;
inline constexpr float kBrickArenaMaxY = 360.0f;

inline constexpr float kDefaultBaseBallSpeed = 420.0f;
inline constexpr float kHitFlashDurationSeconds = 0.14f;
inline constexpr int kChipHitPoints = 25;
inline constexpr int kExplosiveBlastDamage = 1;

inline constexpr std::size_t kMaxGridRows = 14;
inline constexpr std::size_t kMaxGridCols = 24;
inline constexpr std::size_t kInvalidBrickIndex = std::numeric_limits<std::size_t>::max();

enum class BrickKind : std::uint8_t {
  Normal = 0,     // 1 HP
  Armored = 1,    // 2 HP
  Heavy = 2,      // 3 HP
  Steel = 3,      // Unbreakable; does not block level clear
  Explosive = 4,  // 1 HP; damages adjacent bricks in 3x3 neighborhood on destroy
  Bonus = 5,      // 1 HP; higher score and guaranteed/high power-up drop hint
};

[[nodiscard]] constexpr bool is_breakable(BrickKind kind) noexcept {
  return kind != BrickKind::Steel;
}

[[nodiscard]] constexpr int default_hp_for_kind(BrickKind kind) noexcept {
  switch (kind) {
    case BrickKind::Normal:
      return 1;
    case BrickKind::Armored:
      return 2;
    case BrickKind::Heavy:
      return 3;
    case BrickKind::Steel:
      return 0;
    case BrickKind::Explosive:
      return 1;
    case BrickKind::Bonus:
      return 1;
  }
  return 1;
}

[[nodiscard]] constexpr int default_score_for_kind(BrickKind kind) noexcept {
  switch (kind) {
    case BrickKind::Normal:
      return 100;
    case BrickKind::Armored:
      return 200;
    case BrickKind::Heavy:
      return 350;
    case BrickKind::Steel:
      return 0;
    case BrickKind::Explosive:
      return 250;
    case BrickKind::Bonus:
      return 500;
  }
  return 100;
}

[[nodiscard]] constexpr std::string_view brick_kind_name(BrickKind kind) noexcept {
  switch (kind) {
    case BrickKind::Normal:
      return "Normal";
    case BrickKind::Armored:
      return "Armored";
    case BrickKind::Heavy:
      return "Heavy";
    case BrickKind::Steel:
      return "Steel";
    case BrickKind::Explosive:
      return "Explosive";
    case BrickKind::Bonus:
      return "Bonus";
  }
  return "Unknown";
}

struct LevelPalette {
  std::array<engine::Color, 6> row_colors{{
      engine::Color{0.10f, 0.92f, 1.00f, 1.0f},  // Electric Cyan
      engine::Color{0.25f, 0.58f, 1.00f, 1.0f},  // Neon Cobalt
      engine::Color{0.72f, 0.28f, 1.00f, 1.0f},  // Ultraviolet
      engine::Color{1.00f, 0.22f, 0.68f, 1.0f},  // Hot Magenta
      engine::Color{1.00f, 0.48f, 0.16f, 1.0f},  // Solar Orange
      engine::Color{0.20f, 0.96f, 0.62f, 1.0f},  // Mint Pulse
  }};
  engine::Color armored_color{0.34f, 0.78f, 1.00f, 1.0f};
  engine::Color heavy_color{0.96f, 0.30f, 0.86f, 1.0f};
  engine::Color steel_color{0.62f, 0.68f, 0.76f, 1.0f};
  engine::Color explosive_color{1.00f, 0.34f, 0.12f, 1.0f};
  engine::Color bonus_color{1.00f, 0.88f, 0.18f, 1.0f};
  engine::Color accent_color{0.10f, 0.92f, 1.00f, 1.0f};
};

// Declarative ASCII level schema.
// Supported row tokens:
//   '.' or ' ' : empty cell
//   'N' or '1' : Normal (1 HP)
//   'A' or '2' : Armored (2 HP)
//   'H' or '3' : Heavy (3 HP)
//   'S'        : Steel (unbreakable)
//   'E'        : Explosive (1 HP, 3x3 blast)
//   'B'        : Bonus (1 HP, high score + power-up hint)
struct LevelDefinition {
  std::string name;
  LevelPalette palette{};
  float base_ball_speed = kDefaultBaseBallSpeed;
  std::vector<std::string> rows;
};

struct ParsedCell {
  std::size_t row = 0;
  std::size_t col = 0;
  BrickKind kind = BrickKind::Normal;
};

struct ParsedLevel {
  std::string name;
  LevelPalette palette{};
  float base_ball_speed = kDefaultBaseBallSpeed;
  std::size_t rows = 0;
  std::size_t cols = 0;
  std::vector<ParsedCell> cells;
};

struct LevelParseResult {
  bool ok = false;
  ParsedLevel level{};
  std::string error;
};

struct GridLayoutConfig {
  float min_x = kBrickArenaMinX;
  float max_x = kBrickArenaMaxX;
  float min_y = kBrickArenaMinY;
  float max_y = kBrickArenaMaxY;
  float padding_x = 14.0f;
  float padding_y = 10.0f;
  float gap_x = 6.0f;
  float gap_y = 6.0f;
  float max_brick_width = 76.0f;
  float max_brick_height = 24.0f;
};

struct Brick {
  std::size_t id = 0;
  std::size_t row = 0;
  std::size_t col = 0;
  engine::Vec2 center{};
  engine::Vec2 size{};
  BrickKind kind = BrickKind::Normal;
  int hp = 1;
  int max_hp = 1;
  bool alive = true;
  float hit_flash_timer = 0.0f;
  engine::Color base_color{};
  int score_value = 100;

  [[nodiscard]] float min_x() const noexcept { return center.x - size.x * 0.5f; }
  [[nodiscard]] float max_x() const noexcept { return center.x + size.x * 0.5f; }
  [[nodiscard]] float min_y() const noexcept { return center.y - size.y * 0.5f; }
  [[nodiscard]] float max_y() const noexcept { return center.y + size.y * 0.5f; }
  [[nodiscard]] bool is_breakable() const noexcept { return breakout::game::is_breakable(kind); }
};

struct BrickHitResult {
  std::vector<std::size_t> hit_brick_indices;
  std::vector<std::size_t> destroyed_brick_indices;
  std::vector<std::size_t> bonus_brick_indices;
  int points_earned = 0;
  bool steel_clank = false;
  bool bonus_triggered = false;
};

[[nodiscard]] LevelParseResult parse_level_definition(const LevelDefinition& def);

// Computes display color: dims/shifts damaged multi-HP bricks and flashes white on recent hit.
[[nodiscard]] engine::Color effective_color(const Brick& brick) noexcept;

class BrickGrid {
 public:
  bool load(const LevelDefinition& def, const GridLayoutConfig& layout = GridLayoutConfig{});
  bool load(const ParsedLevel& parsed, const GridLayoutConfig& layout = GridLayoutConfig{});
  void clear() noexcept;

  [[nodiscard]] BrickHitResult apply_hit(std::size_t index, int damage = 1);
  void update_timers(float dt) noexcept;

  [[nodiscard]] std::size_t remaining_breakable_count() const noexcept {
    return remaining_breakable_count_;
  }
  [[nodiscard]] bool is_cleared() const noexcept { return remaining_breakable_count_ == 0; }

  // Returns indices of alive bricks overlapping the query AABB [min_x, max_x] x [min_y, max_y].
  [[nodiscard]] std::vector<std::size_t> query_candidates(float min_x,
                                                          float min_y,
                                                          float max_x,
                                                          float max_y) const;

  [[nodiscard]] const std::vector<Brick>& bricks() const noexcept { return bricks_; }
  [[nodiscard]] std::size_t brick_count() const noexcept { return bricks_.size(); }
  [[nodiscard]] std::size_t brick_index_at_cell(std::size_t row, std::size_t col) const noexcept;
  [[nodiscard]] const Brick* brick_at_cell(std::size_t row, std::size_t col) const noexcept;

  [[nodiscard]] std::size_t rows() const noexcept { return rows_; }
  [[nodiscard]] std::size_t cols() const noexcept { return cols_; }
  [[nodiscard]] const std::string& level_name() const noexcept { return level_name_; }
  [[nodiscard]] float base_ball_speed() const noexcept { return base_ball_speed_; }
  [[nodiscard]] const LevelPalette& palette() const noexcept { return palette_; }
  [[nodiscard]] const std::string& last_error() const noexcept { return last_error_; }

 private:
  std::vector<Brick> bricks_;
  std::vector<std::size_t> cell_to_brick_;
  std::size_t rows_ = 0;
  std::size_t cols_ = 0;
  std::size_t remaining_breakable_count_ = 0;

  float grid_origin_x_ = 0.0f;
  float grid_origin_y_ = 0.0f;
  float grid_min_x_ = 0.0f;
  float grid_max_x_ = 0.0f;
  float grid_min_y_ = 0.0f;
  float grid_max_y_ = 0.0f;
  float brick_width_ = 0.0f;
  float brick_height_ = 0.0f;
  float cell_stride_x_ = 0.0f;
  float cell_stride_y_ = 0.0f;

  std::string level_name_;
  LevelPalette palette_{};
  float base_ball_speed_ = kDefaultBaseBallSpeed;
  std::string last_error_;
};

[[nodiscard]] const std::vector<LevelDefinition>& starter_campaign();
[[nodiscard]] std::size_t starter_campaign_count() noexcept;

}  // namespace breakout::game

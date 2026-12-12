#include "game/levels.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <queue>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace breakout::game {
namespace {

[[nodiscard]] bool parse_cell_token(char ch, bool& is_empty, BrickKind& out_kind) noexcept {
  switch (ch) {
    case '.':
    case ' ':
      is_empty = true;
      return true;
    case 'N':
    case '1':
      is_empty = false;
      out_kind = BrickKind::Normal;
      return true;
    case 'A':
    case '2':
      is_empty = false;
      out_kind = BrickKind::Armored;
      return true;
    case 'H':
    case '3':
      is_empty = false;
      out_kind = BrickKind::Heavy;
      return true;
    case 'S':
      is_empty = false;
      out_kind = BrickKind::Steel;
      return true;
    case 'E':
      is_empty = false;
      out_kind = BrickKind::Explosive;
      return true;
    case 'B':
      is_empty = false;
      out_kind = BrickKind::Bonus;
      return true;
    default:
      return false;
  }
}

[[nodiscard]] engine::Color color_for_brick(BrickKind kind,
                                            std::size_t row,
                                            const LevelPalette& palette) noexcept {
  switch (kind) {
    case BrickKind::Normal:
      return palette.row_colors[row % palette.row_colors.size()];
    case BrickKind::Armored:
      return palette.armored_color;
    case BrickKind::Heavy:
      return palette.heavy_color;
    case BrickKind::Steel:
      return palette.steel_color;
    case BrickKind::Explosive:
      return palette.explosive_color;
    case BrickKind::Bonus:
      return palette.bonus_color;
  }
  return palette.row_colors[0];
}

[[nodiscard]] LevelPalette make_synthwave_palette() {
  LevelPalette p{};
  p.row_colors = {{
      engine::Color{0.08f, 0.94f, 1.00f, 1.0f},  // Electric Cyan
      engine::Color{0.24f, 0.56f, 1.00f, 1.0f},  // Hyper Blue
      engine::Color{0.68f, 0.24f, 1.00f, 1.0f},  // Neon Violet
      engine::Color{1.00f, 0.20f, 0.68f, 1.0f},  // Hot Pink
      engine::Color{1.00f, 0.48f, 0.18f, 1.0f},  // Sunset Orange
      engine::Color{0.22f, 0.96f, 0.66f, 1.0f},  // Cyber Mint
  }};
  p.armored_color = engine::Color{0.34f, 0.78f, 1.00f, 1.0f};
  p.heavy_color = engine::Color{0.96f, 0.24f, 0.84f, 1.0f};
  p.steel_color = engine::Color{0.62f, 0.68f, 0.76f, 1.0f};
  p.explosive_color = engine::Color{1.00f, 0.34f, 0.12f, 1.0f};
  p.bonus_color = engine::Color{1.00f, 0.90f, 0.20f, 1.0f};
  p.accent_color = engine::Color{0.08f, 0.94f, 1.00f, 1.0f};
  return p;
}

[[nodiscard]] LevelPalette make_emerald_fortress_palette() {
  LevelPalette p = make_synthwave_palette();
  p.row_colors = {{
      engine::Color{0.16f, 0.98f, 0.68f, 1.0f},
      engine::Color{0.12f, 0.86f, 0.94f, 1.0f},
      engine::Color{0.26f, 0.64f, 1.00f, 1.0f},
      engine::Color{0.46f, 0.96f, 0.34f, 1.0f},
      engine::Color{0.98f, 0.82f, 0.18f, 1.0f},
      engine::Color{0.18f, 0.94f, 0.80f, 1.0f},
  }};
  p.armored_color = engine::Color{0.20f, 0.88f, 0.98f, 1.0f};
  p.accent_color = engine::Color{0.16f, 0.98f, 0.68f, 1.0f};
  return p;
}

[[nodiscard]] LevelPalette make_steel_corridor_palette() {
  LevelPalette p = make_synthwave_palette();
  p.row_colors = {{
      engine::Color{0.36f, 0.72f, 1.00f, 1.0f},
      engine::Color{0.56f, 0.42f, 1.00f, 1.0f},
      engine::Color{0.86f, 0.28f, 0.96f, 1.0f},
      engine::Color{0.18f, 0.88f, 0.96f, 1.0f},
      engine::Color{0.96f, 0.42f, 0.62f, 1.0f},
      engine::Color{0.46f, 0.60f, 1.00f, 1.0f},
  }};
  p.steel_color = engine::Color{0.70f, 0.76f, 0.84f, 1.0f};
  p.heavy_color = engine::Color{0.92f, 0.22f, 0.68f, 1.0f};
  p.accent_color = engine::Color{0.56f, 0.42f, 1.00f, 1.0f};
  return p;
}

[[nodiscard]] LevelPalette make_blast_core_palette() {
  LevelPalette p = make_synthwave_palette();
  p.row_colors = {{
      engine::Color{1.00f, 0.56f, 0.14f, 1.0f},
      engine::Color{1.00f, 0.30f, 0.42f, 1.0f},
      engine::Color{0.98f, 0.78f, 0.18f, 1.0f},
      engine::Color{0.94f, 0.24f, 0.68f, 1.0f},
      engine::Color{0.20f, 0.90f, 1.00f, 1.0f},
      engine::Color{1.00f, 0.44f, 0.20f, 1.0f},
  }};
  p.explosive_color = engine::Color{1.00f, 0.28f, 0.08f, 1.0f};
  p.accent_color = engine::Color{1.00f, 0.44f, 0.14f, 1.0f};
  return p;
}

[[nodiscard]] LevelPalette make_citadel_finale_palette() {
  LevelPalette p = make_synthwave_palette();
  p.row_colors = {{
      engine::Color{1.00f, 0.18f, 0.64f, 1.0f},
      engine::Color{0.72f, 0.22f, 1.00f, 1.0f},
      engine::Color{0.18f, 0.84f, 1.00f, 1.0f},
      engine::Color{0.18f, 0.98f, 0.68f, 1.0f},
      engine::Color{1.00f, 0.64f, 0.16f, 1.0f},
      engine::Color{1.00f, 0.30f, 0.46f, 1.0f},
  }};
  p.armored_color = engine::Color{0.26f, 0.82f, 1.00f, 1.0f};
  p.heavy_color = engine::Color{0.96f, 0.18f, 0.74f, 1.0f};
  p.steel_color = engine::Color{0.68f, 0.74f, 0.82f, 1.0f};
  p.explosive_color = engine::Color{1.00f, 0.34f, 0.10f, 1.0f};
  p.bonus_color = engine::Color{1.00f, 0.92f, 0.22f, 1.0f};
  p.accent_color = engine::Color{1.00f, 0.18f, 0.64f, 1.0f};
  return p;
}

}  // namespace

LevelParseResult parse_level_definition(const LevelDefinition& def) {
  LevelParseResult result{};

  if (!std::isfinite(def.base_ball_speed) || def.base_ball_speed <= 0.0f) {
    result.error = "base_ball_speed must be a positive finite number";
    return result;
  }

  if (def.rows.empty()) {
    result.error = "level grid must contain at least one row";
    return result;
  }

  if (def.rows.size() > kMaxGridRows) {
    std::ostringstream oss;
    oss << "level grid row count (" << def.rows.size() << ") exceeds maximum (" << kMaxGridRows
        << ")";
    result.error = oss.str();
    return result;
  }

  const std::size_t expected_cols = def.rows.front().size();
  if (expected_cols == 0) {
    result.error = "level grid rows must not be empty";
    return result;
  }

  if (expected_cols > kMaxGridCols) {
    std::ostringstream oss;
    oss << "level grid column count (" << expected_cols << ") exceeds maximum (" << kMaxGridCols
        << ")";
    result.error = oss.str();
    return result;
  }

  ParsedLevel parsed{};
  parsed.name = def.name.empty() ? std::string("Untitled Level") : def.name;
  parsed.palette = def.palette;
  parsed.base_ball_speed = def.base_ball_speed;
  parsed.rows = def.rows.size();
  parsed.cols = expected_cols;
  parsed.cells.reserve(parsed.rows * parsed.cols);

  for (std::size_t r = 0; r < def.rows.size(); ++r) {
    const std::string& row_str = def.rows[r];
    if (row_str.size() != expected_cols) {
      std::ostringstream oss;
      oss << "row " << r << " length (" << row_str.size() << ") does not match expected width ("
          << expected_cols << ")";
      result.error = oss.str();
      return result;
    }

    for (std::size_t c = 0; c < expected_cols; ++c) {
      const char ch = row_str[c];
      bool is_empty = false;
      BrickKind kind = BrickKind::Normal;
      if (!parse_cell_token(ch, is_empty, kind)) {
        std::ostringstream oss;
        oss << "unknown brick token '" << ch << "' at row " << r << ", col " << c;
        result.error = oss.str();
        return result;
      }

      if (!is_empty) {
        parsed.cells.push_back(ParsedCell{r, c, kind});
      }
    }
  }

  if (parsed.cells.empty()) {
    result.error = "level grid contains no bricks";
    return result;
  }

  result.ok = true;
  result.level = std::move(parsed);
  return result;
}

engine::Color effective_color(const Brick& brick) noexcept {
  engine::Color c = brick.base_color;

  if (brick.is_breakable() && brick.max_hp > 1) {
    const float hp_ratio = std::clamp(
        static_cast<float>(brick.hp) / static_cast<float>(brick.max_hp), 0.0f, 1.0f);
    const float damage = 1.0f - hp_ratio;
    if (damage > 0.0f) {
      // Dim and subtly shift cooler channels down more so damaged bricks read warmer/cracked.
      c.r *= (1.0f - 0.24f * damage);
      c.g *= (1.0f - 0.46f * damage);
      c.b *= (1.0f - 0.52f * damage);
    }
  }

  if (brick.hit_flash_timer > 0.0f && kHitFlashDurationSeconds > 0.0f) {
    const float flash = std::clamp(brick.hit_flash_timer / kHitFlashDurationSeconds, 0.0f, 1.0f);
    c.r += (1.0f - c.r) * flash;
    c.g += (1.0f - c.g) * flash;
    c.b += (1.0f - c.b) * flash;
  }

  c.r = std::clamp(c.r, 0.0f, 1.0f);
  c.g = std::clamp(c.g, 0.0f, 1.0f);
  c.b = std::clamp(c.b, 0.0f, 1.0f);
  c.a = std::clamp(c.a, 0.0f, 1.0f);
  return c;
}

bool BrickGrid::load(const LevelDefinition& def, const GridLayoutConfig& layout) {
  const LevelParseResult parsed = parse_level_definition(def);
  if (!parsed.ok) {
    last_error_ = parsed.error;
    return false;
  }
  return load(parsed.level, layout);
}

bool BrickGrid::load(const ParsedLevel& parsed, const GridLayoutConfig& layout) {
  if (parsed.rows == 0 || parsed.cols == 0 || parsed.rows > kMaxGridRows ||
      parsed.cols > kMaxGridCols) {
    last_error_ = "parsed level has invalid grid dimensions";
    return false;
  }
  if (parsed.cells.empty()) {
    last_error_ = "parsed level has no bricks";
    return false;
  }
  if (!std::isfinite(parsed.base_ball_speed) || parsed.base_ball_speed <= 0.0f) {
    last_error_ = "parsed level has invalid base_ball_speed";
    return false;
  }
  if (!std::isfinite(layout.min_x) || !std::isfinite(layout.max_x) ||
      !std::isfinite(layout.min_y) || !std::isfinite(layout.max_y) ||
      !std::isfinite(layout.padding_x) || !std::isfinite(layout.padding_y) ||
      !std::isfinite(layout.gap_x) || !std::isfinite(layout.gap_y) ||
      !std::isfinite(layout.max_brick_width) || !std::isfinite(layout.max_brick_height) ||
      layout.max_x <= layout.min_x || layout.max_y <= layout.min_y ||
      layout.max_brick_width <= 0.0f || layout.max_brick_height <= 0.0f) {
    last_error_ = "invalid grid layout configuration";
    return false;
  }

  const float arena_w = layout.max_x - layout.min_x;
  const float arena_h = layout.max_y - layout.min_y;
  const float pad_x = std::clamp(layout.padding_x, 0.0f, arena_w * 0.25f);
  const float pad_y = std::clamp(layout.padding_y, 0.0f, arena_h * 0.25f);
  const float usable_w = arena_w - 2.0f * pad_x;
  const float usable_h = arena_h - 2.0f * pad_y;

  float gap_x = std::max(0.0f, layout.gap_x);
  float gap_y = std::max(0.0f, layout.gap_y);

  if (parsed.cols > 1) {
    const float gap_count_x = static_cast<float>(parsed.cols - 1);
    const float max_total_gap_x = usable_w * 0.5f;
    if (gap_count_x * gap_x > max_total_gap_x) {
      gap_x = max_total_gap_x / gap_count_x;
    }
  }
  if (parsed.rows > 1) {
    const float gap_count_y = static_cast<float>(parsed.rows - 1);
    const float max_total_gap_y = usable_h * 0.5f;
    if (gap_count_y * gap_y > max_total_gap_y) {
      gap_y = max_total_gap_y / gap_count_y;
    }
  }

  const float cols_f = static_cast<float>(parsed.cols);
  const float rows_f = static_cast<float>(parsed.rows);
  const float total_gap_x = static_cast<float>(parsed.cols - 1) * gap_x;
  const float total_gap_y = static_cast<float>(parsed.rows - 1) * gap_y;

  const float brick_w = std::min(layout.max_brick_width, (usable_w - total_gap_x) / cols_f);
  const float brick_h = std::min(layout.max_brick_height, (usable_h - total_gap_y) / rows_f);
  if (brick_w <= 0.0f || brick_h <= 0.0f) {
    last_error_ = "computed brick dimensions are non-positive";
    return false;
  }

  const float grid_w = cols_f * brick_w + total_gap_x;
  const float grid_h = rows_f * brick_h + total_gap_y;
  const float origin_x = layout.min_x + (arena_w - grid_w) * 0.5f;
  const float origin_y = layout.min_y + pad_y;
  const float stride_x = brick_w + gap_x;
  const float stride_y = brick_h + gap_y;

  std::vector<std::size_t> lookup(parsed.rows * parsed.cols, kInvalidBrickIndex);
  std::vector<Brick> built_bricks;
  built_bricks.reserve(parsed.cells.size());
  std::size_t breakable_count = 0;

  for (const ParsedCell& cell : parsed.cells) {
    if (cell.row >= parsed.rows || cell.col >= parsed.cols) {
      last_error_ = "parsed cell coordinates out of grid bounds";
      return false;
    }
    const std::size_t flat_idx = cell.row * parsed.cols + cell.col;
    if (lookup[flat_idx] != kInvalidBrickIndex) {
      last_error_ = "duplicate cell coordinates in parsed level";
      return false;
    }

    const std::size_t brick_id = built_bricks.size();
    const int hp = default_hp_for_kind(cell.kind);

    Brick brick{};
    brick.id = brick_id;
    brick.row = cell.row;
    brick.col = cell.col;
    brick.center = engine::Vec2{
        origin_x + static_cast<float>(cell.col) * stride_x + brick_w * 0.5f,
        origin_y + static_cast<float>(cell.row) * stride_y + brick_h * 0.5f,
    };
    brick.size = engine::Vec2{brick_w, brick_h};
    brick.kind = cell.kind;
    brick.hp = hp;
    brick.max_hp = hp;
    brick.alive = true;
    brick.hit_flash_timer = 0.0f;
    brick.base_color = color_for_brick(cell.kind, cell.row, parsed.palette);
    brick.score_value = default_score_for_kind(cell.kind);

    if (brick.is_breakable()) {
      ++breakable_count;
    }

    lookup[flat_idx] = brick_id;
    built_bricks.push_back(brick);
  }

  bricks_ = std::move(built_bricks);
  cell_to_brick_ = std::move(lookup);
  rows_ = parsed.rows;
  cols_ = parsed.cols;
  remaining_breakable_count_ = breakable_count;
  grid_origin_x_ = origin_x;
  grid_origin_y_ = origin_y;
  grid_min_x_ = origin_x;
  grid_max_x_ = origin_x + grid_w;
  grid_min_y_ = origin_y;
  grid_max_y_ = origin_y + grid_h;
  brick_width_ = brick_w;
  brick_height_ = brick_h;
  cell_stride_x_ = stride_x;
  cell_stride_y_ = stride_y;
  level_name_ = parsed.name;
  palette_ = parsed.palette;
  base_ball_speed_ = parsed.base_ball_speed;
  last_error_.clear();
  return true;
}

void BrickGrid::clear() noexcept {
  bricks_.clear();
  cell_to_brick_.clear();
  rows_ = 0;
  cols_ = 0;
  remaining_breakable_count_ = 0;
  grid_origin_x_ = 0.0f;
  grid_origin_y_ = 0.0f;
  grid_min_x_ = 0.0f;
  grid_max_x_ = 0.0f;
  grid_min_y_ = 0.0f;
  grid_max_y_ = 0.0f;
  brick_width_ = 0.0f;
  brick_height_ = 0.0f;
  cell_stride_x_ = 0.0f;
  cell_stride_y_ = 0.0f;
  level_name_.clear();
  palette_ = LevelPalette{};
  base_ball_speed_ = kDefaultBaseBallSpeed;
  last_error_.clear();
}

BrickHitResult BrickGrid::apply_hit(std::size_t index, int damage) {
  BrickHitResult result{};
  if (index >= bricks_.size() || damage <= 0) {
    return result;
  }

  Brick& initial = bricks_[index];
  if (!initial.alive) {
    return result;
  }

  if (!initial.is_breakable()) {
    initial.hit_flash_timer = kHitFlashDurationSeconds;
    result.hit_brick_indices.push_back(index);
    result.steel_clank = true;
    return result;
  }

  std::vector<bool> recorded_hit(bricks_.size(), false);
  std::vector<bool> exploded(bricks_.size(), false);
  std::queue<std::size_t> blast_queue;

  auto record_hit = [&](std::size_t idx) {
    if (!recorded_hit[idx]) {
      recorded_hit[idx] = true;
      result.hit_brick_indices.push_back(idx);
    }
  };

  auto apply_damage = [&](std::size_t target_idx, int dmg) {
    Brick& brick = bricks_[target_idx];
    if (!brick.alive || !brick.is_breakable() || dmg <= 0) {
      return;
    }

    brick.hit_flash_timer = kHitFlashDurationSeconds;
    record_hit(target_idx);
    brick.hp = std::max(0, brick.hp - dmg);

    if (brick.hp == 0) {
      brick.alive = false;
      if (remaining_breakable_count_ > 0) {
        --remaining_breakable_count_;
      }
      result.destroyed_brick_indices.push_back(target_idx);
      result.points_earned += brick.score_value;

      if (brick.kind == BrickKind::Bonus) {
        result.bonus_triggered = true;
        result.bonus_brick_indices.push_back(target_idx);
      }

      if (brick.kind == BrickKind::Explosive && !exploded[target_idx]) {
        exploded[target_idx] = true;
        blast_queue.push(target_idx);
      }
    } else {
      result.points_earned += kChipHitPoints;
    }
  };

  apply_damage(index, damage);

  while (!blast_queue.empty()) {
    const std::size_t src_idx = blast_queue.front();
    blast_queue.pop();

    const std::size_t src_row = bricks_[src_idx].row;
    const std::size_t src_col = bricks_[src_idx].col;

    for (int dr = -1; dr <= 1; ++dr) {
      if (dr < 0 && src_row == 0) {
        continue;
      }
      const std::size_t nr =
          (dr < 0) ? (src_row - 1) : (src_row + static_cast<std::size_t>(dr));
      if (nr >= rows_) {
        continue;
      }

      for (int dc = -1; dc <= 1; ++dc) {
        if (dr == 0 && dc == 0) {
          continue;
        }
        if (dc < 0 && src_col == 0) {
          continue;
        }
        const std::size_t nc =
            (dc < 0) ? (src_col - 1) : (src_col + static_cast<std::size_t>(dc));
        if (nc >= cols_) {
          continue;
        }

        const std::size_t nb_idx = cell_to_brick_[nr * cols_ + nc];
        if (nb_idx == kInvalidBrickIndex) {
          continue;
        }
        if (bricks_[nb_idx].alive && bricks_[nb_idx].is_breakable()) {
          apply_damage(nb_idx, kExplosiveBlastDamage);
        }
      }
    }
  }

  return result;
}

void BrickGrid::update_timers(float dt) noexcept {
  if (!std::isfinite(dt) || dt <= 0.0f) {
    return;
  }
  for (Brick& brick : bricks_) {
    if (brick.hit_flash_timer > 0.0f) {
      brick.hit_flash_timer = std::max(0.0f, brick.hit_flash_timer - dt);
    }
  }
}

std::vector<std::size_t> BrickGrid::query_candidates(float min_x,
                                                     float min_y,
                                                     float max_x,
                                                     float max_y) const {
  std::vector<std::size_t> out;
  if (bricks_.empty() || rows_ == 0 || cols_ == 0 || cell_stride_x_ <= 0.0f ||
      cell_stride_y_ <= 0.0f) {
    return out;
  }
  if (!std::isfinite(min_x) || !std::isfinite(min_y) || !std::isfinite(max_x) ||
      !std::isfinite(max_y)) {
    return out;
  }

  const float qmin_x = std::min(min_x, max_x);
  const float qmax_x = std::max(min_x, max_x);
  const float qmin_y = std::min(min_y, max_y);
  const float qmax_y = std::max(min_y, max_y);

  if (qmax_x < grid_min_x_ || qmin_x > grid_max_x_ || qmax_y < grid_min_y_ ||
      qmin_y > grid_max_y_) {
    return out;
  }

  const float max_col_f = static_cast<float>(cols_ - 1);
  const float max_row_f = static_cast<float>(rows_ - 1);

  const float raw_c0 = std::floor((qmin_x - grid_origin_x_ - brick_width_) / cell_stride_x_);
  const float raw_c1 = std::floor((qmax_x - grid_origin_x_) / cell_stride_x_) + 1.0f;
  const float raw_r0 = std::floor((qmin_y - grid_origin_y_ - brick_height_) / cell_stride_y_);
  const float raw_r1 = std::floor((qmax_y - grid_origin_y_) / cell_stride_y_) + 1.0f;

  const std::size_t c0 = static_cast<std::size_t>(std::clamp(raw_c0, 0.0f, max_col_f));
  const std::size_t c1 = static_cast<std::size_t>(std::clamp(raw_c1, 0.0f, max_col_f));
  const std::size_t r0 = static_cast<std::size_t>(std::clamp(raw_r0, 0.0f, max_row_f));
  const std::size_t r1 = static_cast<std::size_t>(std::clamp(raw_r1, 0.0f, max_row_f));

  for (std::size_t r = r0; r <= r1; ++r) {
    for (std::size_t c = c0; c <= c1; ++c) {
      const std::size_t idx = cell_to_brick_[r * cols_ + c];
      if (idx == kInvalidBrickIndex) {
        continue;
      }
      const Brick& brick = bricks_[idx];
      if (!brick.alive) {
        continue;
      }
      if (brick.max_x() >= qmin_x && brick.min_x() <= qmax_x && brick.max_y() >= qmin_y &&
          brick.min_y() <= qmax_y) {
        out.push_back(idx);
      }
    }
  }

  return out;
}

std::size_t BrickGrid::brick_index_at_cell(std::size_t row, std::size_t col) const noexcept {
  if (row >= rows_ || col >= cols_) {
    return kInvalidBrickIndex;
  }
  return cell_to_brick_[row * cols_ + col];
}

const Brick* BrickGrid::brick_at_cell(std::size_t row, std::size_t col) const noexcept {
  const std::size_t idx = brick_index_at_cell(row, col);
  if (idx == kInvalidBrickIndex) {
    return nullptr;
  }
  return &bricks_[idx];
}

const std::vector<LevelDefinition>& starter_campaign() {
  static const std::vector<LevelDefinition> kCampaign = {
      LevelDefinition{
          "Neon Gateway",
          make_synthwave_palette(),
          420.0f,
          {
              "NNNNNBNNNNN",
              "NNNN...NNNN",
              "NNN.NBN.NNN",
              "NN..NNN..NN",
              "NNNN...NNNN",
          },
      },
      LevelDefinition{
          "Twin Fortress",
          make_emerald_fortress_palette(),
          445.0f,
          {
              "AABA...ABAA",
              "ANNN...NNNA",
              "ANBN...NBNA",
              "ANNN.N.NNNA",
              "AAAA.N.AAAA",
              "NNNN...NNNN",
          },
      },
      LevelDefinition{
          "Steel Corridor",
          make_steel_corridor_palette(),
          470.0f,
          {
              ".HBHHHHHBH.",
              ".ANNNNNNNA.",
              ".SS..A..SS.",
              "NN...N...NN",
              ".A.SS.SS.A.",
              ".NNNNBNNNN.",
              "..AA...AA..",
          },
      },
      LevelDefinition{
          "Blast Core",
          make_blast_core_palette(),
          495.0f,
          {
              "..NHHBHHN..",
              ".NAENNNENA.",
              "S.NNAAANN.S",
              ".NEAEBEAEN.",
              "S.NNAAANN.S",
              ".NAENNNENA.",
              "..NNNNNNN..",
          },
      },
      LevelDefinition{
          "Citadel Finale",
          make_citadel_finale_palette(),
          520.0f,
          {
              "H.H.HHBHH.H.H",
              "AAA.AEHEA.AAA",
              "NEN.HAAAH.NEN",
              "SS..ANBNA..SS",
              ".A.ENAAANE.A.",
              ".N.S.NNN.S.N.",
              "NN.AA.B.AA.NN",
              "..NNNN.NNNN..",
          },
      },
  };
  return kCampaign;
}

std::size_t starter_campaign_count() noexcept {
  return starter_campaign().size();
}

}  // namespace breakout::game

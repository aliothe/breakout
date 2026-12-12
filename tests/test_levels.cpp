#include "game/levels.hpp"
#include "test_framework.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {

using breakout::engine::Color;
using breakout::game::Brick;
using breakout::game::BrickGrid;
using breakout::game::BrickHitResult;
using breakout::game::BrickKind;
using breakout::game::LevelDefinition;
using breakout::game::LevelParseResult;

float luminance(const Color& c) {
  return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
}

bool contains_index(const std::vector<std::size_t>& list, std::size_t target) {
  return std::find(list.begin(), list.end(), target) != list.end();
}

bool has_no_duplicates(std::vector<std::size_t> list) {
  std::sort(list.begin(), list.end());
  return std::adjacent_find(list.begin(), list.end()) == list.end();
}

}  // namespace

TEST_CASE(levels_parse_valid_grid_and_aliases) {
  LevelDefinition def{};
  def.name = "Token Showcase";
  def.base_ball_speed = 450.0f;
  def.rows = {
      "N A H S",
      "1.2.3.E",
      "B..... ",
  };

  const LevelParseResult parsed = breakout::game::parse_level_definition(def);
  EXPECT_TRUE(parsed.ok);
  EXPECT_TRUE(parsed.error.empty());
  EXPECT_EQ(parsed.level.name, std::string("Token Showcase"));
  EXPECT_NEAR(parsed.level.base_ball_speed, 450.0f, 1e-6f);
  EXPECT_EQ(parsed.level.rows, std::size_t{3});
  EXPECT_EQ(parsed.level.cols, std::size_t{7});
  EXPECT_EQ(parsed.level.cells.size(), std::size_t{9});

  BrickGrid grid;
  EXPECT_TRUE(grid.load(def));
  EXPECT_EQ(grid.brick_count(), std::size_t{9});
  EXPECT_EQ(grid.remaining_breakable_count(), std::size_t{8});
  EXPECT_TRUE(!grid.is_cleared());

  const Brick* b_n = grid.brick_at_cell(0, 0);
  const Brick* b_a = grid.brick_at_cell(0, 2);
  const Brick* b_h = grid.brick_at_cell(0, 4);
  const Brick* b_s = grid.brick_at_cell(0, 6);
  const Brick* b_1 = grid.brick_at_cell(1, 0);
  const Brick* b_2 = grid.brick_at_cell(1, 2);
  const Brick* b_3 = grid.brick_at_cell(1, 4);
  const Brick* b_e = grid.brick_at_cell(1, 6);
  const Brick* b_b = grid.brick_at_cell(2, 0);
  const Brick* b_empty = grid.brick_at_cell(2, 1);

  EXPECT_TRUE(b_n != nullptr && b_n->kind == BrickKind::Normal && b_n->hp == 1 && b_n->max_hp == 1);
  EXPECT_TRUE(b_a != nullptr && b_a->kind == BrickKind::Armored && b_a->hp == 2 &&
              b_a->max_hp == 2);
  EXPECT_TRUE(b_h != nullptr && b_h->kind == BrickKind::Heavy && b_h->hp == 3 && b_h->max_hp == 3);
  EXPECT_TRUE(b_s != nullptr && b_s->kind == BrickKind::Steel && !b_s->is_breakable());
  EXPECT_TRUE(b_1 != nullptr && b_1->kind == BrickKind::Normal);
  EXPECT_TRUE(b_2 != nullptr && b_2->kind == BrickKind::Armored);
  EXPECT_TRUE(b_3 != nullptr && b_3->kind == BrickKind::Heavy);
  EXPECT_TRUE(b_e != nullptr && b_e->kind == BrickKind::Explosive && b_e->hp == 1);
  EXPECT_TRUE(b_b != nullptr && b_b->kind == BrickKind::Bonus && b_b->hp == 1);
  EXPECT_TRUE(b_empty == nullptr);
}

TEST_CASE(levels_parse_rejects_invalid_grids) {
  // Empty rows
  {
    LevelDefinition def{};
    def.name = "Empty";
    const LevelParseResult res = breakout::game::parse_level_definition(def);
    EXPECT_TRUE(!res.ok);
    EXPECT_TRUE(!res.error.empty());
  }

  // Empty row string
  {
    LevelDefinition def{};
    def.rows = {""};
    const LevelParseResult res = breakout::game::parse_level_definition(def);
    EXPECT_TRUE(!res.ok);
  }

  // Jagged row widths
  {
    LevelDefinition def{};
    def.rows = {"NNN", "NN"};
    const LevelParseResult res = breakout::game::parse_level_definition(def);
    EXPECT_TRUE(!res.ok);
  }

  // Unknown token
  {
    LevelDefinition def{};
    def.rows = {"NN?NN"};
    const LevelParseResult res = breakout::game::parse_level_definition(def);
    EXPECT_TRUE(!res.ok);
  }

  // All-empty grid (no bricks)
  {
    LevelDefinition def{};
    def.rows = {"....", "    "};
    const LevelParseResult res = breakout::game::parse_level_definition(def);
    EXPECT_TRUE(!res.ok);
  }

  // Non-positive or NaN ball speed
  {
    LevelDefinition def{};
    def.base_ball_speed = 0.0f;
    def.rows = {"NNN"};
    EXPECT_TRUE(!breakout::game::parse_level_definition(def).ok);

    def.base_ball_speed = -120.0f;
    EXPECT_TRUE(!breakout::game::parse_level_definition(def).ok);

    def.base_ball_speed = std::numeric_limits<float>::quiet_NaN();
    EXPECT_TRUE(!breakout::game::parse_level_definition(def).ok);
  }

  // Exceeds max dimensions
  {
    LevelDefinition def{};
    def.rows = {std::string(breakout::game::kMaxGridCols + 1, 'N')};
    EXPECT_TRUE(!breakout::game::parse_level_definition(def).ok);

    def.rows.assign(breakout::game::kMaxGridRows + 1, "NNN");
    EXPECT_TRUE(!breakout::game::parse_level_definition(def).ok);
  }

  // Failed load reports error and does not leave a cleared valid level corrupted
  {
    BrickGrid grid;
    LevelDefinition valid{};
    valid.name = "Valid";
    valid.rows = {"NNN"};
    EXPECT_TRUE(grid.load(valid));
    EXPECT_EQ(grid.brick_count(), std::size_t{3});

    LevelDefinition broken{};
    broken.name = "Broken";
    broken.rows = {"N", "NN"};
    EXPECT_TRUE(!grid.load(broken));
    EXPECT_TRUE(!grid.last_error().empty());
    EXPECT_EQ(grid.brick_count(), std::size_t{3});
    EXPECT_EQ(grid.level_name(), std::string("Valid"));
  }
}

TEST_CASE(levels_durability_tiers_and_color_shading) {
  LevelDefinition def{};
  def.name = "Durability Test";
  def.rows = {"NAHB"};

  BrickGrid grid;
  EXPECT_TRUE(grid.load(def));
  EXPECT_EQ(grid.remaining_breakable_count(), std::size_t{4});

  const std::size_t idx_n = grid.brick_index_at_cell(0, 0);
  const std::size_t idx_a = grid.brick_index_at_cell(0, 1);
  const std::size_t idx_h = grid.brick_index_at_cell(0, 2);
  const std::size_t idx_b = grid.brick_index_at_cell(0, 3);

  // Normal (1 HP): destroyed in 1 hit
  {
    const BrickHitResult r = grid.apply_hit(idx_n);
    EXPECT_EQ(r.hit_brick_indices.size(), std::size_t{1});
    EXPECT_EQ(r.destroyed_brick_indices.size(), std::size_t{1});
    EXPECT_EQ(r.destroyed_brick_indices[0], idx_n);
    EXPECT_EQ(r.points_earned, breakout::game::default_score_for_kind(BrickKind::Normal));
    EXPECT_TRUE(!r.steel_clank);
    EXPECT_TRUE(!r.bonus_triggered);
    EXPECT_TRUE(!grid.bricks()[idx_n].alive);
    EXPECT_EQ(grid.remaining_breakable_count(), std::size_t{3});

    // Hitting an already destroyed brick is a no-op
    const BrickHitResult r_dead = grid.apply_hit(idx_n);
    EXPECT_TRUE(r_dead.hit_brick_indices.empty());
    EXPECT_TRUE(r_dead.destroyed_brick_indices.empty());
    EXPECT_EQ(r_dead.points_earned, 0);
  }

  // Armored (2 HP): hit 1 chips it, hit 2 destroys it
  {
    const Color full_col = breakout::game::effective_color(grid.bricks()[idx_a]);

    const BrickHitResult r1 = grid.apply_hit(idx_a);
    EXPECT_EQ(r1.hit_brick_indices.size(), std::size_t{1});
    EXPECT_TRUE(r1.destroyed_brick_indices.empty());
    EXPECT_EQ(r1.points_earned, breakout::game::kChipHitPoints);
    EXPECT_TRUE(grid.bricks()[idx_a].alive);
    EXPECT_EQ(grid.bricks()[idx_a].hp, 1);
    EXPECT_NEAR(grid.bricks()[idx_a].hit_flash_timer,
                breakout::game::kHitFlashDurationSeconds,
                1e-5f);

    // Recent hit flashes white (brighter than base color)
    const Color flashed_col = breakout::game::effective_color(grid.bricks()[idx_a]);
    EXPECT_TRUE(luminance(flashed_col) > luminance(full_col));

    // After flash decays, damaged brick is dimmer than undamaged color
    grid.update_timers(1.0f);
    const Color damaged_col = breakout::game::effective_color(grid.bricks()[idx_a]);
    EXPECT_TRUE(luminance(damaged_col) < luminance(full_col));

    const BrickHitResult r2 = grid.apply_hit(idx_a);
    EXPECT_EQ(r2.destroyed_brick_indices.size(), std::size_t{1});
    EXPECT_EQ(r2.destroyed_brick_indices[0], idx_a);
    EXPECT_EQ(r2.points_earned, breakout::game::default_score_for_kind(BrickKind::Armored));
    EXPECT_TRUE(!grid.bricks()[idx_a].alive);
    EXPECT_EQ(grid.remaining_breakable_count(), std::size_t{2});
  }

  // Heavy (3 HP): 3 -> 2 -> 1 -> 0 with progressive darkening
  {
    const Color col_3 = breakout::game::effective_color(grid.bricks()[idx_h]);

    const BrickHitResult h1 = grid.apply_hit(idx_h);
    EXPECT_TRUE(h1.destroyed_brick_indices.empty());
    EXPECT_EQ(grid.bricks()[idx_h].hp, 2);
    grid.update_timers(1.0f);
    const Color col_2 = breakout::game::effective_color(grid.bricks()[idx_h]);

    const BrickHitResult h2 = grid.apply_hit(idx_h);
    EXPECT_TRUE(h2.destroyed_brick_indices.empty());
    EXPECT_EQ(grid.bricks()[idx_h].hp, 1);
    grid.update_timers(1.0f);
    const Color col_1 = breakout::game::effective_color(grid.bricks()[idx_h]);

    EXPECT_TRUE(luminance(col_3) > luminance(col_2));
    EXPECT_TRUE(luminance(col_2) > luminance(col_1));

    const BrickHitResult h3 = grid.apply_hit(idx_h);
    EXPECT_EQ(h3.destroyed_brick_indices.size(), std::size_t{1});
    EXPECT_EQ(h3.points_earned, breakout::game::default_score_for_kind(BrickKind::Heavy));
    EXPECT_TRUE(!grid.bricks()[idx_h].alive);
  }

  // Bonus (1 HP): higher score and sets bonus_triggered
  {
    const BrickHitResult rb = grid.apply_hit(idx_b);
    EXPECT_TRUE(rb.bonus_triggered);
    EXPECT_EQ(rb.bonus_brick_indices.size(), std::size_t{1});
    EXPECT_EQ(rb.bonus_brick_indices[0], idx_b);
    EXPECT_EQ(rb.points_earned, breakout::game::default_score_for_kind(BrickKind::Bonus));
    EXPECT_TRUE(rb.points_earned > breakout::game::default_score_for_kind(BrickKind::Normal));
    EXPECT_TRUE(grid.is_cleared());
  }
}

TEST_CASE(levels_steel_bricks_unbreakable_and_ignored_by_clear) {
  LevelDefinition def{};
  def.name = "Steel Gate";
  def.rows = {
      "SNS",
      "S.S",
  };

  BrickGrid grid;
  EXPECT_TRUE(grid.load(def));
  EXPECT_EQ(grid.brick_count(), std::size_t{5});
  EXPECT_EQ(grid.remaining_breakable_count(), std::size_t{1});
  EXPECT_TRUE(!grid.is_cleared());

  const std::size_t steel_idx = grid.brick_index_at_cell(0, 0);
  const std::size_t normal_idx = grid.brick_index_at_cell(0, 1);

  for (int i = 0; i < 5; ++i) {
    const BrickHitResult r = grid.apply_hit(steel_idx, 3);
    EXPECT_TRUE(r.steel_clank);
    EXPECT_EQ(r.points_earned, 0);
    EXPECT_TRUE(r.destroyed_brick_indices.empty());
    EXPECT_EQ(r.hit_brick_indices.size(), std::size_t{1});
    EXPECT_TRUE(grid.bricks()[steel_idx].alive);
    EXPECT_NEAR(grid.bricks()[steel_idx].hit_flash_timer,
                breakout::game::kHitFlashDurationSeconds,
                1e-5f);
  }

  // Destroying the lone Normal brick clears the level even though 4 Steel bricks remain alive
  const BrickHitResult rn = grid.apply_hit(normal_idx);
  EXPECT_EQ(rn.destroyed_brick_indices.size(), std::size_t{1});
  EXPECT_EQ(grid.remaining_breakable_count(), std::size_t{0});
  EXPECT_TRUE(grid.is_cleared());
  EXPECT_TRUE(grid.bricks()[steel_idx].alive);

  // Steel-only grid is already cleared on load
  LevelDefinition steel_only{};
  steel_only.name = "Steel Only";
  steel_only.rows = {"SSS"};
  EXPECT_TRUE(grid.load(steel_only));
  EXPECT_EQ(grid.remaining_breakable_count(), std::size_t{0});
  EXPECT_TRUE(grid.is_cleared());
}

TEST_CASE(levels_explosive_chain_reaction_and_no_infinite_loop) {
  // 2x2 cluster of explosives plus surrounding Armored, Bonus, Normal, Steel, and distant Normal
  LevelDefinition def{};
  def.name = "Chain Reactor";
  def.rows = {
      "S A B . N",
      "N E E N .",
      "N E E H .",
      ". N . . .",
  };

  BrickGrid grid;
  EXPECT_TRUE(grid.load(def));

  const std::size_t steel_idx = grid.brick_index_at_cell(0, 0);
  const std::size_t armored_idx = grid.brick_index_at_cell(0, 2);
  const std::size_t bonus_idx = grid.brick_index_at_cell(0, 4);
  const std::size_t far_normal_idx = grid.brick_index_at_cell(0, 8);
  const std::size_t e00 = grid.brick_index_at_cell(1, 2);
  const std::size_t e01 = grid.brick_index_at_cell(1, 4);
  const std::size_t e10 = grid.brick_index_at_cell(2, 2);
  const std::size_t e11 = grid.brick_index_at_cell(2, 4);
  const std::size_t heavy_idx = grid.brick_index_at_cell(2, 6);

  // Wait: spaces in row strings count as empty columns, so let's verify direct adjacent 3x3 grid!
  EXPECT_TRUE(steel_idx != breakout::game::kInvalidBrickIndex);
  EXPECT_TRUE(armored_idx != breakout::game::kInvalidBrickIndex);
  EXPECT_TRUE(bonus_idx != breakout::game::kInvalidBrickIndex);
  EXPECT_TRUE(far_normal_idx != breakout::game::kInvalidBrickIndex);
  EXPECT_TRUE(e00 != breakout::game::kInvalidBrickIndex);
  EXPECT_TRUE(e01 != breakout::game::kInvalidBrickIndex);
  EXPECT_TRUE(e10 != breakout::game::kInvalidBrickIndex);
  EXPECT_TRUE(e11 != breakout::game::kInvalidBrickIndex);
  EXPECT_TRUE(heavy_idx != breakout::game::kInvalidBrickIndex);

  // Now test a tight contiguous grid with direct 3x3 adjacency
  LevelDefinition tight{};
  tight.name = "Tight Chain Reactor";
  tight.rows = {
      "SAB.N",
      "NEEN.",
      "NEEH.",
      ".N...",
  };

  EXPECT_TRUE(grid.load(tight));
  const std::size_t t_steel = grid.brick_index_at_cell(0, 0);
  const std::size_t t_armored = grid.brick_index_at_cell(0, 1);
  const std::size_t t_bonus = grid.brick_index_at_cell(0, 2);
  const std::size_t t_far = grid.brick_index_at_cell(0, 4);
  const std::size_t t_e11 = grid.brick_index_at_cell(1, 1);
  const std::size_t t_e12 = grid.brick_index_at_cell(1, 2);
  const std::size_t t_e21 = grid.brick_index_at_cell(2, 1);
  const std::size_t t_e22 = grid.brick_index_at_cell(2, 2);
  const std::size_t t_heavy = grid.brick_index_at_cell(2, 3);
  const std::size_t t_bottom_n = grid.brick_index_at_cell(3, 1);

  const BrickHitResult res = grid.apply_hit(t_e11);

  // All 4 explosives chain-detonate without infinite recursion or duplicate entries
  EXPECT_TRUE(has_no_duplicates(res.hit_brick_indices));
  EXPECT_TRUE(has_no_duplicates(res.destroyed_brick_indices));

  EXPECT_TRUE(!grid.bricks()[t_e11].alive);
  EXPECT_TRUE(!grid.bricks()[t_e12].alive);
  EXPECT_TRUE(!grid.bricks()[t_e21].alive);
  EXPECT_TRUE(!grid.bricks()[t_e22].alive);

  // Armored at (0,1) is adjacent to both E(1,1) and E(1,2) -> takes 2 blast hits -> destroyed!
  EXPECT_TRUE(!grid.bricks()[t_armored].alive);
  EXPECT_TRUE(contains_index(res.destroyed_brick_indices, t_armored));

  // Bonus at (0,2) is adjacent to E(1,1) and E(1,2) -> destroyed and triggers bonus flag!
  EXPECT_TRUE(!grid.bricks()[t_bonus].alive);
  EXPECT_TRUE(res.bonus_triggered);
  EXPECT_TRUE(contains_index(res.bonus_brick_indices, t_bonus));

  // Heavy (3 HP) at (2,3) is adjacent to E(1,2) and E(2,2) -> takes 2 blast damage -> survives with 1 HP!
  EXPECT_TRUE(grid.bricks()[t_heavy].alive);
  EXPECT_EQ(grid.bricks()[t_heavy].hp, 1);
  EXPECT_TRUE(contains_index(res.hit_brick_indices, t_heavy));
  EXPECT_TRUE(!contains_index(res.destroyed_brick_indices, t_heavy));

  // Bottom normal at (3,1) is adjacent to E(2,1) and E(2,2) -> destroyed!
  EXPECT_TRUE(!grid.bricks()[t_bottom_n].alive);

  // Steel at (0,0) survives blast completely intact
  EXPECT_TRUE(grid.bricks()[t_steel].alive);
  EXPECT_TRUE(!res.steel_clank);

  // Far normal at (0,4) is outside 3x3 blast radius -> untouched
  EXPECT_TRUE(grid.bricks()[t_far].alive);
  EXPECT_TRUE(!contains_index(res.hit_brick_indices, t_far));

  // Remaining breakable bricks: only t_heavy (1 HP) and t_far (1 HP)
  EXPECT_EQ(grid.remaining_breakable_count(), std::size_t{2});
  EXPECT_TRUE(res.points_earned > 0);
}

TEST_CASE(levels_spatial_query_accuracy) {
  LevelDefinition def{};
  def.name = "Spatial Grid";
  def.rows = {
      "NNNNN",
      "N.N.N",
      "NNNNN",
  };

  BrickGrid grid;
  EXPECT_TRUE(grid.load(def));

  // Destroy one brick and ensure spatial query skips dead bricks
  const std::size_t center_idx = grid.brick_index_at_cell(1, 2);
  EXPECT_TRUE(center_idx != breakout::game::kInvalidBrickIndex);
  const Brick center_copy = grid.bricks()[center_idx];
  const BrickHitResult hit = grid.apply_hit(center_idx);
  EXPECT_EQ(hit.destroyed_brick_indices.size(), std::size_t{1});

  // Querying the destroyed brick's exact interior returns empty
  {
    const auto dead_q = grid.query_candidates(
        center_copy.center.x - 1.0f,
        center_copy.center.y - 1.0f,
        center_copy.center.x + 1.0f,
        center_copy.center.y + 1.0f);
    EXPECT_TRUE(dead_q.empty());
  }

  // Single alive brick interior query returns exactly that brick
  {
    const std::size_t top_left = grid.brick_index_at_cell(0, 0);
    const Brick& b = grid.bricks()[top_left];
    const auto single_q = grid.query_candidates(
        b.center.x - 2.0f, b.center.y - 2.0f, b.center.x + 2.0f, b.center.y + 2.0f);
    EXPECT_EQ(single_q.size(), std::size_t{1});
    EXPECT_EQ(single_q[0], top_left);
  }

  // Compare spatial query against exact brute-force AABB overlap across multiple query boxes
  struct QueryBox {
    float min_x;
    float min_y;
    float max_x;
    float max_y;
  };
  const std::array<QueryBox, 5> boxes{{
      {0.0f, 0.0f, 800.0f, 600.0f},     // Full arena
      {100.0f, 60.0f, 420.0f, 150.0f},  // Partial overlap
      {380.0f, 120.0f, 200.0f, 70.0f},  // Reversed min/max coordinates
      {0.0f, 500.0f, 800.0f, 590.0f},   // Below grid (empty)
      {790.0f, 0.0f, 850.0f, 600.0f},   // Right of grid (empty)
  }};

  for (const QueryBox& box : boxes) {
    const float qmin_x = std::min(box.min_x, box.max_x);
    const float qmax_x = std::max(box.min_x, box.max_x);
    const float qmin_y = std::min(box.min_y, box.max_y);
    const float qmax_y = std::max(box.min_y, box.max_y);

    std::vector<std::size_t> expected;
    for (std::size_t i = 0; i < grid.bricks().size(); ++i) {
      const Brick& b = grid.bricks()[i];
      if (!b.alive) {
        continue;
      }
      if (b.max_x() >= qmin_x && b.min_x() <= qmax_x && b.max_y() >= qmin_y &&
          b.min_y() <= qmax_y) {
        expected.push_back(i);
      }
    }

    std::vector<std::size_t> actual =
        grid.query_candidates(box.min_x, box.min_y, box.max_x, box.max_y);
    std::sort(expected.begin(), expected.end());
    std::sort(actual.begin(), actual.end());

    EXPECT_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i) {
      EXPECT_EQ(actual[i], expected[i]);
    }
  }

  // NaN query is safely ignored
  {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    EXPECT_TRUE(grid.query_candidates(nan, 0.0f, 100.0f, 100.0f).empty());
  }
}

TEST_CASE(levels_hit_flash_timer_decay) {
  LevelDefinition def{};
  def.name = "Flash Decay";
  def.rows = {"A"};

  BrickGrid grid;
  EXPECT_TRUE(grid.load(def));

  const std::size_t idx = grid.brick_index_at_cell(0, 0);
  const BrickHitResult res = grid.apply_hit(idx);
  EXPECT_EQ(res.hit_brick_indices.size(), std::size_t{1});
  EXPECT_NEAR(grid.bricks()[idx].hit_flash_timer,
              breakout::game::kHitFlashDurationSeconds,
              1e-6f);

  // Non-positive or NaN dt does not alter timer
  grid.update_timers(0.0f);
  grid.update_timers(-0.5f);
  grid.update_timers(std::numeric_limits<float>::quiet_NaN());
  EXPECT_NEAR(grid.bricks()[idx].hit_flash_timer,
              breakout::game::kHitFlashDurationSeconds,
              1e-6f);

  // Partial decay
  const float half = breakout::game::kHitFlashDurationSeconds * 0.5f;
  grid.update_timers(half);
  EXPECT_NEAR(grid.bricks()[idx].hit_flash_timer, half, 1e-5f);

  // Decay past zero clamps cleanly to 0.0f
  grid.update_timers(1.0f);
  EXPECT_NEAR(grid.bricks()[idx].hit_flash_timer, 0.0f, 1e-6f);
}

TEST_CASE(levels_starter_campaign_integrity_and_bounds) {
  const auto& campaign = breakout::game::starter_campaign();
  EXPECT_TRUE(campaign.size() >= 5);
  EXPECT_EQ(breakout::game::starter_campaign_count(), campaign.size());

  std::array<bool, 6> campaign_seen_kinds{};
  float prev_speed = 0.0f;

  for (std::size_t level_idx = 0; level_idx < campaign.size(); ++level_idx) {
    const LevelDefinition& def = campaign[level_idx];
    EXPECT_TRUE(!def.name.empty());
    EXPECT_TRUE(def.base_ball_speed >= prev_speed);
    prev_speed = def.base_ball_speed;

    BrickGrid grid;
    EXPECT_TRUE(grid.load(def));
    EXPECT_TRUE(grid.brick_count() > 0);
    EXPECT_TRUE(grid.remaining_breakable_count() > 0);
    EXPECT_TRUE(!grid.is_cleared());

    std::array<bool, 6> level_seen_kinds{};
    const auto& bricks = grid.bricks();

    for (std::size_t i = 0; i < bricks.size(); ++i) {
      const Brick& b = bricks[i];
      EXPECT_EQ(b.id, i);
      EXPECT_TRUE(b.alive);
      EXPECT_TRUE(b.size.x > 0.0f);
      EXPECT_TRUE(b.size.y > 0.0f);
      EXPECT_TRUE(b.min_x() >= breakout::game::kBrickArenaMinX);
      EXPECT_TRUE(b.max_x() <= breakout::game::kBrickArenaMaxX);
      EXPECT_TRUE(b.min_y() >= breakout::game::kBrickArenaMinY);
      EXPECT_TRUE(b.max_y() <= breakout::game::kBrickArenaMaxY);

      const std::size_t kind_idx = static_cast<std::size_t>(b.kind);
      EXPECT_TRUE(kind_idx < campaign_seen_kinds.size());
      campaign_seen_kinds[kind_idx] = true;
      level_seen_kinds[kind_idx] = true;

      // Verify no overlap with other bricks
      for (std::size_t j = i + 1; j < bricks.size(); ++j) {
        const Brick& o = bricks[j];
        const bool separated =
            (b.max_x() <= o.min_x()) || (o.max_x() <= b.min_x()) ||
            (b.max_y() <= o.min_y()) || (o.max_y() <= b.min_y());
        EXPECT_TRUE(separated);
      }
    }

    // Final level (Citadel Finale) combines all 6 brick types
    if (level_idx == 4) {
      for (bool seen : level_seen_kinds) {
        EXPECT_TRUE(seen);
      }
    }
  }

  for (bool seen : campaign_seen_kinds) {
    EXPECT_TRUE(seen);
  }
}

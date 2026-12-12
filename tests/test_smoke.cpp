#include "engine/version.hpp"
#include "fx/fx_module.hpp"
#include "game/game_module.hpp"
#include "test_framework.hpp"
#include "ui/ui_module.hpp"

#include <string_view>

TEST_CASE(virtual_playfield_constants) {
  EXPECT_NEAR(breakout::engine::kVirtualWidth, 800.0f, 1e-6f);
  EXPECT_NEAR(breakout::engine::kVirtualHeight, 600.0f, 1e-6f);
  EXPECT_NEAR(breakout::engine::kFixedTimeStepSeconds, 1.0f / 120.0f, 1e-6f);
}

TEST_CASE(engine_and_module_layout_present) {
  EXPECT_TRUE(!breakout::engine::engine_name().empty());
  EXPECT_EQ(std::string_view(breakout::game::ModuleInfo::kName), std::string_view("game"));
  EXPECT_EQ(std::string_view(breakout::fx::ModuleInfo::kName), std::string_view("fx"));
  EXPECT_EQ(std::string_view(breakout::ui::ModuleInfo::kName), std::string_view("ui"));
}

#include "engine/game_loop.hpp"
#include "engine/input.hpp"
#include "test_framework.hpp"

#include <limits>

namespace {

using breakout::engine::FixedTimestepLoop;
using breakout::engine::InputState;

TEST_CASE(fixed_timestep_executes_exact_steps_at_60hz_frame_rate) {
  FixedTimestepLoop loop(1.0 / 120.0, 0.1, 12);
  int steps = 0;
  float total_sim_time = 0.0f;

  // One 60Hz frame (1/60s) should run exactly 2 physics steps at 120Hz.
  const auto res = loop.advance(1.0 / 60.0, [&](float dt) {
    ++steps;
    total_sim_time += dt;
  });

  EXPECT_EQ(res.steps_executed, static_cast<std::uint32_t>(2));
  EXPECT_EQ(steps, 2);
  EXPECT_NEAR(total_sim_time, 2.0f / 120.0f, 1e-5f);
  EXPECT_NEAR(res.alpha, 0.0f, 1e-4f);
}

TEST_CASE(fixed_timestep_preserves_remainder_and_computes_interpolation_alpha) {
  FixedTimestepLoop loop(1.0 / 120.0, 0.1, 12);
  int steps = 0;

  // 1.5 steps -> executes 1 step and leaves alpha = 0.5
  const auto r1 = loop.advance(1.5 / 120.0, [&](float) { ++steps; });
  EXPECT_EQ(r1.steps_executed, static_cast<std::uint32_t>(1));
  EXPECT_NEAR(r1.alpha, 0.5f, 1e-4f);

  // Another 0.5 step -> completes 2nd step and leaves alpha = 0.0
  const auto r2 = loop.advance(0.5 / 120.0, [&](float) { ++steps; });
  EXPECT_EQ(r2.steps_executed, static_cast<std::uint32_t>(1));
  EXPECT_NEAR(r2.alpha, 0.0f, 1e-4f);
  EXPECT_EQ(steps, 2);
}

TEST_CASE(fixed_timestep_clamps_large_dt_and_ignores_invalid_dt) {
  FixedTimestepLoop loop(1.0 / 120.0, 0.05, 6);
  int steps = 0;

  // Negative, zero, and NaN deltas do nothing.
  EXPECT_EQ(loop.advance(-0.2, [&](float) { ++steps; }).steps_executed,
            static_cast<std::uint32_t>(0));
  EXPECT_EQ(loop.advance(0.0, [&](float) { ++steps; }).steps_executed,
            static_cast<std::uint32_t>(0));
  EXPECT_EQ(loop.advance(std::numeric_limits<double>::quiet_NaN(), [&](float) { ++steps; })
                .steps_executed,
            static_cast<std::uint32_t>(0));

  // Huge 5-second tab-switch hitch gets clamped to 0.05s (6 steps at 120Hz).
  const auto spike = loop.advance(5.0, [&](float) { ++steps; });
  EXPECT_NEAR(spike.clamped_dt, 0.05, 1e-6);
  EXPECT_EQ(spike.steps_executed, static_cast<std::uint32_t>(6));
  EXPECT_EQ(steps, 6);
}

TEST_CASE(fixed_timestep_timestamp_baseline_and_reset) {
  FixedTimestepLoop loop(1.0 / 120.0, 0.1, 12);
  int steps = 0;

  // First timestamp initializes baseline without stepping.
  const auto first = loop.tick_from_timestamp(10.0, [&](float) { ++steps; });
  EXPECT_EQ(first.steps_executed, static_cast<std::uint32_t>(0));

  // 1/60s later -> 2 steps.
  const auto second = loop.tick_from_timestamp(10.0 + 1.0 / 60.0, [&](float) { ++steps; });
  EXPECT_EQ(second.steps_executed, static_cast<std::uint32_t>(2));

  // After reset, next timestamp establishes a new baseline.
  loop.reset();
  const auto after_reset = loop.tick_from_timestamp(50.0, [&](float) { ++steps; });
  EXPECT_EQ(after_reset.steps_executed, static_cast<std::uint32_t>(0));
  EXPECT_EQ(steps, 2);
}

TEST_CASE(input_state_keyboard_axes_and_edge_triggers) {
  InputState input;

  EXPECT_TRUE(input.on_key_event("ArrowLeft", true));
  EXPECT_NEAR(input.peek_snapshot().move_axis, -1.0f, 1e-6f);

  // Holding both Left and Right cancels axis to 0.
  EXPECT_TRUE(input.on_key_event("KeyD", true));
  EXPECT_NEAR(input.peek_snapshot().move_axis, 0.0f, 1e-6f);

  EXPECT_TRUE(input.on_key_event("ArrowLeft", false));
  EXPECT_NEAR(input.peek_snapshot().move_axis, 1.0f, 1e-6f);

  // Edge-triggered actions ignore key repeat and clear on consume.
  EXPECT_TRUE(input.on_key_event("Space", true, true));
  EXPECT_TRUE(!input.peek_snapshot().launch_pressed);

  EXPECT_TRUE(input.on_key_event("Space", true, false));
  EXPECT_TRUE(input.on_key_event("Escape", true, false));
  EXPECT_TRUE(!input.on_key_event("KeyZ", true, false));

  const auto frame1 = input.consume_frame_snapshot();
  EXPECT_TRUE(frame1.launch_pressed);
  EXPECT_TRUE(frame1.pause_pressed);

  const auto frame2 = input.consume_frame_snapshot();
  EXPECT_TRUE(!frame2.launch_pressed);
  EXPECT_TRUE(!frame2.pause_pressed);
}

TEST_CASE(input_state_pointer_mapping_clamping_and_keyboard_handoff) {
  InputState input;

  // Pillarboxed 1600x600 canvas -> active 4:3 region is x in [400, 1200]
  input.on_pointer_move(800.0f, 300.0f, 1600.0f, 600.0f, 800.0f, 600.0f);
  auto snap = input.peek_snapshot();
  EXPECT_TRUE(snap.pointer_active);
  EXPECT_NEAR(snap.pointer_virtual.x, 400.0f, 1e-4f);
  EXPECT_NEAR(snap.pointer_virtual.y, 300.0f, 1e-4f);

  // Pointer outside active letterbox clamps cleanly to [0, 800] x [0, 600].
  input.on_pointer_down(100.0f, 900.0f, 1600.0f, 600.0f, 800.0f, 600.0f);
  snap = input.consume_frame_snapshot();
  EXPECT_TRUE(snap.launch_pressed);
  EXPECT_NEAR(snap.pointer_virtual.x, 0.0f, 1e-4f);
  EXPECT_NEAR(snap.pointer_virtual.y, 600.0f, 1e-4f);

  // Pressing a keyboard movement key hands control back to keyboard.
  input.on_key_event("KeyA", true);
  EXPECT_TRUE(!input.peek_snapshot().pointer_active);
  EXPECT_NEAR(input.peek_snapshot().move_axis, -1.0f, 1e-6f);

  // Window blur releases held keys so paddle never gets stuck.
  input.on_focus_lost();
  EXPECT_NEAR(input.peek_snapshot().move_axis, 0.0f, 1e-6f);
}

TEST_CASE(input_state_mute_and_bloom_shortcuts_edge_trigger_and_clear) {
  InputState input;

  // Repeat keydowns are ignored for toggle shortcuts.
  EXPECT_TRUE(input.on_key_event("KeyM", true, true));
  EXPECT_TRUE(input.on_key_event("KeyB", true, true));
  EXPECT_TRUE(!input.peek_snapshot().mute_pressed);
  EXPECT_TRUE(!input.peek_snapshot().bloom_pressed);

  // Fresh keydowns set edge-triggered flags.
  EXPECT_TRUE(input.on_key_event("KeyM", true, false));
  EXPECT_TRUE(input.on_key_event("KeyB", true, false));
  const auto frame1 = input.consume_frame_snapshot();
  EXPECT_TRUE(frame1.mute_pressed);
  EXPECT_TRUE(frame1.bloom_pressed);

  // Consumed cleanly on next frame; keyup does not re-trigger.
  EXPECT_TRUE(input.on_key_event("KeyM", false, false));
  EXPECT_TRUE(input.on_key_event("KeyB", false, false));
  const auto frame2 = input.consume_frame_snapshot();
  EXPECT_TRUE(!frame2.mute_pressed);
  EXPECT_TRUE(!frame2.bloom_pressed);
}

}  // namespace

#include "engine/math.hpp"
#include "engine/render_types.hpp"
#include "test_framework.hpp"

namespace {

using breakout::engine::Color;
using breakout::engine::ShapeBatch;
using breakout::engine::ShapeInstance;
using breakout::engine::ShapeKind;
using breakout::engine::Vec2;
using breakout::engine::compute_letterbox_viewport;
using breakout::engine::make_orthographic;
using breakout::engine::screen_to_virtual;
using breakout::engine::transform_point_2d;

TEST_CASE(orthographic_projection_maps_virtual_space_to_ndc) {
  const auto proj = make_orthographic(0.0f, 800.0f, 600.0f, 0.0f);

  const Vec2 top_left = transform_point_2d(proj, Vec2{0.0f, 0.0f});
  EXPECT_NEAR(top_left.x, -1.0f, 1e-5f);
  EXPECT_NEAR(top_left.y, 1.0f, 1e-5f);

  const Vec2 bottom_right = transform_point_2d(proj, Vec2{800.0f, 600.0f});
  EXPECT_NEAR(bottom_right.x, 1.0f, 1e-5f);
  EXPECT_NEAR(bottom_right.y, -1.0f, 1e-5f);

  const Vec2 center = transform_point_2d(proj, Vec2{400.0f, 300.0f});
  EXPECT_NEAR(center.x, 0.0f, 1e-5f);
  EXPECT_NEAR(center.y, 0.0f, 1e-5f);
}

TEST_CASE(letterbox_viewport_widescreen_pillarbox) {
  // 1920x1080 is wider than 4:3 -> height-limited (scale = 1.8), 1440x1080 centered at x=240
  const auto vp = compute_letterbox_viewport(1920, 1080, 800.0f, 600.0f);
  EXPECT_EQ(vp.x, 240);
  EXPECT_EQ(vp.y, 0);
  EXPECT_EQ(vp.width, 1440);
  EXPECT_EQ(vp.height, 1080);
  EXPECT_NEAR(vp.scale, 1.8f, 1e-5f);
}

TEST_CASE(letterbox_viewport_portrait_letterbox) {
  // 800x1200 is taller than 4:3 -> width-limited (scale = 1.0), 800x600 centered at y=300
  const auto vp = compute_letterbox_viewport(800, 1200, 800.0f, 600.0f);
  EXPECT_EQ(vp.x, 0);
  EXPECT_EQ(vp.y, 300);
  EXPECT_EQ(vp.width, 800);
  EXPECT_EQ(vp.height, 600);
  EXPECT_NEAR(vp.scale, 1.0f, 1e-5f);
}

TEST_CASE(letterbox_viewport_handles_zero_framebuffer) {
  const auto vp = compute_letterbox_viewport(0, 0, 800.0f, 600.0f);
  EXPECT_EQ(vp.x, 0);
  EXPECT_EQ(vp.y, 0);
  EXPECT_EQ(vp.width, 1);
  EXPECT_EQ(vp.height, 1);
}

TEST_CASE(screen_to_virtual_inverts_pillarbox_and_letterbox) {
  // Pillarboxed 1600x600 canvas -> active 4:3 region is x in [400, 1200], y in [0, 600]
  const Vec2 left_edge = screen_to_virtual(400.0f, 0.0f, 1600.0f, 600.0f, 800.0f, 600.0f);
  EXPECT_NEAR(left_edge.x, 0.0f, 1e-4f);
  EXPECT_NEAR(left_edge.y, 0.0f, 1e-4f);

  const Vec2 center = screen_to_virtual(800.0f, 300.0f, 1600.0f, 600.0f, 800.0f, 600.0f);
  EXPECT_NEAR(center.x, 400.0f, 1e-4f);
  EXPECT_NEAR(center.y, 300.0f, 1e-4f);

  // Letterboxed 800x1000 canvas -> active 4:3 region is x in [0, 800], y in [200, 800]
  const Vec2 bottom_right = screen_to_virtual(800.0f, 800.0f, 800.0f, 1000.0f, 800.0f, 600.0f);
  EXPECT_NEAR(bottom_right.x, 800.0f, 1e-4f);
  EXPECT_NEAR(bottom_right.y, 600.0f, 1e-4f);
}

TEST_CASE(shape_batch_packs_rounded_rect_and_circle_instances) {
  ShapeBatch batch(8);
  EXPECT_TRUE(batch.empty());

  // Corner radius > half-min-dimension should clamp cleanly.
  batch.push_rounded_rect(Vec2{120.0f, 80.0f},
                          Vec2{64.0f, 20.0f},
                          Color{0.1f, 0.8f, 1.0f, 0.9f},
                          50.0f,
                          0.75f,
                          0.25f);
  batch.push_circle(Vec2{400.0f, 300.0f}, 9.0f, Color{1.0f, 0.9f, 0.4f, 1.0f}, 1.2f);

  // Degenerate zero-size shapes should be ignored.
  batch.push_rounded_rect(Vec2{0.0f, 0.0f}, Vec2{0.0f, 10.0f}, Color{});
  batch.push_circle(Vec2{0.0f, 0.0f}, -5.0f, Color{});

  EXPECT_EQ(batch.count(), static_cast<std::size_t>(2));
  EXPECT_EQ(batch.byte_size(), 2 * sizeof(ShapeInstance));

  const ShapeInstance& rect = batch.data()[0];
  EXPECT_NEAR(rect.x, 120.0f, 1e-6f);
  EXPECT_NEAR(rect.y, 80.0f, 1e-6f);
  EXPECT_NEAR(rect.width, 64.0f, 1e-6f);
  EXPECT_NEAR(rect.height, 20.0f, 1e-6f);
  EXPECT_NEAR(rect.corner_radius, 10.0f, 1e-6f);
  EXPECT_NEAR(rect.glow, 0.75f, 1e-6f);
  EXPECT_NEAR(rect.rotation, 0.25f, 1e-6f);
  EXPECT_NEAR(rect.kind, static_cast<float>(ShapeKind::RoundedRect), 1e-6f);

  const ShapeInstance& circle = batch.data()[1];
  EXPECT_NEAR(circle.x, 400.0f, 1e-6f);
  EXPECT_NEAR(circle.y, 300.0f, 1e-6f);
  EXPECT_NEAR(circle.width, 18.0f, 1e-6f);
  EXPECT_NEAR(circle.height, 18.0f, 1e-6f);
  EXPECT_NEAR(circle.corner_radius, 9.0f, 1e-6f);
  EXPECT_NEAR(circle.glow, 1.2f, 1e-6f);
  EXPECT_NEAR(circle.kind, static_cast<float>(ShapeKind::Circle), 1e-6f);

  batch.clear();
  EXPECT_TRUE(batch.empty());
  EXPECT_EQ(batch.count(), static_cast<std::size_t>(0));
}

}  // namespace

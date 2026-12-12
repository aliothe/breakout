#include "engine/render_types.hpp"
#include "fx/camera_fx.hpp"
#include "fx/particles.hpp"
#include "test_framework.hpp"

#include <cmath>
#include <cstddef>
#include <limits>

namespace {

using breakout::engine::Color;
using breakout::engine::ShapeBatch;
using breakout::engine::ShapeInstance;
using breakout::engine::Vec2;
using breakout::fx::CameraFx;
using breakout::fx::ParticleSystem;

}  // namespace

TEST_CASE(fx_particles_emitters_update_and_decay_to_zero) {
  ParticleSystem particles(0x12345678u);
  EXPECT_EQ(particles.active_count(), std::size_t{0});

  const Color cyan{0.1f, 0.9f, 1.0f, 1.0f};
  particles.emit_brick_shatter(Vec2{400.0f, 200.0f}, cyan, 16, false);
  EXPECT_EQ(particles.active_count(), std::size_t{16});

  particles.emit_brick_shatter(Vec2{300.0f, 180.0f}, Color{1.0f, 0.3f, 0.1f, 1.0f}, 16, true);
  EXPECT_EQ(particles.active_count(), std::size_t{40});  // 16 + 24

  particles.emit_paddle_sparks(Vec2{400.0f, 550.0f}, cyan, 10);
  EXPECT_EQ(particles.active_count(), std::size_t{50});

  particles.emit_ball_ember(Vec2{400.0f, 300.0f}, Vec2{200.0f, -350.0f}, Color{1.0f, 1.0f, 1.0f, 1.0f});
  EXPECT_EQ(particles.active_count(), std::size_t{51});

  particles.emit_powerup_pickup(Vec2{400.0f, 540.0f}, Color{1.0f, 0.9f, 0.2f, 1.0f}, 14);
  EXPECT_EQ(particles.active_count(), std::size_t{65});

  // Invalid dt values do not corrupt or expire particles
  particles.update(0.0f);
  particles.update(-0.25f);
  particles.update(std::numeric_limits<float>::quiet_NaN());
  EXPECT_EQ(particles.active_count(), std::size_t{65});

  // Advance simulation until all particles expire cleanly
  for (int step = 0; step < 120; ++step) {
    particles.update(1.0f / 60.0f);
  }
  EXPECT_EQ(particles.active_count(), std::size_t{0});

  // Clear resets active particles immediately
  particles.emit_paddle_sparks(Vec2{200.0f, 500.0f}, cyan, 12);
  EXPECT_EQ(particles.active_count(), std::size_t{12});
  particles.clear();
  EXPECT_EQ(particles.active_count(), std::size_t{0});
}

TEST_CASE(fx_particles_pool_saturation_and_recycling) {
  ParticleSystem particles(42u);
  const Color magenta{1.0f, 0.2f, 0.7f, 1.0f};

  // Emit far beyond fixed capacity across several time steps to exercise recycling
  for (int wave = 0; wave < 40; ++wave) {
    particles.emit_brick_shatter(Vec2{200.0f + static_cast<float>(wave) * 5.0f, 220.0f},
                                 magenta,
                                 24,
                                 true);
    EXPECT_TRUE(particles.active_count() <= ParticleSystem::capacity());
    particles.update(1.0f / 120.0f);
  }

  EXPECT_EQ(particles.active_count(), ParticleSystem::capacity());

  // After sufficient time with no further emissions, all recycled particles expire cleanly
  for (int step = 0; step < 120; ++step) {
    particles.update(1.0f / 60.0f);
  }
  EXPECT_EQ(particles.active_count(), std::size_t{0});
}

TEST_CASE(fx_particles_reduced_motion_and_determinism) {
  const Color gold{1.0f, 0.88f, 0.18f, 1.0f};

  // Identical seeds yield identical rendered output
  ParticleSystem a(999u);
  ParticleSystem b(999u);
  a.emit_brick_shatter(Vec2{320.0f, 180.0f}, gold, 16, false);
  b.emit_brick_shatter(Vec2{320.0f, 180.0f}, gold, 16, false);
  a.update(0.05f);
  b.update(0.05f);

  ShapeBatch batch_a(64);
  ShapeBatch batch_b(64);
  a.render(batch_a, 0.5f);
  b.render(batch_b, 0.5f);
  EXPECT_EQ(batch_a.count(), batch_b.count());
  for (std::size_t i = 0; i < batch_a.count(); ++i) {
    EXPECT_NEAR(batch_a.data()[i].x, batch_b.data()[i].x, 1e-6f);
    EXPECT_NEAR(batch_a.data()[i].y, batch_b.data()[i].y, 1e-6f);
    EXPECT_NEAR(batch_a.data()[i].rotation, batch_b.data()[i].rotation, 1e-6f);
  }

  // Reduced motion scales burst counts down and suppresses ball embers
  ParticleSystem normal(77u);
  ParticleSystem reduced(77u);
  reduced.set_reduced_motion(true);
  EXPECT_TRUE(reduced.reduced_motion());

  normal.emit_brick_shatter(Vec2{400.0f, 200.0f}, gold, 16, false);
  reduced.emit_brick_shatter(Vec2{400.0f, 200.0f}, gold, 16, false);
  EXPECT_TRUE(reduced.active_count() > 0);
  EXPECT_TRUE(reduced.active_count() < normal.active_count());

  const std::size_t before_ember = reduced.active_count();
  reduced.emit_ball_ember(Vec2{400.0f, 300.0f}, Vec2{120.0f, -300.0f}, gold);
  EXPECT_EQ(reduced.active_count(), before_ember);
}

TEST_CASE(fx_particles_render_emits_circles_and_rotated_shards) {
  ParticleSystem particles(1337u);
  particles.emit_brick_shatter(Vec2{400.0f, 240.0f}, Color{0.2f, 0.9f, 1.0f, 1.0f}, 20, false);
  particles.emit_powerup_pickup(Vec2{350.0f, 450.0f}, Color{1.0f, 0.85f, 0.2f, 1.0f}, 10);
  particles.update(1.0f / 60.0f);

  ShapeBatch batch(128);
  particles.render(batch, 0.5f);

  EXPECT_EQ(batch.count(), particles.active_count());
  EXPECT_TRUE(batch.count() > 0);

  bool saw_circle = false;
  bool saw_shard = false;
  for (std::size_t i = 0; i < batch.count(); ++i) {
    const ShapeInstance& inst = batch.data()[i];
    EXPECT_TRUE(std::isfinite(inst.x) && std::isfinite(inst.y));
    EXPECT_TRUE(inst.width > 0.0f && inst.height > 0.0f);
    EXPECT_TRUE(inst.a > 0.0f && inst.a <= 1.0f);
    if (inst.kind > 0.5f) {
      saw_circle = true;
    } else {
      saw_shard = true;
    }
  }
  EXPECT_TRUE(saw_circle);
  EXPECT_TRUE(saw_shard);
}

TEST_CASE(fx_camera_trauma_accumulation_clamping_and_decay) {
  CameraFx cam(14.0f, 2.5f);
  EXPECT_NEAR(cam.trauma(), 0.0f, 1e-6f);
  EXPECT_NEAR(cam.current_offset().x, 0.0f, 1e-6f);
  EXPECT_NEAR(cam.current_offset().y, 0.0f, 1e-6f);

  // Invalid trauma inputs are ignored
  cam.trigger_shake(0.0f);
  cam.trigger_shake(-0.5f);
  cam.trigger_shake(std::numeric_limits<float>::quiet_NaN());
  EXPECT_NEAR(cam.trauma(), 0.0f, 1e-6f);

  // Trauma accumulates and clamps at 1.0
  cam.trigger_shake(0.4f);
  EXPECT_NEAR(cam.trauma(), 0.4f, 1e-6f);
  cam.trigger_shake(0.9f);
  EXPECT_NEAR(cam.trauma(), 1.0f, 1e-6f);

  // Active shake produces bounded non-zero offset that scales with trauma^2
  bool saw_nonzero = false;
  for (int i = 0; i < 10; ++i) {
    const Vec2 off = cam.update_shake(1.0f / 60.0f);
    const float max_bound = cam.max_shake_offset_px() * cam.trauma() * cam.trauma() + 1e-4f;
    EXPECT_TRUE(std::fabs(off.x) <= max_bound);
    EXPECT_TRUE(std::fabs(off.y) <= max_bound);
    if (std::fabs(off.x) > 1e-3f || std::fabs(off.y) > 1e-3f) {
      saw_nonzero = true;
    }
  }
  EXPECT_TRUE(saw_nonzero);

  // Decays completely to zero after sufficient time
  const Vec2 settled = cam.update_shake(2.0f);
  EXPECT_NEAR(cam.trauma(), 0.0f, 1e-6f);
  EXPECT_NEAR(settled.x, 0.0f, 1e-6f);
  EXPECT_NEAR(settled.y, 0.0f, 1e-6f);
}

TEST_CASE(fx_camera_hit_stop_countdown) {
  CameraFx cam;
  EXPECT_TRUE(!cam.is_hit_stopped());
  EXPECT_TRUE(!cam.update_hit_stop(0.016f));

  // Ignore invalid hit-stop durations
  cam.trigger_hit_stop(0.0f);
  cam.trigger_hit_stop(-0.1f);
  cam.trigger_hit_stop(std::numeric_limits<float>::quiet_NaN());
  EXPECT_TRUE(!cam.is_hit_stopped());

  // 0.05s hit-stop pauses across steps until elapsed
  cam.trigger_hit_stop(0.05f);
  EXPECT_TRUE(cam.is_hit_stopped());
  EXPECT_NEAR(cam.hit_stop_remaining(), 0.05f, 1e-6f);

  // Shorter trigger does not shorten an active hit-stop
  cam.trigger_hit_stop(0.02f);
  EXPECT_NEAR(cam.hit_stop_remaining(), 0.05f, 1e-6f);

  EXPECT_TRUE(cam.update_hit_stop(0.02f));
  EXPECT_NEAR(cam.hit_stop_remaining(), 0.03f, 1e-5f);

  EXPECT_TRUE(cam.update_hit_stop(0.02f));
  EXPECT_NEAR(cam.hit_stop_remaining(), 0.01f, 1e-5f);

  EXPECT_TRUE(cam.update_hit_stop(0.02f));
  EXPECT_NEAR(cam.hit_stop_remaining(), 0.0f, 1e-6f);
  EXPECT_TRUE(!cam.is_hit_stopped());

  // Next update resumes simulation
  EXPECT_TRUE(!cam.update_hit_stop(0.02f));
}

TEST_CASE(fx_camera_reduced_motion_suppresses_shake_and_hit_stop) {
  CameraFx cam;
  cam.trigger_shake(0.8f);
  cam.trigger_hit_stop(0.05f);
  EXPECT_TRUE(cam.trauma() > 0.0f);
  EXPECT_TRUE(cam.is_hit_stopped());

  // Enabling reduced motion immediately suppresses active shake and hit-stop
  cam.set_reduced_motion(true);
  EXPECT_TRUE(cam.reduced_motion());
  EXPECT_NEAR(cam.trauma(), 0.0f, 1e-6f);
  EXPECT_NEAR(cam.current_offset().x, 0.0f, 1e-6f);
  EXPECT_NEAR(cam.current_offset().y, 0.0f, 1e-6f);
  EXPECT_TRUE(!cam.is_hit_stopped());
  EXPECT_TRUE(!cam.update_hit_stop(0.016f));

  // Subsequent triggers remain suppressed while reduced motion is active
  cam.trigger_shake(1.0f);
  cam.trigger_hit_stop(0.06f);
  const Vec2 off = cam.update_shake(1.0f / 60.0f);
  EXPECT_NEAR(off.x, 0.0f, 1e-6f);
  EXPECT_NEAR(off.y, 0.0f, 1e-6f);
  EXPECT_TRUE(!cam.update_hit_stop(1.0f / 60.0f));

  // Reset leaves reduced_motion preference intact while clearing state
  cam.reset();
  EXPECT_TRUE(cam.reduced_motion());
}

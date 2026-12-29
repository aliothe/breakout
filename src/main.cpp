#include "engine/game_loop.hpp"
#include "engine/input.hpp"
#include "engine/math.hpp"
#include "engine/render_types.hpp"
#include "engine/version.hpp"
#include "game/breakout_session.hpp"
#include "game/storage.hpp"
#include "ui/hud_bridge.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>

#ifdef __EMSCRIPTEN__
#include "engine/sdf_renderer.hpp"
#include "engine/web_input.hpp"
#include "engine/webgl_context.hpp"
#include "fx/bloom_pass.hpp"

#include <emscripten/emscripten.h>

namespace {

using breakout::engine::Color;
using breakout::engine::FixedTimestepLoop;
using breakout::engine::InputSnapshot;
using breakout::engine::InputState;
using breakout::engine::Mat4;
using breakout::engine::SdfRenderer;
using breakout::engine::ShapeBatch;
using breakout::engine::Vec2;
using breakout::engine::WebGLContext;
using breakout::engine::WebInputBridge;
using breakout::engine::kVirtualHeight;
using breakout::engine::kVirtualWidth;
using breakout::engine::make_orthographic;
using breakout::fx::BloomPass;
using breakout::game::BreakoutSession;
using breakout::game::WebLocalStorage;
using breakout::ui::HudBridge;

struct EngineApp {
  WebGLContext context;
  SdfRenderer renderer;
  BloomPass bloom;
  ShapeBatch batch{2048};
  FixedTimestepLoop loop{};
  InputState input_state{};
  WebInputBridge input_bridge{};
  WebLocalStorage storage{};
  BreakoutSession session{&storage};
  HudBridge hud_bridge{};

  // Latched edge/delta inputs so 0-step frames never drop them and multi-step
  // frames apply them once on the first physics step only.
  bool pending_launch = false;
  float pending_pointer_delta_x = 0.0f;
};

EngineApp* g_app = nullptr;

void tick_main_loop() {
  if (g_app == nullptr || !g_app->context.is_valid() || !g_app->renderer.is_ready()) {
    return;
  }

  g_app->context.sync_viewport();
  const InputSnapshot raw_input = g_app->input_state.consume_frame_snapshot();

  if (raw_input.launch_pressed || raw_input.pointer_active || raw_input.pause_pressed ||
      raw_input.mute_pressed || raw_input.bloom_pressed || raw_input.pointer_delta_x != 0.0f ||
      raw_input.move_axis != 0.0f) {
    g_app->session.unlock_audio();
  }

  if (raw_input.mute_pressed) {
    (void)g_app->session.toggle_mute();
  }
  if (raw_input.bloom_pressed) {
    (void)g_app->session.toggle_bloom();
  }

  if (raw_input.pause_pressed && g_app->session.toggle_pause()) {
    g_app->loop.reset();
    g_app->pending_launch = false;
    g_app->pending_pointer_delta_x = 0.0f;
  }

  if (!g_app->session.is_paused()) {
    if (raw_input.launch_pressed) {
      g_app->pending_launch = true;
    }
    if (std::isfinite(raw_input.pointer_delta_x) && raw_input.pointer_delta_x != 0.0f) {
      g_app->pending_pointer_delta_x += raw_input.pointer_delta_x;
    }
  }

  const double now_seconds = emscripten_get_now() * 0.001;
  float render_alpha = 1.0f;
  if (!g_app->session.is_paused()) {
    const auto step_result = g_app->loop.tick_from_timestamp(now_seconds, [&](float dt) {
      InputSnapshot step_input = raw_input;
      step_input.pause_pressed = false;
      step_input.mute_pressed = false;
      step_input.bloom_pressed = false;
      step_input.launch_pressed = g_app->pending_launch;
      step_input.pointer_delta_x = g_app->pending_pointer_delta_x;
      g_app->pending_launch = false;
      g_app->pending_pointer_delta_x = 0.0f;
      (void)g_app->session.update(step_input, dt);
    });
    render_alpha = step_result.alpha;
  }

  const int fb_w = g_app->context.framebuffer_width();
  const int fb_h = g_app->context.framebuffer_height();
  g_app->bloom.set_enabled(g_app->session.effective_bloom_enabled());
  const bool capturing_bloom = g_app->bloom.begin_scene_capture(fb_w, fb_h);

  g_app->renderer.begin_frame(
      Color{0.02f, 0.03f, 0.07f, 1.0f},
      Color{0.04f, 0.06f, 0.14f, 1.0f},
      fb_w,
      fb_h,
      g_app->context.viewport());

  const Vec2 shake = g_app->session.camera_shake_offset();
  const Mat4 frame_projection = make_orthographic(
      -shake.x, kVirtualWidth - shake.x, kVirtualHeight - shake.y, -shake.y);

  // DOM HUD renders top status bar & modal overlays; canvas draws world + in-world cues.
  g_app->session.render(g_app->batch, render_alpha, false);
  g_app->renderer.render(g_app->batch, frame_projection);

  if (capturing_bloom) {
    g_app->bloom.end_scene_and_present(fb_w, fb_h);
  }

  (void)g_app->hud_bridge.sync(g_app->session);
}

}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE void breakout_ui_unlock_audio() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_start(int level_index) {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  const std::size_t idx = (level_index > 0) ? static_cast<std::size_t>(level_index) : std::size_t{0};
  g_app->session.start_at_level(idx);
  g_app->loop.reset();
  g_app->pending_launch = false;
  g_app->pending_pointer_delta_x = 0.0f;
  (void)g_app->hud_bridge.sync(g_app->session);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_resume() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  if (g_app->session.resume_from_pause()) {
    g_app->loop.reset();
    g_app->pending_launch = false;
    g_app->pending_pointer_delta_x = 0.0f;
  }
  (void)g_app->hud_bridge.sync(g_app->session);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_toggle_pause() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  if (g_app->session.toggle_pause()) {
    g_app->loop.reset();
    g_app->pending_launch = false;
    g_app->pending_pointer_delta_x = 0.0f;
  }
  (void)g_app->hud_bridge.sync(g_app->session);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_restart() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  g_app->session.restart_current_level();
  g_app->loop.reset();
  g_app->pending_launch = false;
  g_app->pending_pointer_delta_x = 0.0f;
  (void)g_app->hud_bridge.sync(g_app->session);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_title() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  g_app->session.return_to_title();
  g_app->loop.reset();
  g_app->pending_launch = false;
  g_app->pending_pointer_delta_x = 0.0f;
  (void)g_app->hud_bridge.sync(g_app->session);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_next_level() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  if (g_app->session.advance_or_restart()) {
    g_app->loop.reset();
    g_app->pending_launch = false;
    g_app->pending_pointer_delta_x = 0.0f;
  }
  (void)g_app->hud_bridge.sync(g_app->session);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_toggle_mute() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  (void)g_app->session.toggle_mute();
  (void)g_app->hud_bridge.sync(g_app->session);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_toggle_bloom() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  (void)g_app->session.toggle_bloom();
  g_app->bloom.set_enabled(g_app->session.effective_bloom_enabled());
  (void)g_app->hud_bridge.sync(g_app->session);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_toggle_reduced_motion() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  g_app->session.set_reduced_motion(!g_app->session.reduced_motion());
  g_app->bloom.set_enabled(g_app->session.effective_bloom_enabled());
  (void)g_app->hud_bridge.sync(g_app->session);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_touch_delta(float delta_virtual_x) {
  if (g_app == nullptr) {
    return;
  }
  g_app->input_state.on_pointer_delta_x(delta_virtual_x);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_touch_direct(float css_x, float css_y) {
  if (g_app == nullptr) {
    return;
  }
  const float css_w = std::max(1.0f, g_app->context.css_width());
  const float css_h = std::max(1.0f, g_app->context.css_height());
  g_app->input_state.on_pointer_move(css_x, css_y, css_w, css_h, kVirtualWidth, kVirtualHeight);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_touch_launch() {
  if (g_app == nullptr) {
    return;
  }
  g_app->session.unlock_audio();
  g_app->input_state.trigger_launch();
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_set_analog_axis(float axis) {
  if (g_app == nullptr) {
    return;
  }
  g_app->input_state.set_analog_move_axis(axis);
}

EMSCRIPTEN_KEEPALIVE void breakout_ui_set_virtual_buttons(int left, int right) {
  if (g_app == nullptr) {
    return;
  }
  g_app->input_state.set_virtual_buttons(left != 0, right != 0);
}

}  // extern "C"

int main() {
  static EngineApp app;
  g_app = &app;

  if (!app.context.init("#canvas", kVirtualWidth, kVirtualHeight)) {
    return 1;
  }

  if (!app.renderer.init(2048)) {
    return 1;
  }

  if (!app.bloom.init(app.context.framebuffer_width(), app.context.framebuffer_height())) {
    std::fprintf(stderr, "Breakout: BloomPass init failed; falling back to direct rendering\n");
    app.bloom.set_enabled(false);
    app.session.set_bloom_enabled(false);
  }

  app.context.set_context_callbacks(
      []() {
        if (g_app != nullptr) {
          g_app->renderer.on_context_lost();
          g_app->bloom.on_context_lost();
        }
      },
      []() {
        if (g_app != nullptr) {
          if (!g_app->renderer.on_context_restored()) {
            std::fprintf(stderr,
                         "Breakout: failed to restore SdfRenderer after WebGL2 context loss\n");
          }
          if (!g_app->bloom.on_context_restored(g_app->context.framebuffer_width(),
                                                g_app->context.framebuffer_height())) {
            std::fprintf(stderr,
                         "Breakout: failed to restore BloomPass after WebGL2 context loss\n");
            g_app->bloom.set_enabled(false);
            g_app->session.set_bloom_enabled(false);
          }
          g_app->loop.reset();
          g_app->session.snap_interpolation();
          g_app->hud_bridge.force_sync(g_app->session);
        }
      });

  app.input_bridge.attach("#canvas", &app.context, &app.input_state, kVirtualWidth, kVirtualHeight);
  app.hud_bridge.force_sync(app.session);

  std::printf("%s v%u.%u.%u ready (%.0fx%.0f @ 120Hz physics, %zu levels, bloom=%s)\n",
              breakout::engine::engine_name().data(),
              breakout::engine::kVersionMajor,
              breakout::engine::kVersionMinor,
              breakout::engine::kVersionPatch,
              kVirtualWidth,
              kVirtualHeight,
              app.session.state().total_levels(),
              app.bloom.is_ready() ? "on" : "off");

  emscripten_set_main_loop(tick_main_loop, 0, true);
  return 0;
}
#else
int main() {
  std::printf("%s native stub\n", breakout::engine::engine_name().data());
  return 0;
}
#endif

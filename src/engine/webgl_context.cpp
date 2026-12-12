#include "engine/webgl_context.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace breakout::engine {

WebGLContext::~WebGLContext() {
  shutdown();
}

bool WebGLContext::init(const char* canvas_selector,
                        float virtual_width,
                        float virtual_height) {
  shutdown();

  canvas_selector_ = canvas_selector != nullptr ? canvas_selector : "#canvas";
  virtual_width_ = virtual_width;
  virtual_height_ = virtual_height;

  EmscriptenWebGLContextAttributes attrs{};
  emscripten_webgl_init_context_attributes(&attrs);
  attrs.majorVersion = 2;
  attrs.minorVersion = 0;
  attrs.alpha = EM_FALSE;
  attrs.antialias = EM_TRUE;
  attrs.depth = EM_FALSE;
  attrs.stencil = EM_FALSE;
  attrs.premultipliedAlpha = EM_TRUE;
  attrs.preserveDrawingBuffer = EM_FALSE;
  attrs.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;

  handle_ = emscripten_webgl_create_context(canvas_selector_.c_str(), &attrs);
  if (handle_ <= 0) {
    std::fprintf(stderr, "WebGLContext: failed to create WebGL2 context (code=%d)\n",
                 static_cast<int>(handle_));
    handle_ = 0;
    return false;
  }

  if (emscripten_webgl_make_context_current(handle_) != EMSCRIPTEN_RESULT_SUCCESS) {
    std::fprintf(stderr, "WebGLContext: failed to activate WebGL2 context\n");
    emscripten_webgl_destroy_context(handle_);
    handle_ = 0;
    return false;
  }

  context_lost_ = false;
  emscripten_set_webglcontextlost_callback(
      canvas_selector_.c_str(), this, EM_TRUE, &WebGLContext::handle_context_lost);
  emscripten_set_webglcontextrestored_callback(
      canvas_selector_.c_str(), this, EM_TRUE, &WebGLContext::handle_context_restored);

  int initial_w = 0;
  int initial_h = 0;
  if (emscripten_get_canvas_element_size(canvas_selector_.c_str(), &initial_w, &initial_h) ==
      EMSCRIPTEN_RESULT_SUCCESS) {
    fb_width_ = initial_w;
    fb_height_ = initial_h;
  } else {
    fb_width_ = 0;
    fb_height_ = 0;
  }

  sync_viewport();
  return true;
}

void WebGLContext::shutdown() noexcept {
  if (!canvas_selector_.empty()) {
    emscripten_set_webglcontextlost_callback(canvas_selector_.c_str(), nullptr, EM_TRUE, nullptr);
    emscripten_set_webglcontextrestored_callback(
        canvas_selector_.c_str(), nullptr, EM_TRUE, nullptr);
  }
  if (handle_ > 0) {
    emscripten_webgl_destroy_context(handle_);
    handle_ = 0;
  }
  context_lost_ = false;
}

void WebGLContext::sync_viewport() noexcept {
  if (handle_ <= 0) {
    return;
  }

  double css_w = 0.0;
  double css_h = 0.0;
  emscripten_get_element_css_size(canvas_selector_.c_str(), &css_w, &css_h);

  const double raw_dpr = emscripten_get_device_pixel_ratio();
  dpr_ = static_cast<float>(std::max(1.0, raw_dpr));
  css_width_ = static_cast<float>(std::max(1.0, css_w));
  css_height_ = static_cast<float>(std::max(1.0, css_h));

  const int target_w = std::max(1, static_cast<int>(std::lround(css_w * static_cast<double>(dpr_))));
  const int target_h = std::max(1, static_cast<int>(std::lround(css_h * static_cast<double>(dpr_))));

  if (target_w != fb_width_ || target_h != fb_height_) {
    fb_width_ = target_w;
    fb_height_ = target_h;
    emscripten_set_canvas_element_size(canvas_selector_.c_str(), fb_width_, fb_height_);
  }

  viewport_ = compute_letterbox_viewport(fb_width_, fb_height_, virtual_width_, virtual_height_);
}

void WebGLContext::set_context_callbacks(std::function<void()> on_lost,
                                         std::function<void()> on_restored) {
  on_lost_ = std::move(on_lost);
  on_restored_ = std::move(on_restored);
}

EM_BOOL WebGLContext::handle_context_lost(int /*event_type*/,
                                          const void* /*reserved*/,
                                          void* user_data) {
  auto* self = static_cast<WebGLContext*>(user_data);
  if (self != nullptr) {
    self->context_lost_ = true;
    std::fprintf(stderr, "WebGLContext: WebGL2 context lost\n");
    if (self->on_lost_) {
      self->on_lost_();
    }
  }
  // Returning EM_TRUE calls event.preventDefault() so the browser can restore the context.
  return EM_TRUE;
}

EM_BOOL WebGLContext::handle_context_restored(int /*event_type*/,
                                              const void* /*reserved*/,
                                              void* user_data) {
  auto* self = static_cast<WebGLContext*>(user_data);
  if (self != nullptr) {
    if (self->handle_ > 0) {
      emscripten_webgl_make_context_current(self->handle_);
    }
    self->context_lost_ = false;
    self->sync_viewport();
    std::fprintf(stderr, "WebGLContext: WebGL2 context restored\n");
    if (self->on_restored_) {
      self->on_restored_();
    }
  }
  return EM_TRUE;
}

}  // namespace breakout::engine

#pragma once

#include "engine/math.hpp"

#include <emscripten/html5.h>
#include <functional>
#include <string>

namespace breakout::engine {

class WebGLContext {
 public:
  WebGLContext() = default;
  ~WebGLContext();

  WebGLContext(const WebGLContext&) = delete;
  WebGLContext& operator=(const WebGLContext&) = delete;

  [[nodiscard]] bool init(const char* canvas_selector,
                          float virtual_width,
                          float virtual_height);
  void shutdown() noexcept;

  // Synchronizes backing canvas resolution to CSS size * devicePixelRatio and
  // computes the centered letterboxed viewport for the virtual playfield.
  void sync_viewport() noexcept;

  void set_context_callbacks(std::function<void()> on_lost,
                             std::function<void()> on_restored);

  [[nodiscard]] bool is_valid() const noexcept { return handle_ > 0 && !context_lost_; }
  [[nodiscard]] bool is_context_lost() const noexcept { return context_lost_; }
  [[nodiscard]] int framebuffer_width() const noexcept { return fb_width_; }
  [[nodiscard]] int framebuffer_height() const noexcept { return fb_height_; }
  [[nodiscard]] float css_width() const noexcept { return css_width_; }
  [[nodiscard]] float css_height() const noexcept { return css_height_; }
  [[nodiscard]] float device_pixel_ratio() const noexcept { return dpr_; }
  [[nodiscard]] const LetterboxViewport& viewport() const noexcept { return viewport_; }

 private:
  static EM_BOOL handle_context_lost(int event_type,
                                     const void* reserved,
                                     void* user_data);
  static EM_BOOL handle_context_restored(int event_type,
                                         const void* reserved,
                                         void* user_data);

  std::string canvas_selector_;
  EMSCRIPTEN_WEBGL_CONTEXT_HANDLE handle_ = 0;
  bool context_lost_ = false;
  float virtual_width_ = 800.0f;
  float virtual_height_ = 600.0f;
  float css_width_ = 800.0f;
  float css_height_ = 600.0f;
  float dpr_ = 1.0f;
  int fb_width_ = 800;
  int fb_height_ = 600;
  LetterboxViewport viewport_{};
  std::function<void()> on_lost_;
  std::function<void()> on_restored_;
};

}  // namespace breakout::engine

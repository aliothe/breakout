#pragma once

#include "engine/input.hpp"
#include "engine/webgl_context.hpp"

#include <emscripten/html5.h>
#include <string>

namespace breakout::engine {

class WebInputBridge {
 public:
  WebInputBridge() = default;
  ~WebInputBridge();

  WebInputBridge(const WebInputBridge&) = delete;
  WebInputBridge& operator=(const WebInputBridge&) = delete;

  void attach(const char* canvas_selector,
              const WebGLContext* context,
              InputState* input_state,
              float virtual_width = kVirtualWidth,
              float virtual_height = kVirtualHeight);

  void detach() noexcept;

 private:
  static EM_BOOL on_key_down(int event_type,
                             const EmscriptenKeyboardEvent* event,
                             void* user_data);
  static EM_BOOL on_key_up(int event_type,
                           const EmscriptenKeyboardEvent* event,
                           void* user_data);
  static EM_BOOL on_mouse_move(int event_type,
                               const EmscriptenMouseEvent* event,
                               void* user_data);
  static EM_BOOL on_mouse_down(int event_type,
                               const EmscriptenMouseEvent* event,
                               void* user_data);
  static EM_BOOL on_touch_start(int event_type,
                                const EmscriptenTouchEvent* event,
                                void* user_data);
  static EM_BOOL on_touch_move(int event_type,
                               const EmscriptenTouchEvent* event,
                               void* user_data);
  static EM_BOOL on_window_blur(int event_type,
                                const EmscriptenFocusEvent* event,
                                void* user_data);

  void query_css_size(float& width, float& height) const noexcept;

  std::string canvas_selector_;
  const WebGLContext* context_ = nullptr;
  InputState* input_state_ = nullptr;
  float virtual_width_ = kVirtualWidth;
  float virtual_height_ = kVirtualHeight;
  bool attached_ = false;
};

}  // namespace breakout::engine

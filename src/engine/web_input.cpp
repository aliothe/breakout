#include "engine/web_input.hpp"

#include <algorithm>
#include <emscripten/emscripten.h>
#include <string_view>

EM_JS(int, breakout_is_hud_control_focused, (), {
  try {
    var active = document.activeElement;
    if (!active) {
      return 0;
    }
    var hud = document.getElementById("hud-root");
    if (!hud || !hud.contains(active)) {
      return 0;
    }
    var tag = active.tagName ? active.tagName.toUpperCase() : "";
    if (tag === "BUTTON" || tag === "INPUT" || tag === "SELECT" || tag === "TEXTAREA" ||
        tag === "A" || active.getAttribute("role") === "button") {
      return 1;
    }
    return 0;
  } catch (err) {
    return 0;
  }
})

EM_JS(void, breakout_blur_hud_focus, (), {
  try {
    var active = document.activeElement;
    var hud = document.getElementById("hud-root");
    if (active && hud && hud.contains(active) && typeof active.blur === "function") {
      active.blur();
    }
  } catch (err) {
  }
})

namespace breakout::engine {

WebInputBridge::~WebInputBridge() {
  detach();
}

void WebInputBridge::attach(const char* canvas_selector,
                            const WebGLContext* context,
                            InputState* input_state,
                            float virtual_width,
                            float virtual_height) {
  detach();

  canvas_selector_ = canvas_selector != nullptr ? canvas_selector : "#canvas";
  context_ = context;
  input_state_ = input_state;
  virtual_width_ = virtual_width;
  virtual_height_ = virtual_height;

  if (input_state_ == nullptr) {
    return;
  }

  emscripten_set_keydown_callback(
      EMSCRIPTEN_EVENT_TARGET_WINDOW, this, EM_TRUE, &WebInputBridge::on_key_down);
  emscripten_set_keyup_callback(
      EMSCRIPTEN_EVENT_TARGET_WINDOW, this, EM_TRUE, &WebInputBridge::on_key_up);
  emscripten_set_blur_callback(
      EMSCRIPTEN_EVENT_TARGET_WINDOW, this, EM_TRUE, &WebInputBridge::on_window_blur);

  emscripten_set_mousemove_callback(
      canvas_selector_.c_str(), this, EM_TRUE, &WebInputBridge::on_mouse_move);
  emscripten_set_mousedown_callback(
      canvas_selector_.c_str(), this, EM_TRUE, &WebInputBridge::on_mouse_down);
  emscripten_set_touchstart_callback(
      canvas_selector_.c_str(), this, EM_TRUE, &WebInputBridge::on_touch_start);
  emscripten_set_touchmove_callback(
      canvas_selector_.c_str(), this, EM_TRUE, &WebInputBridge::on_touch_move);

  attached_ = true;
}

void WebInputBridge::detach() noexcept {
  if (!attached_) {
    return;
  }

  emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, nullptr);
  emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, nullptr);
  emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, nullptr);

  if (!canvas_selector_.empty()) {
    emscripten_set_mousemove_callback(canvas_selector_.c_str(), nullptr, EM_TRUE, nullptr);
    emscripten_set_mousedown_callback(canvas_selector_.c_str(), nullptr, EM_TRUE, nullptr);
    emscripten_set_touchstart_callback(canvas_selector_.c_str(), nullptr, EM_TRUE, nullptr);
    emscripten_set_touchmove_callback(canvas_selector_.c_str(), nullptr, EM_TRUE, nullptr);
  }

  attached_ = false;
  context_ = nullptr;
  input_state_ = nullptr;
}

void WebInputBridge::query_css_size(float& width, float& height) const noexcept {
  if (context_ != nullptr && context_->css_width() > 0.0f && context_->css_height() > 0.0f) {
    width = context_->css_width();
    height = context_->css_height();
    return;
  }
  double w = 0.0;
  double h = 0.0;
  emscripten_get_element_css_size(canvas_selector_.c_str(), &w, &h);
  width = static_cast<float>(std::max(1.0, w));
  height = static_cast<float>(std::max(1.0, h));
}

EM_BOOL WebInputBridge::on_key_down(int /*event_type*/,
                                    const EmscriptenKeyboardEvent* event,
                                    void* user_data) {
  auto* self = static_cast<WebInputBridge*>(user_data);
  if (self == nullptr || self->input_state_ == nullptr || event == nullptr) {
    return EM_FALSE;
  }

  const std::string_view code(event->code);
  if (breakout_is_hud_control_focused() != 0 && code != "Escape" && code != "KeyM" &&
      code != "KeyB") {
    return EM_FALSE;
  }

  const bool handled =
      self->input_state_->on_key_event(code, true, event->repeat != 0);
  return handled ? EM_TRUE : EM_FALSE;
}

EM_BOOL WebInputBridge::on_key_up(int /*event_type*/,
                                  const EmscriptenKeyboardEvent* event,
                                  void* user_data) {
  auto* self = static_cast<WebInputBridge*>(user_data);
  if (self == nullptr || self->input_state_ == nullptr || event == nullptr) {
    return EM_FALSE;
  }

  const std::string_view code(event->code);
  if (breakout_is_hud_control_focused() != 0 && code != "Escape" && code != "KeyM" &&
      code != "KeyB") {
    return EM_FALSE;
  }

  const bool handled = self->input_state_->on_key_event(code, false, false);
  return handled ? EM_TRUE : EM_FALSE;
}

EM_BOOL WebInputBridge::on_mouse_move(int /*event_type*/,
                                      const EmscriptenMouseEvent* event,
                                      void* user_data) {
  auto* self = static_cast<WebInputBridge*>(user_data);
  if (self == nullptr || self->input_state_ == nullptr || event == nullptr) {
    return EM_FALSE;
  }

  float css_w = 1.0f;
  float css_h = 1.0f;
  self->query_css_size(css_w, css_h);
  self->input_state_->on_pointer_move(static_cast<float>(event->targetX),
                                      static_cast<float>(event->targetY),
                                      css_w,
                                      css_h,
                                      self->virtual_width_,
                                      self->virtual_height_);
  return EM_FALSE;
}

EM_BOOL WebInputBridge::on_mouse_down(int /*event_type*/,
                                      const EmscriptenMouseEvent* event,
                                      void* user_data) {
  auto* self = static_cast<WebInputBridge*>(user_data);
  if (self == nullptr || self->input_state_ == nullptr || event == nullptr) {
    return EM_FALSE;
  }

  if (event->button != 0) {
    return EM_FALSE;
  }

  breakout_blur_hud_focus();
  float css_w = 1.0f;
  float css_h = 1.0f;
  self->query_css_size(css_w, css_h);
  self->input_state_->on_pointer_down(static_cast<float>(event->targetX),
                                      static_cast<float>(event->targetY),
                                      css_w,
                                      css_h,
                                      self->virtual_width_,
                                      self->virtual_height_);
  return EM_TRUE;
}

EM_BOOL WebInputBridge::on_touch_start(int /*event_type*/,
                                       const EmscriptenTouchEvent* event,
                                       void* user_data) {
  auto* self = static_cast<WebInputBridge*>(user_data);
  if (self == nullptr || self->input_state_ == nullptr || event == nullptr ||
      event->numTouches <= 0) {
    return EM_FALSE;
  }

  breakout_blur_hud_focus();
  float css_w = 1.0f;
  float css_h = 1.0f;
  self->query_css_size(css_w, css_h);
  const auto& touch = event->touches[0];
  self->input_state_->on_pointer_down(static_cast<float>(touch.targetX),
                                      static_cast<float>(touch.targetY),
                                      css_w,
                                      css_h,
                                      self->virtual_width_,
                                      self->virtual_height_);
  return EM_TRUE;
}

EM_BOOL WebInputBridge::on_touch_move(int /*event_type*/,
                                      const EmscriptenTouchEvent* event,
                                      void* user_data) {
  auto* self = static_cast<WebInputBridge*>(user_data);
  if (self == nullptr || self->input_state_ == nullptr || event == nullptr ||
      event->numTouches <= 0) {
    return EM_FALSE;
  }

  float css_w = 1.0f;
  float css_h = 1.0f;
  self->query_css_size(css_w, css_h);
  const auto& touch = event->touches[0];
  self->input_state_->on_pointer_move(static_cast<float>(touch.targetX),
                                      static_cast<float>(touch.targetY),
                                      css_w,
                                      css_h,
                                      self->virtual_width_,
                                      self->virtual_height_);
  return EM_TRUE;
}

EM_BOOL WebInputBridge::on_window_blur(int /*event_type*/,
                                       const EmscriptenFocusEvent* /*event*/,
                                       void* user_data) {
  auto* self = static_cast<WebInputBridge*>(user_data);
  if (self != nullptr && self->input_state_ != nullptr) {
    self->input_state_->on_focus_lost();
  }
  return EM_FALSE;
}

}  // namespace breakout::engine

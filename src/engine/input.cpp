#include "engine/input.hpp"

#include <algorithm>

namespace breakout::engine {

bool InputState::on_key_event(std::string_view code, bool is_down, bool is_repeat) noexcept {
  if (code == "ArrowLeft") {
    arrow_left_ = is_down;
    if (is_down) {
      pointer_active_ = false;
    }
    return true;
  }
  if (code == "KeyA") {
    key_a_ = is_down;
    if (is_down) {
      pointer_active_ = false;
    }
    return true;
  }
  if (code == "ArrowRight") {
    arrow_right_ = is_down;
    if (is_down) {
      pointer_active_ = false;
    }
    return true;
  }
  if (code == "KeyD") {
    key_d_ = is_down;
    if (is_down) {
      pointer_active_ = false;
    }
    return true;
  }
  if (code == "Space") {
    if (is_down && !is_repeat) {
      launch_pressed_ = true;
    }
    return true;
  }
  if (code == "KeyP" || code == "Escape") {
    if (is_down && !is_repeat) {
      pause_pressed_ = true;
    }
    return true;
  }
  if (code == "KeyM") {
    if (is_down && !is_repeat) {
      mute_pressed_ = true;
    }
    return true;
  }
  if (code == "KeyB") {
    if (is_down && !is_repeat) {
      bloom_pressed_ = true;
    }
    return true;
  }
  return false;
}

void InputState::update_pointer_virtual(float css_x,
                                        float css_y,
                                        float css_width,
                                        float css_height,
                                        float virtual_width,
                                        float virtual_height) noexcept {
  const Vec2 mapped =
      screen_to_virtual(css_x, css_y, css_width, css_height, virtual_width, virtual_height);
  pointer_virtual_.x = std::clamp(mapped.x, 0.0f, std::max(1.0f, virtual_width));
  pointer_virtual_.y = std::clamp(mapped.y, 0.0f, std::max(1.0f, virtual_height));
  pointer_active_ = true;
}

void InputState::on_pointer_move(float css_x,
                                 float css_y,
                                 float css_width,
                                 float css_height,
                                 float virtual_width,
                                 float virtual_height) noexcept {
  update_pointer_virtual(css_x, css_y, css_width, css_height, virtual_width, virtual_height);
}

void InputState::on_pointer_down(float css_x,
                                 float css_y,
                                 float css_width,
                                 float css_height,
                                 float virtual_width,
                                 float virtual_height) noexcept {
  update_pointer_virtual(css_x, css_y, css_width, css_height, virtual_width, virtual_height);
  launch_pressed_ = true;
}

void InputState::on_focus_lost() noexcept {
  arrow_left_ = false;
  key_a_ = false;
  arrow_right_ = false;
  key_d_ = false;
}

InputSnapshot InputState::peek_snapshot() const noexcept {
  const bool left = arrow_left_ || key_a_;
  const bool right = arrow_right_ || key_d_;
  const float axis = (right ? 1.0f : 0.0f) - (left ? 1.0f : 0.0f);

  return InputSnapshot{
      left,
      right,
      axis,
      launch_pressed_,
      pause_pressed_,
      mute_pressed_,
      bloom_pressed_,
      pointer_active_,
      pointer_virtual_,
  };
}

InputSnapshot InputState::consume_frame_snapshot() noexcept {
  const InputSnapshot snapshot = peek_snapshot();
  launch_pressed_ = false;
  pause_pressed_ = false;
  mute_pressed_ = false;
  bloom_pressed_ = false;
  return snapshot;
}

}  // namespace breakout::engine

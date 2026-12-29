#include "engine/input.hpp"

#include <algorithm>
#include <cmath>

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
  pointer_delta_x_ = 0.0f;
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

void InputState::on_pointer_delta_x(float delta_virtual_x) noexcept {
  if (!std::isfinite(delta_virtual_x) || delta_virtual_x == 0.0f) {
    return;
  }
  pointer_active_ = false;
  pointer_delta_x_ += delta_virtual_x;
}

void InputState::set_analog_move_axis(float axis) noexcept {
  if (!std::isfinite(axis)) {
    analog_axis_ = 0.0f;
    return;
  }
  analog_axis_ = std::clamp(axis, -1.0f, 1.0f);
  if (std::fabs(analog_axis_) > 1e-4f) {
    pointer_active_ = false;
  }
}

void InputState::set_virtual_buttons(bool left, bool right) noexcept {
  virtual_left_ = left;
  virtual_right_ = right;
  if (left || right) {
    pointer_active_ = false;
  }
}

void InputState::trigger_launch() noexcept {
  launch_pressed_ = true;
}

void InputState::on_focus_lost() noexcept {
  arrow_left_ = false;
  key_a_ = false;
  arrow_right_ = false;
  key_d_ = false;
  virtual_left_ = false;
  virtual_right_ = false;
  analog_axis_ = 0.0f;
  pointer_delta_x_ = 0.0f;
}

InputSnapshot InputState::peek_snapshot() const noexcept {
  const bool left = arrow_left_ || key_a_ || virtual_left_;
  const bool right = arrow_right_ || key_d_ || virtual_right_;
  const float digital_axis = (right ? 1.0f : 0.0f) - (left ? 1.0f : 0.0f);
  const float axis = (digital_axis != 0.0f) ? digital_axis : analog_axis_;

  return InputSnapshot{
      left || (axis < -1e-4f),
      right || (axis > 1e-4f),
      axis,
      launch_pressed_,
      pause_pressed_,
      mute_pressed_,
      bloom_pressed_,
      pointer_active_,
      pointer_virtual_,
      pointer_delta_x_,
  };
}

InputSnapshot InputState::consume_frame_snapshot() noexcept {
  const InputSnapshot snapshot = peek_snapshot();
  launch_pressed_ = false;
  pause_pressed_ = false;
  mute_pressed_ = false;
  bloom_pressed_ = false;
  pointer_delta_x_ = 0.0f;
  return snapshot;
}

}  // namespace breakout::engine

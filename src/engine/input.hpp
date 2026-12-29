#pragma once

#include "engine/math.hpp"
#include "engine/version.hpp"

#include <string_view>

namespace breakout::engine {

struct InputSnapshot {
  bool move_left = false;
  bool move_right = false;
  float move_axis = 0.0f;
  bool launch_pressed = false;
  bool pause_pressed = false;
  bool mute_pressed = false;
  bool bloom_pressed = false;
  bool pointer_active = false;
  Vec2 pointer_virtual{kVirtualWidth * 0.5f, kVirtualHeight * 0.5f};
  float pointer_delta_x = 0.0f;
};

class InputState {
 public:
  // Returns true if the key code is recognized and handled by the game.
  bool on_key_event(std::string_view code, bool is_down, bool is_repeat = false) noexcept;

  void on_pointer_move(float css_x,
                       float css_y,
                       float css_width,
                       float css_height,
                       float virtual_width = kVirtualWidth,
                       float virtual_height = kVirtualHeight) noexcept;

  void on_pointer_down(float css_x,
                       float css_y,
                       float css_width,
                       float css_height,
                       float virtual_width = kVirtualWidth,
                       float virtual_height = kVirtualHeight) noexcept;

  // Relative horizontal touch/trackpad displacement in virtual arena coordinates.
  void on_pointer_delta_x(float delta_virtual_x) noexcept;

  // Continuous analog movement axis in [-1, 1] (e.g., mobile tilt/gyroscope).
  void set_analog_move_axis(float axis) noexcept;

  // On-screen directional button state (combined cleanly with keyboard keys).
  void set_virtual_buttons(bool left, bool right) noexcept;

  // Edge-triggered launch/serve without moving or activating absolute pointer tracking.
  void trigger_launch() noexcept;

  void on_focus_lost() noexcept;

  [[nodiscard]] InputSnapshot consume_frame_snapshot() noexcept;
  [[nodiscard]] InputSnapshot peek_snapshot() const noexcept;

 private:
  void update_pointer_virtual(float css_x,
                              float css_y,
                              float css_width,
                              float css_height,
                              float virtual_width,
                              float virtual_height) noexcept;

  bool arrow_left_ = false;
  bool key_a_ = false;
  bool arrow_right_ = false;
  bool key_d_ = false;
  bool virtual_left_ = false;
  bool virtual_right_ = false;
  float analog_axis_ = 0.0f;

  bool launch_pressed_ = false;
  bool pause_pressed_ = false;
  bool mute_pressed_ = false;
  bool bloom_pressed_ = false;

  bool pointer_active_ = false;
  Vec2 pointer_virtual_{kVirtualWidth * 0.5f, kVirtualHeight * 0.5f};
  float pointer_delta_x_ = 0.0f;
};

}  // namespace breakout::engine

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

  bool launch_pressed_ = false;
  bool pause_pressed_ = false;
  bool mute_pressed_ = false;
  bool bloom_pressed_ = false;

  bool pointer_active_ = false;
  Vec2 pointer_virtual_{kVirtualWidth * 0.5f, kVirtualHeight * 0.5f};
};

}  // namespace breakout::engine

#pragma once

#include "engine/math.hpp"

namespace breakout::fx {

// Trauma-based camera shake and hit-stop controller with reduced-motion accessibility support.
class CameraFx {
 public:
  static constexpr float kDefaultMaxShakeOffsetPx = 14.0f;
  static constexpr float kDefaultTraumaDecayPerSec = 2.6f;
  static constexpr float kMaxHitStopSeconds = 0.15f;

  explicit CameraFx(float max_shake_offset_px = kDefaultMaxShakeOffsetPx,
                    float trauma_decay_per_sec = kDefaultTraumaDecayPerSec) noexcept;

  // Adds trauma in [0, 1] (clamped). Shake amplitude scales quadratically (trauma^2).
  void trigger_shake(float trauma_amount) noexcept;

  // Requests a brief simulation freeze (e.g., 0.03-0.06s on explosive breaks).
  void trigger_hit_stop(float duration_seconds) noexcept;

  // Advances hit-stop countdown. Returns true while simulation should pause;
  // immediately returns false when reduced_motion is enabled.
  [[nodiscard]] bool update_hit_stop(float dt) noexcept;

  // Advances shake decay/oscillation and returns current virtual-px offset.
  // Always returns (0, 0) when reduced_motion is enabled.
  [[nodiscard]] engine::Vec2 update_shake(float dt) noexcept;

  void reset() noexcept;
  void set_reduced_motion(bool enabled) noexcept;
  [[nodiscard]] bool reduced_motion() const noexcept { return reduced_motion_; }

  [[nodiscard]] engine::Vec2 current_offset() const noexcept {
    return reduced_motion_ ? engine::Vec2{0.0f, 0.0f} : current_offset_;
  }
  [[nodiscard]] float trauma() const noexcept { return reduced_motion_ ? 0.0f : trauma_; }
  [[nodiscard]] float hit_stop_remaining() const noexcept {
    return reduced_motion_ ? 0.0f : hit_stop_remaining_;
  }
  [[nodiscard]] bool is_hit_stopped() const noexcept {
    return !reduced_motion_ && hit_stop_remaining_ > 0.0f;
  }
  [[nodiscard]] float max_shake_offset_px() const noexcept { return max_shake_offset_px_; }

 private:
  void recompute_offset() noexcept;

  float max_shake_offset_px_ = kDefaultMaxShakeOffsetPx;
  float trauma_decay_per_sec_ = kDefaultTraumaDecayPerSec;
  float trauma_ = 0.0f;
  float phase_ = 0.0f;
  float hit_stop_remaining_ = 0.0f;
  engine::Vec2 current_offset_{};
  bool reduced_motion_ = false;
};

}  // namespace breakout::fx

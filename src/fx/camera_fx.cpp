#include "fx/camera_fx.hpp"

#include <algorithm>
#include <cmath>

namespace breakout::fx {
namespace {

constexpr float kPhaseWrapSeconds = 600.0f;
constexpr float kPhaseSeedX = 0.73f;
constexpr float kPhaseSeedY = 2.19f;

}  // namespace

CameraFx::CameraFx(float max_shake_offset_px, float trauma_decay_per_sec) noexcept
    : max_shake_offset_px_(
          (std::isfinite(max_shake_offset_px) && max_shake_offset_px > 0.0f)
              ? max_shake_offset_px
              : kDefaultMaxShakeOffsetPx),
      trauma_decay_per_sec_(
          (std::isfinite(trauma_decay_per_sec) && trauma_decay_per_sec > 0.0f)
              ? trauma_decay_per_sec
              : kDefaultTraumaDecayPerSec) {}

void CameraFx::trigger_shake(float trauma_amount) noexcept {
  if (reduced_motion_ || !std::isfinite(trauma_amount) || trauma_amount <= 0.0f) {
    return;
  }
  trauma_ = std::clamp(trauma_ + trauma_amount, 0.0f, 1.0f);
  recompute_offset();
}

void CameraFx::trigger_hit_stop(float duration_seconds) noexcept {
  if (reduced_motion_ || !std::isfinite(duration_seconds) || duration_seconds <= 0.0f) {
    return;
  }
  const float clamped = std::min(duration_seconds, kMaxHitStopSeconds);
  hit_stop_remaining_ = std::max(hit_stop_remaining_, clamped);
}

bool CameraFx::update_hit_stop(float dt) noexcept {
  if (reduced_motion_) {
    hit_stop_remaining_ = 0.0f;
    return false;
  }
  if (hit_stop_remaining_ <= 0.0f) {
    return false;
  }
  if (std::isfinite(dt) && dt > 0.0f) {
    hit_stop_remaining_ = std::max(0.0f, hit_stop_remaining_ - dt);
  }
  return true;
}

engine::Vec2 CameraFx::update_shake(float dt) noexcept {
  if (reduced_motion_) {
    trauma_ = 0.0f;
    current_offset_ = engine::Vec2{0.0f, 0.0f};
    return current_offset_;
  }

  if (std::isfinite(dt) && dt > 0.0f) {
    phase_ = std::fmod(phase_ + dt, kPhaseWrapSeconds);
    if (trauma_ > 0.0f) {
      trauma_ = std::max(0.0f, trauma_ - trauma_decay_per_sec_ * dt);
    }
  }

  recompute_offset();
  return current_offset_;
}

void CameraFx::reset() noexcept {
  trauma_ = 0.0f;
  phase_ = 0.0f;
  hit_stop_remaining_ = 0.0f;
  current_offset_ = engine::Vec2{0.0f, 0.0f};
}

void CameraFx::set_reduced_motion(bool enabled) noexcept {
  reduced_motion_ = enabled;
  if (reduced_motion_) {
    trauma_ = 0.0f;
    hit_stop_remaining_ = 0.0f;
    current_offset_ = engine::Vec2{0.0f, 0.0f};
  }
}

void CameraFx::recompute_offset() noexcept {
  if (reduced_motion_ || trauma_ <= 0.0f) {
    current_offset_ = engine::Vec2{0.0f, 0.0f};
    return;
  }

  // Squared trauma gives snappy heavy impacts with smooth fine tail decay.
  const float intensity = trauma_ * trauma_;
  const float amplitude = max_shake_offset_px_ * intensity;

  // Deterministic multi-frequency oscillation bounded within [-1, 1] per axis.
  const float ox = 0.65f * std::sin(phase_ * 37.0f + kPhaseSeedX) +
                   0.35f * std::cos(phase_ * 61.3f + kPhaseSeedX * 1.7f);
  const float oy = 0.65f * std::cos(phase_ * 43.0f + kPhaseSeedY) +
                   0.35f * std::sin(phase_ * 53.7f + kPhaseSeedY * 1.3f);

  current_offset_ = engine::Vec2{ox * amplitude, oy * amplitude};
}

}  // namespace breakout::fx

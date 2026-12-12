#include "engine/game_loop.hpp"

#include <algorithm>
#include <cmath>

namespace breakout::engine {

FixedTimestepLoop::FixedTimestepLoop(double fixed_dt_seconds,
                                     double max_frame_dt_seconds,
                                     std::uint32_t max_steps_per_frame) noexcept
    : fixed_dt_(fixed_dt_seconds > 1e-6 ? fixed_dt_seconds : (1.0 / 120.0)),
      max_frame_dt_(max_frame_dt_seconds > fixed_dt_ ? max_frame_dt_seconds : fixed_dt_),
      max_steps_per_frame_(max_steps_per_frame > 0 ? max_steps_per_frame : 1) {}

void FixedTimestepLoop::reset() noexcept {
  accumulator_ = 0.0;
  has_last_timestamp_ = false;
  last_timestamp_ = 0.0;
}

float FixedTimestepLoop::alpha() const noexcept {
  return static_cast<float>(std::clamp(accumulator_ / fixed_dt_, 0.0, 1.0));
}

StepResult FixedTimestepLoop::advance(double frame_dt_seconds,
                                      const std::function<void(float)>& on_step) {
  StepResult result{};

  if (!std::isfinite(frame_dt_seconds) || frame_dt_seconds <= 0.0) {
    result.alpha = alpha();
    return result;
  }

  const double clamped_dt = std::min(frame_dt_seconds, max_frame_dt_);
  result.clamped_dt = clamped_dt;
  accumulator_ += clamped_dt;

  const float step_dt = static_cast<float>(fixed_dt_);
  while (accumulator_ + 1e-9 >= fixed_dt_ && result.steps_executed < max_steps_per_frame_) {
    if (on_step) {
      on_step(step_dt);
    }
    accumulator_ = std::max(0.0, accumulator_ - fixed_dt_);
    ++result.steps_executed;
  }

  // If the step cap was reached under extreme stall, drop remaining backlog to avoid spiral.
  if (result.steps_executed >= max_steps_per_frame_ && accumulator_ > fixed_dt_) {
    accumulator_ = 0.0;
  }

  result.alpha = alpha();
  return result;
}

StepResult FixedTimestepLoop::tick_from_timestamp(double now_seconds,
                                                  const std::function<void(float)>& on_step) {
  if (!std::isfinite(now_seconds)) {
    return StepResult{0, alpha(), 0.0};
  }

  if (!has_last_timestamp_) {
    has_last_timestamp_ = true;
    last_timestamp_ = now_seconds;
    return StepResult{0, alpha(), 0.0};
  }

  const double delta = now_seconds - last_timestamp_;
  last_timestamp_ = now_seconds;
  return advance(delta, on_step);
}

}  // namespace breakout::engine

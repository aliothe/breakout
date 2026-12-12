#pragma once

#include "engine/version.hpp"

#include <cstdint>
#include <functional>

namespace breakout::engine {

struct StepResult {
  std::uint32_t steps_executed = 0;
  float alpha = 0.0f;
  double clamped_dt = 0.0;
};

class FixedTimestepLoop {
 public:
  explicit FixedTimestepLoop(double fixed_dt_seconds = static_cast<double>(kFixedTimeStepSeconds),
                             double max_frame_dt_seconds = 0.1,
                             std::uint32_t max_steps_per_frame = 12) noexcept;

  void reset() noexcept;

  StepResult advance(double frame_dt_seconds, const std::function<void(float)>& on_step);

  // Advances using a monotonic timestamp in seconds (e.g. emscripten_get_now() * 0.001).
  // The first call establishes the baseline timestamp and executes 0 steps.
  StepResult tick_from_timestamp(double now_seconds, const std::function<void(float)>& on_step);

  [[nodiscard]] double fixed_dt() const noexcept { return fixed_dt_; }
  [[nodiscard]] double accumulator() const noexcept { return accumulator_; }
  [[nodiscard]] float alpha() const noexcept;

 private:
  double fixed_dt_;
  double max_frame_dt_;
  std::uint32_t max_steps_per_frame_;
  double accumulator_ = 0.0;
  bool has_last_timestamp_ = false;
  double last_timestamp_ = 0.0;
};

}  // namespace breakout::engine

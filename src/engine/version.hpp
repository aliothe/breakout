#pragma once

#include <cstdint>
#include <string_view>

namespace breakout::engine {

inline constexpr float kVirtualWidth = 800.0f;
inline constexpr float kVirtualHeight = 600.0f;
inline constexpr float kFixedTimeStepSeconds = 1.0f / 120.0f;
inline constexpr std::uint32_t kVersionMajor = 0;
inline constexpr std::uint32_t kVersionMinor = 1;
inline constexpr std::uint32_t kVersionPatch = 0;

[[nodiscard]] std::string_view engine_name() noexcept;

}  // namespace breakout::engine

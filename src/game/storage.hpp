#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace breakout::game {

class HighScoreStorage {
 public:
  virtual ~HighScoreStorage() = default;

  [[nodiscard]] virtual std::uint32_t load_high_score() = 0;
  virtual void save_high_score(std::uint32_t score) = 0;
};

class InMemoryStorage final : public HighScoreStorage {
 public:
  explicit InMemoryStorage(std::uint32_t initial_high_score = 0u) noexcept
      : high_score_(initial_high_score) {}

  [[nodiscard]] std::uint32_t load_high_score() override { return high_score_; }
  void save_high_score(std::uint32_t score) override { high_score_ = score; }

  [[nodiscard]] std::uint32_t peek() const noexcept { return high_score_; }

 private:
  std::uint32_t high_score_ = 0u;
};

class WebLocalStorage final : public HighScoreStorage {
 public:
  static constexpr std::string_view kDefaultStorageKey = "breakout.high_score";

  explicit WebLocalStorage(std::string storage_key = std::string(kDefaultStorageKey));

  [[nodiscard]] std::uint32_t load_high_score() override;
  void save_high_score(std::uint32_t score) override;

  [[nodiscard]] std::string_view storage_key() const noexcept { return storage_key_; }

 private:
  std::string storage_key_;
  std::uint32_t fallback_score_ = 0u;
};

}  // namespace breakout::game

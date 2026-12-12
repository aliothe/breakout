#pragma once

#include <cstdint>
#include <iosfwd>
#include <string_view>

namespace breakout::fx {

enum class Waveform : int {
  Sine = 0,
  Square = 1,
  Triangle = 2,
  Sawtooth = 3,
  Noise = 4,
};

[[nodiscard]] constexpr std::string_view to_string(Waveform waveform) noexcept {
  switch (waveform) {
    case Waveform::Sine:
      return "Sine";
    case Waveform::Square:
      return "Square";
    case Waveform::Triangle:
      return "Triangle";
    case Waveform::Sawtooth:
      return "Sawtooth";
    case Waveform::Noise:
      return "Noise";
  }
  return "Unknown";
}

std::ostream& operator<<(std::ostream& os, Waveform waveform);

enum class SoundEvent : int {
  PaddleBounce = 0,
  BrickHit = 1,
  SteelClank = 2,
  PowerUpPickup = 3,
  LifeLost = 4,
  LevelClear = 5,
  GameOver = 6,
  Victory = 7,
};

[[nodiscard]] constexpr std::string_view to_string(SoundEvent event) noexcept {
  switch (event) {
    case SoundEvent::PaddleBounce:
      return "PaddleBounce";
    case SoundEvent::BrickHit:
      return "BrickHit";
    case SoundEvent::SteelClank:
      return "SteelClank";
    case SoundEvent::PowerUpPickup:
      return "PowerUpPickup";
    case SoundEvent::LifeLost:
      return "LifeLost";
    case SoundEvent::LevelClear:
      return "LevelClear";
    case SoundEvent::GameOver:
      return "GameOver";
    case SoundEvent::Victory:
      return "Victory";
  }
  return "Unknown";
}

std::ostream& operator<<(std::ostream& os, SoundEvent event);

struct SynthTone {
  Waveform waveform = Waveform::Sine;
  float freq_start_hz = 440.0f;
  float freq_end_hz = 440.0f;
  float duration_sec = 0.1f;
  float gain = 0.2f;
  float delay_sec = 0.0f;
};

class AudioBackend {
 public:
  virtual ~AudioBackend() = default;

  virtual void unlock() = 0;
  virtual void play_tone(Waveform waveform,
                         float freq_start_hz,
                         float freq_end_hz,
                         float duration_sec,
                         float gain,
                         float delay_sec) = 0;
};

class WebAudioBackend final : public AudioBackend {
 public:
  void unlock() override;
  void play_tone(Waveform waveform,
                 float freq_start_hz,
                 float freq_end_hz,
                 float duration_sec,
                 float gain,
                 float delay_sec) override;

  [[nodiscard]] static WebAudioBackend& default_instance() noexcept;
};

class AudioEngine {
 public:
  static constexpr std::uint32_t kMaxComboPitchStep = 12u;

  // Non-owning pointer to an AudioBackend. When nullptr (default), binds to
  // WebAudioBackend::default_instance(). Any caller-provided backend must
  // outlive this AudioEngine instance.
  explicit AudioEngine(AudioBackend* backend = nullptr) noexcept;

  // Idempotent user-gesture unlock hook. Unlocks tone dispatch and creates or
  // resumes the browser AudioContext when running under Emscripten.
  void unlock_on_user_gesture();
  [[nodiscard]] bool is_unlocked() const noexcept { return unlocked_; }

  void set_muted(bool muted) noexcept { muted_ = muted; }
  bool toggle_mute() noexcept {
    muted_ = !muted_;
    return muted_;
  }
  [[nodiscard]] bool is_muted() const noexcept { return muted_; }

  void set_master_volume(float volume) noexcept;
  [[nodiscard]] float master_volume() const noexcept { return master_volume_; }

  void play_event(SoundEvent event);
  void play_paddle_bounce(float hit_offset_norm = 0.0f);
  void play_brick_hit(std::uint32_t combo_count, bool destroyed, bool explosive = false);
  void play_steel_clank();
  void play_powerup_pickup();
  void play_life_lost();
  void play_level_clear();
  void play_game_over();
  void play_victory();

  [[nodiscard]] static float combo_brick_frequency_hz(std::uint32_t combo_count) noexcept;

 private:
  void emit_tone(const SynthTone& tone);

  AudioBackend* backend_ = nullptr;
  bool unlocked_ = false;
  bool muted_ = false;
  float master_volume_ = 1.0f;
};

}  // namespace breakout::fx

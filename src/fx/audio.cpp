#include "fx/audio.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <ostream>

namespace breakout::fx {

namespace {

// G major pentatonic climb across two+ octaves (G4 -> B6) for harmonious rapid brick hits.
constexpr std::array<float, AudioEngine::kMaxComboPitchStep + 1u> kComboPentatonicHz = {
    392.00f,   // G4
    440.00f,   // A4
    493.88f,   // B4
    587.33f,   // D5
    659.25f,   // E5
    783.99f,   // G5
    880.00f,   // A5
    987.77f,   // B5
    1174.66f,  // D6
    1318.51f,  // E6
    1567.98f,  // G6
    1760.00f,  // A6
    1975.53f,  // B6
};

}  // namespace

std::ostream& operator<<(std::ostream& os, Waveform waveform) {
  return os << to_string(waveform);
}

std::ostream& operator<<(std::ostream& os, SoundEvent event) {
  return os << to_string(event);
}

AudioEngine::AudioEngine(AudioBackend* backend) noexcept
    : backend_(backend != nullptr ? backend : &WebAudioBackend::default_instance()) {}

void AudioEngine::unlock_on_user_gesture() {
  unlocked_ = true;
  if (backend_ != nullptr) {
    backend_->unlock();
  }
}

void AudioEngine::set_master_volume(float volume) noexcept {
  if (std::isnan(volume)) {
    master_volume_ = 0.0f;
    return;
  }
  master_volume_ = std::clamp(volume, 0.0f, 1.0f);
}

float AudioEngine::combo_brick_frequency_hz(std::uint32_t combo_count) noexcept {
  const std::uint32_t clamped = std::min(combo_count, kMaxComboPitchStep);
  return kComboPentatonicHz[static_cast<std::size_t>(clamped)];
}

void AudioEngine::play_event(SoundEvent event) {
  switch (event) {
    case SoundEvent::PaddleBounce:
      play_paddle_bounce(0.0f);
      break;
    case SoundEvent::BrickHit:
      play_brick_hit(0u, true, false);
      break;
    case SoundEvent::SteelClank:
      play_steel_clank();
      break;
    case SoundEvent::PowerUpPickup:
      play_powerup_pickup();
      break;
    case SoundEvent::LifeLost:
      play_life_lost();
      break;
    case SoundEvent::LevelClear:
      play_level_clear();
      break;
    case SoundEvent::GameOver:
      play_game_over();
      break;
    case SoundEvent::Victory:
      play_victory();
      break;
  }
}

void AudioEngine::play_paddle_bounce(float hit_offset_norm) {
  const float safe_offset =
      std::isfinite(hit_offset_norm) ? std::clamp(hit_offset_norm, -1.0f, 1.0f) : 0.0f;
  const float base_hz = 280.0f + safe_offset * 70.0f;

  emit_tone(SynthTone{
      Waveform::Triangle,
      base_hz,
      base_hz * 1.45f,
      0.075f,
      0.24f,
      0.0f,
  });
  emit_tone(SynthTone{
      Waveform::Sine,
      base_hz * 2.0f,
      base_hz * 2.5f,
      0.035f,
      0.10f,
      0.0f,
  });
}

void AudioEngine::play_brick_hit(std::uint32_t combo_count, bool destroyed, bool explosive) {
  const float freq = combo_brick_frequency_hz(combo_count);

  if (destroyed) {
    emit_tone(SynthTone{
        Waveform::Square,
        freq,
        freq * 1.18f,
        0.095f,
        0.20f,
        0.0f,
    });
    emit_tone(SynthTone{
        Waveform::Triangle,
        freq * 1.5f,
        freq * 2.0f,
        0.070f,
        0.12f,
        0.015f,
    });
  } else {
    emit_tone(SynthTone{
        Waveform::Triangle,
        freq * 0.85f,
        freq * 0.72f,
        0.060f,
        0.16f,
        0.0f,
    });
  }

  if (explosive) {
    emit_tone(SynthTone{
        Waveform::Sawtooth,
        140.0f,
        42.0f,
        0.26f,
        0.26f,
        0.0f,
    });
    emit_tone(SynthTone{
        Waveform::Noise,
        900.0f,
        180.0f,
        0.22f,
        0.24f,
        0.0f,
    });
  }
}

void AudioEngine::play_steel_clank() {
  emit_tone(SynthTone{Waveform::Square, 1180.0f, 1120.0f, 0.065f, 0.14f, 0.0f});
  emit_tone(SynthTone{Waveform::Triangle, 1665.0f, 1610.0f, 0.085f, 0.16f, 0.0f});
  emit_tone(SynthTone{Waveform::Sine, 3120.0f, 2980.0f, 0.050f, 0.09f, 0.005f});
}

void AudioEngine::play_powerup_pickup() {
  emit_tone(SynthTone{Waveform::Square, 523.25f, 523.25f, 0.085f, 0.18f, 0.000f});
  emit_tone(SynthTone{Waveform::Square, 659.25f, 659.25f, 0.085f, 0.19f, 0.065f});
  emit_tone(SynthTone{Waveform::Triangle, 783.99f, 1046.50f, 0.150f, 0.22f, 0.130f});
}

void AudioEngine::play_life_lost() {
  emit_tone(SynthTone{Waveform::Sawtooth, 420.0f, 165.0f, 0.22f, 0.22f, 0.00f});
  emit_tone(SynthTone{Waveform::Square, 260.0f, 92.0f, 0.28f, 0.18f, 0.14f});
}

void AudioEngine::play_level_clear() {
  emit_tone(SynthTone{Waveform::Square, 523.25f, 523.25f, 0.10f, 0.18f, 0.000f});
  emit_tone(SynthTone{Waveform::Square, 659.25f, 659.25f, 0.10f, 0.19f, 0.085f});
  emit_tone(SynthTone{Waveform::Square, 783.99f, 783.99f, 0.10f, 0.20f, 0.170f});
  emit_tone(SynthTone{Waveform::Triangle, 1046.50f, 1046.50f, 0.26f, 0.24f, 0.255f});
}

void AudioEngine::play_game_over() {
  emit_tone(SynthTone{Waveform::Sawtooth, 440.00f, 428.00f, 0.16f, 0.19f, 0.00f});
  emit_tone(SynthTone{Waveform::Sawtooth, 392.00f, 380.00f, 0.16f, 0.19f, 0.15f});
  emit_tone(SynthTone{Waveform::Sawtooth, 349.23f, 336.00f, 0.18f, 0.19f, 0.30f});
  emit_tone(SynthTone{Waveform::Triangle, 329.63f, 220.00f, 0.38f, 0.22f, 0.46f});
}

void AudioEngine::play_victory() {
  emit_tone(SynthTone{Waveform::Square, 523.25f, 523.25f, 0.10f, 0.18f, 0.00f});
  emit_tone(SynthTone{Waveform::Square, 659.25f, 659.25f, 0.10f, 0.18f, 0.09f});
  emit_tone(SynthTone{Waveform::Square, 783.99f, 783.99f, 0.10f, 0.19f, 0.18f});
  emit_tone(SynthTone{Waveform::Square, 1046.50f, 1046.50f, 0.14f, 0.20f, 0.27f});
  emit_tone(SynthTone{Waveform::Triangle, 783.99f, 783.99f, 0.10f, 0.18f, 0.42f});
  emit_tone(SynthTone{Waveform::Triangle, 1046.50f, 1046.50f, 0.42f, 0.24f, 0.52f});
  emit_tone(SynthTone{Waveform::Sine, 1318.51f, 1318.51f, 0.42f, 0.14f, 0.52f});
}

void AudioEngine::emit_tone(const SynthTone& tone) {
  if (backend_ == nullptr || !unlocked_ || muted_ || master_volume_ <= 0.0f) {
    return;
  }
  if (!std::isfinite(tone.freq_start_hz) || !std::isfinite(tone.freq_end_hz) ||
      !std::isfinite(tone.duration_sec) || !std::isfinite(tone.gain) ||
      !std::isfinite(tone.delay_sec)) {
    return;
  }
  if (tone.freq_start_hz <= 0.0f || tone.freq_end_hz <= 0.0f ||
      tone.duration_sec <= 0.0f || tone.gain <= 0.0f || tone.delay_sec < 0.0f) {
    return;
  }

  const float scaled_gain = std::clamp(tone.gain * master_volume_, 0.0f, 1.0f);
  if (scaled_gain <= 0.0f) {
    return;
  }

  backend_->play_tone(tone.waveform,
                      tone.freq_start_hz,
                      tone.freq_end_hz,
                      tone.duration_sec,
                      scaled_gain,
                      tone.delay_sec);
}

}  // namespace breakout::fx

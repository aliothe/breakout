#include "fx/audio.hpp"
#include "test_framework.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace {

using breakout::fx::AudioBackend;
using breakout::fx::AudioEngine;
using breakout::fx::SoundEvent;
using breakout::fx::SynthTone;
using breakout::fx::Waveform;

class MockAudioBackend final : public AudioBackend {
 public:
  void unlock() override { ++unlock_calls; }

  void play_tone(Waveform waveform,
                 float freq_start_hz,
                 float freq_end_hz,
                 float duration_sec,
                 float gain,
                 float delay_sec) override {
    tones.push_back(SynthTone{
        waveform,
        freq_start_hz,
        freq_end_hz,
        duration_sec,
        gain,
        delay_sec,
    });
  }

  void clear() { tones.clear(); }

  std::uint32_t unlock_calls = 0u;
  std::vector<SynthTone> tones;
};

void expect_all_tones_valid(const std::vector<SynthTone>& tones) {
  EXPECT_TRUE(!tones.empty());
  for (const auto& t : tones) {
    EXPECT_TRUE(std::isfinite(t.freq_start_hz) && t.freq_start_hz > 0.0f);
    EXPECT_TRUE(std::isfinite(t.freq_end_hz) && t.freq_end_hz > 0.0f);
    EXPECT_TRUE(std::isfinite(t.duration_sec) && t.duration_sec > 0.0f);
    EXPECT_TRUE(std::isfinite(t.gain) && t.gain > 0.0f && t.gain <= 1.0f);
    EXPECT_TRUE(std::isfinite(t.delay_sec) && t.delay_sec >= 0.0f);
  }
}

TEST_CASE(audio_unlock_gating_and_forwarding) {
  MockAudioBackend mock;
  AudioEngine engine(&mock);

  EXPECT_TRUE(!engine.is_unlocked());
  EXPECT_TRUE(!engine.is_muted());
  EXPECT_NEAR(engine.master_volume(), 1.0f, 1e-6f);

  // Before user gesture unlock, playback is gated and emits nothing.
  engine.play_paddle_bounce(0.0f);
  engine.play_brick_hit(1u, true, false);
  engine.play_powerup_pickup();
  EXPECT_EQ(mock.unlock_calls, 0u);
  EXPECT_EQ(mock.tones.size(), std::size_t{0});

  // Unlocking forwards to backend and enables SFX playback.
  engine.unlock_on_user_gesture();
  EXPECT_TRUE(engine.is_unlocked());
  EXPECT_EQ(mock.unlock_calls, 1u);

  engine.play_paddle_bounce(0.0f);
  EXPECT_TRUE(!mock.tones.empty());

  // Calling unlock_on_user_gesture again is safe and forwards for browser resume.
  engine.unlock_on_user_gesture();
  EXPECT_TRUE(engine.is_unlocked());
  EXPECT_EQ(mock.unlock_calls, 2u);
}

TEST_CASE(audio_mute_toggle_and_volume_clamping_scaling) {
  MockAudioBackend mock;
  AudioEngine engine(&mock);
  engine.unlock_on_user_gesture();

  // Baseline unmuted at volume 1.0
  engine.play_steel_clank();
  expect_all_tones_valid(mock.tones);
  const float baseline_gain = mock.tones[0].gain;

  // Muting suppresses all SFX
  engine.set_muted(true);
  EXPECT_TRUE(engine.is_muted());
  mock.clear();
  engine.play_steel_clank();
  engine.play_brick_hit(2u, true, true);
  engine.play_victory();
  EXPECT_EQ(mock.tones.size(), std::size_t{0});

  // toggle_mute unmutes and restores playback
  EXPECT_TRUE(!engine.toggle_mute());
  EXPECT_TRUE(!engine.is_muted());
  engine.play_steel_clank();
  EXPECT_TRUE(!mock.tones.empty());

  // toggle_mute re-mutes
  EXPECT_TRUE(engine.toggle_mute());
  EXPECT_TRUE(engine.is_muted());
  engine.set_muted(false);

  // Volume clamping checks (negative, >1, NaN, +/-inf)
  engine.set_master_volume(-0.5f);
  EXPECT_NEAR(engine.master_volume(), 0.0f, 1e-6f);
  mock.clear();
  engine.play_steel_clank();
  EXPECT_EQ(mock.tones.size(), std::size_t{0});

  engine.set_master_volume(std::numeric_limits<float>::quiet_NaN());
  EXPECT_NEAR(engine.master_volume(), 0.0f, 1e-6f);

  engine.set_master_volume(std::numeric_limits<float>::infinity());
  EXPECT_NEAR(engine.master_volume(), 1.0f, 1e-6f);

  engine.set_master_volume(2.75f);
  EXPECT_NEAR(engine.master_volume(), 1.0f, 1e-6f);

  // Half volume scales emitted gains by 0.5
  engine.set_master_volume(0.5f);
  EXPECT_NEAR(engine.master_volume(), 0.5f, 1e-6f);
  mock.clear();
  engine.play_steel_clank();
  expect_all_tones_valid(mock.tones);
  EXPECT_NEAR(mock.tones[0].gain, baseline_gain * 0.5f, 1e-5f);
}

TEST_CASE(audio_paddle_bounce_offset_pitch_shift_and_clamping) {
  MockAudioBackend mock;
  AudioEngine engine(&mock);
  engine.unlock_on_user_gesture();

  engine.play_paddle_bounce(-1.0f);
  expect_all_tones_valid(mock.tones);
  const float left_hz = mock.tones[0].freq_start_hz;

  mock.clear();
  engine.play_paddle_bounce(0.0f);
  expect_all_tones_valid(mock.tones);
  const float center_hz = mock.tones[0].freq_start_hz;

  mock.clear();
  engine.play_paddle_bounce(1.0f);
  expect_all_tones_valid(mock.tones);
  const float right_hz = mock.tones[0].freq_start_hz;

  EXPECT_TRUE(left_hz < center_hz);
  EXPECT_TRUE(center_hz < right_hz);

  // Out-of-range offsets clamp cleanly; NaN falls back to center.
  mock.clear();
  engine.play_paddle_bounce(-10.0f);
  EXPECT_NEAR(mock.tones[0].freq_start_hz, left_hz, 1e-4f);

  mock.clear();
  engine.play_paddle_bounce(10.0f);
  EXPECT_NEAR(mock.tones[0].freq_start_hz, right_hz, 1e-4f);

  mock.clear();
  engine.play_paddle_bounce(std::numeric_limits<float>::quiet_NaN());
  EXPECT_NEAR(mock.tones[0].freq_start_hz, center_hz, 1e-4f);
}

TEST_CASE(audio_brick_hit_combo_pitch_escalation_cap_and_explosive) {
  MockAudioBackend mock;
  AudioEngine engine(&mock);
  engine.unlock_on_user_gesture();

  // Strictly increasing pentatonic climb up to kMaxComboPitchStep, then capped.
  float prev_hz = 0.0f;
  for (std::uint32_t c = 0u; c <= AudioEngine::kMaxComboPitchStep; ++c) {
    const float hz = AudioEngine::combo_brick_frequency_hz(c);
    EXPECT_TRUE(hz > prev_hz);
    prev_hz = hz;

    mock.clear();
    engine.play_brick_hit(c, true, false);
    expect_all_tones_valid(mock.tones);
    EXPECT_NEAR(mock.tones[0].freq_start_hz, hz, 1e-4f);
  }

  const float cap_hz = AudioEngine::combo_brick_frequency_hz(AudioEngine::kMaxComboPitchStep);
  EXPECT_NEAR(AudioEngine::combo_brick_frequency_hz(AudioEngine::kMaxComboPitchStep + 1u),
              cap_hz,
              1e-4f);
  EXPECT_NEAR(AudioEngine::combo_brick_frequency_hz(1000u), cap_hz, 1e-4f);

  // Destroyed brick emits richer multi-tone transient than a non-destroyed chip hit.
  mock.clear();
  engine.play_brick_hit(3u, false, false);
  expect_all_tones_valid(mock.tones);
  const std::size_t chip_count = mock.tones.size();

  mock.clear();
  engine.play_brick_hit(3u, true, false);
  expect_all_tones_valid(mock.tones);
  const std::size_t destroy_count = mock.tones.size();
  EXPECT_TRUE(destroy_count > chip_count);

  // Explosive brick adds a low boom and a Noise burst.
  mock.clear();
  engine.play_brick_hit(3u, true, true);
  expect_all_tones_valid(mock.tones);
  EXPECT_TRUE(mock.tones.size() > destroy_count);

  bool has_noise = false;
  bool has_low_boom = false;
  for (const auto& t : mock.tones) {
    if (t.waveform == Waveform::Noise) {
      has_noise = true;
    }
    if (t.waveform == Waveform::Sawtooth && t.freq_end_hz < t.freq_start_hz &&
        t.freq_end_hz < 100.0f) {
      has_low_boom = true;
    }
  }
  EXPECT_TRUE(has_noise);
  EXPECT_TRUE(has_low_boom);
}

TEST_CASE(audio_all_arcade_sfx_structure_and_event_dispatch) {
  MockAudioBackend mock;
  AudioEngine engine(&mock);
  engine.unlock_on_user_gesture();

  // Steel clank: high metallic harmonics
  mock.clear();
  engine.play_steel_clank();
  expect_all_tones_valid(mock.tones);
  EXPECT_TRUE(mock.tones.size() >= std::size_t{2});
  EXPECT_TRUE(mock.tones[0].freq_start_hz >= 1000.0f);

  // Power-up pickup: rising 3-note arpeggio
  mock.clear();
  engine.play_powerup_pickup();
  expect_all_tones_valid(mock.tones);
  EXPECT_EQ(mock.tones.size(), std::size_t{3});
  EXPECT_TRUE(mock.tones[0].freq_start_hz < mock.tones[1].freq_start_hz);
  EXPECT_TRUE(mock.tones[1].freq_start_hz < mock.tones[2].freq_start_hz);
  EXPECT_TRUE(mock.tones[0].delay_sec < mock.tones[1].delay_sec);
  EXPECT_TRUE(mock.tones[1].delay_sec < mock.tones[2].delay_sec);

  // Life lost: descending synth sweep
  mock.clear();
  engine.play_life_lost();
  expect_all_tones_valid(mock.tones);
  EXPECT_TRUE(mock.tones[0].freq_end_hz < mock.tones[0].freq_start_hz);

  // Level clear: upbeat 4-note ascending arpeggio
  mock.clear();
  engine.play_level_clear();
  expect_all_tones_valid(mock.tones);
  EXPECT_EQ(mock.tones.size(), std::size_t{4});
  for (std::size_t i = 1; i < mock.tones.size(); ++i) {
    EXPECT_TRUE(mock.tones[i].freq_start_hz > mock.tones[i - 1].freq_start_hz);
    EXPECT_TRUE(mock.tones[i].delay_sec > mock.tones[i - 1].delay_sec);
  }

  // Game over: descending minor cadence
  mock.clear();
  engine.play_game_over();
  expect_all_tones_valid(mock.tones);
  EXPECT_TRUE(mock.tones.size() >= std::size_t{3});
  EXPECT_TRUE(mock.tones.front().freq_start_hz > mock.tones.back().freq_end_hz);

  // Victory: celebratory multi-note fanfare
  mock.clear();
  engine.play_victory();
  expect_all_tones_valid(mock.tones);
  EXPECT_TRUE(mock.tones.size() >= std::size_t{5});

  // Event-enum dispatch works for all 8 SoundEvent values
  constexpr SoundEvent kAllEvents[] = {
      SoundEvent::PaddleBounce,
      SoundEvent::BrickHit,
      SoundEvent::SteelClank,
      SoundEvent::PowerUpPickup,
      SoundEvent::LifeLost,
      SoundEvent::LevelClear,
      SoundEvent::GameOver,
      SoundEvent::Victory,
  };
  for (const SoundEvent ev : kAllEvents) {
    mock.clear();
    engine.play_event(ev);
    expect_all_tones_valid(mock.tones);
  }
}

TEST_CASE(audio_default_web_backend_native_fallback_is_safe) {
  AudioEngine default_engine;
  default_engine.unlock_on_user_gesture();
  EXPECT_TRUE(default_engine.is_unlocked());

  default_engine.play_paddle_bounce(0.25f);
  default_engine.play_brick_hit(4u, true, true);
  default_engine.play_steel_clank();
  default_engine.play_powerup_pickup();
  default_engine.play_life_lost();
  default_engine.play_level_clear();
  default_engine.play_game_over();
  default_engine.play_victory();
}

}  // namespace

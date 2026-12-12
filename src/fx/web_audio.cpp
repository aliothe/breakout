#include "fx/audio.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>

EM_JS(void, breakout_web_audio_unlock, (), {
  try {
    if (typeof window === "undefined") {
      return;
    }
    var AudioCtx = window.AudioContext || window.webkitAudioContext;
    if (!AudioCtx) {
      return;
    }
    var state = window.__breakoutAudio;
    if (!state) {
      state = { ctx: null, noiseBuffer: null };
      window.__breakoutAudio = state;
    }
    if (!state.ctx || state.ctx.state === "closed") {
      state.ctx = new AudioCtx();
      state.noiseBuffer = null;
    }
    if (state.ctx.state === "suspended" && typeof state.ctx.resume === "function") {
      var p = state.ctx.resume();
      if (p && typeof p.catch === "function") {
        p.catch(function() {});
      }
    }
  } catch (err) {
  }
})

EM_JS(void,
      breakout_web_audio_play_tone,
      (int waveform_id,
       float freq_start_hz,
       float freq_end_hz,
       float duration_sec,
       float gain_val,
       float delay_sec),
      {
        try {
          if (typeof window === "undefined") {
            return;
          }
          var state = window.__breakoutAudio;
          if (!state || !state.ctx || state.ctx.state === "closed") {
            return;
          }
          var ctx = state.ctx;
          if (ctx.state !== "running") {
            if (ctx.state === "suspended" && typeof ctx.resume === "function") {
              var rp = ctx.resume();
              if (rp && typeof rp.catch === "function") {
                rp.catch(function() {});
              }
            }
            return;
          }
          if (!Number.isFinite(freq_start_hz) || !Number.isFinite(freq_end_hz) ||
              !Number.isFinite(duration_sec) || !Number.isFinite(gain_val) ||
              !Number.isFinite(delay_sec)) {
            return;
          }

          var f0 = Math.max(20.0, Math.min(20000.0, freq_start_hz));
          var f1 = Math.max(20.0, Math.min(20000.0, freq_end_hz));
          var dur = Math.max(0.005, Math.min(4.0, duration_sec));
          var amp = Math.max(0.0001, Math.min(1.0, gain_val));
          var del = Math.max(0.0, delay_sec);

          var t0 = ctx.currentTime + del;
          var t1 = t0 + dur;
          var attack = Math.min(0.008, dur * 0.25);

          var gainNode = ctx.createGain();
          gainNode.gain.setValueAtTime(0.0001, t0);
          gainNode.gain.linearRampToValueAtTime(amp, t0 + attack);
          gainNode.gain.exponentialRampToValueAtTime(0.0001, t1);
          gainNode.connect(ctx.destination);

          if (waveform_id === 4) {
            if (!state.noiseBuffer) {
              var sampleRate = ctx.sampleRate || 44100;
              var frameCount = Math.max(1024, Math.floor(sampleRate * 0.5));
              var buffer = ctx.createBuffer(1, frameCount, sampleRate);
              var data = buffer.getChannelData(0);
              for (var i = 0; i < frameCount; ++i) {
                data[i] = Math.random() * 2.0 - 1.0;
              }
              state.noiseBuffer = buffer;
            }
            var src = ctx.createBufferSource();
            src.buffer = state.noiseBuffer;
            src.loop = true;

            var filter = ctx.createBiquadFilter();
            filter.type = "lowpass";
            filter.frequency.setValueAtTime(f0, t0);
            if (Math.abs(f1 - f0) > 0.01) {
              filter.frequency.exponentialRampToValueAtTime(f1, t1);
            }

            src.connect(filter);
            filter.connect(gainNode);
            src.onended = function() {
              try {
                src.disconnect();
                filter.disconnect();
                gainNode.disconnect();
              } catch (e) {
              }
            };
            src.start(t0);
            src.stop(t1 + 0.01);
          } else {
            var types = ["sine", "square", "triangle", "sawtooth"];
            var osc = ctx.createOscillator();
            osc.type = types[waveform_id] || "sine";
            osc.frequency.setValueAtTime(f0, t0);
            if (Math.abs(f1 - f0) > 0.01) {
              osc.frequency.exponentialRampToValueAtTime(f1, t1);
            }
            osc.connect(gainNode);
            osc.onended = function() {
              try {
                osc.disconnect();
                gainNode.disconnect();
              } catch (e) {
              }
            };
            osc.start(t0);
            osc.stop(t1 + 0.01);
          }
        } catch (err) {
        }
      })
#endif  // __EMSCRIPTEN__

namespace breakout::fx {

void WebAudioBackend::unlock() {
#ifdef __EMSCRIPTEN__
  breakout_web_audio_unlock();
#endif
}

void WebAudioBackend::play_tone(Waveform waveform,
                                float freq_start_hz,
                                float freq_end_hz,
                                float duration_sec,
                                float gain,
                                float delay_sec) {
#ifdef __EMSCRIPTEN__
  breakout_web_audio_play_tone(static_cast<int>(waveform),
                               freq_start_hz,
                               freq_end_hz,
                               duration_sec,
                               gain,
                               delay_sec);
#else
  (void)waveform;
  (void)freq_start_hz;
  (void)freq_end_hz;
  (void)duration_sec;
  (void)gain;
  (void)delay_sec;
#endif
}

WebAudioBackend& WebAudioBackend::default_instance() noexcept {
  static WebAudioBackend instance;
  return instance;
}

}  // namespace breakout::fx

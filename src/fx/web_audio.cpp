#include "fx/audio.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>

EM_JS(void, breakout_web_audio_unlock, (), {
  try {
    if (typeof window === "undefined") {
      return;
    }

    var state = window.__breakoutAudio;
    if (!state) {
      state = {
        ctx: null,
        noiseBuffer: null,
        primed: false,
        legacyEl: null,
        visibilityBound: false
      };
      window.__breakoutAudio = state;
    }

    // Modern iOS Safari (16.4+) defaults Web Audio to "ambient", which is muted by
    // the physical Ring/Silent switch. Switching to "playback" routes game SFX
    // through the media channel like native iOS games.
    try {
      if (typeof navigator !== "undefined" && navigator.audioSession &&
          navigator.audioSession.type !== "playback") {
        navigator.audioSession.type = "playback";
      }
    } catch (sessionErr) {
    }

    // Legacy iOS (< 16.4) fallback when AudioSession API is unavailable: a one-shot
    // silent <audio> playback inside a user gesture promotes the audio session.
    try {
      var hasAudioSession = typeof navigator !== "undefined" && !!navigator.audioSession;
      var ua = (typeof navigator !== "undefined" && navigator.userAgent) ? navigator.userAgent : "";
      var isIOS = /iPad|iPhone|iPod/.test(ua) ||
                  (typeof navigator !== "undefined" && navigator.platform === "MacIntel" &&
                   navigator.maxTouchPoints > 1);
      if (!hasAudioSession && isIOS && !state.legacyEl && typeof document !== "undefined") {
        var el = document.createElement("audio");
        el.setAttribute("playsinline", "");
        el.setAttribute("x-webkit-airplay", "deny");
        el.preload = "auto";
        el.src = "data:audio/wav;base64,UklGRnQAAABXQVZFZm10IBAAAAABAAEAQB8AAEAfAAABAAgAZGF0YVAAAACAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgA==";
        state.legacyEl = el;
        var playPromise = el.play();
        if (playPromise && typeof playPromise.catch === "function") {
          playPromise.catch(function() {
            state.legacyEl = null;
          });
        }
      }
    } catch (legacyErr) {
    }

    var AudioCtx = window.AudioContext || window.webkitAudioContext;
    if (!AudioCtx) {
      return;
    }

    if (!state.ctx || state.ctx.state === "closed") {
      state.ctx = new AudioCtx();
      state.noiseBuffer = null;
      state.primed = false;
    }

    var ctx = state.ctx;
    if (!state.visibilityBound && typeof document !== "undefined") {
      state.visibilityBound = true;
      document.addEventListener("visibilitychange", function() {
        if (!document.hidden && state.ctx && state.ctx.state !== "running") {
          state.primed = false;
        }
      });
    }

    // Resume handles both "suspended" and iOS-specific "interrupted" states.
    if (ctx.state !== "running" && typeof ctx.resume === "function") {
      var p = ctx.resume();
      if (p && typeof p.catch === "function") {
        p.catch(function() {});
      }
    }

    // Play a 1-sample silent buffer synchronously inside the user gesture to wake
    // iOS WebKit's audio hardware immediately.
    if (!state.primed || ctx.state !== "running") {
      try {
        var silentBuf = ctx.createBuffer(1, 1, 22050);
        var silentSrc = ctx.createBufferSource();
        silentSrc.buffer = silentBuf;
        silentSrc.connect(ctx.destination);
        silentSrc.start(0);
        state.primed = true;
      } catch (primeErr) {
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
            if (typeof ctx.resume === "function") {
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

#include "game/storage.hpp"

#include <utility>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#include <stdint.h>

#include <limits>

EM_JS(double, breakout_web_storage_load_high_score, (const char* key_ptr), {
  try {
    if (typeof window === "undefined" || !window.localStorage) {
      return -1.0;
    }
    var key = "breakout.high_score";
    if (key_ptr !== 0) {
      if (typeof UTF8ToString === "function") {
        key = UTF8ToString(key_ptr);
      } else if (typeof HEAPU8 !== "undefined") {
        var chars = [];
        for (var i = key_ptr; HEAPU8[i] !== 0; ++i) {
          chars.push(String.fromCharCode(HEAPU8[i]));
        }
        key = chars.join("");
      }
    }
    var raw = window.localStorage.getItem(key);
    if (raw === null || raw === "") {
      return -1.0;
    }
    var parsed = Number(raw);
    if (!Number.isFinite(parsed) || parsed < 0) {
      return -1.0;
    }
    if (parsed > 4294967295) {
      return 4294967295;
    }
    return Math.floor(parsed);
  } catch (err) {
    return -1.0;
  }
})

EM_JS(void, breakout_web_storage_save_high_score, (const char* key_ptr, uint32_t score), {
  try {
    if (typeof window === "undefined" || !window.localStorage) {
      return;
    }
    var key = "breakout.high_score";
    if (key_ptr !== 0) {
      if (typeof UTF8ToString === "function") {
        key = UTF8ToString(key_ptr);
      } else if (typeof HEAPU8 !== "undefined") {
        var chars = [];
        for (var i = key_ptr; HEAPU8[i] !== 0; ++i) {
          chars.push(String.fromCharCode(HEAPU8[i]));
        }
        key = chars.join("");
      }
    }
    window.localStorage.setItem(key, String(score >>> 0));
  } catch (err) {
  }
})
#endif  // __EMSCRIPTEN__

namespace breakout::game {

WebLocalStorage::WebLocalStorage(std::string storage_key)
    : storage_key_(storage_key.empty() ? std::string(kDefaultStorageKey)
                                       : std::move(storage_key)) {}

std::uint32_t WebLocalStorage::load_high_score() {
#ifdef __EMSCRIPTEN__
  const double loaded = breakout_web_storage_load_high_score(storage_key_.c_str());
  if (loaded >= 0.0 &&
      loaded <= static_cast<double>(std::numeric_limits<std::uint32_t>::max())) {
    fallback_score_ = static_cast<std::uint32_t>(loaded);
  }
#endif
  return fallback_score_;
}

void WebLocalStorage::save_high_score(std::uint32_t score) {
  fallback_score_ = score;
#ifdef __EMSCRIPTEN__
  breakout_web_storage_save_high_score(storage_key_.c_str(), score);
#endif
}

}  // namespace breakout::game

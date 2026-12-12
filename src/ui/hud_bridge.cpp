#include "ui/hud_bridge.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>

EM_JS(void, breakout_dom_hud_update, (const char* json_ptr), {
  try {
    if (typeof window === "undefined" || typeof window.__breakoutHudUpdate !== "function") {
      return;
    }
    var jsonStr = "";
    if (typeof UTF8ToString === "function") {
      jsonStr = UTF8ToString(json_ptr);
    } else if (typeof HEAPU8 !== "undefined") {
      var bytes = [];
      var ptr = json_ptr;
      while (HEAPU8[ptr] !== 0) {
        bytes.push(HEAPU8[ptr++]);
      }
      jsonStr = new TextDecoder("utf-8").decode(new Uint8Array(bytes));
    }
    if (jsonStr.length > 0) {
      window.__breakoutHudUpdate(jsonStr);
    }
  } catch (err) {
  }
})
#endif  // __EMSCRIPTEN__

namespace breakout::ui {

namespace {

void append_json_escaped(std::ostringstream& oss, std::string_view text) {
  oss << '"';
  for (const char ch : text) {
    switch (ch) {
      case '"':
        oss << "\\\"";
        break;
      case '\\':
        oss << "\\\\";
        break;
      case '\n':
        oss << "\\n";
        break;
      case '\r':
        oss << "\\r";
        break;
      case '\t':
        oss << "\\t";
        break;
      default: {
        const auto uch = static_cast<unsigned char>(ch);
        if (uch >= 0x20u) {
          oss << ch;
        }
        break;
      }
    }
  }
  oss << '"';
}

[[nodiscard]] std::string_view powerup_css_key(game::PowerUpKind kind) noexcept {
  switch (kind) {
    case game::PowerUpKind::MultiBall:
      return "multiball";
    case game::PowerUpKind::WidePaddle:
      return "wide";
    case game::PowerUpKind::StickyPaddle:
      return "sticky";
    case game::PowerUpKind::SlowMo:
      return "slowmo";
    case game::PowerUpKind::PiercingBall:
      return "piercing";
  }
  return "unknown";
}

}  // namespace

HudSnapshot build_hud_snapshot(const game::BreakoutSession& session) {
  HudSnapshot snap{};
  const auto& st = session.state();
  const auto& pu = session.powerups();

  snap.phase = st.phase();
  snap.score = st.score();
  snap.high_score = st.high_score();
  snap.combo = st.combo();
  snap.combo_multiplier = st.combo_multiplier();
  snap.lives = st.lives();
  snap.max_lives = st.max_lives();
  snap.level_index = st.level_index();
  snap.level_count = session.level_count();
  snap.level_name = std::string(session.current_level_name());

  snap.level_names.reserve(snap.level_count);
  for (std::size_t i = 0; i < snap.level_count; ++i) {
    snap.level_names.emplace_back(session.level_name_at(i));
  }

  constexpr std::array<game::PowerUpKind, 4> kTimedKinds = {
      game::PowerUpKind::WidePaddle,
      game::PowerUpKind::StickyPaddle,
      game::PowerUpKind::SlowMo,
      game::PowerUpKind::PiercingBall,
  };
  for (const game::PowerUpKind kind : kTimedKinds) {
    if (!pu.is_active(kind)) {
      continue;
    }
    const float rem = pu.remaining_seconds(kind);
    const float dur = pu.duration_seconds(kind);
    const float scaled = std::max(1.0f, std::ceil(rem * 10.0f - 1e-4f));
    const auto tenths = static_cast<std::uint32_t>(scaled);

    snap.active_powerups.push_back(ActivePowerUpHud{
        kind,
        game::powerup_kind_name(kind),
        rem,
        dur,
        tenths,
        pu.is_expiring_soon(kind),
    });
  }

  snap.muted = session.is_muted();
  snap.bloom_enabled = session.effective_bloom_enabled();
  snap.reduced_motion = session.reduced_motion();
  return snap;
}

std::string serialize_hud_snapshot_json(const HudSnapshot& snapshot) {
  std::ostringstream oss;
  oss << '{';
  oss << "\"phase\":";
  append_json_escaped(oss, game::to_string(snapshot.phase));
  oss << ",\"score\":" << snapshot.score;
  oss << ",\"highScore\":" << snapshot.high_score;
  oss << ",\"combo\":" << snapshot.combo;
  oss << ",\"comboMultiplier\":" << snapshot.combo_multiplier;
  oss << ",\"lives\":" << snapshot.lives;
  oss << ",\"maxLives\":" << snapshot.max_lives;
  oss << ",\"levelIndex\":" << snapshot.level_index;
  oss << ",\"levelCount\":" << snapshot.level_count;
  oss << ",\"levelName\":";
  append_json_escaped(oss, snapshot.level_name);

  oss << ",\"levelNames\":[";
  for (std::size_t i = 0; i < snapshot.level_names.size(); ++i) {
    if (i > 0) {
      oss << ',';
    }
    append_json_escaped(oss, snapshot.level_names[i]);
  }
  oss << ']';

  oss << ",\"powerups\":[";
  for (std::size_t i = 0; i < snapshot.active_powerups.size(); ++i) {
    if (i > 0) {
      oss << ',';
    }
    const auto& p = snapshot.active_powerups[i];
    const auto dur_tenths =
        static_cast<std::uint32_t>(std::max(1.0f, std::round(p.duration_seconds * 10.0f)));
    oss << "{\"id\":";
    append_json_escaped(oss, powerup_css_key(p.kind));
    oss << ",\"name\":";
    append_json_escaped(oss, p.name);
    oss << ",\"remainingTenths\":" << p.remaining_tenths;
    oss << ",\"durationTenths\":" << dur_tenths;
    oss << ",\"expiringSoon\":" << (p.expiring_soon ? "true" : "false") << '}';
  }
  oss << ']';

  oss << ",\"muted\":" << (snapshot.muted ? "true" : "false");
  oss << ",\"bloomEnabled\":" << (snapshot.bloom_enabled ? "true" : "false");
  oss << ",\"reducedMotion\":" << (snapshot.reduced_motion ? "true" : "false");
  oss << '}';
  return oss.str();
}

void HudBridge::push_snapshot(const HudSnapshot& snapshot) {
  last_snapshot_ = snapshot;
  has_synced_ = true;
  ++push_count_;

#ifdef __EMSCRIPTEN__
  const std::string json = serialize_hud_snapshot_json(snapshot);
  breakout_dom_hud_update(json.c_str());
#endif
}

bool HudBridge::sync(const game::BreakoutSession& session) {
  const HudSnapshot current = build_hud_snapshot(session);
  if (has_synced_ && current == last_snapshot_) {
    return false;
  }
  push_snapshot(current);
  return true;
}

void HudBridge::force_sync(const game::BreakoutSession& session) {
  push_snapshot(build_hud_snapshot(session));
}

}  // namespace breakout::ui

# WebGL2 Breakout (C++20 / Emscripten)

A modern neon arcade Breakout game built in **C++20** and compiled to **WebAssembly** with **Emscripten** and **WebGL2 / OpenGL ES 3.00**—with zero external art or audio asset files and a portable core library fully covered by native C++ unit tests.

## Highlights

- **Instanced WebGL2 SDF Renderer**: Single-pass instanced rendering of rounded rectangles and circles using GLSL ES 3.00 signed distance fields (`fwidth` anti-aliasing, crisp inner neon rims, outer glow, and letterboxed `800x600` virtual coordinates at full `devicePixelRatio`).
- **120 Hz Swept Collision Physics**: Fixed-timestep accumulator with render interpolation, exact Minkowski rounded-box swept circle-vs-AABB continuous collision detection (anti-tunneling), accurate corner normals, simultaneous brick-seam handling, paddle hit-offset bounce modulation, and minimum vertical velocity clamping to prevent horizontal soft-locks.
- **5-Level Neon Campaign & Brick Tiers**: Declarative ASCII level loader with 6 brick kinds—`Normal` (1 HP), `Armored` (2 HP), `Heavy` (3 HP), unbreakable `Steel`, chain-reacting `Explosive` (3×3 BFS blast), and high-value `Bonus` bricks.
- **5 Arcade Power-Ups**:
  - **Multi-Ball** — splits an active ball into up to 2 extra balls at ±25° (capped at 6 active balls)
  - **Wide Paddle** — expands paddle width by 1.45× for 14 s
  - **Sticky Paddle** — catches balls on contact for aimed re-launch for 15 s (auto-releases on expiration)
  - **Slow-Mo** — slows ball speed to 0.68× for 10 s
  - **Piercing Ball** — slices straight through breakable bricks (once per pass) while still bouncing off Steel for 10 s
- **Visual Juice & Post-Processing**:
  - Zero-allocation 512-slot particle pool (brick shatter shards, explosive sparks, paddle sparks, ball embers, power-up bursts)
  - Trauma-squared camera shake and brief explosive hit-stop
  - Offscreen `GL_RGBA8` FBO + half-resolution separable 9-tap Gaussian **BloomPass** with highlight compression, automatic resize, and full WebGL2 context loss/restore support
- **Procedural Web Audio Synthesizer**: Zero external audio files—generates arcade SFX on the fly via Web Audio API oscillators, click-free envelopes, filtered white noise, and a G-major pentatonic combo pitch climb.
- **Responsive HUD, Menus & Accessibility**: Clean DOM HUD overlay (score, persistent `localStorage` high score, combo multiplier, lives, active power-up timers with expiration blink), level-select Title / Pause / Level Clear / Victory / Game Over menus, and **Mute**, **Bloom**, and **Reduced Motion** toggles.

---

## Controls

| Input | Action |
| :--- | :--- |
| **Left / Right Arrow** or **A / D** | Move paddle |
| **Mouse move** / **Touch drag** | Steer paddle directly to pointer position |
| **Space** / **Left Click** / **Tap** | Launch docked ball, start game, advance level, or retry |
| **P** or **Escape** | Pause / resume gameplay |
| **M** | Toggle audio mute |
| **B** | Toggle neon bloom post-processing |
| **HUD & Menu Buttons** | Select starting level (1–5), Start, Resume, Restart, Next Level, Title, Mute, Bloom, and Reduced Motion |

> **Reduced Motion**: Disables camera shake, hit-stop freezes, ball ember trails, and bloom post-processing while scaling particle bursts down cleanly.

---

## Architecture & Directory Layout

Gameplay logic, physics, levels, power-ups, particles, camera FX, audio dispatch, and HUD state live in the portable **`breakout_core`** static library so they compile and run natively with strict warnings (`-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror`) under CTest. Browser-specific WebGL2, DOM, input, Web Audio, and `localStorage` bridges are cleanly isolated for **`breakout_wasm`**.

```text
.
├── CMakeLists.txt             # Portable breakout_core + breakout_wasm (Emscripten) + breakout_tests (native)
├── web/
│   └── shell.html             # Emscripten HTML5 shell, responsive neon HUD bar, and modal menus
├── src/
│   ├── main.cpp               # Emscripten main loop, WebGL2 + BloomPass render pass, UI exports
│   ├── engine/
│   │   ├── version.hpp        # Virtual 800x600 playfield & 120 Hz fixed-timestep constants
│   │   ├── math.{hpp,cpp}     # Vec2, Color, Mat4 orthographic projection, letterboxing, screen->virtual
│   │   ├── game_loop.{hpp,cpp}# Fixed-timestep accumulator with clamp & interpolation alpha
│   │   ├── input.{hpp,cpp}    # Portable InputState / InputSnapshot (keyboard, pointer, shortcuts)
│   │   ├── render_types.hpp   # Tightly-packed 48-byte ShapeInstance & ShapeBatch
│   │   ├── render_batch.cpp   # ShapeBatch builder (rounded rects, circles)
│   │   ├── webgl_context.*    # Emscripten WebGL2 context lifecycle, DPR sync, context lost/restored
│   │   ├── shader.{hpp,cpp}   # RAII GLSL ES 3.00 ShaderProgram compiler/linker
│   │   ├── sdf_renderer.*     # Instanced WebGL2 SDF renderer with VBO orphaning
│   │   └── web_input.*        # Browser keyboard, mouse, and touch event bridge
│   ├── game/
│   │   ├── physics.{hpp,cpp}  # Paddle, Ball, BallTrail, Minkowski swept CCD, piercing & sticky catch
│   │   ├── levels.{hpp,cpp}   # ASCII level schema/parser, BrickGrid, BFS explosive chains, 5-level campaign
│   │   ├── game_state.*       # GamePhase state machine, scoring, combo multiplier, lives & extra-life steps
│   │   ├── powerups.{hpp,cpp} # Seeded drops, falling capsules, timed effects, Multi-Ball spawning
│   │   ├── storage.hpp        # Injectable HighScoreStorage interface & InMemoryStorage
│   │   ├── web_storage.cpp    # Emscripten localStorage bridge (with native fallback)
│   │   └── breakout_session.* # Top-level portable gameplay controller & ShapeBatch scene renderer
│   ├── fx/
│   │   ├── particles.{hpp,cpp}# Fixed-capacity 512-slot zero-allocation particle pool
│   │   ├── camera_fx.{hpp,cpp}# Trauma^2 screen shake & hit-stop controller
│   │   ├── bloom_pass.*       # GLES3 offscreen FBO + half-res ping-pong 9-tap Gaussian bloom
│   │   ├── audio.{hpp,cpp}    # AudioEngine, combo pentatonic pitch climb, injectable AudioBackend
│   │   └── web_audio.cpp      # Emscripten EM_JS procedural Web Audio synthesizer (with native no-op)
│   └── ui/
│       └── hud_bridge.*       # Dirty-checked HudSnapshot builder & Emscripten DOM HUD updater
└── tests/
    ├── test_framework.hpp     # Lightweight zero-dependency C++20 unit test harness
    ├── test_main.cpp          # Test runner entry point
    ├── test_smoke.cpp         # Core constants & module layout checks
    ├── test_renderer_math.cpp # Orthographic projection, letterboxing, ShapeBatch layout tests
    ├── test_loop_and_input.cpp# Fixed-timestep clamping/alpha & InputState edge-trigger tests
    ├── test_physics.cpp       # Swept CCD, corners, seams, anti-tunneling, paddle angles, piercing
    ├── test_levels.cpp        # Parser validation, HP tiers, steel, explosive chains, spatial queries, campaign
    ├── test_game_state.cpp    # State machine transitions, combos, extra lives, storage persistence
    ├── test_powerups.cpp      # Weighted drops, catches, timers, refresh, Multi-Ball, piercing pass tracking
    ├── test_fx.cpp            # Particle pool saturation/recycling, reduced motion, trauma shake, hit-stop
    ├── test_audio.cpp         # Audio unlock, mute, volume scaling, combo pitch cap, SFX verification
    ├── test_session.cpp       # End-to-end BreakoutSession gameplay & P2 subsystem integration tests
    └── test_hud.cpp           # HudSnapshot & toggle state verification
```

---

## Declarative ASCII Level Format

Levels are defined via `breakout::game::LevelDefinition` in `src/game/levels.hpp` using uniform-width ASCII rows validated by `parse_level_definition(...)` and positioned inside the inner brick arena (`x = [16, 784]`, `y = [56, 360]`).

### Brick Token Legend

| Token | Brick Kind | HP | Score | Behavior |
| :---: | :--- | :---: | :---: | :--- |
| `.` or ` ` | Empty | — | — | Open space |
| `N` or `1` | **Normal** | 1 | 100 | Standard neon brick (row-colored from level palette) |
| `A` or `2` | **Armored** | 2 | 200 | Chips for +25 pts and dims/shifts color when damaged |
| `H` or `3` | **Heavy** | 3 | 350 | Three-stage durability with progressive visual wear |
| `S` | **Steel** | ∞ | 0 | Unbreakable metallic blocker; does **not** block level clear |
| `E` | **Explosive** | 1 | 250 | Detonates its 3×3 neighborhood on destroy (chains cleanly via BFS) |
| `B` | **Bonus** | 1 | 500 | High-score gold brick with guaranteed power-up capsule drop |

### Starter Campaign

| # | Level Name | Grid | Base Ball Speed | Design Focus |
| :---: | :--- | :---: | :---: | :--- |
| 1 | **Neon Gateway** | 11×5 | 420 px/s | Inviting synthwave arch with Normal rows and 2 Bonus targets |
| 2 | **Twin Fortress** | 11×6 | 445 px/s | Fortified Armored towers flanking a central breakthrough channel |
| 3 | **Steel Corridor** | 11×7 | 470 px/s | Steel blockers with side flank gaps guarding Heavy & Bonus vaults |
| 4 | **Blast Core** | 11×7 | 495 px/s | Explosive reactor nodes packed for multi-brick chain reactions |
| 5 | **Citadel Finale** | 13×8 | 520 px/s | Symmetrical finale combining all 6 brick kinds |

---

## Prerequisites

- **C++20 compiler**: `g++` (GCC 11+) or `clang++` (for native unit tests)
- **Emscripten SDK**: `em++` / `emcmake` (tested with Emscripten 3.1.69, for WebGL2 WASM builds)
- **CMake** >= 3.20
- **Ninja** build generator
- **Python 3** (for local static HTTP serving)

---

## Build, Test & Run

### 1. Build & Run Native Unit Tests

```bash
cmake -B build-native -G Ninja && cmake --build build-native && ctest --test-dir build-native --output-on-failure -V
```

### 2. Build Emscripten WebGL2 / WASM Bundle

**Release build** (recommended for playing):

```bash
emcmake cmake -B build-wasm -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-wasm
```

**Debug build**:

```bash
emcmake cmake -B build-wasm-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build-wasm-debug
```

Both builds emit `index.html`, `index.js`, and `index.wasm` in their respective build directories.

### 3. Serve & Play Locally

WebAssembly modules must be served over HTTP (not `file://`):

```bash
python3 -m http.server -d build-wasm 8000
```

Then open **http://localhost:8000** in any WebGL2-capable desktop or mobile browser.

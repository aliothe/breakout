cmake_minimum_required(VERSION 3.20)
project(webgl_breakout VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

function(breakout_apply_warnings target_name)
  if(MSVC)
    target_compile_options(${target_name} PRIVATE /W4 /WX)
  else()
    target_compile_options(${target_name} PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      -Wconversion
      -Wsign-conversion
      -Werror
    )
  endif()
endfunction()

# Portable C++20 core library (compiled for both native unit tests and Emscripten WASM)
add_library(breakout_core STATIC
  src/engine/engine_stub.cpp
  src/engine/game_loop.cpp
  src/engine/input.cpp
  src/engine/math.cpp
  src/engine/render_batch.cpp
  src/fx/audio.cpp
  src/fx/camera_fx.cpp
  src/fx/particles.cpp
  src/fx/web_audio.cpp
  src/game/breakout_session.cpp
  src/game/game_state.cpp
  src/game/levels.cpp
  src/game/physics.cpp
  src/game/powerups.cpp
  src/game/web_storage.cpp
  src/ui/hud_bridge.cpp
)
target_include_directories(breakout_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)
breakout_apply_warnings(breakout_core)

if(EMSCRIPTEN)
  add_executable(breakout_wasm
    src/main.cpp
    src/engine/shader.cpp
    src/engine/webgl_context.cpp
    src/engine/sdf_renderer.cpp
    src/engine/web_input.cpp
    src/fx/bloom_pass.cpp
  )
  target_link_libraries(breakout_wasm PRIVATE breakout_core)
  breakout_apply_warnings(breakout_wasm)

  set_target_properties(breakout_wasm PROPERTIES
    OUTPUT_NAME "index"
    SUFFIX ".html"
  )

  target_link_options(breakout_wasm PRIVATE
    "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
    "-sUSE_WEBGL2=1"
    "-sMIN_WEBGL_VERSION=2"
    "-sMAX_WEBGL_VERSION=2"
    "-sFULL_ES3=1"
    "-sWASM=1"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sNO_EXIT_RUNTIME=1"
    "-sMINIFY_HTML=0"
    "-sEXPORTED_FUNCTIONS=_main,_breakout_ui_unlock_audio,_breakout_ui_start,_breakout_ui_resume,_breakout_ui_toggle_pause,_breakout_ui_restart,_breakout_ui_title,_breakout_ui_next_level,_breakout_ui_toggle_mute,_breakout_ui_toggle_bloom,_breakout_ui_toggle_reduced_motion,_breakout_ui_touch_delta,_breakout_ui_touch_direct,_breakout_ui_touch_launch,_breakout_ui_set_analog_axis,_breakout_ui_set_virtual_buttons"
  )
else()
  include(CTest)
  if(BUILD_TESTING)
    add_executable(breakout_tests
      tests/test_main.cpp
      tests/test_smoke.cpp
      tests/test_renderer_math.cpp
      tests/test_loop_and_input.cpp
      tests/test_physics.cpp
      tests/test_levels.cpp
      tests/test_game_state.cpp
      tests/test_powerups.cpp
      tests/test_fx.cpp
      tests/test_audio.cpp
      tests/test_session.cpp
      tests/test_hud.cpp
    )
    target_link_libraries(breakout_tests PRIVATE breakout_core)
    target_include_directories(breakout_tests PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/tests
    )
    breakout_apply_warnings(breakout_tests)

    add_test(NAME breakout_unit_tests COMMAND breakout_tests)
  endif()
endif()

cmake_minimum_required(VERSION 3.20)
project(chexa_pc LANGUAGES C)

# Default to a 32-bit build so struct layouts match the PSP (ILP32). Configure with
#   cmake --preset m32   (or -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-m32.cmake)
# A 64-bit build (no toolchain file) also works for the platform layer, but decompiled
# game structs will only be checked against the 32-bit layout.

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Optimized by default: the GE is a software rasterizer, and a Debug build (no -O)
# can't hold 60 frames a second (docs/graphics.md, "Performance"). RelWithDebInfo
# keeps the symbols; configure with -DCMAKE_BUILD_TYPE=Debug (or the m32-debug preset)
# to step through the code.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  message(STATUS "Debug build: unoptimized, expect well under 60 frames a second")
endif()

# SDL3: the 32-bit static build from tools/setup_pc_deps.sh, or a system SDL3 for 64-bit.
list(PREPEND CMAKE_PREFIX_PATH "${CMAKE_SOURCE_DIR}/.deps/sdl3-m32")
find_package(SDL3 3.4 REQUIRED CONFIG) # 3.4: SDL_LoadPNG_IO (overlay button icons)

# Dear ImGui for the F1 settings overlay (downloaded into .deps/ on first configure).
include(cmake/imgui.cmake)
include(cmake/enet.cmake)
# MinGW: the C and C++ runtimes go inside the exe, so Windows needs no libgcc or
# libstdc++ DLL. Set here, not only in the toolchain file, because the toolchain's
# linker flags reach a build folder only when it is configured for the first time.
if(WIN32 AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
  add_link_options(-static-libgcc $<$<LINK_LANGUAGE:CXX>:-static-libstdc++>)
endif()
if(CHEXA_HAVE_OVERLAY)
  set(OVERLAY_SOURCES "${CMAKE_SOURCE_DIR}/src/overlay/overlay.cpp")
else()
  set(OVERLAY_SOURCES "${CMAKE_SOURCE_DIR}/src/overlay/overlay_none.c")
endif()

file(GLOB GAME_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/game/*.c"
     "${CMAKE_SOURCE_DIR}/src/game/net/*.c")

# The build id Network Play compares (src/game/net/netplay_net.c): two PCs only stay in
# step running the same code, so a room refuses another build. The git commit, written
# to a header when CMake configures (and again after each commit or checkout, which
# touch .git/logs/HEAD). No platform: the battle maths is the port's own (dmath.c), so
# Windows and Linux builds of one commit compute the same battle.
set(CHEXA_BUILD_ID "unknown")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/.git")
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                  OUTPUT_VARIABLE _git_head OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _git_rc)
  if(_git_rc EQUAL 0 AND _git_head)
    set(CHEXA_BUILD_ID "${_git_head}")
  endif()
  if(EXISTS "${CMAKE_SOURCE_DIR}/.git/logs/HEAD")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/.git/logs/HEAD")
  endif()
endif()
file(WRITE "${CMAKE_BINARY_DIR}/gen/chexa_build_id.h.new"
     "/* Made by CMakeLists.txt: the build id Network Play compares. */\n#define CHEXA_BUILD_ID \"${CHEXA_BUILD_ID}\"\n")
file(COPY_FILE "${CMAKE_BINARY_DIR}/gen/chexa_build_id.h.new" "${CMAKE_BINARY_DIR}/gen/chexa_build_id.h" ONLY_IF_DIFFERENT)
message(STATUS "Network Play build id: ${CHEXA_BUILD_ID}")
file(GLOB PLATFORM_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/platform/*.c"
     "${CMAKE_SOURCE_DIR}/src/platform/net/*.c")

function(chexa_target_setup target)
  target_include_directories(${target} PRIVATE src/platform src/platform/net src/game src/game/net src/overlay
                             ${CMAKE_BINARY_DIR}/gen)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter)
  # No fused multiply-add, even where a compiler or CPU flag would allow it: a*b+c must
  # round twice on every PC (docs/DESIGN.md, "the same battle maths").
  target_compile_options(${target} PRIVATE -ffp-contract=off)
  if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    target_compile_definitions(${target} PRIVATE PCPORT_M32=1)
    # i386 code defaults to x87 floating point, where every float-to-int conversion
    # reloads the FPU control word and results depend on register spills. Every
    # x86-64 CPU, which the 32-bit build targets, has SSE2.
    target_compile_options(${target} PRIVATE -msse2 -mfpmath=sse)
  endif()
  # 64-bit off_t/ino_t/time_t even in the 32-bit build: without them stat() fails with
  # EOVERFLOW on file systems with large inode numbers (e.g. WSL's /mnt/c).
  target_compile_definitions(${target} PRIVATE _FILE_OFFSET_BITS=64 _TIME_BITS=64)
endfunction()

# PSP shim + decompiled game code, shared by the game and the tests.
add_library(chexa_core STATIC ${PLATFORM_SOURCES} ${GAME_SOURCES} ${OVERLAY_SOURCES})
chexa_target_setup(chexa_core)
# Every C file of the game and the PSP layer calls the port's own maths functions
# (src/game/dmath.c), the same bits on Windows and Linux, for Network Play.
target_compile_options(chexa_core PRIVATE
                       "$<$<COMPILE_LANGUAGE:C>:SHELL:-include ${CMAKE_SOURCE_DIR}/src/game/dmath_force.h>")
if(CHEXA_HAVE_OVERLAY)
  target_link_libraries(chexa_core PUBLIC chexa_imgui)
  target_compile_definitions(chexa_core PRIVATE CHEXA_HAVE_OVERLAY=1)
endif()
if(CHEXA_HAVE_ENET)
  target_link_libraries(chexa_core PUBLIC chexa_enet)
  target_compile_definitions(chexa_core PRIVATE CHEXA_HAVE_ENET=1)
endif()
if(TARGET SDL3::SDL3-static)
  target_link_libraries(chexa_core PUBLIC SDL3::SDL3-static)
else()
  target_link_libraries(chexa_core PUBLIC SDL3::SDL3)
endif()

# libavcodec (FFmpeg, LGPL-2.1-or-later) decodes the ATRAC3plus music, linked dynamically
# from the system (for the 32-bit build: tools/setup_pc_deps.sh --libavcodec). Without
# it the port builds and runs with sound effects only.
option(CHEXA_LIBAVCODEC "Use the system libavcodec for ATRAC3plus (music)" ON)
if(CHEXA_LIBAVCODEC)
  find_path(AVCODEC_INCLUDE_DIR libavcodec/avcodec.h)
  find_library(AVCODEC_LIBRARY avcodec)
  find_library(AVUTIL_LIBRARY avutil)
endif()
if(CHEXA_LIBAVCODEC AND AVCODEC_INCLUDE_DIR AND AVCODEC_LIBRARY AND AVUTIL_LIBRARY)
  message(STATUS "ATRAC3plus: libavcodec ${AVCODEC_LIBRARY}")
  target_include_directories(chexa_core SYSTEM BEFORE PRIVATE ${AVCODEC_INCLUDE_DIR})
  target_compile_definitions(chexa_core PRIVATE CHEXA_HAVE_LIBAVCODEC=1)
  target_link_libraries(chexa_core PUBLIC ${AVCODEC_LIBRARY} ${AVUTIL_LIBRARY})
else()
  message(STATUS "ATRAC3plus: no libavcodec, the music won't play")
endif()

add_executable(chexa-pc src/pc/main.c)
if(WIN32)
  # The Windows program's name (owner's choice, 2026-12-11); the target and the Linux
  # build stay chexa-pc.
  set_target_properties(chexa-pc PROPERTIES OUTPUT_NAME CarnageHeartEXA-PC)
endif()
chexa_target_setup(chexa-pc)
target_link_libraries(chexa-pc PRIVATE chexa_core)

add_executable(chexa-settings-test tests/settings_test.c)
chexa_target_setup(chexa-settings-test)
target_link_libraries(chexa-settings-test PRIVATE chexa_core)

add_executable(chexa-portable-test tests/portable_test.c)
chexa_target_setup(chexa-portable-test)
target_link_libraries(chexa-portable-test PRIVATE chexa_core)

add_executable(chexa-rom-setup-test tests/rom_setup_test.c)
chexa_target_setup(chexa-rom-setup-test)
target_link_libraries(chexa-rom-setup-test PRIVATE chexa_core)

add_executable(chexa-gpu-test tests/gpu_test.c)
chexa_target_setup(chexa-gpu-test)
target_link_libraries(chexa-gpu-test PRIVATE chexa_core)
add_executable(chexa-gpu-ge-test tests/gpu_ge_test.c)
chexa_target_setup(chexa-gpu-ge-test)
target_link_libraries(chexa-gpu-ge-test PRIVATE chexa_core)

add_executable(chexa-overlay-input-test tests/overlay_input_test.c)
chexa_target_setup(chexa-overlay-input-test)
target_link_libraries(chexa-overlay-input-test PRIVATE chexa_core)

add_executable(chexa-mouse-input-test tests/mouse_input_test.c)
chexa_target_setup(chexa-mouse-input-test)
target_link_libraries(chexa-mouse-input-test PRIVATE chexa_core)

add_executable(chexa-typing-input-test tests/typing_input_test.c)
chexa_target_setup(chexa-typing-input-test)
target_link_libraries(chexa-typing-input-test PRIVATE chexa_core)

add_executable(chexa-pgchip-test tests/pgchip_test.c)
chexa_target_setup(chexa-pgchip-test)
target_link_libraries(chexa-pgchip-test PRIVATE chexa_core)
add_executable(chexa-counter-test tests/counter_test.c)
chexa_target_setup(chexa-counter-test)
target_link_libraries(chexa-counter-test PRIVATE chexa_core)
add_executable(chexa-chip-judge-test tests/chip_judge_test.c)
chexa_target_setup(chexa-chip-judge-test)
target_link_libraries(chexa-chip-judge-test PRIVATE chexa_core)
add_executable(chexa-battle-test tests/battle_test.c)
chexa_target_setup(chexa-battle-test)
target_link_libraries(chexa-battle-test PRIVATE chexa_core)
add_executable(chexa-battle-rules-test tests/battle_rules_test.c)
chexa_target_setup(chexa-battle-rules-test)
target_link_libraries(chexa-battle-rules-test PRIVATE chexa_core)

add_executable(chexa-io-test tests/io_test.c)
chexa_target_setup(chexa-io-test)
target_link_libraries(chexa-io-test PRIVATE chexa_core)

add_executable(chexa-savedata-test tests/savedata_test.c)
chexa_target_setup(chexa-savedata-test)
target_link_libraries(chexa-savedata-test PRIVATE chexa_core)
add_executable(chexa-match-transfer-test tests/match_transfer_test.c)
chexa_target_setup(chexa-match-transfer-test)
target_link_libraries(chexa-match-transfer-test PRIVATE chexa_core)
add_executable(chexa-dmath-test tests/dmath_test.c)
chexa_target_setup(chexa-dmath-test)
target_link_libraries(chexa-dmath-test PRIVATE chexa_core m)
add_executable(chexa-battle-lockstep-test tests/battle_lockstep_test.c)
chexa_target_setup(chexa-battle-lockstep-test)
target_link_libraries(chexa-battle-lockstep-test PRIVATE chexa_core)

add_executable(chexa-netplay-net-test tests/netplay_net_test.c)
chexa_target_setup(chexa-netplay-net-test)
target_link_libraries(chexa-netplay-net-test PRIVATE chexa_core)
add_executable(chexa-match-schedule-test tests/match_schedule_test.c)
chexa_target_setup(chexa-match-schedule-test)
target_link_libraries(chexa-match-schedule-test PRIVATE chexa_core)
add_executable(chexa-team-swap-test tests/team_swap_test.c)
chexa_target_setup(chexa-team-swap-test)
target_link_libraries(chexa-team-swap-test PRIVATE chexa_core)
add_executable(chexa-netplay-lockstep-test tests/netplay_lockstep_test.c)
chexa_target_setup(chexa-netplay-lockstep-test)
target_link_libraries(chexa-netplay-lockstep-test PRIVATE chexa_core)

add_executable(chexa-pcnet-test tests/pcnet_test.c)
chexa_target_setup(chexa-pcnet-test)
target_link_libraries(chexa-pcnet-test PRIVATE chexa_core)
add_executable(chexa-adhoc-lan-test tests/adhoc_lan_test.c)
chexa_target_setup(chexa-adhoc-lan-test)
target_link_libraries(chexa-adhoc-lan-test PRIVATE chexa_core)
add_executable(chexa-team-rules-test tests/team_rules_test.c)
chexa_target_setup(chexa-team-rules-test)
target_link_libraries(chexa-team-rules-test PRIVATE chexa_core)

# Drives chexa-pc through the shell (rm -rf, mkdtemp): Linux only.
if(NOT WIN32)
  add_executable(chexa-chip-edit-test tests/chip_edit_test.c)
  chexa_target_setup(chexa-chip-edit-test)
  target_link_libraries(chexa-chip-edit-test PRIVATE chexa_core)
endif()

add_executable(chexa-chip-deform-test tests/chip_deform_test.c)
chexa_target_setup(chexa-chip-deform-test)
target_link_libraries(chexa-chip-deform-test PRIVATE chexa_core)

add_executable(chexa-oke-parts-test tests/oke_parts_test.c)
chexa_target_setup(chexa-oke-parts-test)
target_link_libraries(chexa-oke-parts-test PRIVATE chexa_core)

add_executable(chexa-paint-patterns-test tests/paint_patterns_test.c)
chexa_target_setup(chexa-paint-patterns-test)
target_link_libraries(chexa-paint-patterns-test PRIVATE chexa_core)

add_executable(chexa-oke-view-test tests/oke_view_test.c)
chexa_target_setup(chexa-oke-view-test)
target_link_libraries(chexa-oke-view-test PRIVATE chexa_core)
add_executable(chexa-part-view-test tests/part_view_test.c)
chexa_target_setup(chexa-part-view-test)
target_link_libraries(chexa-part-view-test PRIVATE chexa_core)

add_executable(chexa-gmo-tim2-test tests/gmo_tim2_test.c)
chexa_target_setup(chexa-gmo-tim2-test)
target_link_libraries(chexa-gmo-tim2-test PRIVATE chexa_core)

add_executable(chexa-hud-test tests/hud_test.c)
chexa_target_setup(chexa-hud-test)
target_link_libraries(chexa-hud-test PRIVATE chexa_core)
add_executable(chexa-battle-speed-test tests/battle_speed_test.c)
chexa_target_setup(chexa-battle-speed-test)
target_link_libraries(chexa-battle-speed-test PRIVATE chexa_core)
add_executable(chexa-battle-camera-test tests/battle_camera_test.c)
chexa_target_setup(chexa-battle-camera-test)
target_link_libraries(chexa-battle-camera-test PRIVATE chexa_core)
add_executable(chexa-chip-face-test tests/chip_face_test.c)
chexa_target_setup(chexa-chip-face-test)
target_link_libraries(chexa-chip-face-test PRIVATE chexa_core)

add_executable(chexa-snapshot-cam-test tests/snapshot_cam_test.c)
chexa_target_setup(chexa-snapshot-cam-test)
target_link_libraries(chexa-snapshot-cam-test PRIVATE chexa_core)

add_executable(chexa-soft-zoom-test tests/soft_zoom_test.c)
chexa_target_setup(chexa-soft-zoom-test)
target_link_libraries(chexa-soft-zoom-test PRIVATE chexa_core)

add_executable(chexa-chiplib-test tests/chiplib_test.c)
chexa_target_setup(chexa-chiplib-test)
target_link_libraries(chexa-chiplib-test PRIVATE chexa_core)
add_executable(chexa-emblemlib-test tests/emblemlib_test.c)
chexa_target_setup(chexa-emblemlib-test)
target_link_libraries(chexa-emblemlib-test PRIVATE chexa_core)

add_executable(chexa-story-cards-test tests/story_cards_test.c)
chexa_target_setup(chexa-story-cards-test)
target_link_libraries(chexa-story-cards-test PRIVATE chexa_core)

add_executable(chexa-cursor-breath-test tests/cursor_breath_test.c)
chexa_target_setup(chexa-cursor-breath-test)
target_link_libraries(chexa-cursor-breath-test PRIVATE chexa_core)

add_executable(chexa-oke-data-test tests/oke_data_test.c)
chexa_target_setup(chexa-oke-data-test)
target_link_libraries(chexa-oke-data-test PRIVATE chexa_core)
add_executable(chexa-debug-menu-test tests/debug_menu_test.c)
chexa_target_setup(chexa-debug-menu-test)
target_link_libraries(chexa-debug-menu-test PRIVATE chexa_core)

add_executable(chexa-font-layout-test tests/font_layout_test.c)
chexa_target_setup(chexa-font-layout-test)
target_link_libraries(chexa-font-layout-test PRIVATE chexa_core)

add_executable(chexa-lesson-guide-test tests/lesson_guide_test.c)
chexa_target_setup(chexa-lesson-guide-test)
target_link_libraries(chexa-lesson-guide-test PRIVATE chexa_core)

add_executable(chexa-menu-title-test tests/menu_title_test.c)
chexa_target_setup(chexa-menu-title-test)
target_link_libraries(chexa-menu-title-test PRIVATE chexa_core)

add_executable(chexa-key-guide-test tests/key_guide_test.c)
chexa_target_setup(chexa-key-guide-test)
target_link_libraries(chexa-key-guide-test PRIVATE chexa_core)

add_executable(chexa-value-window-test tests/value_window_test.c)
chexa_target_setup(chexa-value-window-test)
target_link_libraries(chexa-value-window-test PRIVATE chexa_core)

add_executable(chexa-card-stack-test tests/card_stack_test.c)
chexa_target_setup(chexa-card-stack-test)
target_link_libraries(chexa-card-stack-test PRIVATE chexa_core)

add_executable(chexa-bgm-custom-test tests/bgm_custom_test.c)
chexa_target_setup(chexa-bgm-custom-test)
target_link_libraries(chexa-bgm-custom-test PRIVATE chexa_core)

add_executable(chexa-sound-test tests/sound_test.c)
chexa_target_setup(chexa-sound-test)
target_link_libraries(chexa-sound-test PRIVATE chexa_core)

add_executable(chexa-movie-test tests/movie_test.c)
chexa_target_setup(chexa-movie-test)
target_link_libraries(chexa-movie-test PRIVATE chexa_core)

add_executable(chexa-movie-avi-test tests/movie_avi_test.c)
chexa_target_setup(chexa-movie-avi-test)
target_link_libraries(chexa-movie-avi-test PRIVATE chexa_core)

add_executable(chexa-controls-test tests/controls_test.c)
chexa_target_setup(chexa-controls-test)
target_link_libraries(chexa-controls-test PRIVATE chexa_core)

add_executable(chexa-scene-files-test tests/scene_files_test.c)
chexa_target_setup(chexa-scene-files-test)
target_link_libraries(chexa-scene-files-test PRIVATE chexa_core)

add_executable(chexa-story-test tests/story_test.c)
chexa_target_setup(chexa-story-test)
target_link_libraries(chexa-story-test PRIVATE chexa_core)

add_executable(chexa-gu-test tests/gu_test.c)
chexa_target_setup(chexa-gu-test)
target_link_libraries(chexa-gu-test PRIVATE chexa_core)

# Tests that need the game's files are skipped (exit 77) when they aren't found.
# Point them at your dump with CHEXA_DISC=/path/to/disc-root.
enable_testing()
add_test(NAME io_disc COMMAND chexa-io-test)
add_test(NAME gu_render COMMAND chexa-gu-test)
add_test(NAME gu_render_threads COMMAND chexa-gu-test --threads 4)
# Every check again with the internal resolution's 2x copy drawn alongside: VRAM must not change.
add_test(NAME gu_render_scaled COMMAND chexa-gu-test --threads 4 --scale 2)
add_test(NAME savedata_roundtrip COMMAND chexa-savedata-test ${CMAKE_CURRENT_BINARY_DIR}/test-saves/unit)
add_test(NAME match_transfer COMMAND chexa-match-transfer-test ${CMAKE_CURRENT_BINARY_DIR}/test-saves/match
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME dmath_accuracy COMMAND chexa-dmath-test)
add_test(NAME battle_lockstep COMMAND chexa-battle-lockstep-test WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME pcnet_players COMMAND chexa-pcnet-test --players 6)
set_tests_properties(pcnet_players PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
add_test(NAME pcnet_check COMMAND chexa-pcnet-test --check --port 47190 --lan-port 47191)
set_tests_properties(pcnet_check PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
add_test(NAME adhoc_lan COMMAND chexa-adhoc-lan-test)
set_tests_properties(adhoc_lan PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
add_test(NAME netplay_net COMMAND chexa-netplay-net-test)
add_test(NAME netplay_lockstep COMMAND chexa-netplay-lockstep-test)
add_test(NAME match_schedule COMMAND chexa-match-schedule-test)
add_test(NAME team_swap COMMAND chexa-team-swap-test)
set_tests_properties(team_swap PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
set_tests_properties(netplay_net PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90)
set_tests_properties(battle_lockstep PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME team_rules COMMAND chexa-team-rules-test WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(team_rules PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME pgchip_one_record COMMAND chexa-pgchip-test --ticks 20 -q)
add_test(NAME pgchip_all_records COMMAND chexa-pgchip-test --all --ticks 600)
add_test(NAME counter_chips COMMAND chexa-counter-test)
add_test(NAME late_chips COMMAND chexa-chip-judge-test)
add_test(NAME hud_radar COMMAND chexa-hud-test -v)
add_test(NAME battle_speed COMMAND chexa-battle-speed-test -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_camera COMMAND chexa-battle-camera-test -v)
add_test(NAME battle_rules COMMAND chexa-battle-rules-test -v)
add_test(NAME battle_presets COMMAND chexa-battle-test --all
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_teams COMMAND chexa-battle-test --teams
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_replay COMMAND chexa-battle-test --replay -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_manual COMMAND chexa-battle-test --manual -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_melee COMMAND chexa-battle-test --melee -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_turn COMMAND chexa-battle-test --turn -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_contact COMMAND chexa-battle-test --contact -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_attacks COMMAND chexa-battle-test --attacks -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_circle COMMAND chexa-battle-test --circle -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_move_turn COMMAND chexa-battle-test --move-turn -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_chip_attacks COMMAND chexa-battle-test --chip-attacks -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_lunge COMMAND chexa-battle-test --lunge -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_muzzle COMMAND chexa-battle-test --muzzle -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_rules_fights COMMAND chexa-battle-test --rules -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_lock_box COMMAND chexa-battle-test --lock-box -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_bullet_models COMMAND chexa-battle-test --bullet-models
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_missile_smoke COMMAND chexa-battle-test --smoke
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_effects COMMAND chexa-battle-test --effects
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_ground_shots COMMAND chexa-battle-test --ground-shots
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_tank_speed COMMAND chexa-battle-test --tank-speed -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_jump COMMAND chexa-battle-test --jump -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_jump PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_altitude COMMAND chexa-battle-test --altitude -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_altitude PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_shadow COMMAND chexa-battle-test --shadow -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_shadow PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_stun COMMAND chexa-battle-test --stun -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_stun PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_ragdoll COMMAND chexa-battle-test --ragdoll -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_ragdoll PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_damage_log COMMAND chexa-battle-test --damage-log -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_damage_log PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_fire_frames COMMAND chexa-battle-test --fire-frames -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_fire_frames PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_bullet_boxes COMMAND chexa-battle-test --bullet-boxes -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_bullet_boxes PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_hit_reactions COMMAND chexa-battle-test --hit-reactions -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_hit_reactions PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_map_size COMMAND chexa-battle-test --map-size -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_map_size PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_melee_mate COMMAND chexa-battle-test --melee-mate -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_melee_mate PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_auto_rotate COMMAND chexa-battle-test --auto-rotate -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_auto_rotate PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_turn_speed COMMAND chexa-battle-test --turn-speed -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_turn_speed PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_walk_speed COMMAND chexa-battle-test --walk-speed -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_walk_speed PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_move_rules COMMAND chexa-battle-test --move-rules -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_move_rules PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_orders COMMAND chexa-battle-test --orders -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_orders PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_fire_turn COMMAND chexa-battle-test --fire-turn -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_fire_turn PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_body_sounds COMMAND chexa-battle-test --body-sounds -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_body_sounds PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_weapon_hits COMMAND chexa-battle-test --weapon-hits -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_weapon_hits PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_move_effects COMMAND chexa-battle-test --move-effects -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_move_effects PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_body_bones COMMAND chexa-battle-test --body-bones -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_body_bones PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_pair_search COMMAND chexa-battle-test --pair-search -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_pair_search PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_box_slips COMMAND chexa-battle-test --box-slips -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_box_slips PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_scenery_outline COMMAND chexa-battle-test --scenery-outline -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_scenery_outline PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_slope_walk COMMAND chexa-battle-test --slope-walk -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_slope_walk PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_tank_tilt COMMAND chexa-battle-test --tank-tilt -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_tank_tilt PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_flyer_ground COMMAND chexa-battle-test --flyer-ground -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_flyer_ground PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_world_heights COMMAND chexa-battle-test --world-heights -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_world_heights PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_scenery_shots COMMAND chexa-battle-test --scenery-shots -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_scenery_shots PROPERTIES SKIP_RETURN_CODE 77)
# Mines that turn: on landing, rolling, their push up a slope and their box.
add_test(NAME battle_mine_turn COMMAND chexa-battle-test --mine-turn -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_mine_turn PROPERTIES SKIP_RETURN_CODE 77)
# A leaning tank's guns, and the ground outside the field (what a tank's sight meets there).
add_test(NAME battle_lean_aim COMMAND chexa-battle-test --lean-aim -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_lean_aim PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_land_round COMMAND chexa-battle-test --land-round -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_land_round PROPERTIES SKIP_RETURN_CODE 77)
# An OKE that leaves a map without a barricade is out of the battle after 1 s (ESCAPE).
add_test(NAME battle_escape COMMAND chexa-battle-test --escape -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_escape PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_gun_mount COMMAND chexa-battle-test --gun-mount -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_gun_mount PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_chip_frames COMMAND chexa-battle-test --chip-frames -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_chip_frames PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_keep_target COMMAND chexa-battle-test --keep-target -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_keep_target PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_empty_event COMMAND chexa-battle-test --empty-event -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_empty_event PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_muzzle_light COMMAND chexa-battle-test --muzzle-light -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_muzzle_light PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_burning COMMAND chexa-battle-test --burning -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_burning PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_aim_part COMMAND chexa-battle-test --aim-part -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(battle_aim_part PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME battle_fire_rate COMMAND chexa-battle-test --fire-rate -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_launcher COMMAND chexa-battle-test --launcher -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_shell_gravity COMMAND chexa-battle-test --shell-gravity -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_split COMMAND chexa-battle-test --split -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_uphill COMMAND chexa-battle-test --uphill -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_avalanche COMMAND chexa-battle-test --avalanche -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_energy COMMAND chexa-battle-test --energy -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_aim COMMAND chexa-battle-test --aim -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_walk_fire COMMAND chexa-battle-test --walk-fire -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_gun_aim COMMAND chexa-battle-test --gun-aim -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
# every body x slot x weapon the game allows: aim, muzzle, counts, models, effects
add_test(NAME battle_weapon_sweep COMMAND chexa-battle-test --weapon-sweep
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_sonic COMMAND chexa-battle-test --sonic -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_ground_mines COMMAND chexa-battle-test --ground-mines -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_missiles COMMAND chexa-battle-test --missiles -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_options COMMAND chexa-battle-test --options -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_jamming_fog COMMAND chexa-battle-test --jamming-fog -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_walls COMMAND chexa-battle-test --walls -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_mine_homing COMMAND chexa-battle-test --mine-homing -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_scenery_block COMMAND chexa-battle-test --scenery-block -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME battle_scenery COMMAND chexa-battle-test --scenery -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME oke_parts COMMAND chexa-oke-parts-test
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME paint_patterns COMMAND chexa-paint-patterns-test -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME oke_view COMMAND chexa-oke-view-test -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME part_view COMMAND chexa-part-view-test -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME gmo_tim2 COMMAND chexa-gmo-tim2-test -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME chip_faces COMMAND chexa-chip-face-test -v
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME soft_zoom COMMAND chexa-soft-zoom-test -v)
add_test(NAME chip_deform COMMAND chexa-chip-deform-test -v)
add_test(NAME chip_library COMMAND chexa-chiplib-test -v ${CMAKE_CURRENT_BINARY_DIR}/chiplib-test-dir)
add_test(NAME emblem_library COMMAND chexa-emblemlib-test -v ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME snapshot_camera COMMAND chexa-snapshot-cam-test -v)
add_test(NAME menu_title COMMAND chexa-menu-title-test -v)
add_test(NAME lesson_guide COMMAND chexa-lesson-guide-test -v WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(lesson_guide PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME story_cards COMMAND chexa-story-cards-test -v WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(story_cards PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME cursor_breath COMMAND chexa-cursor-breath-test -v WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME debug_menu COMMAND chexa-debug-menu-test -v WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME oke_data COMMAND chexa-oke-data-test WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(oke_data PROPERTIES SKIP_RETURN_CODE 77)
set_tests_properties(debug_menu PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME font_layout COMMAND chexa-font-layout-test)
add_test(NAME key_guide COMMAND chexa-key-guide-test -v)
add_test(NAME value_window COMMAND chexa-value-window-test -v)
add_test(NAME card_stack COMMAND chexa-card-stack-test -v)
add_test(NAME controls_mapping COMMAND chexa-controls-test)
add_test(NAME settings_file COMMAND chexa-settings-test)
add_test(NAME portable_install COMMAND chexa-portable-test)
add_test(NAME rom_setup COMMAND chexa-rom-setup-test -v)
# --list-gamepads with one virtual pad: listed as a gamepad, east bound to circle.
add_test(NAME list_gamepads COMMAND chexa-pc --list-gamepads)
set_tests_properties(list_gamepads PROPERTIES ENVIRONMENT "CHEXA_TEST_VIRTUAL_PAD=1;CHEXA_CONTROLS=${CMAKE_CURRENT_BINARY_DIR}/no-controls.ini"
                     PASS_REGULAR_EXPRESSION "chexa test pad.*east[^\n]*= circle")
# The F1 settings overlay opens on a page and is drawn into the window (no game files).
if(CHEXA_HAVE_OVERLAY)
  add_test(NAME settings_overlay COMMAND chexa-pc --settings-menu graphics --frames 3
           --window-shot 0 ${CMAKE_CURRENT_BINARY_DIR}/settings-overlay.png)
  set_tests_properties(settings_overlay PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                       PASS_REGULAR_EXPRESSION "settings menu opened.*window \\(frame 0\\) saved")
  # The Controls page draws the PSP button pictures (all 16 must load; a failure logs "icons loaded").
  add_test(NAME settings_controls_icons COMMAND chexa-pc --settings-menu controls --frames 3
           --window-shot 0 ${CMAKE_CURRENT_BINARY_DIR}/settings-controls.png)
  set_tests_properties(settings_controls_icons PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                       PASS_REGULAR_EXPRESSION "settings menu opened.*window \\(frame 0\\) saved"
                       FAIL_REGULAR_EXPRESSION "PSP button icons loaded")
endif()
# The GPU renderer's device, shared renderer and present shader (skips without Vulkan).
add_test(NAME gpu_present COMMAND chexa-gpu-test)
set_tests_properties(gpu_present PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")
# GPU steps 2-3: the GE's primitives and textures on the GPU, against the software picture.
add_test(NAME gpu_ge_draw COMMAND chexa-gpu-ge-test)
add_test(NAME gpu_ge_draw_2x COMMAND chexa-gpu-ge-test --scale 2)
add_test(NAME gpu_ge_draw_3x COMMAND chexa-gpu-ge-test --scale 3)
add_test(NAME gpu_ge_draw_4x COMMAND chexa-gpu-ge-test --scale 4)
add_test(NAME gpu_ge_draw_6x COMMAND chexa-gpu-ge-test --scale 6)
add_test(NAME gpu_ge_draw_8x COMMAND chexa-gpu-ge-test --scale 8)
add_test(NAME gpu_ge_draw_aa COMMAND chexa-gpu-ge-test --scale 2 --aa 2)
add_test(NAME gpu_ge_draw_16x COMMAND chexa-gpu-ge-test --scale 8 --aa 2)
add_test(NAME gpu_ge_draw_aniso COMMAND chexa-gpu-ge-test --aniso 8)
add_test(NAME gpu_ge_fx COMMAND chexa-gpu-ge-test --fx --scale 2 --aa 2)
add_test(NAME gpu_ge_fx_16x COMMAND chexa-gpu-ge-test --fx --scale 8 --aa 2)
add_test(NAME gpu_ge_fx_noaa COMMAND chexa-gpu-ge-test --fx --scale 4)
set_tests_properties(gpu_ge_draw gpu_ge_draw_2x gpu_ge_draw_3x gpu_ge_draw_4x gpu_ge_draw_6x gpu_ge_draw_8x
                     gpu_ge_draw_aa gpu_ge_draw_16x gpu_ge_draw_aniso gpu_ge_fx gpu_ge_fx_16x gpu_ge_fx_noaa PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")
add_test(NAME settings_overlay_input COMMAND chexa-overlay-input-test)
set_tests_properties(settings_overlay_input PROPERTIES SKIP_RETURN_CODE 77
                     ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy")
add_test(NAME mouse_input COMMAND chexa-mouse-input-test)
set_tests_properties(mouse_input PROPERTIES SKIP_RETURN_CODE 77
                     ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy")
add_test(NAME keyboard_typing COMMAND chexa-typing-input-test)
set_tests_properties(keyboard_typing PROPERTIES SKIP_RETURN_CODE 77
                     ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy")
# --mission past the 49 mission records is refused before anything is loaded.
add_test(NAME mission_range COMMAND chexa-pc --mission 49)
set_tests_properties(mission_range PROPERTIES PASS_REGULAR_EXPRESSION "--mission: .49. is not a mission number \\(0 to 48\\)")
add_test(NAME scene_files COMMAND chexa-scene-files-test
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME story_steps COMMAND chexa-story-test
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
if(NOT WIN32)
  add_test(NAME chip_edit_roundtrip COMMAND chexa-chip-edit-test
           --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/chip-edit
           WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  set_tests_properties(chip_edit_roundtrip PROPERTIES SKIP_RETURN_CODE 77)
endif()
add_test(NAME sound_effects COMMAND chexa-sound-test
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME sound_3d COMMAND chexa-sound-test --3d
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(sound_3d PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME sound_scene_loop COMMAND chexa-sound-test --loop
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(sound_scene_loop PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME movie_decode COMMAND chexa-movie-test)
add_test(NAME movie_avi COMMAND chexa-movie-avi-test)
add_test(NAME music_decode COMMAND chexa-sound-test --music
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
# Customize Music against the disc's BGM table (skipped without the game files).
add_test(NAME bgm_custom COMMAND chexa-bgm-custom-test -v)
# The game's start-up path into the main loop: 30 frames drawn, then the HOME-menu exit.
set(CHEXA_TEST_DISC "$ENV{CHEXA_DISC}")
if(NOT CHEXA_TEST_DISC)
  set(CHEXA_TEST_DISC /mnt/c/psp/chexa)
endif()
add_test(NAME startup_path COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --frames 30
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/startup)
# --settings-menu with the game running: the menu's pause (on by default) must not stop the
# game's frames, or --frames and --window-shot are never reached and the run hangs.
if(CHEXA_HAVE_OVERLAY)
  add_test(NAME settings_overlay_startup COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie
           --settings-menu general --window-shot 60 ${CMAKE_CURRENT_BINARY_DIR}/settings-overlay-startup.png
           --frames 90 --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/settings-startup)
  set_tests_properties(settings_overlay_startup PROPERTIES
                       ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy;CHEXA_SETTINGS=${CMAKE_CURRENT_BINARY_DIR}/settings-overlay-startup.ini"
                       PASS_REGULAR_EXPRESSION "doesn't pause the game.*window \\(frame [0-9]+\\) saved.*the game called sceKernelExitGame"
                       SKIP_RETURN_CODE 77 TIMEOUT 120)
endif()
# The opening movie plays until circle stops it, as on the PSP.
add_test(NAME movie_skip COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --press 40 circle --frames 80
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/movie)
set_tests_properties(movie_skip PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "movie/che_op.pmf skipped after [0-9]+ pictures")
set_tests_properties(startup_path PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "the game called sceKernelExitGame")
# Story Mode's Battle > Mission (CBattleMissionMngr): mission 39's screen with its info
# window, after the briefing script; team 01 passes the mission's rules (Start Mission
# on); Select Team, team 01, Start Mission, Yes builds the battle. Checked against the game's code, not yet against PPSSPP.
add_test(NAME mission_screen COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --story-step 48
         --press 90 circle --press 130 down --press 160 circle --press 300 circle --press 380 circle
         --press 460 circle --press 560 circle --press 620 circle --press 680 down --press 720 circle
         --press 800 circle --frames 900 --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/mission)
set_tests_properties(mission_screen PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "mission screen: record 38 \\(Battle Mission 39\\), Destroy Enemy OKEs; enemies Barking Dog x2, Lotus x1; map North River Research; 0 rule rows; pictures ms_39_1.*mission rules: team 1, Start Mission on \\(help 0x2E\\).*Battle Mission 39: .* \\(1\\) vs 3 OKEs"
                     SKIP_RETURN_CODE 77)
# Story Mode's 13 lesson days, each from its first script to the next chapter.
foreach(step 2 6 10 13 16 19 22 26 29 33 36 40 44)
  add_test(NAME story_day_${step} COMMAND sh ${CMAKE_SOURCE_DIR}/tests/story_day.sh $<TARGET_FILE:chexa-pc>
           ${CHEXA_TEST_DISC} ${step} ${CMAKE_CURRENT_BINARY_DIR}/test-saves/day${step})
  set_tests_properties(story_day_${step} PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                       SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()
# Software Setup > Copy from Card > From Save Data (CSoftDesignMngr modes 0x20-0x25):
# two Battle Data saves, the second one's card 2 copied over card 1's program.
set(CHEXA_COPY_SAVES ${CMAKE_CURRENT_BINARY_DIR}/test-saves/copy-card)
set(CHEXA_COPY_PRESSES --press 70 down --press 90 circle --press 130 down --press 160 circle --press 200 circle
    --press 400 up --press 410 up --press 430 circle --press 480 down --press 490 down --press 520 circle
    --press 600 down --press 610 down --press 620 down --press 630 down --press 640 down --press 650 down
    --press 660 down --press 700 circle --press 740 down --press 760 circle --press 800 circle
    --press 870 circle --press 960 down --press 1000 circle --press 1040 left --press 1060 circle)
string(REPLACE ";" " " CHEXA_COPY_PRESSES "${CHEXA_COPY_PRESSES}")
# One shell line: no disc folder -> 77 (skipped); else make the two saves, then the run.
add_test(NAME copy_card_from_save COMMAND sh -c
         "[ -d '${CHEXA_TEST_DISC}' ] || exit 77; rm -rf '${CHEXA_COPY_SAVES}' && \
$<TARGET_FILE:chexa-pc> --disc '${CHEXA_TEST_DISC}' --saves '${CHEXA_COPY_SAVES}' --make-test-save TESTDATA --frames 1 >/dev/null 2>&1 && \
$<TARGET_FILE:chexa-pc> --disc '${CHEXA_TEST_DISC}' --saves '${CHEXA_COPY_SAVES}' --make-test-save OTHER --frames 1 >/dev/null 2>&1 && \
$<TARGET_FILE:chexa-pc> --disc '${CHEXA_TEST_DISC}' --startup --skip-movie ${CHEXA_COPY_PRESSES} --frames 1100 --saves '${CHEXA_COPY_SAVES}' 2>&1")
set_tests_properties(copy_card_from_save PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "Copy from Card: the cards of OTHER.CHE.*software copied from card 2 of OTHER.CHE"
                     SKIP_RETURN_CODE 77)
# --map on its own: the terrain without a model, then the normal exit (it used to crash
# on the missing model path).
add_test(NAME map_view COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 14 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(map_view PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 14: 33x33 grid.*the game called sceKernelExitGame")
# The desert (map 06): the ground tile painter's bands (FUN_08aa69d0), pinned to the
# numbers the port gives now (not checked against the game).
add_test(NAME desert_tiles COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 6 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(desert_tiles PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 06 tiles: mean 74, low 30, high 155, bands 52 / 83.*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
# Map 22 paints its ground by the slope map (FUN_0891eb80), not the heights; the
# painter's random numbers also move the scenery. Pinned to the port's numbers.
add_test(NAME slope_tiles COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 22 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(slope_tiles PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 22 tiles: mean 84, low 0, high 248, bands 64 / 124.*map 22 scenery: first at \\(-82.5, -337.5\\), height 12.549.*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
# The land's shading (FUN_08aa5014) on the desert, the one map with all four
# directions. Pinned to the port's numbers.
add_test(NAME land_shading COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 6 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(land_shading PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 06 shading: 154\\.\\.255, mean 224.*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
# The desert's scenery (FUN_08aa53cc's random walk): 20 pieces, as the parameter
# file asks; where they land is the port's, not checked against the game.
add_test(NAME desert_scenery COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 6 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(desert_scenery PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 06 scenery: 20 pieces \\(walk 48 x 48, distance 10, count 20\\).*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
# The stage's lights (parameter file 0xF0 / 0x100, read by CBattleScene's set-up
# FUN_0886936c): map 01 is one of the three maps with both lights on.
add_test(NAME stage_lights COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 1 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(stage_lights PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 01 lights: ambient 0xFF646E78, light 0 on 0xFFB4BEC8, light 1 on 0xFF040EC8.*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
# Mass Driver (map 05), a built map (block 0 byte 0x1F = 1): the clusters, roads and
# floor painter (FUN_08aa6ee0), pinned to the numbers the port gives now (the tile
# layout itself is not checked against the game).
add_test(NAME built_tiles COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 5 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(built_tiles PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 05 built tiles: 4 clusters \\(biggest 192 cells\\), 149 road cells.*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
# Mass Driver's pieces (FUN_08aa77f8): both steps place what block 9 asks (5 and 20
# squares), with the map file's seed (built_seed checks a real battle's seed).
add_test(NAME built_pieces COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 5 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(built_pieces PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 05 pieces: 25 \\(step 1 5 of 5, step 2 20 of 20\\).*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
# The seeds of two PPSSPP battles (Test Program on Desert and on Mass Driver, read from
# the owner's save states, 2026-12-11): with them the game's memory held these first
# rock / piece positions and rock height (all 20 rocks and the pieces matched).
add_test(NAME desert_seed COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 6
         --land-seed 062AE4DF --frames 20 --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(desert_seed PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 06 scenery: first at \\(-202.5, -337.5\\), height 7.529.*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
add_test(NAME built_seed COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 5
         --land-seed 9AF143BD --frames 20 --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(built_seed PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 05 pieces: first at \\(52.5, -277.5\\).*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
# Map 12 (the training area of most story missions, the arena and Test Program) has
# no land/map12 folder: the game takes map 02's floor pictures and models
# (FUN_08aab128). Without the swap the floor drew black (owner report, 2026-12-06).
add_test(NAME shared_map_files COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 12 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(shared_map_files PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 12: 33x33 grid .*texture land/map02/map02_a00.gim.*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
# Frozen Planet (map 03): its fog starts behind the camera (near -1000, far 2500), so
# everything, the OKEs too, is part fogged, as on the PSP.
add_test(NAME frozen_fog COMMAND chexa-pc --disc ${CHEXA_TEST_DISC} --startup --skip-movie --map 3 --frames 20
         --saves ${CMAKE_CURRENT_BINARY_DIR}/test-saves/map)
set_tests_properties(frozen_fog PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
                     PASS_REGULAR_EXPRESSION "map 03 fog: on, colour 0xFFDCDCD2, -1000\\.\\.2500.*the game called sceKernelExitGame"
                     SKIP_RETURN_CODE 77)
set_tests_properties(io_disc pgchip_one_record pgchip_all_records battle_presets battle_weapon_sweep battle_teams battle_replay battle_manual battle_melee battle_turn battle_contact battle_attacks battle_circle battle_move_turn battle_chip_attacks battle_lunge oke_parts oke_view part_view gmo_tim2 chip_faces scene_files story_steps sound_effects music_decode bgm_custom movie_decode startup_path movie_skip map_view PROPERTIES SKIP_RETURN_CODE 77)

# SDL loads libX11 and friends at runtime with dlopen. With the user-local sysroot those
# are 32-bit libraries under .deps, so bake their directory into the binary. DT_RPATH (not
# RUNPATH) also covers their own dependencies, such as libxcb.
if(PCPORT_I386_LIBDIR)
  # libpulse.so.0 finds its private libpulsecommon through its own RUNPATH, a system
  # path; audio.c loads it from here first (see psp_audio_preload_pulse).
  target_compile_definitions(chexa_core PRIVATE PCPORT_I386_LIBDIR="${PCPORT_I386_LIBDIR}")
  foreach(exe chexa-pc chexa-pgchip-test chexa-io-test chexa-gu-test chexa-battle-test chexa-savedata-test chexa-match-transfer-test chexa-sound-test chexa-movie-test chexa-story-test chexa-scene-files-test chexa-oke-parts-test chexa-paint-patterns-test chexa-controls-test chexa-settings-test chexa-portable-test chexa-overlay-input-test chexa-chip-face-test chexa-hud-test chexa-battle-speed-test chexa-battle-camera-test chexa-soft-zoom-test chexa-menu-title-test chexa-key-guide-test chexa-value-window-test
          chexa-oke-view-test chexa-part-view-test chexa-gmo-tim2-test chexa-counter-test chexa-chip-judge-test chexa-chip-edit-test
          chexa-bgm-custom-test)
    set_target_properties(${exe} PROPERTIES BUILD_RPATH "${PCPORT_I386_LIBDIR}")
    target_link_options(${exe} PRIVATE "-Wl,--disable-new-dtags")
  endforeach()
endif()

# No test reads the developer's own settings.ini (it could turn on --unlock-all and the
# like): point every test at a file that doesn't exist.
get_property(_all_tests DIRECTORY PROPERTY TESTS)
if(_all_tests)
  set_property(TEST ${_all_tests} APPEND PROPERTY ENVIRONMENT
               "CHEXA_SETTINGS=${CMAKE_CURRENT_BINARY_DIR}/no-such-settings.ini")
endif()

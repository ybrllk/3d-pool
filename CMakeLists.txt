cmake_minimum_required(VERSION 3.22)
project(pool3d VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Use static CRT (/MT) across all targets & FetchContent deps on MSVC for a standalone .exe
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(SNOOKER_BUILD_APP "Build the 3d-pool OpenGL application" ON)
option(SNOOKER_BUILD_TESTS "Build the Catch2 unit test suite" ON)
option(POOL_BUILD_E2E_TESTS "Build E2E tests" OFF)
option(POOL_DEV_ACCOUNT "3d-pool --dev: a test account with everything unlocked. Never in a game for sale" OFF)
set(POOL_RELEASE 0 CACHE STRING "Number of the testers' game, given by the last job on GitHub; 0: a build that never asks for a newer one")

if(CMAKE_CROSSCOMPILING)
    set(SNOOKER_BUILD_TESTS OFF CACHE BOOL "Disable tests when cross-compiling" FORCE)
    set(POOL_BUILD_E2E_TESTS OFF CACHE BOOL "Disable E2E tests when cross-compiling" FORCE)
endif()

include(FetchContent)

# ---------------------------------------------------------------------------
# pool_core: Pure C++20 deterministic WPBSA physics, geometry & rules
# ---------------------------------------------------------------------------
add_library(pool_core STATIC
    src/core/table_geometry.cpp
    src/core/det_math.cpp
    src/core/physics_solver.cpp
    src/core/cluster_impact.cpp
    src/core/miscue.cpp
    src/core/cue_room.cpp
    src/core/lag_rules.cpp
    src/core/jump_watch.cpp
    src/core/snooker_rules.cpp
    src/core/match_controller.cpp
    src/core/match_action.cpp
    src/core/ruleset.cpp
    src/core/heyball_rules.cpp
    src/core/nineball_rules.cpp
    src/core/american_eightball_rules.cpp
    src/core/chinese_nineball_rules.cpp
    src/core/snooker_ruleset.cpp
    src/core/drill_rules.cpp
    src/core/training.cpp
    src/core/ai_player.cpp
    src/core/ai_stroke.cpp
    src/core/replay_recorder.cpp
)
target_include_directories(pool_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
find_package(Threads REQUIRED)
target_link_libraries(pool_core PUBLIC Threads::Threads) # AI plans on a worker thread
if(MSVC)
    target_compile_options(pool_core PRIVATE /W4 /fp:precise)
else()
    # No fused multiply-add, which rounds once where the source rounds twice: see core/det_math.hpp
    target_compile_options(pool_core PUBLIC -ffp-contract=off PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# pool_app_logic: Raylib-free app logic (camera rig, stroke, settings INI,
# SFX synthesis, window policy) so the unit tests cover it headless
# ---------------------------------------------------------------------------
# The models of the tables and the arena and their pictures go into the program itself: one source file for each, and one for the pictures
set(TABLE_FILES_pictures wood=wood.png mahogany=mahogany.png leather=leather.png silver=silver.png)
foreach(table chinese snooker american)
    set(TABLE_FILES_${table} ${table}_pro=${table}_pro.bin ${table}_club=${table}_club.bin ${table}_standard=${table}_standard.bin)
endforeach()
set(TABLE_FILES_arena arena=arena.bin)
set(TABLE_SOURCES "")
foreach(group pictures chinese snooker american arena)
    set(FOLDER assets/table)
    set(HEADER app/renderer/table_model_data.hpp)
    set(SPACE snooker::renderer::table_files)
    if(group STREQUAL "arena")
        set(FOLDER assets/room)
        set(HEADER app/renderer/room_model.hpp)
        set(SPACE snooker::renderer::room_files)
    endif()
    set(TABLE_PATHS "")
    set(TABLE_PAIRS "")
    foreach(file IN LISTS TABLE_FILES_${group})
        string(REPLACE "=" ";" file "${file}")
        list(GET file 0 name)
        list(GET file 1 path)
        list(APPEND TABLE_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/${FOLDER}/${path})
        list(APPEND TABLE_PAIRS "${name}=${CMAKE_CURRENT_SOURCE_DIR}/${FOLDER}/${path}")
    endforeach()
    string(REPLACE ";" "|" TABLE_PAIRS "${TABLE_PAIRS}")
    set(TABLE_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/generated/table_${group}.cpp)
    add_custom_command(
        OUTPUT ${TABLE_SOURCE}
        COMMAND ${CMAKE_COMMAND} -DOUT=${TABLE_SOURCE}
            -DHEADER=${HEADER} -DSPACE=${SPACE} "-DFILES=${TABLE_PAIRS}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
        DEPENDS ${TABLE_PATHS} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
        COMMENT "Putting the models into the program: ${group}"
        VERBATIM)
    list(APPEND TABLE_SOURCES ${TABLE_SOURCE})
endforeach()

add_library(pool_app_logic STATIC
    src/app/input/camera_rig.cpp
    src/app/input/stroke_controller.cpp
    src/app/input/aim_helper.cpp
    src/app/input/cursor_policy.cpp
    src/app/input/esc_router.cpp
    src/app/input/gamepad.cpp
    src/app/input/vibration.cpp
    src/app/input/fast_forward.cpp
    src/app/input/pad_play.cpp
    src/app/input/placement_drag.cpp
    src/app/input/ball_hand.cpp
    src/app/settings_io.cpp
    src/app/user_files.cpp
    src/app/dev_account.cpp
    src/app/launch_options.cpp
    src/app/audio/dsp.cpp
    src/app/audio/mixer.cpp
    src/app/audio/room_synth.cpp
    src/app/audio/sfx_synth.cpp
    src/app/window_policy.cpp
    src/app/perf_stats.cpp
    src/app/ball_trails.cpp
    src/app/text/language.cpp
    src/app/text/strings.cpp
    src/app/text/match_text.cpp
    src/app/text/names.cpp
    src/app/ui/toast_queue.cpp
    src/app/ui/hud_layout.cpp
    src/app/ui/home_model.cpp
    src/app/ui/wipe_model.cpp
    src/app/ui/rank_model.cpp
    src/app/opening/opening.cpp
    src/app/rooms/letters.cpp
    src/app/rooms/room_art.cpp
    src/app/rooms/score_board.cpp
    src/app/rooms/room_shade.cpp
    src/app/renderer/cut_sheet.cpp
    src/app/renderer/rounded_outline.cpp
    src/app/renderer/shared_corners.cpp
    src/app/inflate.cpp
    src/app/renderer/table_model.cpp
    src/app/renderer/room_model.cpp
    ${TABLE_SOURCES}
    src/app/rooms/room_choice.cpp
    src/app/rooms/room_looks.cpp
    src/app/rooms/room_sound.cpp
    src/app/rooms/room_pictures.cpp
    src/app/rank/rank.cpp
    src/app/card/rank_art.cpp
    src/app/card/card_scenes.cpp
    src/app/card/card_motion.cpp
    src/app/ui/pad_symbols.cpp
    src/app/career/rivals.cpp
    src/app/career/progress.cpp
    src/app/career/looks.cpp
    src/app/items/ownership.cpp
    src/app/story/cast.cpp
    src/app/story/stories.cpp
    src/app/story/progress.cpp
    src/app/story/play.cpp
    src/app/story/acting.cpp
    src/app/story/telling.cpp
    src/app/ui/story_model.cpp
    src/app/story/people.cpp
    src/app/story/four_tables.cpp
    src/app/story/night_shift.cpp
    src/app/story/no_name.cpp
    src/app/story/other_hand.cpp
    src/app/story/new_rules.cpp
    src/app/story/quiet_room.cpp
    src/app/store/goods.cpp
    src/app/store/pay.cpp
    src/app/store/purse.cpp
    src/app/card/card_items.cpp
    src/app/card/how_you_play.cpp
    src/app/card/titles.cpp
    src/app/card/card_book.cpp
    src/app/card/card_art.cpp
    src/app/card/entrance.cpp
    src/app/cues/cue_styles.cpp
    src/app/cues/cue_rack.cpp
    src/app/cues/cue_trial.cpp
    src/app/cues/cue_shape.cpp
    src/app/cues/cue_art.cpp
    src/app/cues/cue_dragon.cpp
    src/app/cues/cue_gallery.cpp
    src/app/ui/career_model.cpp
    src/app/ui/cues_model.cpp
    src/app/ui/card_model.cpp
    src/app/ui/store_model.cpp
    src/app/moments/match_stats.cpp
    src/app/moments/records.cpp
    src/app/moments/saved_match.cpp
    src/app/moments/positions.cpp
    src/app/ui/positions_model.cpp
    src/app/moments/winning_shot.cpp
    src/app/ui/moments_model.cpp
    src/app/training/progress.cpp
    src/app/training/flow.cpp
    src/app/ui/training_model.cpp
    src/app/ui/lag_model.cpp
    src/app/ui/online_model.cpp
    src/app/update/release.cpp
    src/app/update/sha256.cpp
    src/app/update/swap.cpp
    src/app/update/updater.cpp
    src/app/update/windows_update.cpp
)
target_link_libraries(pool_app_logic PUBLIC pool_net pool_core)
if(WIN32)
    target_link_libraries(pool_app_logic PUBLIC winhttp shell32) # Part of Windows
endif()
if(POOL_DEV_ACCOUNT)
    target_compile_definitions(pool_app_logic PUBLIC POOL_DEV_ACCOUNT)
endif()
if(POOL_RELEASE)
    if(POOL_DEV_ACCOUNT)
        message(FATAL_ERROR "The testers' game (POOL_RELEASE) has no test account (POOL_DEV_ACCOUNT)")
    endif()
    target_compile_definitions(pool_app_logic PUBLIC POOL_RELEASE=${POOL_RELEASE})
endif()
if(MSVC)
    target_compile_options(pool_app_logic PUBLIC /utf-8 PRIVATE /W4) # Our sources hold Chinese characters
else()
    target_compile_options(pool_app_logic PRIVATE -Wall -Wextra -Wpedantic)
endif()

# What Windows shows about the game's file: its name, from branding.hpp, and the testers' number
if(WIN32)
    enable_language(RC)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/app/branding.hpp)
    file(STRINGS src/app/branding.hpp POOL_NAME REGEX "kName = ")
    string(REGEX REPLACE ".*\"(.+)\".*" "\\1" POOL_NAME "${POOL_NAME}")
    configure_file(cmake/details.rc.in details.rc @ONLY)
endif()

# ---------------------------------------------------------------------------
# pool_net: a match against a friend over a line (docs/superpowers/specs/2026-12-23-online-friend-design.md)
# ---------------------------------------------------------------------------
add_library(pool_net STATIC
    src/net/codec.cpp
    src/net/friend_match.cpp
    src/net/relay_rooms.cpp
    src/net/relay_server.cpp
    src/net/room_line.cpp
    src/net/sockets.cpp
)
target_link_libraries(pool_net PUBLIC pool_core)
if(WIN32)
    target_link_libraries(pool_net PUBLIC ws2_32) # Part of Windows
endif()
if(MSVC)
    target_compile_options(pool_net PRIVATE /W4)
else()
    target_compile_options(pool_net PRIVATE -Wall -Wextra -Wpedantic)
endif()

# The server behind the room codes (docs/RELAY.md); needs no graphics
add_executable(pool-relay tools/pool_relay.cpp)
target_link_libraries(pool-relay PRIVATE pool_net)
if(MINGW)
    target_link_options(pool-relay PRIVATE -static)
endif()

# ---------------------------------------------------------------------------
# snooker: Windows / Linux OpenGL 3.3 Application (Raylib 5.5 + Dear ImGui)
# ---------------------------------------------------------------------------
if(SNOOKER_BUILD_APP)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    set(OPENGL_VERSION "3.3" CACHE STRING "" FORCE)
    set(USE_AUDIO ON CACHE BOOL "" FORCE) # raudio / miniaudio (no external DLLs)

    FetchContent_Declare(
        raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 5.5
        GIT_SHALLOW TRUE
    )
    FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.91.6
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(raylib imgui)

    add_library(imgui_lib STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    )
    target_include_directories(imgui_lib PUBLIC ${imgui_SOURCE_DIR})

    add_executable(3d-pool
        src/app/main.cpp
        src/app/game_app.cpp
        src/app/gl_probe.cpp
        src/app/ui/imgui_raylib.cpp
        src/app/ui/board_paint.cpp
        src/app/ui/hud.cpp
        src/app/ui/menus.cpp
        src/app/ui/career_screen.cpp
        src/app/ui/story_screen.cpp
        src/app/ui/scene_screen.cpp
        src/app/story_play.cpp
        src/app/ui/cues_screen.cpp
        src/app/ui/card_view.cpp
        src/app/ui/wipe_view.cpp
        src/app/ui/rank_view.cpp
        src/app/opening_play.cpp
        src/app/ui/card_screen.cpp
        src/app/ui/store_screen.cpp
        src/app/ui/training_screen.cpp
        src/app/ui/online_screen.cpp
        src/app/card_play.cpp
        src/app/room_play.cpp
        src/app/rank_play.cpp
        src/app/e2e_suite.cpp
        src/app/store_play.cpp
        src/app/update_play.cpp
        src/app/online_play.cpp
        src/app/ui/theme.cpp
        src/app/ui/fonts_data.cpp
        src/app/renderer/pbr_shader.cpp
        src/app/renderer/mesh_builder.cpp
        src/app/renderer/procedural_textures.cpp
        src/app/renderer/post_process.cpp
        src/app/renderer/scene_target.cpp
        src/app/renderer/table_mesh.cpp
        src/app/renderer/cabinet_parts.cpp
        src/app/renderer/tournament_cabinets.cpp
        src/app/renderer/ball_renderer.cpp
        src/app/renderer/cue_renderer.cpp
        src/app/renderer/club_scene.cpp
        src/app/renderer/room_furniture.cpp
        src/app/renderer/scene_renderer.cpp
        src/app/renderer/gpu_timer.cpp
        src/app/renderer/trail_renderer.cpp
        src/app/window_manager.cpp
        src/app/input/pad_reader.cpp
        src/app/input/pad_motor.cpp
        src/app/audio/audio_engine.cpp
    )
    target_link_libraries(3d-pool PRIVATE pool_app_logic pool_net pool_core raylib imgui_lib)
    target_include_directories(3d-pool PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    # Third-party headers are system headers: our own code stays warning-clean on its own terms
    target_include_directories(3d-pool SYSTEM PRIVATE ${raylib_SOURCE_DIR}/src ${raylib_SOURCE_DIR}/src/external/glfw/include ${imgui_SOURCE_DIR})
    if(MSVC)
        target_compile_options(3d-pool PRIVATE /W4)
        target_compile_definitions(3d-pool PRIVATE _CRT_SECURE_NO_WARNINGS) # fopen and getenv are standard C++
    else()
        target_compile_options(3d-pool PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    if(WIN32)
        target_sources(3d-pool PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/details.rc)
        if(MINGW)
            # Standalone single-file Windows .exe with zero external runtime DLLs
            target_link_options(3d-pool PRIVATE -static -static-libgcc -static-libstdc++ -mwindows)
            target_link_libraries(3d-pool PRIVATE opengl32 gdi32 winmm hid setupapi)
        elseif(MSVC)
            target_link_options(3d-pool PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
            target_link_libraries(3d-pool PRIVATE hid setupapi)
        endif()
    endif()

    # The speed check on GitHub (scripts/run_e2e.py) measures the machine with it. No part of the game.
    if(UNIX)
        add_executable(speed-yardstick tools/speed_yardstick.cpp)
        target_link_libraries(speed-yardstick PRIVATE raylib)
        target_include_directories(speed-yardstick SYSTEM PRIVATE ${raylib_SOURCE_DIR}/src)
        target_compile_options(speed-yardstick PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

# ---------------------------------------------------------------------------
# pool_tests: Catch2 deterministic physics & WPBSA rules verification
# ---------------------------------------------------------------------------
if(SNOOKER_BUILD_TESTS)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.7.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(Catch2)

    enable_testing()
    add_executable(pool_tests
        tests/test_physics.cpp
        tests/test_rules.cpp
        tests/test_heyball_rules.cpp
        tests/test_nineball_rules.cpp
        tests/test_american_eightball_rules.cpp
        tests/test_chinese_nineball_rules.cpp
        tests/test_ai.cpp
        tests/test_ai_turn.cpp
        tests/test_career.cpp
        tests/test_career_progress.cpp
        tests/test_store.cpp
        tests/test_update.cpp
        tests/test_windows_update.cpp
        tests/test_file_details.cpp
        tests/test_story.cpp
        tests/test_story_play.cpp
        tests/test_story_ui.cpp
        tests/test_story_acting.cpp
        tests/test_story_people.cpp
        tests/test_store_ui.cpp
        tests/test_card.cpp
        tests/test_card_motion.cpp
        tests/test_club_rooms.cpp
        tests/test_dev_account.cpp
        tests/test_opening.cpp
        tests/test_rank.cpp
        tests/test_rank_ui.cpp
        tests/test_card_titles.cpp
        tests/test_card_ui.cpp
        tests/test_cues.cpp
        tests/test_cues_ui.cpp
        tests/test_camera_audio.cpp
        tests/test_room_sound.cpp
        tests/test_cut_sheet.cpp
        tests/test_rounded_outline.cpp
        tests/test_shared_corners.cpp
        tests/test_table_model.cpp
        tests/test_room_model.cpp
        tests/test_score_board.cpp
        tests/test_text.cpp
        tests/test_gamepad.cpp
        tests/test_vibration.cpp
        tests/test_positions.cpp
        tests/test_ball_hand.cpp
        tests/test_break_physics.cpp
        tests/test_miscue.cpp
        tests/test_cue_room.cpp
        tests/test_jump_foul.cpp
        tests/test_training.cpp
        tests/test_training_app.cpp
        tests/test_match_moments.cpp
        tests/test_saved_match.cpp
        tests/test_lag.cpp
        tests/test_same_everywhere.cpp
        tests/test_online.cpp
        tests/test_rooms.cpp
        tests/test_online_ui.cpp
    )
    target_link_libraries(pool_tests PRIVATE pool_app_logic pool_net pool_core Catch2::Catch2WithMain)
    if(WIN32)
        target_sources(pool_tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/details.rc)
        target_link_libraries(pool_tests PRIVATE version) # Reads what the file says about itself
    endif()
    include(CTest)
    include(Catch)
    catch_discover_tests(pool_tests)

    # Player-visible text must not name a real maker, federation or competitor
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME branding_check COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_branding.py)
        add_test(NAME core_math_check COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_core_math.py)
        add_test(NAME chinese_text_check COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_chinese_text.py)
        add_test(NAME release_check COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_next_release.py)
        add_test(NAME speed_check_rules COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/run_e2e.py --self-test)
    endif()
endif()

if(POOL_BUILD_E2E_TESTS AND EXISTS "${CMAKE_SOURCE_DIR}/tests/e2e/e2e_tests.cmake")
    include("${CMAKE_SOURCE_DIR}/tests/e2e/e2e_tests.cmake")
endif()

# omnicapsule-gen1-3 — Modular Headless Gen 1-3 Static Recompilation Runtime
#
# Per-game build ergonomics:
#   - Shared static libraries (`gbrt`, `omnicapsule_config`, `omnicapsule_runtime`,
#     `omnicapsule_hooks`) are compiled once.
#   - `omnicapsule-gen1-3` is a lightweight unified CLI dispatcher + GBA SDL2/shader shell.
#   - Each requested Gen 1-2 game in OMNICAPSULE_GAMES builds its OWN standalone
#     executable `bin/omnicapsule-<game>` without relinking any other game.
#
# Parameters:
#   OMNICAPSULE_GEN_DIR   Directory with per-game generated C outputs (build/gen)
#   OMNICAPSULE_GAMES     Semicolon-separated Gen 1-2 games to build (e.g. "red;crystal")
#   GBRT_DIR             Path to third_party/gb-recompiled/runtime
#   OMNICAPSULE_BUILD_TESTS  ON/OFF (default ON)
cmake_minimum_required(VERSION 3.20)
project(omnicapsule_gen1_3 C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(OMNICAPSULE_GEN_DIR "" CACHE PATH "Directory containing generated C per Gen 1-2 game")
set(OMNICAPSULE_GAMES "" CACHE STRING "Semicolon-separated Gen 1-2 games to build")
set(GBRT_DIR "" CACHE PATH "Path to gb-recompiled/runtime")
option(OMNICAPSULE_BUILD_TESTS "Build standalone C++ unit tests" ON)
option(OMNICAPSULE_BUILD_RUNTIME "Build SDL2/gbrt runtime executables" ON)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    add_compile_options(-ffunction-sections -fdata-sections -Wno-unused-parameter)
endif()

# --- Pure C++ config library (no SDL2 dependency; shared by tests & runtime) ---
add_library(omnicapsule_config_core STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/config.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime/process.cpp
)
target_include_directories(omnicapsule_config_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/runtime)

# --- Unit tests (zero SDL2 dependency; fast standalone verification) ----------
if(OMNICAPSULE_BUILD_TESTS)
    add_executable(omnicapsule_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/config_test.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_gen1.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_trade_evo.cpp
    )
    target_include_directories(omnicapsule_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks
    )
    target_link_libraries(omnicapsule_tests PRIVATE omnicapsule_config_core)
    if(MINGW)
        target_link_options(omnicapsule_tests PRIVATE -static)
    endif()
endif()

if(OMNICAPSULE_BUILD_RUNTIME)
    if(NOT GBRT_DIR)
        message(FATAL_ERROR "GBRT_DIR must point to third_party/gb-recompiled/runtime when OMNICAPSULE_BUILD_RUNTIME=ON")
    endif()
    find_package(SDL2 REQUIRED)

    # --- Shared gb-recompiled runtime + Dear ImGui ----------------------------
    add_library(gbrt STATIC
        ${GBRT_DIR}/src/gbrt.c
        ${GBRT_DIR}/src/gbrt_data_mod.c
        ${GBRT_DIR}/src/gbrt_hash.c
        ${GBRT_DIR}/src/gbrt_host_configuration.c
        ${GBRT_DIR}/src/gbrt_port.c
        ${GBRT_DIR}/src/gbrt_presentation.c
        ${GBRT_DIR}/src/gbrt_semantic.c
        ${GBRT_DIR}/src/differential.c
        ${GBRT_DIR}/src/ppu.c
        ${GBRT_DIR}/src/audio.c
        ${GBRT_DIR}/src/audio_stats.c
        ${GBRT_DIR}/src/interpreter.c
        ${GBRT_DIR}/src/platform_sdl.cpp
        ${GBRT_DIR}/src/gbrt_gameplay_mutation.c
        ${GBRT_DIR}/src/gbrt_native_patch.c
        ${GBRT_DIR}/vendor/imgui/imgui.cpp
        ${GBRT_DIR}/vendor/imgui/imgui_draw.cpp
        ${GBRT_DIR}/vendor/imgui/imgui_tables.cpp
        ${GBRT_DIR}/vendor/imgui/imgui_widgets.cpp
        ${GBRT_DIR}/vendor/imgui/backends/imgui_impl_sdl2.cpp
        ${GBRT_DIR}/vendor/imgui/backends/imgui_impl_sdlrenderer2.cpp
    )
    target_include_directories(gbrt PUBLIC ${GBRT_DIR}/include ${GBRT_DIR}/vendor/imgui)
    target_link_libraries(gbrt PUBLIC SDL2::SDL2)
    target_compile_definitions(gbrt PUBLIC GB_HAS_SDL2 GBRT_ENABLE_NATIVE_PATCHES)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(gbrt PRIVATE -w)
    endif()

    # --- Runtime shell (config w/ SDL2 + RetroArch GLSL shaders + GBA player) -
    add_library(omnicapsule_runtime STATIC
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime/config.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime/process.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime/shader.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime/gba_player.cpp
    )
    target_include_directories(omnicapsule_runtime PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    )
    target_compile_definitions(omnicapsule_runtime PUBLIC OMNICAPSULE_HAS_SDL2)
    target_link_libraries(omnicapsule_runtime PUBLIC gbrt SDL2::SDL2)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/runtime/shader.cpp
            PROPERTIES COMPILE_OPTIONS "-Wno-unused-function")
    endif()

    # --- Unified headless CLI dispatcher & Gen 3 GBA SDL2/shader runner -------
    add_executable(omnicapsule-gen1-3
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime/main.cpp
    )
    target_link_libraries(omnicapsule-gen1-3 PRIVATE omnicapsule_runtime gbrt SDL2::SDL2)
    if(MINGW)
        target_link_options(omnicapsule-gen1-3 PRIVATE -static -s -Wl,--gc-sections)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" AND NOT APPLE)
        target_link_options(omnicapsule-gen1-3 PRIVATE -Wl,--gc-sections)
    endif()

    # --- Modular Gen 1-2 hooks (compiled once, linked per-game) ---------------
    add_library(omnicapsule_hooks STATIC
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/hook_config.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_gen1.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_trade_evo.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_npc.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_npc2.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_shiny.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_celebi.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_boxes1.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_boxes2.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_caught.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_autosave.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_ball.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_gym1.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_gym2.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks/solo_soundpace.cpp
    )
    target_include_directories(omnicapsule_hooks PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/hooks
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime
    )
    target_link_libraries(omnicapsule_hooks PUBLIC omnicapsule_runtime gbrt)

    # --- Kit description, read by scripts/build_kit.sh --------------------------
    # Definitions and include directories are transitive (gbrt, runtime, hooks).
    # Libraries are in link order. System libraries are listed in build_kit.sh.
    set(_hooks_defs "$<TARGET_PROPERTY:omnicapsule_hooks,INTERFACE_COMPILE_DEFINITIONS>")
    set(_hooks_incs "$<TARGET_PROPERTY:omnicapsule_hooks,INTERFACE_INCLUDE_DIRECTORIES>")
    file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/kit-flags.json CONTENT
"{\"defines\": \"${_hooks_defs}\",
 \"includes\": \"${_hooks_incs}\",
 \"libs\": [\"$<TARGET_FILE:omnicapsule_hooks>\", \"$<TARGET_FILE:omnicapsule_runtime>\", \"$<TARGET_FILE:gbrt>\"]}\n")

    # --- Independent per-game Gen 1-2 binaries (bin/omnicapsule-<game>) --------
    foreach(game IN LISTS OMNICAPSULE_GAMES)
        file(GLOB game_sources
            ${OMNICAPSULE_GEN_DIR}/${game}/*.c
            ${OMNICAPSULE_GEN_DIR}/${game}/native_patch/*.c
        )
        if(NOT game_sources)
            message(FATAL_ERROR "No generated C sources found for game '${game}' in ${OMNICAPSULE_GEN_DIR}/${game}")
        endif()
        add_library(game_${game} OBJECT ${game_sources})
        target_include_directories(game_${game} PRIVATE ${OMNICAPSULE_GEN_DIR}/${game})
        target_link_libraries(game_${game} PRIVATE gbrt)
        if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
            target_compile_options(game_${game} PRIVATE -O1 -w)
        endif()

        add_executable(omnicapsule-${game}
            ${CMAKE_CURRENT_SOURCE_DIR}/runtime/gb_runner_main.cpp
            $<TARGET_OBJECTS:game_${game}>
        )
        set_target_properties(omnicapsule-${game} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
        )
        target_include_directories(omnicapsule-${game} PRIVATE
            ${OMNICAPSULE_GEN_DIR}/${game}
            ${CMAKE_CURRENT_SOURCE_DIR}/hooks
            ${CMAKE_CURRENT_SOURCE_DIR}/runtime
        )
        target_compile_definitions(omnicapsule-${game} PRIVATE
            OMNICAPSULE_GAME_PREFIX=${game}
        )
        target_link_libraries(omnicapsule-${game} PRIVATE omnicapsule_hooks omnicapsule_runtime gbrt SDL2::SDL2)
        if(MINGW)
            target_link_options(omnicapsule-${game} PRIVATE -static -s -Wl,--gc-sections)
        elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" AND NOT APPLE)
            target_link_options(omnicapsule-${game} PRIVATE -Wl,--gc-sections)
        endif()
    endforeach()
endif()

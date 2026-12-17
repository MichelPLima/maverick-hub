cmake_minimum_required(VERSION 3.20)
project(mmx_hub LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(ANDROID)
  # No Android só entra o jogo (libmain.so, carregada pelo SDLActivity).
  option(MMX_BUILD_TOOLS "Compila as ferramentas de linha de comando (tools/)" OFF)
  option(MMX_BUILD_TESTS "Compila os testes" OFF)
else()
  option(MMX_BUILD_TOOLS "Compila as ferramentas de linha de comando (tools/)" ON)
  option(MMX_BUILD_TESTS "Compila os testes" ON)
endif()
option(MMX_BUILD_GAMES "Compila os jogos (precisa de SDL2 e do submódulo snesrecomp)" ON)
set(MMX_ROM_DIR "${CMAKE_SOURCE_DIR}/roms" CACHE PATH
    "Pasta com as ROMs locais, usada só pelos testes que precisam da ROM real")

# Avisos só no código do projeto; third_party usa as próprias opções.
if(MSVC)
  set(MMX_WARNINGS /W4)
  add_compile_options(/utf-8)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
  set(MMX_WARNINGS -Wall -Wextra)
endif()

# --- core ------------------------------------------------------------------

add_library(mmx_core STATIC
  core/util/sha256.c
  core/util/fs.c
  core/mods/patch.c
  core/mods/mods.c
  core/launcher/rom_verify.c
  core/fiber/fiber.c
  core/options/options.c
)
target_include_directories(mmx_core PUBLIC core)
target_compile_options(mmx_core PRIVATE ${MMX_WARNINGS})

# --- tools -----------------------------------------------------------------

if(MMX_BUILD_TOOLS)
  add_executable(rom-verify tools/rom-verify/main.c)
  target_link_libraries(rom-verify PRIVATE mmx_core)
  target_compile_options(rom-verify PRIVATE ${MMX_WARNINGS})
endif()

# --- backend SNES e jogos ----------------------------------------------------

if(MMX_BUILD_GAMES)
  # SDL2: no Windows, aponte SDL2_DIR para o pacote de desenvolvimento
  # (ver docs/build.md); o preset windows-msvc já usa deps/SDL2-*/cmake.
  if(ANDROID)
    # SDL2 compilado da fonte (deps/src, fora do git; ver docs/android.md).
    set(MMX_SDL2_SOURCE_DIR "${CMAKE_SOURCE_DIR}/deps/src/SDL2-2.32.10" CACHE PATH "Fonte do SDL2")
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    add_subdirectory("${MMX_SDL2_SOURCE_DIR}" sdl2)
    # O find_package(SDL2) do snesrecomp acha os alvos já criados.
    set(SDL2_DIR "${CMAKE_SOURCE_DIR}/platform/android/cmake")
    set(SNESRECOMP_MENU OFF CACHE BOOL "" FORCE)
  endif()
  find_package(SDL2 REQUIRED)

  set(SNESRECOMP_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  add_subdirectory(third_party/snesrecomp EXCLUDE_FROM_ALL)

  # PPU do LakeSnes trocado pelo fork do projeto (widescreen), que mantém a
  # estrutura Ppu e o comportamento original com o widescreen desligado.
  get_target_property(MMX_LAKESNES_SOURCES lakesnes_hw SOURCES)
  list(FILTER MMX_LAKESNES_SOURCES EXCLUDE REGEX "/ppu\\.c$")
  list(APPEND MMX_LAKESNES_SOURCES ${CMAKE_SOURCE_DIR}/backends/snes/lakesnes/ppu.c)
  set_target_properties(lakesnes_hw PROPERTIES SOURCES "${MMX_LAKESNES_SOURCES}")
  target_include_directories(lakesnes_hw PUBLIC ${CMAKE_SOURCE_DIR}/backends/snes/lakesnes)

  # Apresentação do hub (janela, OpenGL, áudio, entrada), comum a todos os jogos.
  add_library(mmx_frontend STATIC
    core/host/host.c
    core/input/touch.c
    core/video/gl.c
    core/video/font.c
    core/video/font_heavy.c
    core/video/video.c
    core/audio/audio.c
    core/audio/msu_pcm.c
    core/input/input.c
    core/ui/theme.c
    core/ui/perf_hud.c
    core/ui/save_icon.c
    core/ui/menu.c
    core/ui/hub.c
    core/ui/i18n.c)
  target_include_directories(mmx_frontend PUBLIC core)
  target_link_libraries(mmx_frontend PUBLIC mmx_core SDL2::SDL2)
  target_compile_options(mmx_frontend PRIVATE ${MMX_WARNINGS})

  # Backend SNES do projeto: o que serve para mais de um jogo de SNES.
  add_library(mmx_snes STATIC
    backends/snes/task_fibers.c
    backends/snes/frame_compare.c
    backends/snes/pad_script.c
    backends/snes/snes_call.c
    backends/snes/snes_frame.c
    backends/snes/snes_hooks.c
    backends/snes/snes_overclock.c)
  target_include_directories(mmx_snes PUBLIC backends/snes)
  # stb_image_write.h (a implementação é compilada pelo snesrecomp).
  target_include_directories(mmx_snes PRIVATE third_party/snesrecomp/ext)
  target_link_libraries(mmx_snes PUBLIC mmx_core snesrecomp)
  target_compile_options(mmx_snes PRIVATE ${MMX_WARNINGS})

  set(MMX1_SOURCES games/mmx1/src/main.c games/mmx1/src/mmx1_msu.c
    games/mmx1/src/mmx1_wide.c games/mmx1/src/mmx1_diff.c games/mmx1/src/mmx1_items.c
    games/mmx1/src/mmx1_save.c games/mmx1/src/mmx1_glow.c
    games/mmx1/src/mmx1_motion.c games/mmx1/src/mmx1_scenery.c)
  if(ANDROID)
    # O SDLActivity carrega libmain.so e chama SDL_main.
    add_library(mmx1 SHARED ${MMX1_SOURCES})
    set_target_properties(mmx1 PROPERTIES OUTPUT_NAME main)
    target_link_libraries(mmx1 PRIVATE mmx_core mmx_frontend mmx_snes snesrecomp SDL2::SDL2 android log)
  else()
    add_executable(mmx1 ${MMX1_SOURCES})
    target_link_libraries(mmx1 PRIVATE mmx_core mmx_frontend mmx_snes snesrecomp SDL2::SDL2main)
  endif()
  target_compile_options(mmx1 PRIVATE ${MMX_WARNINGS})
  # O rom.toml vai embutido no executável (o Android não tem o código-fonte).
  set(MMX1_ROM_TOML "${CMAKE_SOURCE_DIR}/games/mmx1/config/rom.toml")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MMX1_ROM_TOML}")
  file(READ "${MMX1_ROM_TOML}" MMX1_ROM_TOML_TEXT)
  string(REPLACE "\\" "\\\\" MMX1_ROM_TOML_TEXT "${MMX1_ROM_TOML_TEXT}")
  string(REPLACE "\"" "\\\"" MMX1_ROM_TOML_TEXT "${MMX1_ROM_TOML_TEXT}")
  string(REPLACE "\r" "" MMX1_ROM_TOML_TEXT "${MMX1_ROM_TOML_TEXT}")
  string(REPLACE "\n" "\\n\"\n  \"" MMX1_ROM_TOML_TEXT "${MMX1_ROM_TOML_TEXT}")
  file(WRITE "${CMAKE_BINARY_DIR}/generated/mmx1_rom_toml.h"
    "/* Gerado pelo CMake a partir de games/mmx1/config/rom.toml. */\n"
    "static const char k_mmx1_rom_toml[] =\n  \"${MMX1_ROM_TOML_TEXT}\";\n")
  target_include_directories(mmx1 PRIVATE "${CMAKE_BINARY_DIR}/generated")

  # Código gerado da ROM (tools/recompiler/build_gen.py). Fica fora do git;
  # sem ele o mmx1 compila e roda só a ROM original.
  set(MMX1_GEN "${CMAKE_SOURCE_DIR}/games/mmx1/gen/mmx1_gen.c")
  if(EXISTS "${MMX1_GEN}")
    target_sources(mmx1 PRIVATE "${MMX1_GEN}")
    target_compile_definitions(mmx1 PRIVATE MMX1_HAS_GEN=1)
    # O C gerado não segue o /W4 do projeto.
    set_source_files_properties("${MMX1_GEN}" PROPERTIES COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/W1,-w>")
    message(STATUS "mmx1: usando código gerado em games/mmx1/gen")
  else()
    message(STATUS "mmx1: sem código gerado; só a ROM original")
  endif()

  # Copia o SDL2.dll para junto do executável no Windows.
  if(WIN32 AND TARGET SDL2::SDL2)
    add_custom_command(TARGET mmx1 POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:mmx1>)
  endif()
endif()

# --- testes ----------------------------------------------------------------

if(MMX_BUILD_TESTS)
  enable_testing()

  add_executable(test_sha256 tests/core/test_sha256.c)
  target_link_libraries(test_sha256 PRIVATE mmx_core)
  target_compile_options(test_sha256 PRIVATE ${MMX_WARNINGS})
  add_test(NAME sha256 COMMAND test_sha256)

  add_executable(test_fiber tests/core/test_fiber.c)
  target_link_libraries(test_fiber PRIVATE mmx_core)
  target_compile_options(test_fiber PRIVATE ${MMX_WARNINGS})
  add_test(NAME fiber COMMAND test_fiber)

  set(MMX_TEST_TMP "${CMAKE_BINARY_DIR}/test-tmp")
  file(MAKE_DIRECTORY "${MMX_TEST_TMP}")
  add_executable(test_rom_verify tests/core/test_rom_verify.c)
  target_link_libraries(test_rom_verify PRIVATE mmx_core)
  target_compile_options(test_rom_verify PRIVATE ${MMX_WARNINGS})
  add_test(NAME rom_verify COMMAND test_rom_verify "${MMX_TEST_TMP}")

  add_executable(test_mods tests/core/test_mods.c)
  target_link_libraries(test_mods PRIVATE mmx_core)
  target_compile_options(test_mods PRIVATE ${MMX_WARNINGS})
  add_test(NAME mods COMMAND test_mods "${MMX_TEST_TMP}")

  # Conferência da ROM real do X1, só se ela estiver na máquina.
  set(MMX1_ROM "${MMX_ROM_DIR}/Mega Man X (USA) (Rev 1).sfc")
  if(MMX_BUILD_TOOLS AND EXISTS "${MMX1_ROM}")
    add_test(NAME rom_mmx1 COMMAND rom-verify
      "${CMAKE_SOURCE_DIR}/games/mmx1/config/rom.toml" "${MMX1_ROM}")
  endif()
endif()

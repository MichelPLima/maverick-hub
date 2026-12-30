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
  core/util/png.c
  core/util/state_ring.c
  core/mods/patch.c
  core/mods/ppf.c
  core/mods/lzma2.c
  core/mods/vcdiff.c
  core/mods/mods.c
  core/launcher/rom_verify.c
  core/fiber/fiber.c
  core/options/options.c
  core/options/profile.c
  core/input/pad_script.c
)
target_include_directories(mmx_core PUBLIC core)
# stb_image_write.h, do png.c.
target_include_directories(mmx_core PRIVATE third_party/snesrecomp/ext)
target_compile_options(mmx_core PRIVATE ${MMX_WARNINGS})

# --- tools -----------------------------------------------------------------

if(MMX_BUILD_TOOLS)
  add_executable(rom-verify tools/rom-verify/main.c)
  target_link_libraries(rom-verify PRIVATE mmx_core)
  target_compile_options(rom-verify PRIVATE ${MMX_WARNINGS})
endif()

# --- backend PlayStation (X4 a X6) ---------------------------------------------

add_library(mmx_psx STATIC
  backends/psx/psx.c
  backends/psx/psx_bios.c
  backends/psx/psx_bus.c
  backends/psx/psx_cd.c
  backends/psx/psx_cpu.c
  backends/psx/psx_delta.c
  backends/psx/psx_disc.c
  backends/psx/psx_gen.c
  backends/psx/psx_gpu.c
  backends/psx/psx_gte.c
  backends/psx/psx_mdec.c
  backends/psx/psx_scene.c
  backends/psx/psx_sio.c
  backends/psx/psx_spu.c)
target_include_directories(mmx_psx PUBLIC backends/psx)
target_link_libraries(mmx_psx PUBLIC mmx_core)
target_compile_options(mmx_psx PRIVATE ${MMX_WARNINGS})

# Melhorias do X4 e do X5 que não dependem da interface: o hub e o psx-run usam.
set(PSX_HOOK_SOURCES games/common/xps_diff.c games/common/xps_glow.c games/common/xps_view.c games/common/xps_wheel.c games/common/xps_wide.c
  games/mmx4/src/mmx4_diff.c games/mmx4/src/mmx4_engine.c games/mmx4/src/mmx4_glow.c games/mmx4/src/mmx4_wheel.c
  games/mmx5/src/mmx5_diff.c games/mmx5/src/mmx5_engine.c games/mmx5/src/mmx5_glow.c
  games/mmx5/src/mmx5_wheel.c
  games/mmx6/src/mmx6_engine.c games/mmx6/src/mmx6_fix.c
  games/mmx6/src/mmx6_magma.c games/mmx6/src/mmx6_nightmare.c games/mmx6/src/mmx6_numbers.c
  games/mmx6/src/mmx6_reform.c games/mmx6/src/mmx6_rescue.c games/mmx6/src/mmx6_rules.c
  games/mmx6/src/mmx6_stages.c games/mmx6/src/mmx6_wheel.c)
if(MMX_BUILD_TOOLS)
  add_executable(psx-run tools/psx-run/main.c ${PSX_HOOK_SOURCES})
  target_include_directories(psx-run PRIVATE games/common games/mmx4/src games/mmx5/src games/mmx6/src)
  target_link_libraries(psx-run PRIVATE mmx_psx)
  target_compile_options(psx-run PRIVATE ${MMX_WARNINGS})
endif()

# Código gerado do disco (tools/recompiler/psx_recomp.py). Fica fora do git;
# sem ele o jogo roda no interpretador.
foreach(game mmx4 mmx5 mmx6)
  string(TOUPPER "${game}" game_upper)
  file(GLOB gen CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/games/${game}/gen/${game}_gen_*.c")
  if(gen)
    add_library(${game}_gen STATIC ${gen})
    target_link_libraries(${game}_gen PUBLIC mmx_psx)
    target_compile_definitions(${game}_gen INTERFACE ${game_upper}_HAS_GEN=1)
    # O C gerado não segue o /W4 do projeto.
    target_compile_options(${game}_gen PRIVATE $<IF:$<C_COMPILER_ID:MSVC>,/W1;/MP,-w>)
    if(TARGET psx-run)
      target_link_libraries(psx-run PRIVATE ${game}_gen)
    endif()
    message(STATUS "${game}: usando código gerado em games/${game}/gen")
  else()
    message(STATUS "${game}: sem código gerado; só o interpretador")
  endif()
endforeach()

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
  # O cart.c também é um fork: acrescenta o cartucho com Cx4 (X2 e X3), que
  # fica em backends/snes/cx4.
  # O snes.c anda o relógio até o próximo evento da linha, e não de 2 em 2 ciclos.
  # O statehandler.c copia as memórias de uma vez (o rebobinar tira 30 estados
  # por segundo).
  list(FILTER MMX_LAKESNES_SOURCES EXCLUDE REGEX "/(ppu|cart|statehandler|snes)\\.c$")
  list(APPEND MMX_LAKESNES_SOURCES
    ${CMAKE_SOURCE_DIR}/backends/snes/lakesnes/ppu.c
    ${CMAKE_SOURCE_DIR}/backends/snes/lakesnes/snes.c
    ${CMAKE_SOURCE_DIR}/backends/snes/lakesnes/cart.c
    ${CMAKE_SOURCE_DIR}/backends/snes/lakesnes/statehandler.c
    ${CMAKE_SOURCE_DIR}/backends/snes/cx4/cx4.c)
  set_target_properties(lakesnes_hw PROPERTIES SOURCES "${MMX_LAKESNES_SOURCES}")
  target_include_directories(lakesnes_hw PUBLIC ${CMAKE_SOURCE_DIR}/backends/snes/lakesnes ${CMAKE_SOURCE_DIR}/backends/snes)

  # O bus.c do snesrecomp também é um fork: o original chama getenv a cada byte
  # escrito pelo código gerado.
  get_target_property(MMX_SNESRECOMP_SOURCES snesrecomp SOURCES)
  list(FILTER MMX_SNESRECOMP_SOURCES EXCLUDE REGEX "(^|/)bus\\.c$")
  list(APPEND MMX_SNESRECOMP_SOURCES ${CMAKE_SOURCE_DIR}/backends/snes/snesrecomp/bus.c)
  set_target_properties(snesrecomp PROPERTIES SOURCES "${MMX_SNESRECOMP_SOURCES}")

  # Apresentação do hub (janela, OpenGL, áudio, entrada), comum a todos os jogos.
  add_library(mmx_frontend STATIC
    core/host/host.c
    core/input/touch.c
    core/video/gl.c
    core/video/font.c
    core/video/font_heavy.c
    core/video/glow_fx.c
    core/video/video.c
    core/audio/audio.c
    core/audio/msu_pcm.c
    core/input/input.c
    core/ui/theme.c
    core/ui/perf_hud.c
    core/ui/save_icon.c
    core/ui/menu.c
    core/ui/remap.c
    core/ui/slots.c core/ui/wheel.c
    core/ui/hub.c
    core/ui/i18n.c
    core/app/frontend.c
    core/app/progress.c
    core/app/saved_game.c
    core/app/state_slots.c
    core/app/training_ui.c)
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
    backends/snes/snes_overclock.c
    backends/snes/snes_rewind.c)
  target_include_directories(mmx_snes PUBLIC backends/snes)
  target_link_libraries(mmx_snes PUBLIC mmx_core snesrecomp)
  target_compile_options(mmx_snes PRIVATE ${MMX_WARNINGS})

  # O programa: um executável só, com os jogos de games/*.
  set(MMX_APP_SOURCES
    games/main.c
    backends/snes/app/snes_app.c backends/snes/app/snes_slots.c backends/snes/app/snes_training.c
    games/common/mmx_diff.c games/common/mmx_glow.c games/common/mmx_items.c games/common/mmx_motion.c
    games/common/mmx_msu.c games/common/mmx_rumble.c games/common/mmx_save.c games/common/mmx_sprites.c
    games/common/mmx_margin.c games/common/mmx_wheel.c games/common/mmx_wide.c games/common/mmx_window.c
    games/common/mmx_cx4_beam.c games/common/mmx_cx4_compare.c games/common/mmx_cx4_sprites.c
    games/mmx1/src/mmx1_game.c games/mmx1/src/mmx1_glow.c games/mmx1/src/mmx1_items.c
    games/mmx1/src/mmx1_lamp.c games/mmx1/src/mmx1_scenery.c games/mmx1/src/mmx1_sprites.c
    games/mmx1/src/mmx1_wide.c
    games/mmx2/src/mmx2_game.c games/mmx2/src/mmx2_glow.c games/mmx2/src/mmx2_items.c
    games/mmx2/src/mmx2_scenery.c games/mmx2/src/mmx2_wide.c
    games/mmx3/src/mmx3_game.c games/mmx3/src/mmx3_glow.c games/mmx3/src/mmx3_items.c
    games/mmx3/src/mmx3_scenery.c games/mmx3/src/mmx3_wide.c
    backends/psx/app/psx_app.c backends/psx/app/psx_glow.c backends/psx/app/psx_training.c
    games/common/xps_rumble.c games/common/xps_wheel_view.c
    games/mmx4/src/mmx4_game.c games/mmx4/src/mmx4_rumble.c games/mmx4/src/mmx4_save.c
    games/mmx4/src/mmx4_start.c games/mmx4/src/mmx4_training.c
    ${PSX_HOOK_SOURCES}
    games/mmx5/src/mmx5_game.c games/mmx5/src/mmx5_rumble.c games/mmx5/src/mmx5_save.c games/mmx5/src/mmx5_start.c
    games/mmx5/src/mmx5_training.c
    games/mmx6/src/mmx6_game.c games/mmx6/src/mmx6_notice.c games/mmx6/src/mmx6_pages.c)
  if(ANDROID)
    # O SDLActivity carrega libmain.so e chama SDL_main.
    add_library(maverick-hub SHARED ${MMX_APP_SOURCES})
    set_target_properties(maverick-hub PROPERTIES OUTPUT_NAME main)
    target_link_libraries(maverick-hub PRIVATE mmx_core mmx_frontend mmx_snes mmx_psx snesrecomp SDL2::SDL2 android log)
  else()
    add_executable(maverick-hub ${MMX_APP_SOURCES})
    target_link_libraries(maverick-hub PRIVATE mmx_core mmx_frontend mmx_snes mmx_psx snesrecomp SDL2::SDL2main)
  endif()
  foreach(game mmx4 mmx5 mmx6)
    if(TARGET ${game}_gen)
      target_link_libraries(maverick-hub PRIVATE ${game}_gen)
    endif()
  endforeach()
  target_compile_options(maverick-hub PRIVATE ${MMX_WARNINGS})
  target_include_directories(maverick-hub PRIVATE
    "${CMAKE_BINARY_DIR}/generated" games/common games/mmx1/src games/mmx2/src games/mmx3/src games/mmx4/src games/mmx5/src games/mmx6/src)

  foreach(game mmx1 mmx2 mmx3 mmx4 mmx5 mmx6)
    # O rom.toml vai embutido no executável (o Android não tem o código-fonte).
    set(rom_toml "${CMAKE_SOURCE_DIR}/games/${game}/config/rom.toml")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${rom_toml}")
    file(READ "${rom_toml}" rom_toml_text)
    string(REPLACE "\\" "\\\\" rom_toml_text "${rom_toml_text}")
    string(REPLACE "\"" "\\\"" rom_toml_text "${rom_toml_text}")
    string(REPLACE "\r" "" rom_toml_text "${rom_toml_text}")
    string(REPLACE "\n" "\\n\"\n  \"" rom_toml_text "${rom_toml_text}")
    file(WRITE "${CMAKE_BINARY_DIR}/generated/${game}_rom_toml.h"
      "/* Gerado pelo CMake a partir de games/${game}/config/rom.toml. */\n"
      "static const char k_${game}_rom_toml[] =\n  \"${rom_toml_text}\";\n")

    if(game MATCHES "^mmx[456]$") # o dos discos já são as bibliotecas mmx4_gen, mmx5_gen e mmx6_gen
      continue()
    endif()
    # Código gerado da ROM (tools/recompiler/build_gen.py). Fica fora do git;
    # sem ele o jogo compila e roda só a ROM original.
    set(gen "${CMAKE_SOURCE_DIR}/games/${game}/gen/${game}_gen.c")
    if(EXISTS "${gen}")
      string(TOUPPER "${game}" game_upper)
      target_sources(maverick-hub PRIVATE "${gen}")
      target_compile_definitions(maverick-hub PRIVATE ${game_upper}_HAS_GEN=1)
      # O C gerado não segue o /W4 do projeto.
      set_source_files_properties("${gen}" PROPERTIES COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/W1,-w>")
      message(STATUS "${game}: usando código gerado em games/${game}/gen")
    else()
      message(STATUS "${game}: sem código gerado; só a ROM original")
    endif()
  endforeach()

  # Copia o SDL2.dll para junto do executável no Windows.
  if(WIN32 AND TARGET SDL2::SDL2)
    add_custom_command(TARGET maverick-hub POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:maverick-hub>)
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

  add_executable(test_profile tests/core/test_profile.c)
  target_link_libraries(test_profile PRIVATE mmx_core)
  target_compile_options(test_profile PRIVATE ${MMX_WARNINGS})
  add_test(NAME profile COMMAND test_profile)

  foreach(name cpu scene)
    add_executable(test_psx_${name} tests/psx/test_${name}.c)
    target_include_directories(test_psx_${name} PRIVATE tests/core)
    target_link_libraries(test_psx_${name} PRIVATE mmx_core mmx_psx)
    target_compile_options(test_psx_${name} PRIVATE ${MMX_WARNINGS})
    add_test(NAME psx_${name} COMMAND test_psx_${name})
  endforeach()

  if(MMX_BUILD_GAMES)
    add_executable(test_cx4 tests/snes/test_cx4.c)
    target_link_libraries(test_cx4 PRIVATE mmx_core snesrecomp)
    target_compile_options(test_cx4 PRIVATE ${MMX_WARNINGS})
    add_test(NAME cx4 COMMAND test_cx4)

    # O desenho por linha e o relógio aos saltos contra os caminhos originais, e a
    # imagem do meio dos 120 fps contra quadros comuns.
    foreach(name ppu ppu_interp clock)
      add_executable(test_${name} tests/snes/test_${name}.c)
      target_link_libraries(test_${name} PRIVATE mmx_core snesrecomp)
      target_compile_options(test_${name} PRIVATE ${MMX_WARNINGS})
      add_test(NAME ${name} COMMAND test_${name})
    endforeach()

    # O console é de mentira (o teste define as três funções que ele usa).
    add_executable(test_rewind tests/snes/test_rewind.c backends/snes/snes_rewind.c)
    target_include_directories(test_rewind PRIVATE backends/snes
      $<TARGET_PROPERTY:lakesnes_hw,INTERFACE_INCLUDE_DIRECTORIES>
      $<TARGET_PROPERTY:snesrecomp,INTERFACE_INCLUDE_DIRECTORIES>)
    target_link_libraries(test_rewind PRIVATE mmx_core)
    target_compile_options(test_rewind PRIVATE ${MMX_WARNINGS})
    add_test(NAME rewind COMMAND test_rewind)
  endif()

  # Conferência das ROMs reais, só se elas estiverem na máquina.
  set(MMX1_ROM "${MMX_ROM_DIR}/Mega Man X (USA) (Rev 1).sfc")
  set(MMX2_ROM "${MMX_ROM_DIR}/Mega Man X2 (USA).sfc")
  set(MMX3_ROM "${MMX_ROM_DIR}/Mega Man X3 (USA).sfc")
  set(MMX4_ROM "${MMX_ROM_DIR}/Mega Man X4 (USA).cue")
  set(MMX5_ROM "${MMX_ROM_DIR}/Mega Man X5 (USA).cue")
  set(MMX6_ROM "${MMX_ROM_DIR}/Mega Man X6 (USA) (v1.1).cue")
  foreach(game mmx1 mmx2 mmx3 mmx4 mmx5 mmx6)
    string(TOUPPER "${game}" game_upper)
    if(MMX_BUILD_TOOLS AND EXISTS "${${game_upper}_ROM}")
      add_test(NAME rom_${game} COMMAND rom-verify
        "${CMAKE_SOURCE_DIR}/games/${game}/config/rom.toml" "${${game_upper}_ROM}")
    endif()
  endforeach()
endif()

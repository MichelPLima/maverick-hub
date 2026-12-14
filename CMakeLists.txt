cmake_minimum_required(VERSION 3.20)
project(mmx_hub LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(MMX_BUILD_TOOLS "Compila as ferramentas de linha de comando (tools/)" ON)
option(MMX_BUILD_TESTS "Compila os testes" ON)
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
  core/launcher/rom_verify.c
  core/fiber/fiber.c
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
  find_package(SDL2 REQUIRED)

  set(SNESRECOMP_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  add_subdirectory(third_party/snesrecomp EXCLUDE_FROM_ALL)

  # Backend SNES do projeto: o que serve para mais de um jogo de SNES.
  add_library(mmx_snes STATIC
    backends/snes/task_fibers.c
    backends/snes/frame_compare.c
    backends/snes/pad_script.c
    backends/snes/snes_call.c)
  target_include_directories(mmx_snes PUBLIC backends/snes)
  target_link_libraries(mmx_snes PUBLIC mmx_core snesrecomp)
  target_compile_options(mmx_snes PRIVATE ${MMX_WARNINGS})

  add_executable(mmx1 games/mmx1/src/main.c)
  target_link_libraries(mmx1 PRIVATE mmx_core mmx_snes snesrecomp SDL2::SDL2main)
  target_compile_options(mmx1 PRIVATE ${MMX_WARNINGS})
  target_compile_definitions(mmx1 PRIVATE
    MMX1_DEFAULT_ROM_TOML="${CMAKE_SOURCE_DIR}/games/mmx1/config/rom.toml")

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

  # Conferência da ROM real do X1, só se ela estiver na máquina.
  set(MMX1_ROM "${MMX_ROM_DIR}/Mega Man X (USA) (Rev 1).sfc")
  if(MMX_BUILD_TOOLS AND EXISTS "${MMX1_ROM}")
    add_test(NAME rom_mmx1 COMMAND rom-verify
      "${CMAKE_SOURCE_DIR}/games/mmx1/config/rom.toml" "${MMX1_ROM}")
  endif()
endif()

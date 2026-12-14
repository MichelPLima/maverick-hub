cmake_minimum_required(VERSION 3.20)
project(mmx_hub LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(MMX_BUILD_TOOLS "Compila as ferramentas de linha de comando (tools/)" ON)
option(MMX_BUILD_TESTS "Compila os testes" ON)
set(MMX_ROM_DIR "${CMAKE_SOURCE_DIR}/roms" CACHE PATH
    "Pasta com as ROMs locais, usada só pelos testes que precisam da ROM real")

if(MSVC)
  add_compile_options(/W4 /utf-8)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
  add_compile_options(-Wall -Wextra)
endif()

# --- core ------------------------------------------------------------------

add_library(mmx_core STATIC
  core/util/sha256.c
  core/launcher/rom_verify.c
)
target_include_directories(mmx_core PUBLIC core)

# --- tools -----------------------------------------------------------------

if(MMX_BUILD_TOOLS)
  add_executable(rom-verify tools/rom-verify/main.c)
  target_link_libraries(rom-verify PRIVATE mmx_core)
endif()

# --- testes ----------------------------------------------------------------

if(MMX_BUILD_TESTS)
  enable_testing()

  add_executable(test_sha256 tests/core/test_sha256.c)
  target_link_libraries(test_sha256 PRIVATE mmx_core)
  add_test(NAME sha256 COMMAND test_sha256)

  set(MMX_TEST_TMP "${CMAKE_BINARY_DIR}/test-tmp")
  file(MAKE_DIRECTORY "${MMX_TEST_TMP}")
  add_executable(test_rom_verify tests/core/test_rom_verify.c)
  target_link_libraries(test_rom_verify PRIVATE mmx_core)
  add_test(NAME rom_verify COMMAND test_rom_verify "${MMX_TEST_TMP}")

  # Conferência da ROM real do X1, só se ela estiver na máquina.
  set(MMX1_ROM "${MMX_ROM_DIR}/Mega Man X (USA) (Rev 1).sfc")
  if(MMX_BUILD_TOOLS AND EXISTS "${MMX1_ROM}")
    add_test(NAME rom_mmx1 COMMAND rom-verify
      "${CMAKE_SOURCE_DIR}/games/mmx1/config/rom.toml" "${MMX1_ROM}")
  endif()
endif()

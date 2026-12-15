# Android: o SDL2 é compilado da fonte pelo CMakeLists.txt da raiz
# (add_subdirectory). Este arquivo só faz o find_package(SDL2) achar os alvos.
if(NOT TARGET SDL2::SDL2)
  message(FATAL_ERROR "SDL2::SDL2 não existe: o SDL2 precisa ser adicionado antes")
endif()
set(SDL2_FOUND TRUE)

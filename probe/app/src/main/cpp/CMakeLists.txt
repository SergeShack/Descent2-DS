cmake_minimum_required(VERSION 3.10)
project(d2ds_probe C)

# SDL2 from source (third_party/SDL, see fetch-deps.sh), shared, as SDLActivity loads libSDL2.so.
set(D2DS_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../../../..)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL2_DISABLE_SDL2MAIN ON CACHE BOOL "" FORCE)
add_subdirectory(${D2DS_ROOT}/third_party/SDL SDL2-build)

add_library(main SHARED probe.c)
target_compile_options(main PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(main PRIVATE SDL2 GLESv1_CM EGL android log m)
target_link_options(main PRIVATE "-Wl,-z,max-page-size=16384")

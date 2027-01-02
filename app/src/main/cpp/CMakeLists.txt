# Descent2-DS: D2X-Rebirth (DXX-Rebirth, Descent 2 only) for Android arm64.
#
# Replaces DXX-Rebirth's SCons build for the APK. The configuration that SCons
# would detect (dxxsconf.h, kconfig.udlr.h) and the source list come from a
# real SCons configure run with the NDK, see tools/gen-dxxsconf.sh; they are
# kept in generated/. Configuration: sdl2=1 opengles=1 sdlmixer=1 sdlimage=0
# screenshot=none editor=0 (multiplayer stays on: upstream's no-multiplayer
# build does not compile).
#
# Sources: out/dxx-src, which is third_party/dxx-rebirth with patches/ applied
# (tools/prepare-dxx-src.sh, run by build.sh before Gradle).
cmake_minimum_required(VERSION 3.22)
project(d2ds C CXX)

get_filename_component(D2DS_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../../.. ABSOLUTE)
set(TP ${D2DS_ROOT}/third_party)
set(DXX ${D2DS_ROOT}/out/dxx-src)
set(GEN ${CMAKE_CURRENT_SOURCE_DIR}/generated)
if(NOT EXISTS ${DXX}/.d2ds-stamp)
  message(FATAL_ERROR "${DXX} missing: run tools/prepare-dxx-src.sh (build.sh does)")
endif()

# ---------------- dependencies, from source ----------------
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/SDL SDL2-build)

set(BUILD_SHARED_LIBS ON)
foreach(opt VENDORED SAMPLES DEPS_SHARED MOD OPUS GME WAVPACK CMD MIDI_FLUIDSYNTH MIDI_NATIVE INSTALL)
  set(SDL2MIXER_${opt} OFF CACHE BOOL "" FORCE)
endforeach()
set(SDL2MIXER_WAVE ON CACHE BOOL "" FORCE)
set(SDL2MIXER_VORBIS STB CACHE STRING "" FORCE)
# The jukebox lists MP3 and FLAC files as well; both decoders are built in.
set(SDL2MIXER_MP3 ON CACHE BOOL "" FORCE)
set(SDL2MIXER_MP3_MINIMP3 ON CACHE BOOL "" FORCE)
set(SDL2MIXER_FLAC ON CACHE BOOL "" FORCE)
set(SDL2MIXER_FLAC_DRFLAC ON CACHE BOOL "" FORCE)
set(SDL2MIXER_FLAC_LIBFLAC OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_MIDI ON CACHE BOOL "" FORCE)
set(SDL2MIXER_MIDI_TIMIDITY ON CACHE BOOL "" FORCE)
add_subdirectory(${TP}/SDL_mixer SDL2_mixer-build)

# SDL2_image, PCX only: DXX-Rebirth reads every PCX (menus, titles, briefings)
# through SDL_image; with sdlimage=0 it silently substitutes a blank 640x480 frame.
foreach(fmt VENDORED SAMPLES TESTS DEPS_SHARED BACKEND_STB AVIF BMP GIF JPG JXL LBM PNG PNM QOI SVG TGA TIF WEBP XCF XPM XV INSTALL)
  set(SDL2IMAGE_${fmt} OFF CACHE BOOL "" FORCE)
endforeach()
set(SDL2IMAGE_PCX ON CACHE BOOL "" FORCE)
add_subdirectory(${TP}/SDL_image SDL2_image-build)

# libADLMIDI (OPL3 FM synthesis for the HMP/MIDI music). DXX loads it at run
# time with dlopen("libADLMIDI.so") (adlmidi=runtime), and uses the DOSBox
# emulator, the light one; the heavy emulators are left out.
set(libADLMIDI_SHARED ON CACHE BOOL "" FORCE)
set(libADLMIDI_STATIC OFF CACHE BOOL "" FORCE)
foreach(opt USE_NUKED_EMULATOR USE_OPAL_EMULATOR USE_JAVA_EMULATOR USE_ESFMU_EMULATOR USE_MAME_EMULATOR USE_YMFM_EMULATOR
            WITH_MIDIPLAY WITH_VLC_PLUGIN WITH_OLD_UTILS WITH_MUS2MID WITH_XMI2MID WITH_MIDIDUMP EXAMPLE_SDL2_AUDIO WITH_HQ_RESAMPLER)
  set(${opt} OFF CACHE BOOL "" FORCE)
endforeach()
set(USE_DOSBOX_EMULATOR ON CACHE BOOL "" FORCE)
add_subdirectory(${TP}/libADLMIDI libADLMIDI-build)

set(BUILD_SHARED_LIBS OFF)
# PhysFS straight from its sources: its CMakeLists adds an "uninstall" target
# that clashes with SDL's.
file(GLOB PHYSFS_SRC ${TP}/physfs/src/*.c)
add_library(physfs-static STATIC ${PHYSFS_SRC})
target_include_directories(physfs-static PUBLIC ${TP}/physfs/src)
set_target_properties(physfs-static PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------- D2X-Rebirth ----------------
file(STRINGS ${GEN}/sources.txt DXX_SOURCES)
set(COMMON_SRC)
set(D2X_SRC)
foreach(s ${DXX_SOURCES})
  if(s STREQUAL "similar/main/vers_id.cpp")
    # built through vers_id_android.cpp, which supplies what SCons passes
  elseif(s MATCHES "^common/")
    list(APPEND COMMON_SRC ${DXX}/${s})
  else()
    list(APPEND D2X_SRC ${DXX}/${s})
  endif()
endforeach()

set(DXX_FLAGS -std=gnu++23 -funsigned-char -fvisibility=hidden -pthread
  -Wall -Wextra -Wno-unused-parameter -Wno-braced-scalar-init
  -Wno-gnu-string-literal-operator-template -Wno-unused-lambda-capture)
set(DXX_DEFS ANDROID NDEBUG RELEASE PHYSFS_DEPRECATED= DXX_USE_SHAREPATH=1)

# common/ is DXX-Rebirth's "DXX-Archive": no DXX_BUILD_DESCENT.
add_library(dxx_common OBJECT ${COMMON_SRC})
target_compile_options(dxx_common PRIVATE ${DXX_FLAGS})
target_compile_definitions(dxx_common PRIVATE ${DXX_DEFS})
target_include_directories(dxx_common PRIVATE ${GEN} ${DXX}/common/include ${DXX}/common/main ${DXX})
target_link_libraries(dxx_common PRIVATE SDL2::SDL2 SDL2_mixer::SDL2_mixer SDL2_image::SDL2_image physfs-static)

add_library(main SHARED ${D2X_SRC} $<TARGET_OBJECTS:dxx_common> android_main.cpp vers_id_android.cpp
  second_screen_bridge.cpp second_screen_draw.cpp gyro.cpp anaglyph.cpp text_input.cpp)
target_compile_options(main PRIVATE ${DXX_FLAGS})
# DXX_USE_SECOND_SCREEN: the bottom screen of the Duo Lite (patch 0010 + second_screen_*.cpp).
set(D2DS_VERSION "dev" CACHE STRING "Descent2-DS version (from app/build.gradle.kts)")
target_compile_definitions(main PRIVATE ${DXX_DEFS} DXX_BUILD_DESCENT=2 __STDC_FORMAT_MACROS DXX_USE_SECOND_SCREEN=1 DXX_USE_GYRO=1 D2DS_VERSION="${D2DS_VERSION}")
target_include_directories(main PRIVATE ${GEN} ${DXX}/common/include ${DXX}/common/main ${DXX} ${DXX}/d2x-rebirth/main ${CMAKE_CURRENT_SOURCE_DIR})
set_source_files_properties(${DXX}/similar/main/kconfig.cpp PROPERTIES
  COMPILE_OPTIONS "-include;${GEN}/kconfig.udlr.h")
set_source_files_properties(${DXX}/similar/main/net_udp.cpp ${DXX}/similar/main/playsave.cpp PROPERTIES
  COMPILE_DEFINITIONS "DXX_VERSION_SEQ=0,61,0")
set_source_files_properties(${DXX}/similar/misc/physfsx.cpp PROPERTIES
  COMPILE_DEFINITIONS "DXX_SHAREPATH=\"/nonexistent/d2x-rebirth/\"")
# The engine's main() becomes d2x_engine_main(); android_main.cpp is SDL_main.
set_source_files_properties(${DXX}/similar/main/inferno.cpp PROPERTIES
  COMPILE_DEFINITIONS "DXX_SHAREPATH=\"/nonexistent/d2x-rebirth/\";DXX_git_commit=android;DXX_git_describe=d2ds;SDL_MAIN_HANDLED;main=d2x_engine_main")
target_link_libraries(main PRIVATE SDL2::SDL2 SDL2_mixer::SDL2_mixer SDL2_image::SDL2_image physfs-static GLESv1_CM GLESv2 EGL android log)
target_link_options(main PRIVATE "-Wl,-z,max-page-size=16384")
# Not linked (dlopen), but built and packaged with the APK.
add_dependencies(main ADLMIDI_shared)

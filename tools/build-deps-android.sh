#!/usr/bin/env bash
# Builds SDL2, SDL2_mixer and PhysFS for arm64-v8a into out/deps/arm64 (headers,
# libs, pkg-config files). Used only by tools/gen-dxxsconf.sh, which runs
# DXX-Rebirth's SCons configure against them; the APK builds the same sources
# itself through app/src/main/cpp/CMakeLists.txt.
set -euo pipefail
D=$(cd "$(dirname "$0")/.." && pwd)
. "$D/env.sh"
P="$D/out/deps/arm64"
B="$D/out/deps/build"
mkdir -p "$P" "$B"
TC=(-DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake"
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_shared
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$P" -DCMAKE_PREFIX_PATH="$P"
    -DCMAKE_FIND_ROOT_PATH="$P" -G Ninja)

cmake -S "$D/third_party/SDL" -B "$B/SDL" "${TC[@]}" -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF
cmake --build "$B/SDL" -j"${JOBS:-12}" && cmake --install "$B/SDL"

cmake -S "$D/third_party/SDL_mixer" -B "$B/SDL_mixer" "${TC[@]}" -DSDL2_DIR="$P/lib/cmake/SDL2" \
  -DBUILD_SHARED_LIBS=ON -DSDL2MIXER_VENDORED=OFF -DSDL2MIXER_SAMPLES=OFF -DSDL2MIXER_DEPS_SHARED=OFF \
  -DSDL2MIXER_WAVE=ON -DSDL2MIXER_VORBIS=STB -DSDL2MIXER_MIDI=ON -DSDL2MIXER_MIDI_TIMIDITY=ON \
  -DSDL2MIXER_MIDI_FLUIDSYNTH=OFF -DSDL2MIXER_MIDI_NATIVE=OFF -DSDL2MIXER_FLAC=OFF -DSDL2MIXER_MOD=OFF \
  -DSDL2MIXER_MP3=OFF -DSDL2MIXER_OPUS=OFF -DSDL2MIXER_GME=OFF -DSDL2MIXER_WAVPACK=OFF -DSDL2MIXER_CMD=OFF
cmake --build "$B/SDL_mixer" -j"${JOBS:-12}" && cmake --install "$B/SDL_mixer"

cmake -S "$D/third_party/physfs" -B "$B/physfs" "${TC[@]}" -DPHYSFS_BUILD_SHARED=OFF -DPHYSFS_BUILD_STATIC=ON \
  -DPHYSFS_BUILD_TEST=OFF -DPHYSFS_BUILD_DOCS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON
cmake --build "$B/physfs" -j"${JOBS:-12}" && cmake --install "$B/physfs"
ls -l "$P/lib"

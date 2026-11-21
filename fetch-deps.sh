#!/usr/bin/env bash
# Fetches the third-party sources into third_party/ (gitignored, pinned here).
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p third_party
SDL_TAG=release-2.30.12
if [ ! -d third_party/SDL ]; then
  git -c advice.detachedHead=false clone -q --depth 1 -b "$SDL_TAG" https://github.com/libsdl-org/SDL.git third_party/SDL
fi
if [ ! -d third_party/SDL_mixer ]; then
  git -c advice.detachedHead=false clone -q --depth 1 -b release-2.8.2 https://github.com/libsdl-org/SDL_mixer.git third_party/SDL_mixer
fi
if [ ! -d third_party/SDL_image ]; then
  git -c advice.detachedHead=false clone -q --depth 1 -b release-2.8.12 https://github.com/libsdl-org/SDL_image.git third_party/SDL_image
fi
if [ ! -d third_party/libADLMIDI ]; then
  git -c advice.detachedHead=false clone -q --depth 1 -b v1.6.2.1 https://github.com/Wohlstand/libADLMIDI.git third_party/libADLMIDI
fi
if [ ! -d third_party/physfs ]; then
  git -c advice.detachedHead=false clone -q --depth 1 -b release-3.2.0 https://github.com/icculus/physfs.git third_party/physfs
fi
if [ ! -d third_party/dxx-rebirth ]; then
  git clone -q https://github.com/dxx-rebirth/dxx-rebirth.git third_party/dxx-rebirth
fi
echo "SDL:         $(git -C third_party/SDL describe --tags 2>/dev/null || git -C third_party/SDL rev-parse --short HEAD)"
echo "SDL_mixer:   $(git -C third_party/SDL_mixer describe --tags 2>/dev/null)"
echo "SDL_image:   $(git -C third_party/SDL_image describe --tags 2>/dev/null)"
echo "libADLMIDI:  $(git -C third_party/libADLMIDI describe --tags 2>/dev/null)"
echo "physfs:      $(git -C third_party/physfs describe --tags 2>/dev/null)"
echo "dxx-rebirth: $(git -C third_party/dxx-rebirth log --oneline -1)"

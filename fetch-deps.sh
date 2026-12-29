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
# DXX-Rebirth has no release tags to follow: this is the commit that
# patches/dxx-rebirth/ is made against. Move it together with the patches.
DXX_COMMIT=fda30d3aa27e36ce6d72465d8dcf78dd44b64c26
DXX=third_party/dxx-rebirth
if [ ! -d "$DXX" ]; then
  git init -q "$DXX"
  git -C "$DXX" remote add origin https://github.com/dxx-rebirth/dxx-rebirth.git
  git -C "$DXX" fetch -q --depth 1 origin "$DXX_COMMIT"
fi
if [ "$(git -C "$DXX" rev-parse -q --verify HEAD || true)" != "$DXX_COMMIT" ]; then
  if [ -n "$(git -C "$DXX" status --porcelain)" ]; then
    echo "fetch-deps.sh: $DXX has local changes and is not at $DXX_COMMIT; save or remove them and rerun" >&2
    exit 1
  fi
  git -C "$DXX" cat-file -e "$DXX_COMMIT^{commit}" 2>/dev/null || git -C "$DXX" fetch -q origin "$DXX_COMMIT"
  git -C "$DXX" -c advice.detachedHead=false checkout -q --detach "$DXX_COMMIT"
fi
echo "SDL:         $(git -C third_party/SDL describe --tags 2>/dev/null || git -C third_party/SDL rev-parse --short HEAD)"
echo "SDL_mixer:   $(git -C third_party/SDL_mixer describe --tags 2>/dev/null)"
echo "SDL_image:   $(git -C third_party/SDL_image describe --tags 2>/dev/null)"
echo "libADLMIDI:  $(git -C third_party/libADLMIDI describe --tags 2>/dev/null)"
echo "physfs:      $(git -C third_party/physfs describe --tags 2>/dev/null)"
echo "dxx-rebirth: $(git -C third_party/dxx-rebirth log --oneline -1)"

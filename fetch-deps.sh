#!/usr/bin/env bash
# Fetches the third-party sources into third_party/ (gitignored, pinned here).
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p third_party
SDL_TAG=release-2.30.12
if [ ! -d third_party/SDL ]; then
  git -c advice.detachedHead=false clone -q --depth 1 -b "$SDL_TAG" https://github.com/libsdl-org/SDL.git third_party/SDL
fi
if [ ! -d third_party/dxx-rebirth ]; then
  git clone -q https://github.com/dxx-rebirth/dxx-rebirth.git third_party/dxx-rebirth
fi
echo "SDL:         $(git -C third_party/SDL describe --tags 2>/dev/null || git -C third_party/SDL rev-parse --short HEAD)"
echo "dxx-rebirth: $(git -C third_party/dxx-rebirth log --oneline -1)"

#!/usr/bin/env bash
# Runs DXX-Rebirth's own SCons configure (and a full compile, as a check that
# the patched tree builds with the NDK) against out/deps/arm64, then copies the
# generated dxxsconf.h and kconfig.udlr.h into app/src/main/cpp/generated/,
# which the CMake build uses, plus the compile database for reference.
# Rerun after updating third_party/dxx-rebirth or patches/. Needs
# tools/build-deps-android.sh first. The final link is expected to fail (SCons
# links an executable without -fPIC); only the compile step matters here.
set -euo pipefail
D=$(cd "$(dirname "$0")/.." && pwd)
. "$D/env.sh"
P="$D/out/deps/arm64"
SRC="$D/out/dxx-src"
OUT="$D/out/scons"
GEN="$D/app/src/main/cpp/generated"
NDKBIN="$ANDROID_NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"

"$D/tools/prepare-dxx-src.sh"
export PKG_CONFIG_LIBDIR="$P/lib/pkgconfig" PKG_CONFIG_SYSROOT_DIR=
cd "$SRC"
set +e
"$D/tools-local/scons.sh" -j"${JOBS:-12}" -k \
  d1x=0 d2x=1 builddir="$OUT/" \
  CXX="$NDKBIN/aarch64-linux-android26-clang++" \
  PKG_CONFIG=pkg-config \
  CPPFLAGS="-I$P/include -I$P/include/SDL2 -DANDROID" \
  LINKFLAGS="-L$P/lib -shared" \
  host_platform=linux sdl2=1 opengl=1 opengles=1 opengles_lib=GLESv1_CM egl_lib=EGL \
  sdlmixer=1 sdlimage=1 screenshot=none adlmidi=runtime editor=0 \
  words_need_alignment=0 max_joysticks=8 lto=0 pch=0 syspch=0 \
  git_describe_version=0 git_status=0 show_tool_version=0 show_linker_version=0 show_assembler_version=0 \
  record_sconf_results=1 compilation_database="$OUT/compile_commands.json" \
  verbosebuild=1 "$OUT" 2>&1 | tee "$D/logs/scons.log"
rc=${PIPESTATUS[0]}
set -e
echo "== scons exit $rc (link failure expected)"
if grep -E "^[^ ]+\.(cpp|h):[0-9]+:[0-9]+: (fatal )?error:" "$D/logs/scons.log" | head -5 | grep -q .; then
  echo "== COMPILE ERRORS, see logs/scons.log"; exit 1
fi
mkdir -p "$GEN"
cp "$OUT/dxxsconf.h" "$GEN/dxxsconf.h"
# the header names the path it was generated from: write a placeholder instead
sed "s#$D#<build-dir>#g" "$OUT/d2x-rebirth/kconfig.udlr.h" > "$GEN/kconfig.udlr.h"
sed -i "1,3s|_HOME_USER_DESCENT2_DS_BUILD_OUT_SCONS_||" "$GEN/dxxsconf.h"
python3 - "$OUT/compile_commands.json" "$GEN/sources.txt" <<'EOF'
import json, sys
cc = [e["file"] for e in json.load(open(sys.argv[1])) if e["file"].endswith(".cpp")]
open(sys.argv[2], "w").write("\n".join(sorted(cc)) + "\n")
EOF
echo "== generated: $(ls "$GEN")"

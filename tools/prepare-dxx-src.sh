#!/usr/bin/env bash
# Exports third_party/dxx-rebirth (HEAD) to out/dxx-src and applies
# patches/dxx-rebirth/*.patch in order. third_party itself is never modified.
# Skips the work when the source commit and the patch set are unchanged.
set -euo pipefail
D=$(cd "$(dirname "$0")/.." && pwd)
SRC="$D/out/dxx-src"
STAMP="$( (git -C "$D/third_party/dxx-rebirth" rev-parse HEAD; cat "$D"/patches/dxx-rebirth/*.patch 2>/dev/null) | sha256sum | cut -c1-16)"
if [ -f "$SRC/.d2ds-stamp" ] && [ "$(cat "$SRC/.d2ds-stamp")" = "$STAMP" ]; then
  echo "== dxx-src up to date ($STAMP)"
  exit 0
fi
rm -rf "$SRC" && mkdir -p "$SRC"
git -C "$D/third_party/dxx-rebirth" archive HEAD | tar x -C "$SRC"
for p in "$D"/patches/dxx-rebirth/*.patch; do
  [ -e "$p" ] || continue
  echo "== patch $(basename "$p")"
  patch -d "$SRC" -p1 --forward -s < "$p"
done
echo "$STAMP" > "$SRC/.d2ds-stamp"

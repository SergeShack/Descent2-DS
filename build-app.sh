#!/usr/bin/env bash
# Builds the Descent2-DS APK (app/); tools/run-app-from-pc.sh installs and
# runs it over adb.
#
#   ./build-app.sh            assembleDebug
#   ./build-app.sh assembleRelease
set -euo pipefail
D=$(cd "$(dirname "$0")" && pwd)
. "$D/env.sh"
TASK=${1:-assembleDebug}
mkdir -p "$D/logs"
"$D/fetch-deps.sh"
"$D/tools/prepare-dxx-src.sh"
cd "$D"
echo "sdk.dir=$ANDROID_HOME" > local.properties
start=$(date +%s)
set +e
./gradlew ":app:$TASK" --console=plain 2>&1 | tee "$D/logs/app-build.log"
rc=${PIPESTATUS[0]}
set -e
echo "$rc" > "$D/logs/app-build.exit"
echo "== gradle exit $rc in $(( $(date +%s) - start ))s"
[ "$rc" -eq 0 ] || exit "$rc"
APK=$(find app/build/outputs/apk -name '*.apk' -newer local.properties | head -1)
ls -l "$APK"
unzip -l "$APK" | grep '\.so$'

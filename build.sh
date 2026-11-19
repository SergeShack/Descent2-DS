#!/usr/bin/env bash
# Builds the dual-screen probe APK and, if a device is visible to adb,
# installs it, runs it and saves logcat.
#
#   ./build.sh                       assembleDebug, run 30 s in presentation mode
#   ./build.sh --mode activity       bottom screen as an Activity (setLaunchDisplayId)
#   ./build.sh --seconds 60 --no-run
set -euo pipefail
D=$(cd "$(dirname "$0")" && pwd)
. "$D/env.sh"
TASK=assembleDebug MODE=presentation SECONDS_RUN=30 RUN=1
while [ $# -gt 0 ]; do
  case "$1" in
    --mode) MODE=$2; shift 2;;
    --seconds) SECONDS_RUN=$2; shift 2;;
    --no-run) RUN=0; shift;;
    --release) TASK=assembleRelease; shift;;
    *) TASK=$1; shift;;
  esac
done
PKG=io.github.sergeshack.descent2ds.probe
mkdir -p "$D/logs"
"$D/fetch-deps.sh"

cd "$D/probe"
echo "sdk.dir=$ANDROID_HOME" > local.properties
start=$(date +%s)
set +e
./gradlew "$TASK" --console=plain 2>&1 | tee "$D/logs/build.log"
rc=${PIPESTATUS[0]}
set -e
echo "$rc" > "$D/logs/build.exit"
echo "== gradle exit $rc in $(( $(date +%s) - start ))s"
[ "$rc" -eq 0 ] || exit "$rc"
APK=$(find app/build/outputs/apk -name '*.apk' -newer local.properties | head -1)
ls -l "$APK"

[ "$RUN" -eq 1 ] || exit 0
if ! adb devices | awk 'NR>1 && $2=="device"' | grep -q .; then
  echo "== no adb device: connect the Duo Lite (USB to this server, or adb connect IP:PORT) and rerun"
  adb devices
  exit 0
fi
adb install -r "$APK"
adb logcat -c
adb shell am start -n "$PKG/.LauncherActivity" --es mode "$MODE"
sleep "$SECONDS_RUN"
LOG="$D/logs/run-$MODE-$(date +%Y%m%d-%H%M%S).log"
adb logcat -d -v time D2DS:V D2DS.native:V SDL:V SDL/APP:V AndroidRuntime:E DEBUG:V libc:F ActivityTaskManager:I '*:S' > "$LOG"
adb shell am force-stop "$PKG"
echo "== logcat saved: $LOG"
grep -E "DISPLAY|BOTTOM|STAT|PAD|FATAL" "$LOG" | head -60

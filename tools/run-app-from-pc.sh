#!/usr/bin/env bash
# Runs Descent2-DS on the Duo Lite over adb, saves logcat
# (streamed: the Duo's 256 KiB buffer is pruned), screenshots of both screens
# and window dumps:  ./run-app.sh [seconds] [label]
set -u
# Settings (adb serial of the Duo, adb binary): local.env, see local.env.example.
D2DS_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
[ -f "$D2DS_ROOT/local.env" ] && . "$D2DS_ROOT/local.env"
ADB=${ADB:-adb}
S=${DUO_ADB_SERIAL:?set DUO_ADB_SERIAL to the Duo’s adb serial (ip:port) in local.env}
SEC=${1:-20}; LABEL=${2:-app}
PKG=io.github.sergeshack.descent2ds
OUT=logs/$LABEL-$(date +%Y%m%d-%H%M%S); mkdir -p "$OUT"
$ADB -s $S logcat -c
$ADB -s $S logcat -v time > "$OUT/logcat-all.txt" 2>&1 &
LC=$!
sleep 1
$ADB -s $S shell am start -n $PKG/.LauncherActivity
sleep $((SEC / 2))
$ADB -s $S shell dumpsys SurfaceFlinger --display-id > "$OUT/sf-displays.txt" 2>&1
for id in $(grep -oE 'Display [0-9]+' "$OUT/sf-displays.txt" | awk '{print $2}'); do
  $ADB -s $S exec-out screencap -p -d "$id" > "$OUT/screen-$id.png"
done
$ADB -s $S shell dumpsys window windows > "$OUT/window-windows.txt" 2>&1
sleep $((SEC - SEC / 2))
$ADB -s $S shell run-as $PKG true 2>/dev/null && $ADB -s $S shell "ls -la /sdcard/Android/data/$PKG/files/ /sdcard/Android/data/$PKG/files/*" > "$OUT/files.txt" 2>&1
$ADB -s $S shell "ls -la /sdcard/Android/data/$PKG/files/ /sdcard/Android/data/$PKG/files/*/ ; cat /sdcard/Android/data/$PKG/files/user/descent.cfg" > "$OUT/files.txt" 2>&1
kill $LC 2>/dev/null; sleep 1
grep -E " (D2DS|SDL|SDL/APP|AndroidRuntime|DEBUG|libc|DXX)\b|ANR|FATAL|$PKG" "$OUT/logcat-all.txt" > "$OUT/logcat-app.txt"
echo "$OUT"

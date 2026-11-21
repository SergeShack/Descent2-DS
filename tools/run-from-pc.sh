#!/usr/bin/env bash
# Runs the probe on the Duo Lite over adb: ./run.sh presentation|activity [seconds]
set -u
# Settings (adb serial of the Duo, adb binary): local.env, see local.env.example.
D2DS_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
[ -f "$D2DS_ROOT/local.env" ] && . "$D2DS_ROOT/local.env"
ADB=${ADB:-adb}
S=${DUO_ADB_SERIAL:?set DUO_ADB_SERIAL to the Duo’s adb serial (ip:port) in local.env}
MODE=${1:-presentation}; SEC=${2:-30}
PKG=io.github.sergeshack.descent2ds.probe
OUT=logs/$MODE-$(date +%Y%m%d-%H%M%S); mkdir -p "$OUT"
$ADB -s $S logcat -c
# The Duo's main buffer is 256 KiB and logd prunes the chattiest uid, so stream it live.
$ADB -s $S logcat -v time > "$OUT/logcat-all.txt" 2>&1 &
LC=$!
sleep 1
$ADB -s $S shell am start -n $PKG/.LauncherActivity --es mode "$MODE"
sleep $((SEC / 2))
$ADB -s $S shell dumpsys SurfaceFlinger --display-id > "$OUT/sf-displays.txt" 2>&1
for id in $(grep -oE 'Display [0-9]+' "$OUT/sf-displays.txt" | awk '{print $2}'); do
  $ADB -s $S exec-out screencap -p -d "$id" > "$OUT/screen-$id.png"
done
$ADB -s $S shell dumpsys window windows > "$OUT/window-windows.txt" 2>&1
$ADB -s $S shell dumpsys window displays > "$OUT/window-displays.txt" 2>&1
$ADB -s $S shell dumpsys activity activities > "$OUT/activities.txt" 2>&1
sleep $((SEC - SEC / 2))
kill $LC 2>/dev/null; sleep 1
grep -E " (D2DS|D2DS\.native|SDL|SDL/APP|AndroidRuntime|DEBUG|libc)\b|ANR|FATAL|$PKG" "$OUT/logcat-all.txt" > "$OUT/logcat-probe.txt"
$ADB -s $S shell am force-stop $PKG
echo "$OUT"

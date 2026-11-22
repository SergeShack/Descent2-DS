#!/usr/bin/env bash
# Builds the Descent2-DS APK (app/); tools/run-app-from-pc.sh installs and
# runs it over adb.
#
#   ./build-app.sh            assembleDebug
#   ./build-app.sh assembleRelease   (also writes release/, see below)
set -euo pipefail
D=$(cd "$(dirname "$0")" && pwd)
. "$D/env.sh"
TASK=${1:-assembleDebug}
# release key: a keystore properties file next to the toolchain's keys, unless local.env names another
if [ -z "${RELEASE_KEYSTORE_PROPERTIES:-}" ] && [ -f "$HOME/openmw-ds-build/keys/descent2ds-keystore.properties" ]; then
  export RELEASE_KEYSTORE_PROPERTIES="$HOME/openmw-ds-build/keys/descent2ds-keystore.properties"
fi
case "$TASK" in
  *Release*)
    P=${RELEASE_KEYSTORE_PROPERTIES:-}
    K=${RELEASE_KEYSTORE:-${D2DS_KEYSTORE:-}}
    if [ -n "$P" ]; then
      [ -f "$P" ] || { echo "build-app.sh: RELEASE_KEYSTORE_PROPERTIES: no such file: $P" >&2; exit 2; }
    elif [ -z "$K" ] || [ ! -f "$K" ] || [ -z "${RELEASE_KEYSTORE_PASSWORD:-${D2DS_KEYSTORE_PASSWORD:-}}" ] || [ -z "${RELEASE_KEY_ALIAS:-${D2DS_KEY_ALIAS:-}}" ]; then
      echo "build-app.sh: a release build needs the signing key: set RELEASE_KEYSTORE_PROPERTIES" >&2
      echo "  (storeFile, storePassword, keyAlias, keyPassword), or RELEASE_KEYSTORE (an existing file)," >&2
      echo "  RELEASE_KEY_ALIAS and RELEASE_KEYSTORE_PASSWORD in local.env (see local.env.example)." >&2
      exit 2
    fi ;;
esac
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

# a release build also gives the files a release publishes, in release/:
# Descent2-DS-<version>.apk, the same file as Descent2-DS.apk (the name the
# latest-release download link uses) and their SHA-256
case "$TASK" in
  *Release*)
    V=$(sed -n 's/^val d2dsVersion = "\(.*\)"$/\1/p' app/build.gradle.kts)
    mkdir -p release
    cp "$APK" "release/Descent2-DS-$V.apk"
    cp "$APK" release/Descent2-DS.apk
    (cd release && sha256sum -b "Descent2-DS-$V.apk" Descent2-DS.apk > "Descent2-DS-$V.apk.sha256" && cat "Descent2-DS-$V.apk.sha256") ;;
esac

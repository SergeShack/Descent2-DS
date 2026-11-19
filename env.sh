# Descent2-DS build environment. Reuses the OpenMW-DS toolchain (JDK 21,
# Android SDK, NDK 29, CMake 3.22.1) read-only; nothing here changes it.
source "$HOME/openmw-ds-build/env.sh"
export D2DS="$HOME/descent2-ds-build"
export ANDROID_NDK="$ANDROID_HOME/ndk/29.0.14206865"
export ANDROID_NDK_HOME="$ANDROID_NDK"
export PATH="$ANDROID_HOME/platform-tools:$ANDROID_HOME/build-tools/36.0.0:$ANDROID_HOME/cmake/3.22.1/bin:$PATH"

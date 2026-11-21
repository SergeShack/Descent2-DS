# Descent2-DS

Port of Descent 2 (DXX-Rebirth, d2x) to the Retroid Pocket Duo Lite
(top 1920x1080, bottom 1280x960).

## Toolchain

None of its own: `env.sh` sources `~/openmw-ds-build/env.sh` (Temurin JDK 21,
Android SDK with platforms android-37, build-tools 36.0.0, NDK 29.0.14206865,
CMake 3.22.1 with ninja, platform-tools/adb) and uses it read-only.
Gradle 9.5.1 comes through the wrapper, AGP 9.2.1, as in LBA2-DS.

## Layout

| Path | What |
|---|---|
| `env.sh` | toolchain environment |
| `fetch-deps.sh` | clones `third_party/SDL` (release-2.30.12) and `third_party/dxx-rebirth` (gitignored) |
| `build.sh` | builds the probe APK; if `adb devices` shows a device, installs, runs 30 s, saves logcat to `logs/` |
| `probe/` | stage 0: dual-screen probe (below) |
| `logs/` | build.log, build.exit, run-*.log (gitignored) |

## Stage 0: the dual-screen probe (`probe/`)

Question it answers: can one SDL2 + GLES 1.x context (what DXX-Rebirth uses
with `sdl2=1 opengles=1`) draw both screens of the Duo Lite?

- `ProbeActivity` (an `SDLActivity`, started on display 0 by `LauncherActivity`):
  native `main` in `app/src/main/cpp/probe.c` draws a spinning triangle and the
  FPS on the top screen, vsync on.
- Bottom screen, two paths, picked by the `mode` extra:
  - `presentation` (default): an `android.app.Presentation` on the first
    non-default PRESENTATION display, holding a `SurfaceView`; if it throws,
    falls back to the Activity path.
  - `activity`: `BottomActivity` started with `setLaunchDisplayId`, using the
    focus-anchor trick from OpenMW-DS / LBA2-DS so it does not keep focus.
- The bottom `Surface` goes to native through JNI (`ANativeWindow_fromSurface`);
  native makes a second `EGLSurface` with SDL's EGLDisplay/EGLConfig/EGLContext
  and draws it at 30 Hz from the SDL thread (swap interval 0), then gives the
  context back to SDL's surface. Surface loss (lid, home) is handled under a lock.
- Touches on the bottom are logged and drawn as fading dots; pad events are
  logged on the top (Java and SDL side) and flagged if they land on the bottom.
- Logs: tags `D2DS` (Java) and `D2DS.native`. Lines start with DISPLAY,
  BOTTOM, PAD, STAT.

```
./build.sh                         # build + run 30 s (presentation)
./build.sh --mode activity         # Activity path
./build.sh --no-run                # build only
adb shell am start -n io.github.sergeshack.descent2ds.probe/.LauncherActivity --es mode activity
```

Prior art on the same device (LBA2-DS `CompanionActivity`): a Presentation
cannot hide the bottom screen's navigation bar, because the bar follows the
focused window and a Presentation never has focus. The probe checks both paths.

## Stage 1: D2X-Rebirth on the top screen (`app/`)

The game itself, single screen for now. Root Gradle project (`settings.gradle.kts`,
`app/`); `probe/` stays a separate Gradle build.

```
./build-app.sh                  # -> app/build/outputs/apk/debug/app-debug.apk
tools/run-app-from-pc.sh        # install and run over adb
```

How the native build works:

- `third_party/dxx-rebirth` is never edited. `tools/prepare-dxx-src.sh` exports it to
  `out/dxx-src` and applies `patches/dxx-rebirth/*.patch` (build-app.sh runs it).
- `tools/build-deps-android.sh` builds SDL2 / SDL2_mixer / PhysFS into `out/deps/arm64`, and
  `tools/gen-dxxsconf.sh` runs DXX-Rebirth's own SCons configure + compile against them with
  the NDK clang (SCons from PyPI in `tools-local/`). It writes `app/src/main/cpp/generated/`:
  `dxxsconf.h`, `kconfig.udlr.h`, `sources.txt`. Rerun both after bumping dxx-rebirth.
- `app/src/main/cpp/CMakeLists.txt` builds SDL2 2.30.12, SDL2_mixer 2.8.2 (WAV, OGG via
  stb_vorbis, MIDI via built-in Timidity), PhysFS 3.2.0 and the engine from source, with the
  SCons configuration `sdl2=1 opengles=1 sdlmixer=1 sdlimage=0 screenshot=none editor=0`.
  Multiplayer stays compiled in: upstream's `use_udp=0` build does not compile.
- `android_main.cpp` is `SDL_main`: makes `<files>/data` (game data, `-hogdir`) and
  `<files>/user` (`D2X_REBIRTH_HOME`: config, pilots, saves), seeds `descent.cfg` with
  1920x1080, and without `descent2.hog`/`d2demo.hog` shows where to put the files.
  `<files>` = `/storage/emulated/0/Android/data/io.github.sergeshack.descent2ds/files`.
- Java: `LauncherActivity` (starts the game on display 0), `GameActivity` (SDLActivity,
  `SDL_JOYSTICK_HIDAPI=0`), `DualScreen` (LBA2-DS's ensureCompanion /
  returnToGameDisplayIfMoved / onCompanionBackgrounded, idle until stage 2 sets a companion).

Copying game data from a PC with the Duo on adb:

```
adb push descent2.hog descent2.ham descent2.s11 descent2.s22 *.pig /sdcard/Android/data/io.github.sergeshack.descent2ds/files/data/
```

## Local settings

Copy `local.env.example` to `local.env` and set the Duo's adb serial (`DUO_ADB_SERIAL`),
and if needed the adb binary (`ADB`) and the toolchain's env.sh (`OPENMW_DS_ENV`).

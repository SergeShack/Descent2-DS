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

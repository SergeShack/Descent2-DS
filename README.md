# Descent2-DS

Descent 2 for the Retroid Pocket Duo Lite, using both screens: the game on the
top screen (1920x1080) and a live automap, the status bar and touch buttons on
the bottom screen (1280x960). The engine is [DXX-Rebirth](https://github.com/dxx-rebirth/dxx-rebirth)
(d2x), with a set of patches in `patches/dxx-rebirth/`.

![Descent 2 on Retroid Pocket Duo Lite: cockpit on the top screen, live map and touch buttons on the bottom](docs/duo-lite.jpg)

No game data is included. You need your own copy of Descent 2 (or the
shareware demo).

## Requirements

- Retroid Pocket Duo Lite (Android 15)
- Descent 2 game files: `descent2.hog`, `descent2.ham`, `descent2.s11`,
  `descent2.s22` and the `*.pig` files, or the free demo's files (see Installing)
- To build: a Linux machine with JDK 21, Android SDK (platform android-37,
  build-tools 36.0.0), NDK 29.0.14206865, CMake 3.22.1 with ninja, git and
  Python 3; Gradle comes through the wrapper.

## Building

```
./build-app.sh                   # -> app/build/outputs/apk/debug/app-debug.apk
./build-app.sh assembleRelease   # -> app/build/outputs/apk/release/app-release.apk
```

A release build needs the signing key (see `local.env.example`). It also
writes the files a release publishes to `release/`: `Descent2-DS.apk` (the
same name in every release, which the latest-release download link uses) and
`Descent2-DS.apk.sha256`. The version is set in one place, `d2dsVersion` in
`app/build.gradle.kts`, and shown in the main menu.

`env.sh` sets up the toolchain; by default it sources `~/openmw-ds-build/env.sh`,
or the file named by `OPENMW_DS_ENV`. `build-app.sh` fetches the third-party
sources into `third_party/` (`fetch-deps.sh`), copies DXX-Rebirth to
`out/dxx-src` with the patches applied, and builds SDL2 2.30.12, SDL2_mixer
2.8.2, SDL2_image 2.8.12 (PCX), PhysFS 3.2.0, libADLMIDI and the engine from
source with CMake.

The engine's build configuration (`app/src/main/cpp/generated/`) comes from
DXX-Rebirth's own SCons configure, run with the NDK by `tools/gen-dxxsconf.sh`
after `tools/build-deps-android.sh`. Rerun both after updating DXX-Rebirth or
the patches.

## Local settings

Copy `local.env.example` to `local.env` and set the Duo's adb serial
(`DUO_ADB_SERIAL`), and if needed the adb binary (`ADB`) and the toolchain's
env.sh (`OPENMW_DS_ENV`).

## Installing

Download the APK of the latest release and install it:
[Descent2-DS.apk](https://github.com/SergeShack/Descent2-DS/releases/latest/download/Descent2-DS.apk)
(this link always points to the newest version; each release has the APK under
this name, with its SHA-256 in `Descent2-DS.apk.sha256`).
A new version installs over the old one and keeps the settings and saves.
From a build of your own: `adb install -r app/build/outputs/apk/release/app-release.apk`
(or the debug APK).

Then put the game files where the game finds them. There are two places.

**A folder of your choice** (e.g. `/sdcard/Descent2`), reachable with any file
manager or over USB:

1. Copy the game files there, for example with
   ```
   adb push descent2.hog descent2.ham descent2.s11 descent2.s22 *.pig /sdcard/Descent2/
   ```
2. Start the app. Without game files it shows the game data screen; choose
   *Choose folder…*, allow *All files access* for the app on the settings page
   that opens (Android asks for it to read folders outside the app's own), and
   come back.
3. Go to the folder in the browser, choose *Use this folder* (only a folder
   with `descent2.hog` or `d2demo.hog` in it is taken), then *Start game*.

The choice is kept. To change it later, use Options > *Game data folder...* in
the game's menu; the new folder is used from the next start of the game.
*Use the app's folder* on that screen goes back to the default.

**The app's own folder**, which needs no permission (on Android 15 file
managers usually cannot open `Android/data`, but adb can):

```
adb push descent2.hog descent2.ham descent2.s11 descent2.s22 *.pig \
    /sdcard/Android/data/io.github.sergeshack.descent2ds/files/data/
```

Start the app once first so it creates this folder.

No copy of the game? The free Descent 2 demo (Interplay, 1996) works too:
it is on the Internet Archive as [Descent 2 Demo](https://archive.org/details/descent-2-demo).
From its CD image copy `D2DEMO.HOG`, `D2DEMO.HAM` and `D2DEMO.PIG` (and
`D2DEMO.DEM`, a recorded demo, if you like) to either folder:

```
adb push D2DEMO.HOG D2DEMO.HAM D2DEMO.PIG /sdcard/Descent2/
```

Configuration, pilots and saves are always in the app's own folder,
`/sdcard/Android/data/io.github.sergeshack.descent2ds/files/user/`, whichever
data folder is used; `d2ds.cfg` there holds this port's own settings.
Uninstalling the app deletes that folder: to keep the pilots and saves, copy it
first (`adb pull /sdcard/Android/data/io.github.sergeshack.descent2ds/files/user/`).

`tools/run-app-from-pc.sh [seconds] [label]` installs nothing; it starts the
game over adb and saves logcat and screenshots of both screens to `logs/`.

## Screens

Options > Graphics > *Cockpit on top screen* picks the layout; it switches at
once and is remembered:

- on (default): the D2 cockpit with its full HUD on top (F3 cycles it); the map
  at full height and the buttons below
- off: the full view on top; map, buttons and the D2 status bar below

Options > Graphics > *Anaglyph 3D (red/cyan)* (off by default) draws the view
on the top screen and the map for red/cyan glasses, red lens on the left eye,
with Dubois colours and a white limit per lens against flicker. The cockpit
and HUD float a little in front of the screen and menus are flat, all in the
same colours; the status bar and buttons keep their own. The items below it
set the eye separation, the convergence (the distance where the view is
flat), the maps' depth, the cockpit's depth, brightness, color, white
limit and swapped eyes. Everything switches at once and is remembered in
`d2ds.cfg`, which also has the finer `Anaglyph*` values.

The map on the bottom screen follows the ship. One finger drags to orbit it,
two fingers pinch to zoom and drag to pan, a double tap resets the view.

## Controls

Gamepad (defaults, changeable in Options > Controls):

| Input | Action |
|---|---|
| Left stick | throttle / slide left-right |
| Right stick | turn / pitch |
| R1 / L1 | fire primary / secondary |
| R2 / L2 | bank right / left |
| A | afterburner |
| B / X | slide up / down |
| Y | drop bomb |
| D-pad down | flare |
| Back / Select | automap |
| Start | game menu |
| L3 | Guide-Bot menu |
| R3 | gyro aiming on/off |

Bottom-screen buttons: bomb, flare, headlight, energy-to-shield converter (hold)
and the Guide-Bot menu. Tapping the weapon boxes of the status bar cycles the
primary and secondary weapons. While the Guide-Bot menu is open, its commands
are buttons on the bottom screen; on the gamepad the D-pad selects, A chooses
and B closes.

Android's on-screen keyboard opens on text fields, such as the pilot name and
the description of a save. Back closes it, a tap on the field brings it back.

Gyro aiming turns the ship with the handheld, on top of the sticks. Options >
Controls has it on/off, its sensitivity (50-300%) and a pitch invert;
*Invert Y (stick)* there inverts the right stick.

## Layout

| Path | What |
|---|---|
| `app/` | the Android app: Java shell, native glue, CMake build |
| `patches/dxx-rebirth/` | patches to DXX-Rebirth, applied in order |
| `tools/` | dependency build, SCons configuration, source preparation, run scripts |
| `probe/` | a minimal SDL2 app that tests drawing both screens from one GL context |

## Licenses

- DXX-Rebirth and the patches to it: DXX-Rebirth's `COPYING.txt` (the Parallax
  license for the original Descent source, and the terms for the DXX and Rebirth
  contributions).
- SDL2, SDL2_mixer, SDL2_image, PhysFS: zlib license.
- libADLMIDI: LGPL / GPL in its parts; this build uses its DOSBox OPL3
  emulator (GPL v2+).

The APK carries these license texts in `assets/licenses/`. The source code of
every release, including the patches, is in this repository
(https://github.com/SergeShack/Descent2-DS) at the matching tag.
Descent 2 and its data are not part of this project.

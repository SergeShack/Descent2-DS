# Changelog

## 1.2.2

### Fixes

- The top screen no longer turns lighter after a text field closes. Black
  became dark grey over the whole picture when the field had been used with
  the buttons.
- The jukebox plays MP3 and FLAC files. It listed them before, but could not
  load them.
- With the jukebox in continuous order, level music also starts when no
  briefing music is set.

## 1.2.1

### Features

- The on-screen keyboard opens on text fields, such as the pilot name and
  the description of a save, whichever screen the game was started from.
  The picture moves up while the keyboard would cover the field. Back closes
  the keyboard; a tap on the field brings it back.

### Notes

- Building from a fresh checkout works again: `fetch-deps.sh` gets the
  DXX-Rebirth commit that the patches are made against, not its latest one.

## 1.2.0

### Features

- Optional red/cyan anaglyph 3D on both screens: Options > Graphics >
  *Anaglyph 3D (red/cyan)*, off by default. It covers the view on the top
  screen, the map on the bottom screen and the full-screen automap. The
  colours are mixed with the Dubois red/cyan matrix and a "white comfort"
  limit per lens, which keeps reds and whites from flickering between the
  eyes. The cockpit and HUD float a little in front of the screen, so that
  walls close to the ship do not come out in front of them; menus are flat
  (the same for both eyes), and while one is open the cockpit is too. All of
  it goes through the same colours; the status bar and buttons on the
  bottom screen keep their own.
- Its settings in Options > Graphics apply at once and are saved in
  `d2ds.cfg`: *Anaglyph eye separation* (1-10, 3 by default, each step about
  1.2 times the last), *Anaglyph convergence* (the distance where the view
  is flat, 1-10, 4 by default, a little under one segment ahead), *Anaglyph map
  depth* (1-10, 2 by default, on the scale of the eye separation; the maps
  converge on the ship), *Anaglyph cockpit depth* (0-10, 4 by default,
  0 = in the plane of the screen), *Anaglyph brightness* (0.80-2.00, 1.25 by
  default), *Anaglyph color* (0-100%, 80% by default), *Anaglyph white
  limit* (50-200% of the reference preset, 110% by default, scales both
  lenses' limits) and *Anaglyph swap eyes* (red lens on the
  right eye).
- In 3D the maps' lines are 4 pixels wide instead of 2, which keeps thin
  lines from breaking up in the two colours.
- `d2ds.cfg` also has the values the menu does not show (read at start;
  defaults in brackets): `AnaglyphMapLineWidth` (4.0), `AnaglyphRedGain`
  (1.15), `AnaglyphCyanGain` (1.40), `AnaglyphShoulder` (0.25), and the
  white limits per lens, `AnaglyphWhiteRed` (0.34) and `AnaglyphWhiteCyan`
  (0.47).
- The bottom screen is redrawn at 60 instead of 30 frames per second, once per
  top frame. Measured on the Duo Lite, the top screen stays at 60 in every
  mode, with the GPU under 50% busy.

### Notes

- With the anaglyph on, the GPU is 80-90% busy. The top screen stays at 60
  frames per second; the bottom screen drops to 30-45 at times while turning.

## 1.1.0

### Features

- The game data can be in a folder of your choice, e.g. `/sdcard/Descent2`,
  which any file manager reaches (on Android 15 most cannot open
  `Android/data`). The game data screen shows the folder in use and has a
  folder browser to pick another one; it comes up by itself when no game files
  are found, and from Options > *Game data folder...* in the game. A folder is
  only taken if it holds `descent2.hog` or `d2demo.hog`. Reading a folder
  outside the app's own needs *All files access*, which the screen asks for.
  The app's own folder stays the default and works as before.
- The game data screen works with the gamepad: D-pad to move, A to choose,
  B to go back.
- The release APK is now always called `Descent2-DS.apk`, so
  https://github.com/SergeShack/Descent2-DS/releases/latest/download/Descent2-DS.apk
  always downloads the newest version.

### Notes

- Configuration, pilots and saves stay in the app's own folder,
  `/sdcard/Android/data/io.github.sergeshack.descent2ds/files/user/`, whichever
  data folder is used. Uninstalling the app deletes them; copy that folder
  first to keep them.
- Installs over 1.0.0 and keeps its settings, pilots and saves.

## 1.0.0

First release of Descent 2 for the Retroid Pocket Duo Lite.

### Features

- Both screens in use: the game on the top screen, a live automap, the D2
  status bar and touch buttons on the bottom screen.
- Two layouts, switched at run time in Options > Graphics: the D2 cockpit with
  its full HUD on top (default), or the full view on top with the status bar
  below.
- Live automap that follows the ship: drag to orbit, pinch to zoom, two-finger
  drag to pan, double tap to reset.
- Touch buttons for bomb, flare, headlight, energy-to-shield converter and the
  Guide-Bot menu; tapping the status bar's weapon boxes cycles weapons.
- Guide-Bot menu on the bottom screen as buttons, and on the gamepad (D-pad,
  A to choose, B to close).
- Gyro aiming on top of the sticks, with sensitivity and pitch invert in
  Options > Controls; R3 toggles it.
- Gamepad layout for the Duo Lite (fire on R1/L1, bank on L2/R2), and an
  Invert Y option for the stick.
- Music through libADLMIDI (OPL3 FM synthesis) with the Descent 2 bank.
- Touch in the menus, the app's version in the main menu.

### Requirements

- Retroid Pocket Duo Lite (Android 15).
- Your own Descent 2 game files, or the shareware demo. No game data is
  included.

### Installation

Install the APK, start it once, then copy the game files into
`/sdcard/Android/data/io.github.sergeshack.descent2ds/files/data/` (see
README.md).

### Known limitations

- Built for the Duo Lite's two screens only; other devices are not tested.
- Arm64 only.
- Multiplayer is compiled in but not tested.

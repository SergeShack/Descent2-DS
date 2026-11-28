# Changelog

## Unreleased

### Features

- Optional red/cyan anaglyph 3D for the view on the top screen: Options >
  Graphics > *Anaglyph 3D (red/cyan)*, off by default, with *Anaglyph 3D
  depth* (1-10) for the eye separation. It switches at once and is saved in
  `d2ds.cfg` (`Anaglyph`, `AnaglyphDepth`). The cockpit, HUD, menus and
  inset views stay in full color.
- With anaglyph 3D on, the map is in anaglyph 3D too: the live map on the
  bottom screen and the full-screen automap, converging on the ship, with the
  depth setting scaled to the map's camera distance. Options > Graphics >
  *Anaglyph on map* (on by default; `AnaglyphMap`) turns this off. The status
  bar, buttons and frames stay in full color.
- Test option: Options > Graphics > *Bottom screen 60 fps (test)* (off by
  default; `BottomScreen60`) redraws the bottom screen after every top frame,
  60 instead of 30 times a second. The top screen stayed at 60 fps in every
  combination measured on the Duo Lite.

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

# Changelog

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
- The Guide-Bot menu's gamepad controls have not been tested on the device.
- Multiplayer is compiled in but not tested.

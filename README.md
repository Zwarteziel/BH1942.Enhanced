<img width="2560" height="1440" alt="BH1942-Enhanced 2026-12-03 20-55-05-03" src="https://github.com/user-attachments/assets/88bc9363-ec71-4990-9b1a-fba3c4a50ce0" />

# Battlehawks 1942 Enhanced

Version 0.1.26

In 1988 Lucasfilm Games released **Battlehawks 1942**, the first of Lawrence
Holland's World War II flight simulations. You fly for the US Navy or the
Imperial Japanese Navy in the great carrier battles of 1942: the Coral Sea,
Midway, the Eastern Solomons and Santa Cruz. You escort, intercept, dive-bomb
and torpedo in aircraft such as the Wildcat, Dauntless, Avenger, Zero, Val and
Kate.

Battlehawks 1942 Enhanced lets you play the MS-DOS version of **Battlehawks
1942** on a modern Windows installation without the need to install DOSBox.
You need your own copy of the original game files. The original `BH.EXE` runs
unchanged inside a small PC emulation layer, shared with BOB Enhanced and made
for these games: [ZWZ.DOS.Enhanced.Core](https://github.com/Zwarteziel/ZWZ.DOS.Enhanced.Core).
SDL3 handles the window, scaling, sound and controllers.

## What's enhanced

_Graphics_
- **Sky bands** The single-coloured sky gets bands near the horizon. You can choose between dithered or smoother looks, or the original sky.
- **Ground dots** An addition, off by default: points fixed on the sea show your height and speed when you fly low over the one-coloured water. They are drawn only on the sea, behind planes, ships and the cockpit, in neat rows or scattered (`ground_dots_randomize=1`). Turn them on with `ground_dots=1` in the ini file or Ctrl+D during the game. `ground_dots_spacing` sets the distance between them (360 feet by default, 80 to 2000).
- **CRT shader** The VGA mode of Battlehawks uses the 16 EGA colours, so by default the picture looks like an EGA monitor of the time, with the CRT shaders and colour emulation of DOSBox Staging 0.83. A VGA monitor can be chosen too.
- **Display** Window or full screen, with the original 4:3 aspect ratio, and *sharp*, *nearest* or *linear* scaling.

_Sound_
- **AdLib sound** Battlehawks only had PC speaker sound. An optional AdLib mode plays the engine and other tones with a fuller FM sound, emulated with Nuked-OPL3.
- **Tandy sound** The game contains sound for the Tandy 1000 sound chip that was switched off before release. An experimental option switches it back on.

_Gameplay_
- **Steady frame rate** The flight view runs at a steady pace, so the game no longer slows down when many planes and bullets are on screen. By default 30 frames per second, so that every frame stays on a 60, 120 or 144 Hz monitor equally long (on 144 Hz 28.8) and the picture moves evenly. The game moves equally fast at any of these rates. `frame_rate=26.3` gives the pace that LucasArts gave the game in 1993, which on a fast machine moved about 10% faster.
- **Correct speed** The game measures the speed of the PC at start. That measurement is set to fit the frame rate, so the game is not held back and its timing stays right.
- **Both editions** Works with the first edition (1988) and with the version in the LucasArts Air Combat Classics bundle (1993), which no longer asks for a password from the manual.

_Controls_
- **Gamepad and flight sticks** Play with a modern controller or a traditional joystick, also through a USB gameport adapter. The joystick calibration of the 1993 edition is answered for you.
- **Keyboard flying** The arrow keys drive a smooth virtual joystick while you fly. `keyboard_flight=classic` gives the game's own keyboard control.
- **Look around** The right stick or the hat of a flight stick switches between the views to the sides, the rear and forward.
- **Look up** An addition: the game has no up view, only a down view (3). Keypad 5 (or the number key 5), or the hat or right stick pushed up, looks straight up, as the down view looks straight down, with the game's own camera, so planes above you are drawn as in any other view. The panel says UP. A gamepad or flight stick button can be given it in the ini file (`KP5`). `look_up=0` in the ini file gives the old behaviour (5 looks left, hat up looks forward).
- **Menus** A push of the stick moves the selection one step, like a key, instead of racing through the menu.

All these changes can be turned on or off in the ini file or with hotkeys.

## Installation

1. Copy `BH1942-Enhanced.exe` into the folder that holds `BH.EXE` and the
   `FDAT` and `SCREENS` folders.
2. Start `BH1942-Enhanced.exe`.

On first start the program writes `bh1942-enhanced.ini` next to the exe. All
settings are in that file, each with a short explanation.

## Keys added by Battlehawks 1942 Enhanced

All keys of the original work (see the manual). In flight the number keys
choose the view: 8 forward, 4 left, 6 right, 2 back, 3 down.

| Key | Action |
|---|---|
| Alt+Enter or F11 | Full screen on/off |
| F12 | Screenshot |
| Ctrl+D | Ground dots on/off (saved) |
| Ctrl+F1 | EGA / VGA monitor (saved) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F7 / Ctrl+F8 | Make the stick response less / more curved (saved) |
| Ctrl+F9 | Show speed, frame rate and CPU speed in the picture |
| Ctrl+F10 | Release or capture the mouse |
| Ctrl+F11 / Ctrl+F12 | Lower / raise the frame rate in flight (saved) |

## Building from source

The Windows build is cross-compiled on Linux with mingw-w64 and a static SDL3
3.2 (see `build.sh`). The emulation layer is in `core/` (a git subtree of
[ZWZ.DOS.Enhanced.Core](https://github.com/Zwarteziel/ZWZ.DOS.Enhanced.Core), the core shared by the Enhanced projects).
`core/tools/headless.c` runs the game without a window from a script with key
presses, mouse clicks and screenshots, for tests.

## Licences

- Battlehawks 1942 Enhanced source code, including the shared emulation layer:
  GPL-3.0-or-later, (c) 2026 Zwarteziel. See `LICENSE`.
- Nuked-OPL3 (`core/third_party/opl3.c`, `opl3.h`): LGPL-2.1-or-later,
  (c) Nuke.YKT.
- CRT shaders and image adjustments (`core/third_party/dosbox-staging-shaders`):
  MIT, (c) The DOSBox Staging Team, Hyllian, Tyrells and others.
- SDL3 (linked statically in the Windows build): zlib licence.
- 8x8 BIOS font: derived from font8x8 by Daniel Hepper (public domain).
- Icon: original artwork made for this project, GPL-3.0-or-later.
- Battlehawks 1942 is (c) Lucasfilm Games / LucasArts. No game files are
  included.

# Battlehawks 1942 Enhanced

Runs **Battlehawks 1942** (Lucasfilm Games, 1988) on modern Windows with your original game files: no DOSBox needed, sharp or CRT-style scaling, gamepad and flight stick support, and AdLib music.

Early test version (0.1.x). It uses the shared core of [Lucasfilm WW2 Air Combat](https://github.com/Zwarteziel/Lucasfilm-WW2AirCombat.Core), which also runs Their Finest Hour and Secret Weapons of the Luftwaffe.

## Use

1. Put `BH1942-Enhanced.exe` in the folder with the game: `BH.EXE` and the `FDAT` and `SCREENS` folders (as copied from the original disks or installed with `INSTALL.BAT`).
2. Start `BH1942-Enhanced.exe`. The first start writes `bh1942-enhanced.ini` with all settings and an explanation for each.

The game asks for the graphics mode at start; the program answers it for you (`graphics=vga` in the ini file, or `ega`, `cga`, `tandy`, or `ask`). The VGA mode of Battlehawks uses the EGA colours, so the CRT shader emulates an EGA monitor by default (`monitor=auto`; Ctrl+F1 switches between an EGA and a VGA monitor).

Before a mission the game asks for a password from the manual: the name of the plane whose silhouette is shown. This is the game's own copy protection and is left as it is.

## Keys

| Key | |
|---|---|
| Alt+Enter, F11 | Full screen |
| Ctrl+F1 | EGA / VGA monitor (saved) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F7 / Ctrl+F8 | Stick response curve (saved) |
| Ctrl+F9 | Speed, frame rate and CPU speed in the picture |
| Ctrl+F10 | Release the mouse |
| Ctrl+F11 / Ctrl+F12 | Emulated CPU slower / faster |
| F12 | Screenshot |

## Building

`./build.sh` cross-compiles the Windows program with mingw-w64 and a static SDL3 (`SDL=/path/to/sdl3`). The core is in `core/` (git subtree); see its README for how to bring in core changes.

## Licence

GPL-3.0-or-later, (c) Zwarteziel. See `core/README.md` for third-party parts. Battlehawks 1942 is (c) Lucasfilm Games and is not included.

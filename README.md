# Battlehawks 1942 Enhanced

Runs **Battlehawks 1942** (Lucasfilm Games, 1988) on modern Windows with your original game files: no DOSBox needed, sharp or CRT-style scaling, gamepad and flight stick support, and an optional AdLib sound mode.

Early test version (0.1.x). It uses the shared core of [Lucasfilm WW2 Air Combat](https://github.com/Zwarteziel/Lucasfilm-WW2AirCombat.Core), which also runs Their Finest Hour and Secret Weapons of the Luftwaffe.

## Use

1. Put `BH1942-Enhanced.exe` in the folder with the game: `BH.EXE` and the `FDAT` and `SCREENS` folders (as copied from the original disks or installed with `INSTALL.BAT`).
2. Start `BH1942-Enhanced.exe`. The first start writes `bh1942-enhanced.ini` with all settings and an explanation for each.

Works with the first edition (1988) and with the version in the Air Combat Classics bundle (1993). The Classics version calibrates the joystick at start (centre, upper left, lower right, centre); the program answers that for you.

The program starts the game in VGA mode (`graphics=vga` in the ini file, or `ega`, `cga`, `tandy`, or `ask` to let the game ask). `lowres=1` gives the game's low-resolution mode. The VGA mode of Battlehawks uses the EGA colours, so the CRT shader emulates an EGA monitor by default (`monitor=auto`; Ctrl+F1 switches between an EGA and a VGA monitor).

## Sound

Battlehawks as released only has PC speaker sound. With `speaker=adlib` in the ini file the program plays the engine and other tones with a fuller FM instrument on the (emulated) AdLib card instead of the hard square wave of the speaker. Gunfire and explosions are noise (a random pitch every few milliseconds), which FM turns into quacking little tones; those keep the speaker sound, softened by a low-pass filter. `speaker=pc` is the original sound.

`speaker=tandy` brings back sound that never shipped. The game's sound driver also has a path for the Tandy 1000 sound chip (three tones and a noise channel, with its own set of sounds: real noise for gunfire and explosions), but the start-up code switches it off again right after choosing it, even on a Tandy. This option switches it on and emulates the chip. The Tandy engine sound was unfinished: it played the speaker's engine note six times too high, with a fast flutter, and its loop jumped into other data (the driver then hung for a tenth of a second at a time). The program replaces it in memory with a low 34 Hz pulse, the way Tandy games made low notes; unlike on the speaker it does not change pitch with the throttle. The game files are not changed. Since nobody ever finished testing this sound, other sounds may be odd: `speaker=pc` or `adlib` are the safe choices.

## Speed

These games run per frame: on a faster computer the whole game runs faster, not only more smoothly. The emulated CPU therefore starts at the speed of a fast 286 AT (`mips=3` in the ini file, about DOSBox's default of 3000 cycles). The title bar shows the current CPU speed.

Because the game advances one step per frame, it also slows down when the screen gets busy: many planes, bullets and explosions take longer to draw, so there are fewer frames per second and everything moves more slowly (DOSBox and the original PCs did the same). The program therefore holds the flight view at a steady 26.3 frames per second (`frame_rate=26.3` in the ini file), the speed of the Air Combat Classics edition on a fast computer: in a light scene the emulated CPU waits after each frame, in a busy one it runs up to three times faster, so the game keeps its speed. Ctrl+F11 and Ctrl+F12 make the game slower or faster (fewer or more frames per second) and save the setting. `frame_rate=0` gives the original behaviour, where the speed follows `mips`.

At start the game measures the speed of the computer and keeps an estimate of the frames per second it will get (at most 24). Both editions scale one value per mission with it; the Air Combat Classics edition also uses it to hold its frame rate (each frame at least 1/estimate of a second of its timer, about 26 frames per second at most). With a steady frame rate the program sets that estimate to fit the frame rate (24 up to 26.3 frames per second, as a fast computer measured; the frame rate itself above that), so a higher `frame_rate` is not held back by the Classics edition and the mission value fits the frames the game really gets. With `frame_rate=0` the game's own measurement is left alone.

The menus can be used with the arrow keys, the mouse (click in the window first, so that the mouse is captured; Ctrl+F10 releases it), a gamepad or a flight stick: move up and down to choose, right and left to page through the missions, and press A or the fire button to select, just as with a joystick in 1988. The game itself moves the selection at every poll of the stick (a hundred times a second); in the menus a push of the stick is therefore one step, and holding it repeats after half a second, like a key.

In flight the right stick of a gamepad (or the hat of a flight stick) looks around with the game's view keys: left and right (also diagonally) look to the sides (keys 4 and 6), down looks back (2), and up or letting go looks forward again (8). The down view (3) and the forward view without the gunsight (9) stay on the keyboard. `rightstick_views=0` or `hat_views=0` switch this off.

Before a mission the first edition asks for a password from the manual: the name of the plane whose silhouette is shown. This is the game's own copy protection and is left as it is; the Air Combat Classics edition (1993) no longer asks.

## Keys

| Key | |
|---|---|
| Alt+Enter, F11 | Full screen |
| Ctrl+F1 | EGA / VGA monitor (saved) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F7 / Ctrl+F8 | Stick response curve (saved) |
| Ctrl+F9 | Speed, frame rate and CPU speed in the picture |
| Ctrl+F10 | Release the mouse |
| Ctrl+F11 / Ctrl+F12 | Game slower / faster: frames per second in flight, or the CPU speed with `frame_rate=0` (saved) |
| F12 | Screenshot |

## Building

`./build.sh` cross-compiles the Windows program with mingw-w64 and a static SDL3 (`SDL=/path/to/sdl3`). The core is in `core/` (git subtree); see its README for how to bring in core changes.

## Licence

GPL-3.0-or-later, (c) Zwarteziel. See `core/README.md` for third-party parts. Battlehawks 1942 is (c) Lucasfilm Games and is not included.

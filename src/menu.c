/* Battlehawks 1942 Enhanced - its own settings in the settings menu (Ctrl+M;
 * core/host/menu.h). The settings of the core are in the core; the values and
 * their defaults come from ini_read and ini_write in game.c. To add a
 * setting: a line in ini_write and ini_read, and one here. GPL-3.0-or-later. */
#include "bh_menu.h"

const MenuItem bh_menu[] = {
    {"Display", "display", "monitor", "Monitor", "auto=auto|vga=VGA|ega=EGA", .help =
        "For the CRT shader. VGA draws every line twice, EGA once. auto = VGA with the high-resolution 3D view, EGA without it. Ctrl+F1 switches it."},

    /* ---- Graphics */
    {"Graphics", "game", "hires_aircraft", "Aircraft and ships", "0=original|1=sharp|2=smooth edges", .after = "hires", .help =
        "How the high-resolution 3D view draws aircraft, ships and smoke. original = as the game draws them."},
    {"Graphics", "display", "sky_bands", "Bands in the sky", "0=one colour|1=16 EGA colours|2=subtle|3=deep blue", .help =
        "Bands of colour in the sky near the horizon. one colour = the original."},
    {"Graphics", "game", "graphics", "Graphics card", "vga=VGA|ega=EGA|cga=CGA|ask=ask", .flags = MENU_RESTART, .after = "sky_bands", .help =
        "The graphics card the game draws for; ask = the game asks at the start. The high-resolution 3D view needs VGA."},
    {"Graphics", "game", "lowres", "Low resolution", MENU_ONOFF, .flags = MENU_RESTART, .after = "graphics", .help =
        "The game's own mode for slow computers, with half the detail sideways."},
    {"Graphics", "display", "ground_dots_sea", "Dots on water", .flags = MENU_HIDE},   /* there is only sea */
    {"Graphics", "game", "frame_rate", "Frame rate", NULL, 0, 200, 1, " fps", .help =
        "Frames per second in flight. The speed of the game stays the same. 0 = as many as the CPU speed allows. Ctrl+F11 and Ctrl+F12 change it."},

    /* ---- Sound */
    {"Sound", "game", "engine_sound_fix", "Fix engine sound cuts", MENU_ONOFF, .after = "speaker", .help =
        "The engine keeps running while guns fire. off = every shot cuts it off, as in the original. Only with PC speaker as AdLib."},

    /* ---- Input; the game has no rudder */
    {"Input", "game", "look_up", "Hat or stick up", "0=looks forward|1=looks up", .help =
        "The game has no view up. This adds one, also on key 5. looks forward = as in the original."},
    {MENU_STICK, "joystick", "axis_rudder", "Rudder", .flags = MENU_HIDE},
    {0}
};

/* the colours of "custom" in this game: the dark blue of the US Navy, with
 * the yellow of its lettering and the red of the rising sun; the player can
 * change them in the menu */
const char bh_menu_custom[] =
    "window=#0c1526 window_line=#7f93b2 title=#ffd84a title_back=#0c1526 panel=#0c1526 line=#7f93b2 tab=#9fb0c9 "
    "tab_on=#ffffff tab_back=#b3262a text=#bccadd value=#ffffff select=#0c1526 select_back=#f0c63c head=#ffd84a";

/* what a button can do: the keys of the game */
const char bh_menu_actions[] =
    "joy1=Fire|joy2=Cannon (Zero)|ENTER=Drop load|PLUS=Throttle up|MINUS=Throttle down|"
    "F=Flaps|L=Landing gear|B=Speed brakes|G=Gun sight|"
    "KP2/KP8=Back, held|KP4/KP8=Left, held|KP6/KP8=Right, held|KP3/KP8=Down, held|KP5/KP8=Up, held|KP9=Scan view|KP2=Rear gun|KP8=Look forward|"
    "C=Replay camera|R=Watch replay|E=Engine sound|S=All sound|P=Pause|J=Bail out|Q=End mission|ESC=Esc|none=nothing";

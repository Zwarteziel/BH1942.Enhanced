/* Battlehawks 1942 Enhanced - game profile for the Lucasfilm WW2 Air Combat
 * core (see core/src/game.h). GPL-3.0-or-later. */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "game.h"

/* Battlehawks takes no command line: at start it asks for the graphics mode
 * (E EGA, C CGA, V VGA or MCGA, T Tandy). The answer is typed for the player. */
static const char *gfx_names[] = {"vga", "ega", "cga", "tandy"};
static const uint8_t gfx_keys[] = {0x2F /* V */, 0x12 /* E */, 0x2E /* C */, 0x14 /* T */};

static void defaults(Config *c) { c->graphics = 0; }

static void ini_write(FILE *f, const Config *c) {
    int g = c->graphics >= 0 && c->graphics < 4 ? c->graphics : 0;
    fprintf(f,
        "; Graphics mode the game is started in: vga (VGA or MCGA), ega, cga, tandy.\n"
        "; Battlehawks asks for this at start; this setting answers for you. Its VGA\n"
        "; mode uses the EGA colours. ask = let the game ask.\n"
        "graphics=%s\n", c->graphics < 0 ? "ask" : gfx_names[g]);
}

static int ini_read(Config *c, const char *k, const char *v) {
    if (strcmp(k, "graphics")) return 0;
    c->graphics = 0;
    if (!strcasecmp(v, "ask")) c->graphics = -1;
    for (int i = 0; i < 4; i++) if (!strcasecmp(v, gfx_names[i])) c->graphics = i;
    return 1;
}

static void startup_keys(const Config *c, uint8_t *codes) {
    if (c->graphics < 0 || c->graphics > 3) return;
    codes[0] = gfx_keys[c->graphics];
}

const GameInfo GAME = {
    .name = "Battlehawks 1942 Enhanced",
    .short_name = "bh1942",
    .exe = {"BH.EXE", NULL},
    .files_hint = " and the FDAT and SCREENS folders",
    .original = "Battlehawks 1942 (1988)",
    .ega_monitor = 1,
    .args_example = "nothing; the game takes no command line",
    .defaults = defaults,
    .ini_write = ini_write,
    .ini_read = ini_read,
    .startup_keys = startup_keys,
    .startup_delay_ms = 500,
};

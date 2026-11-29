/* Battlehawks 1942 Enhanced - game profile for the Lucasfilm WW2 Air Combat
 * core (see core/src/game.h). GPL-3.0-or-later. */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "game.h"

/* Battlehawks asks for the graphics mode at start (E EGA, C CGA, V VGA or
 * MCGA, T Tandy) unless it is on the command line: "bh v". An extra "l"
 * gives the low-resolution mode, for slow machines (reference card). */
static const char *gfx_names[] = {"vga", "ega", "cga", "tandy"};
static const char gfx_letters[] = {'v', 'e', 'c', 't'};

static void defaults(Config *c) { c->graphics = 0; c->detail = 0; }

static void ini_write(FILE *f, const Config *c) {
    int g = c->graphics >= 0 && c->graphics < 4 ? c->graphics : 0;
    fprintf(f,
        "; Graphics mode: vga (VGA or MCGA; it uses the EGA colours), ega, cga,\n"
        "; tandy, or ask (the game asks at start)\n"
        "graphics=%s\n"
        "; Low-resolution mode: 0 or 1. Half the horizontal detail; meant for\n"
        "; slow computers, where it makes the game less jerky.\n"
        "lowres=%d\n", c->graphics < 0 ? "ask" : gfx_names[g], c->detail == 1);
}

static int ini_read(Config *c, const char *k, const char *v) {
    if (!strcmp(k, "lowres")) { c->detail = atoi(v) != 0; return 1; }
    if (strcmp(k, "graphics")) return 0;
    c->graphics = 0;
    if (!strcasecmp(v, "ask")) c->graphics = -1;
    for (int i = 0; i < 4; i++) if (!strcasecmp(v, gfx_names[i])) c->graphics = i;
    return 1;
}

static void build_args(const Config *c, int joy, char *out, size_t n) {
    (void)joy;
    if (c->graphics < 0 || c->graphics > 3) { out[0] = 0; return; }
    snprintf(out, n, c->detail == 1 ? "%c l" : "%c", gfx_letters[c->graphics]);
}

const GameInfo GAME = {
    .name = "Battlehawks 1942 Enhanced",
    .short_name = "bh1942",
    .exe = {"BH.EXE", NULL},
    .files_hint = " and the FDAT and SCREENS folders",
    .original = "Battlehawks 1942 (1988)",
    .ega_monitor = 1,
    .args_example = "v, or v l for low resolution",
    .default_mips = 3,
    .defaults = defaults,
    .ini_write = ini_write,
    .ini_read = ini_read,
    .build_args = build_args,
};

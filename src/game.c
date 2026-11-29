/* Battlehawks 1942 Enhanced - game profile for the Lucasfilm WW2 Air Combat
 * core (see core/src/game.h). GPL-3.0-or-later. */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "game.h"
#include "machine.h"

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

/* The 3D view is copied to the screen once per frame by a routine that the
 * menus never use: for VGA 119C:4D67 (from a buffer at [7806]:[7808], width
 * [7818] words, [781A] rows; doubled pixels in low resolution), for EGA
 * 119C:3050 (writes only the bytes that changed). The core counts calls of
 * the routine at cpu.watch_lin: frames, and 3D view on/off (machine_in_3d). */
static const uint8_t sig_vga[] = {0x55, 0x8B, 0xEC, 0x1E, 0x56, 0x57, 0xFC, 0x8E, 0x06, 0, 0, 0x8B, 0x2E, 0, 0,
    0x8B, 0x1E, 0, 0, 0x8B, 0x16, 0, 0, 0xF7, 0x06, 0, 0, 0xFF, 0xFF};
static const uint8_t any_vga[sizeof sig_vga] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0};
static const uint8_t sig_ega[] = {0x55, 0x8B, 0xEC, 0x1E, 0x56, 0x57, 0x8B, 0x0E, 0, 0, 0xA1, 0, 0, 0x2E, 0xA3, 0, 0,
    0xA1, 0, 0, 0x2E, 0xA3, 0, 0, 0x8B, 0x1E, 0, 0, 0xC5, 0x76, 0x06, 0xC4, 0x7E, 0x0A, 0xFC};
static const uint8_t any_ega[sizeof sig_ega] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1,
    0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0};

/* Tandy sound (speaker=tandy). The sound driver at 16FB has a second path
 * for the Tandy sound chip (port C0h: three tones and noise, with its own
 * instruments), chosen by the word [A7F8] in the game's data segment. The
 * start-up code sets it to 1 for Tandy graphics and then, one instruction
 * later, to 0 for every card: Tandy sound was switched off before release.
 * We set it to 1 again. The driver's timer handler (on interrupt 8) starts
 * with push ax, bx, dx, ds, es, si; mov ax,1A03 (its data); its CS:[1E]
 * holds the game's data segment. */
static void tandy_sound(Machine *m) {
    static const uint8_t isr[] = {0x50, 0x53, 0x52, 0x1E, 0x06, 0x56, 0xB8};
    uint32_t seg = m->mem[0x22] | m->mem[0x23] << 8, off = m->mem[0x20] | m->mem[0x21] << 8;
    uint32_t lin = seg * 16 + off;
    if (lin + sizeof isr >= 0xA0000 || memcmp(m->mem + lin, isr, sizeof isr)) return;
    uint32_t ds = m->mem[seg * 16 + 0x1E] | m->mem[seg * 16 + 0x1F] << 8;
    uint32_t flag = ds * 16 + 0xA7F8;
    if (flag + 1 < 0xA0000) { m->mem[flag] = 1; m->mem[flag + 1] = 0; }
    /* The Tandy engine sound: volume on 2 ticks, off 1, loop. The loop's
     * jump distance in the data is -15320 instead of -20, into other data:
     * the driver then parsed garbage with interrupts off for ~110 ms at a
     * time (sound and game stuttered). Point it back at the volume. */
    static const uint8_t eng[] = {0xFF, 0x0A, 0x80, 0xBB, 0xFF, 0x00, 0x02, 0x00, 0xFF, 0x0A, 0x00, 0x00,
                                  0xFF, 0x00, 0x01, 0x00, 0xFE, 0x26};
    for (uint32_t a = 0x10000; a < 0xA0000 - sizeof eng - 2; a++)
        if (m->mem[a] == 0xFF && m->mem[a + 2] == 0x80 && !memcmp(m->mem + a, eng, sizeof eng)) {
            m->mem[a + sizeof eng] = 0xEC; m->mem[a + sizeof eng + 1] = 0xFF;
            break;
        }
}

static void scan(Machine *m) {
    if (m->spk_mode == 2) tandy_sound(m);
    int vga = m->vmode == 0x13;
    const uint8_t *sig = vga ? sig_vga : sig_ega, *any = vga ? any_vga : any_ega;
    size_t n = vga ? sizeof sig_vga : sizeof sig_ega;
    uint32_t w = m->cpu.watch_lin;
    if (w && machine_sig_match(m->mem + w, sig, any, n)) return;
    m->cpu.watch_lin = 0;
    for (uint32_t a = 0x500; a < 0xA0000 - n; a++)
        if (m->mem[a] == 0x55 && machine_sig_match(m->mem + a, sig, any, n)) { m->cpu.watch_lin = a; break; }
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
    .menu_joystick = 1,
    .scan = scan,
};

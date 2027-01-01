/* Battlehawks 1942 Enhanced - game profile for the Lucasfilm WW2 Air Combat
 * core (see core/src/game.h). GPL-3.0-or-later. */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <math.h>
#include "game.h"
#include "icon.inc"
#include "machine.h"
#include "dots.h"
#include "bh.h"
#include "sprites.h"
#include "bh_menu.h"
#include "host.h"

/* Battlehawks asks for the graphics mode at start (E EGA, C CGA, V VGA or
 * MCGA, T Tandy) unless it is on the command line: "bh v". An extra "l"
 * gives the low-resolution mode, for slow machines (reference card). */
static const char *gfx_names[] = {"vga", "ega", "cga", "tandy"};
static const char gfx_letters[] = {'v', 'e', 'c', 't'};

/* PC speaker sounds played with a softer FM tone on the AdLib by default:
 * the original only has the speaker (and a Tandy path it never released) */
static int engine_fix = 1;      /* ini engine_sound_fix: see speaker_voice */
static int look_up = 1;         /* ini look_up: keypad 5 and the hat up look up */
static int up_view, leaving;    /* the up view (below) */
static void apply_up(struct Machine *m);
static void label_up(uint32_t *px, int w);

static void defaults(Config *c) { c->graphics = 0; c->detail = 0; c->speaker = 1; look_up = 1; c->hires = 4; engine_fix = 1;
    /* LB, RB and the d-pad to the left: the gun sight, the speed brakes, the
     * replay; the core has the rudder and the map there, which this game does not have */
    strcpy(c->pad[9], "G"); strcpy(c->pad[10], "B"); strcpy(c->pad[13], "R");
}

static void ini_write(FILE *f, const Config *c) {
    int g = c->graphics >= 0 && c->graphics < 4 ? c->graphics : 0;
    fprintf(f,
        "; Graphics mode: vga (VGA or MCGA; it uses the EGA colours), ega, cga,\n"
        "; tandy, or ask (the game asks at start)\n"
        "graphics=%s\n"
        "; Low-resolution mode: 0 or 1. Half the horizontal detail; meant for\n"
        "; slow computers, where it makes the game less jerky.\n"
        "lowres=%d\n"
        "; Look up (an addition: the game has no up view) with 5 (keypad or the\n"
        "; number keys) and the hat or right stick pushed up: straight up, as the\n"
        "; game's own down view (3) looks straight down. 1 = on (default), 0 = 5\n"
        "; looks left and hat up looks forward, as before\n"
        "look_up=%d\n"
        "; Aircraft, ships and smoke in the high-resolution 3D view (hires): 0 = as\n"
        "; the game draws them, 1 = at the high resolution, 2 = also with smoothed\n"
        "; edges (default)\n"
        "hires_aircraft=%d\n"
        "; Keep the engine running while other sounds play (an addition; only with\n"
        "; speaker=adlib): 1 = on (default), 0 = every shot cuts the engine off for a\n"
        "; moment, as in the original, where the PC speaker has only one voice\n"
        "engine_sound_fix=%d\n", c->graphics < 0 ? "ask" : gfx_names[g], c->detail == 1, look_up, hires_aircraft, engine_fix);
}

static int ini_read(Config *c, const char *k, const char *v) {
    if (!strcmp(k, "lowres")) { c->detail = atoi(v) != 0; return 1; }
    if (!strcmp(k, "look_up")) { look_up = atoi(v) != 0; return 1; }
    if (!strcmp(k, "engine_sound_fix")) { engine_fix = atoi(v) != 0; return 1; }
    if (!strcmp(k, "hires_aircraft")) { int n = atoi(v); hires_aircraft = n < 0 ? 0 : n > 2 ? 2 : n; return 1; }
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
    /* The Tandy engine. Its data plays the tone the main program sets for
     * the speaker engine (a count of about 36000, 33 Hz on the speaker), but
     * the Tandy driver divides counts by 64 for the chip, so it came out 6x
     * too high (195 Hz), switched on 2 ticks and off 1 (a fast 79 Hz
     * flutter). And the loop at the end jumped -15320 bytes instead of -20,
     * into other data: the driver then parsed garbage with interrupts off
     * for about 110 ms at a time. Replaced by what Tandy games did for low
     * notes: the tone at the shortest period (a steady level) and the volume
     * switched on 4 ticks and off 3, a 34 Hz square wave like the speaker
     * engine. The engine moves from voice 0 to voice 1, so the main
     * program's pitch updates (to voice 0 and to the word at +6 of this
     * data) no longer matter. */
    static const uint8_t eng[] = {0xFF, 0x26, 0x00, 0x00, 0xFF, 0x04, 0, 0, 0xFF, 0x0A, 0x80, 0xBB,
                                  0xFF, 0x00, 0x02, 0x00, 0xFF, 0x0A, 0x00, 0x00, 0xFF, 0x00, 0x01, 0x00, 0xFE, 0x26};
    static const uint8_t neweng[32] = {
        0xFF, 0x04, 0x40, 0x00,  /* pitch: count 64, chip period 1 = steady level */
        0xFF, 0x0E, 0x00, 0x00,  /* spare field; the main program writes its pitch here */
        0xFF, 0x0A, 0x00, 0xF0,  /* volume on (full) */
        0xFF, 0x00, 0x04, 0x00,  /* 4 ticks */
        0xFF, 0x0A, 0x00, 0x00,  /* volume off */
        0xFF, 0x00, 0x03, 0x00,  /* 3 ticks */
        0xFE, 0x26, 0xEC, 0xFF,  /* loop for ever, back to "volume on" */
        0xFF, 0x00, 0x00, 0x00}; /* end */
    /* sound 12 through the driver's table of sounds: far pointer at ES:[n*4-2F64] */
    uint32_t t = ds * 16 + ((12 * 4 - 0x2F64) & 0xFFFF);
    if (t + 4 >= 0xA0000) return;
    uint32_t hdr = (uint32_t)(m->mem[t + 2] | m->mem[t + 3] << 8) * 16 + (m->mem[t] | m->mem[t + 1] << 8);
    if (hdr + 0x3C + sizeof eng >= 0xA0000) return;
    uint8_t *h = m->mem + hdr, *q = h + 0x3C;
    if (h[0x0E] != 0x3C || h[0x0F] || h[0x10] || h[0x11]) return;
    for (size_t i = 0; i < sizeof eng; i++) if (i != 6 && i != 7 && q[i] != eng[i]) return;
    memcpy(q, neweng, sizeof neweng);
    h[0x0E] = 0; h[0x10] = 0x3C;
}

/* The game measures its speed at start: 65535 loops against the BIOS clock,
 * looked up in a table (24, 18, 15, 12, 11, 9, ...: frames per second it
 * expects), stored in a byte. The first edition (1988) never reads it. The
 * Air Combat Classics edition (1993) uses it to hold the frame rate: each
 * frame lasts at least 236/estimate ticks of its 236.7 Hz timer: on a fast
 * machine (estimate 24) 9 ticks, 26.3 frames per second. Both editions
 * scale their steps per frame with the estimate, and one
 * per-mission value with it. With a steady frame rate (frame_rate > 0) the
 * estimate follows the frame rate, as Their Finest Hour's does: 24 (what a
 * fast machine measured) up to 26.3 frames per second, the frame rate itself
 * above that, so the game neither holds itself back nor counts in frames it
 * does not get: from 26.3 frames per second up the game moves equally fast
 * whatever the frame rate (147 units a frame at 28.8, 142 at 30). The
 * program holds 30 by default (frame_rate=30): 2 refreshes on a 60 Hz
 * monitor, 4 on 120 Hz, and on 144 Hz 28.8 (5); 26.3 does not fit a
 * 60 Hz monitor, and moves about 10% faster than the estimate means
 * (frames at 26.3 counted as 24), as the Classics edition did on a fast
 * machine. */
static const uint8_t sig_est[] = {0x83, 0xFB, 0x0A, 0x73, 0x0F, 0x8A, 0x87, 0, 0, 0xA2, 0, 0, 0xC6, 0x06, 0, 0, 0x01,
    0xEB, 0x0B, 0x90, 0xC6, 0x06, 0, 0, 0x03};
static const uint8_t any_est[sizeof sig_est] = {0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0};
static uint32_t est_code;
static uint16_t est_off;

static void frame_estimate(Machine *m) {
    if (m->pace_fps <= 0) return;
    int want = (int)(m->pace_fps + 0.5);
    if (want < 3) want = 3;
    if (want > 200) want = 200;
    if (want > 24 && m->pace_fps <= 236.7 / 9 + 0.01) want = 24;   /* 9 ticks a frame: as measured */
    size_t n = sizeof sig_est;
    uint8_t *c = est_code ? m->mem + est_code : NULL;
    if (!c || !(machine_sig_match(c, sig_est, any_est, n) || (c[5] == 0xB0 && c[6] == want))) {
        est_code = 0;
        for (uint32_t a = 0x500; a < 0xA0000 - n; a++)
            if (m->mem[a] == 0x83 && machine_sig_match(m->mem + a, sig_est, any_est, n) &&
                m->mem[a + 10] == m->mem[a + 22] && m->mem[a + 11] == m->mem[a + 23]) {
                est_code = a; est_off = (uint16_t)(m->mem[a + 10] | m->mem[a + 11] << 8);
                break;
            }
        if (!est_code) return;
        c = m->mem + est_code;
    }
    /* mov al,[bx+table] -> mov al,<frame rate>; nop; nop (fast machines), and
     * the minimum for slow ones */
    c[5] = 0xB0; c[6] = (uint8_t)want; c[7] = c[8] = 0x90;
    c[24] = (uint8_t)want;
    /* the measurement may already have run: the byte itself (DS at the
     * frame-present call, or before the first flight the stack segment) */
    uint16_t ds = m->present_ds ? m->present_ds : m->cpu.s[SS];
    uint8_t *v = m->mem + ((uint32_t)ds << 4) + est_off;
    if ((v[0] >= 3 && v[0] <= 24) || v[0] == want) v[0] = (uint8_t)want;
}

/* The Air Combat Classics edition (1993) calibrates the joystick at start:
 * centre, upper left, lower right and centre again, each with the button.
 * The first edition does not. Answered for the player when the game asks. */
static void classics_calibration(Machine *m) {
    static const char ask[] = "Center joystick, then click button.";
    static int looked;
    if (m->joy_autocal || looked > 30) return;   /* only in the first half minute */
    looked++;
    for (uint32_t a = 0x500; a < 0xA0000 - sizeof ask; a++)
        if (m->mem[a] == 'C' && !memcmp(m->mem + a, ask, sizeof ask - 1)) { m->joy_autocal = 2; return; }
}

/* The engine keeps running (ini engine_sound_fix, an addition; only with
 * speaker=adlib). The speaker has one voice: the sound driver gives every
 * sound a priority, the engine the lowest, and a shot, of your own or of any
 * aircraft within 4 miles, takes the speaker for 0.16 s, three times a second
 * in a fight. An AdLib has nine voices: here the engine gets one of its own
 * (channel 8), which goes on with its last tone while the driver holds the
 * engine back, and the other sounds stay on the core's channel 9.
 * The driver's data (its segment is in the timer handler): the sound being
 * played at 4 and the one held back at 8, both as number * 4; 0 = none. Two
 * bytes of the game, tested with cmp es:[..],0, silence everything: the pause
 * and the key S. */
#define ENGINE (12 * 4)
static int eng_fb = -1;              /* the note that sounds on channel 8; -1 = none */
static double eng_seen, eng_called;  /* when the driver last had the engine; the last call */

static void engine_off(Machine *m) {
    if (eng_fb >= 0) machine_opl_write(m, 0xB7, (uint8_t)(eng_fb >> 8 & 0x1F));
    eng_fb = -1;
}

static int speaker_voice(Machine *m, int pit) {
    static const uint8_t isr[] = {0x50, 0x53, 0x52, 0x1E, 0x06, 0x56, 0xB8};
    static uint32_t known, data, mute[2];
    if (pit < 0) { eng_fb = -1; known = 0; return 0; }   /* the core has reset the chip, or does not play on it */
    eng_called = m->time_us;
    uint32_t h = (uint32_t)(m->mem[0x22] | m->mem[0x23] << 8) * 16 + (m->mem[0x20] | m->mem[0x21] << 8);
    if (h != known) {
        known = h; data = 0;
        if (h < 0x500 || h + 0x200 >= 0xA0000 || memcmp(m->mem + h, isr, sizeof isr)) { engine_off(m); return 0; }
        const uint8_t *c = m->mem + h;
        if (c[11] != 0x2E || c[12] != 0xA1) { engine_off(m); return 0; }       /* mov ax,cs:[..]: the game's data segment */
        uint32_t cs = (uint32_t)(m->mem[0x22] | m->mem[0x23] << 8) * 16, at = cs + (uint32_t)(c[13] | c[14] << 8);
        uint32_t ds = (uint32_t)(m->mem[at] | m->mem[at + 1] << 8) * 16;
        int n = 0;
        for (int i = 0x40; i < 0x1F0 && n < 2; i++)
            if (c[i] == 0x26 && c[i + 1] == 0x80 && c[i + 2] == 0x3E && c[i + 5] == 0) mute[n++] = ds + (uint32_t)(c[i + 3] | c[i + 4] << 8);
        uint32_t dd = (uint32_t)(c[7] | c[8] << 8) * 16;
        if (n == 2 && mute[0] < 0xA0000 && mute[1] < 0xA0000 && dd + 16 < 0xA0000) data = dd;
    }
    if (!data || !engine_fix || m->mem[mute[0]] || m->mem[mute[1]]) { engine_off(m); return 0; }
    int now = m->mem[data + 4] | m->mem[data + 5] << 8, held = m->mem[data + 8] | m->mem[data + 9] << 8;
    if (now == ENGINE || held == ENGINE) eng_seen = m->time_us;
    else if (m->time_us - eng_seen > 25000) engine_off(m);   /* (between two sounds the driver has neither for a moment) */
    if (now != ENGINE) return 0;
    unsigned count = m->pit_reload[2];
    if (count == 1) { engine_off(m); return 1; }
    if (!pit || !count) return 1;
    double f = 1193182.0 / count, fn = f * 1048576.0 / 49716.0;
    if (f < 20 || f > 6000) { engine_off(m); return 1; }
    int block = 0;
    while (fn >= 1023.5 && block < 7) { fn /= 2; block++; }
    int fb = block << 10 | (int)(fn + 0.5);
    if (fb == eng_fb) return 1;
    if (eng_fb < 0) {   /* the instrument the core uses for low tones */
        static const uint8_t regs[][2] = {{0x31, 0x21}, {0x51, 0x08}, {0x71, 0xF0}, {0x91, 0x0F}, {0xF1, 0x00},
            {0x34, 0x21}, {0x54, 0x00}, {0x74, 0xF0}, {0x94, 0x0F}, {0xF4, 0x00}, {0xC7, 0x08}};
        for (size_t i = 0; i < sizeof regs / sizeof regs[0]; i++) machine_opl_write(m, regs[i][0], regs[i][1]);
    }
    machine_opl_write(m, 0xA7, (uint8_t)(fb & 0xFF));
    machine_opl_write(m, 0xB7, (uint8_t)(0x20 | fb >> 8));
    eng_fb = fb;
    return 1;
}

static void scan(Machine *m) {
    if (eng_fb >= 0 && m->time_us - eng_called > 200000) engine_off(m);   /* the driver has stopped */
    classics_calibration(m);
    frame_estimate(m);
    apply_up(m);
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

/* Bands of colour in the sky (sky_bands). Battlehawks has only sky (light
 * cyan) and sea (blue) in its 3D view; everything else is a bitmap. The
 * horizon is where the two colours meet: every such meeting point on a grid
 * of every second row and column is collected and a straight line is
 * fitted through them (twice, the second time without points more than
 * 3 pixels off, so planes and ships on the horizon do not matter). Sky
 * pixels then get a colour by their distance above that line:
 *   1 (default) the 16 EGA colours only: white at the horizon, then a
 *     chequered and a sparse dither of white into the light cyan;
 *   2 subtle steps from near white into the game's sky colour;
 *   3 light at the horizon, deeper blue higher up.
 * Sky pixels change inside the 3D view: the box around the panes of
 * sky and sea (stretches of at least 500 pixels). The cockpit art around
 * it has sky-coloured pixels and light patches of its own. Without a horizon in the picture
 * the sky stays as it is. Only the picture changes, not the game. */
#define SKY_RGBA 0xFFFFFF55u /* EGA light cyan 85,255,255 */
#define SEA_RGBA 0xFFAA0000u /* EGA blue 0,0,170 */
#define WHITE_RGBA 0xFFFFFFFFu

static uint32_t rgb(int r, int g, int b) { return 0xFF000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r; }

uint32_t bh_sky_colour(int mode, double d, int x, int y) {
    static const uint8_t edge[] = {3, 6, 9, 13, 18, 24, 31, 41, 54};
    if (mode == 1) {
        if (d < 4) return WHITE_RGBA;
        if (d < 9) return (x + y) & 1 ? SKY_RGBA : WHITE_RGBA;
        if (d < 16) return !(x & 1) && !(y & 1) ? WHITE_RGBA : SKY_RGBA;
        return SKY_RGBA;
    }
    int band = 0;
    while (band < 9 && d >= edge[band]) band++;
    double t;
    if (mode == 2 || band <= 5) {   /* near white (235,255,255) to the sky colour */
        t = mode == 2 ? band / 9.0 : band / 5.0;
        return rgb((int)(235 + (85 - 235) * t + 0.5), 255, 255);
    }
    t = (band - 5) / 4.0;           /* mode 3 higher up: on to a deeper blue */
    return rgb((int)(85 + (40 - 85) * t + 0.5), (int)(255 + (200 - 255) * t + 0.5), (int)(255 + (235 - 255) * t + 0.5));
}

/* the 3D view: the box around every stretch of sky or sea of at least
 * 500 pixels (the window panes between the struts). The cockpit art
 * around it has sky-coloured pixels and light patches of its own (frosted
 * side windows); inside the box every sky pixel is sky, also between the
 * lines of the gunsight, the planes and the bullets. 0 = none. */
typedef struct { int x0, y0, x1, y1; } Box;
static int view_box(const uint32_t *px, int w, int h, Box *b) {
    static uint8_t mark[320 * 200];
    static int queue[320 * 200];
    memset(mark, 0, sizeof mark);
    int bx0 = w, by0 = h, bx1 = -1, by1 = -1;
    for (int i0 = 0; i0 < w * h; i0++) {
        uint32_t col = px[i0];
        if (mark[i0] || (col != SKY_RGBA && col != SEA_RGBA)) continue;
        int qe = 0, x0 = w, y0 = h, x1 = -1, y1 = -1;
        queue[qe++] = i0; mark[i0] = 1;
        for (int q = 0; q < qe; q++) {
            int i = queue[q], x = i % w, y = i / w;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
            int nb[4] = {x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1};
            for (int k = 0; k < 4; k++)
                if (nb[k] >= 0 && !mark[nb[k]] && px[nb[k]] == col) { mark[nb[k]] = 1; queue[qe++] = nb[k]; }
        }
        if (qe < 500) continue;
        if (x0 < bx0) bx0 = x0;
        if (x1 > bx1) bx1 = x1;
        if (y0 < by0) by0 = y0;
        if (y1 > by1) by1 = y1;
    }
    if (bx1 < 0) return 0;
    b->x0 = bx0; b->y0 = by0; b->x1 = bx1; b->y1 = by1;
    return 1;
}

static void sky_bands(Machine *m, uint32_t *px, int w, int h, const Box *box) {
    /* meeting points of sky and sea, along rows and columns */
    static float hx[4000], hy[4000];
    int n = 0;
    for (int y = 0; y < h && n < 3990; y += 2)
        for (int x = 1; x < w; x++) {
            uint32_t a = px[y * w + x - 1], b = px[y * w + x];
            if ((a == SKY_RGBA && b == SEA_RGBA) || (a == SEA_RGBA && b == SKY_RGBA)) { hx[n] = x; hy[n] = y + 0.5f; n++; }
        }
    for (int x = 0; x < w && n < 3990; x += 2)
        for (int y = 1; y < h; y++) {
            uint32_t a = px[(y - 1) * w + x], b = px[y * w + x];
            if ((a == SKY_RGBA && b == SEA_RGBA) || (a == SEA_RGBA && b == SKY_RGBA)) { hx[n] = x + 0.5f; hy[n] = y; n++; }
        }
    if (n < 8) return;
    /* a line through them (principal axis), twice */
    double nx = 0, ny = 1, c = 0;
    for (int pass = 0; pass < 2; pass++) {
        double sx = 0, sy = 0; int k = 0;
        for (int i = 0; i < n; i++) if (!pass || fabs(nx * hx[i] + ny * hy[i] + c) <= 3) { sx += hx[i]; sy += hy[i]; k++; }
        if (k < 8) return;
        double mx = sx / k, my = sy / k, sxx = 0, syy = 0, sxy = 0;
        for (int i = 0; i < n; i++) if (!pass || fabs(nx * hx[i] + ny * hy[i] + c) <= 3) {
            double dx = hx[i] - mx, dy = hy[i] - my; sxx += dx * dx; syy += dy * dy; sxy += dx * dy;
        }
        double ang = 0.5 * atan2(2 * sxy, sxx - syy);   /* direction of the line */
        nx = -sin(ang); ny = cos(ang); c = -(nx * mx + ny * my);
    }
    /* the sky side: positive */
    double sum = 0;
    for (int i = 0; i < w * h; i += 7)
        if (px[i] == SKY_RGBA) sum += nx * (i % w) + ny * (i / w) + c;
    if (sum < 0) { nx = -nx; ny = -ny; c = -c; }
    static uint8_t sky[320 * 200];
    int bx0 = box->x0, by0 = box->y0, bx1 = box->x1, by1 = box->y1;
    memset(sky, 0, sizeof sky);
    for (int y = by0; y <= by1; y++)
        for (int x = bx0; x <= bx1; x++)
            if (px[y * w + x] == SKY_RGBA) sky[y * w + x] = 1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (!sky[y * w + x]) continue;
            double d = nx * (x + 0.5) + ny * (y + 0.5) + c;
            if (d < 60) px[y * w + x] = bh_sky_colour(m->post_fx, d, x, y);
        }
}

/* Ground dots (pc/dots.h, ini ground_dots=1, an addition): points fixed on
 * the sea that show the height above it when flying low. The sea is one flat
 * colour, so nothing else shows the movement over it. The points are drawn
 * in the picture as it is (320x200), on sea pixels inside the 3D view only,
 * so planes, ships, bullets, the gunsight and the cockpit stay on top.
 *
 * The camera, as the game sets it for every frame (DS of the frame-present
 * routine), world in inches, z up, the sea at 0:
 *   position: x [b28e], y [b1fa], z [b29e], 32 bits each (also the camera
 *             the game subtracts from every object before drawing it)
 *   heading [b29c]: 0 = towards +x, 0x4000 towards +y; growing is a turn to
 *             the right (y lies to the right of x, seen from above)
 *   pitch [a338]: 0x4000 level, more is the nose down (0x8000 straight down)
 *   roll [a3cc]: growing is the right wing down
 * The game projects as a camera with 160 pixels per unit sideways and 140
 * up and down (the pixels are not square), centre (160, 81.4): that puts
 * the horizon where the game draws it in every attitude tried, also rolled
 * far over and pitched steeply. */
typedef struct { int ok; double x, y, z, r[3], u[3], f[3]; } BhCam;
static BhCam cam_shown;
#define CAM_FX 160.0
#define CAM_FY 140.0
#define CAM_CX 160.0
#define CAM_CY 81.4

static uint16_t ds16(const uint8_t *d, unsigned o) { return d[o] | d[o + 1] << 8; }
static int32_t ds32(const uint8_t *d, unsigned o) { return (int32_t)(ds16(d, o) | (uint32_t)ds16(d, o + 2) << 16); }

static void read_cam(Machine *m, BhCam *c) {
    c->ok = 0;
    if (!m->present_ds) return;
    const uint8_t *d = m->mem + ((uint32_t)m->present_ds << 4);
    c->x = ds32(d, 0xb28e); c->y = ds32(d, 0xb1fa); c->z = ds32(d, 0xb29e);
    double H = ds16(d, 0xb29c) * (3.14159265358979 / 32768), T = ((int)ds16(d, 0xa338) - 0x4000) * (3.14159265358979 / 32768),
           R = ds16(d, 0xa3cc) * (3.14159265358979 / 32768);
    /* heading, then the nose down by T, then the roll */
    double f0[3] = {cos(H), sin(H), 0}, r0[3] = {-sin(H), cos(H), 0}, u0[3] = {0, 0, 1}, u1[3];
    for (int i = 0; i < 3; i++) {
        c->f[i] = f0[i] * cos(T) - u0[i] * sin(T);
        u1[i] = u0[i] * cos(T) + f0[i] * sin(T);
    }
    for (int i = 0; i < 3; i++) {
        c->r[i] = r0[i] * cos(R) - u1[i] * sin(R);
        c->u[i] = u1[i] * cos(R) + r0[i] * sin(R);
    }
    c->ok = 1;
}

typedef struct { const BhCam *c; uint32_t *px; const uint8_t *mask; float dark; } DotCtx;
static void dot_emit(void *v, double wx, double wy, double r, double alpha) {
    DotCtx *d = v; const BhCam *c = d->c;
    double dx = wx - c->x, dy = wy - c->y, dz = -c->z;
    double zc = dx * c->f[0] + dy * c->f[1] + dz * c->f[2];
    if (zc < 24) return;
    double xc = dx * c->r[0] + dy * c->r[1] + dz * c->r[2], yc = dx * c->u[0] + dy * c->u[1] + dz * c->u[2];
    float sx = (float)(CAM_CX + CAM_FX * xc / zc), sy = (float)(CAM_CY - CAM_FY * yc / zc);
    if (sx < -4 || sy < -4 || sx > 324 || sy > 204) return;
    dots_disc(d->px, 320, 320, 200, d->mask, sx, sy, (float)(r * CAM_FX / zc), (float)alpha, d->dark);
}

static void ground_dots(Machine *m, uint32_t *px, const Box *box) {
    const BhCam *c = &cam_shown;
    if (!c->ok || c->z <= 0) return;
    static uint8_t mask[320 * 200];
    memset(mask, 0, sizeof mask);
    int any = 0;
    for (int y = box->y0; y <= box->y1; y++)
        for (int x = box->x0; x <= box->x1; x++)
            if (px[y * 320 + x] == SEA_RGBA) mask[y * 320 + x] = 1, any = 1;
    if (!any) return;
    DotsCfg cfg;
    dots_defaults(&cfg, 1.0 / 12);   /* the world is in inches */
    /* three times as far apart and twice as large as in the high-resolution
     * games: in 320x200 the points nearer together run into rays and a haze */
    cfg.spacing *= 3; cfg.size *= 2;
    if (m->dots_spacing > 0) cfg.spacing = m->dots_spacing * 12.0;
    if (!m->dots_random) cfg.jitter = 0;
    DotCtx d = {c, px, mask, cfg.dark};
    dots_ground(&cfg, c->x, c->y, c->z, dot_emit, &d);
}

/* the finished picture of the 3D view: sky bands, ground dots, the label
 * of the up view */
static void picture(Machine *m, uint32_t *px, int w, int h) {
    if (w != 320 || h != 200) return;
    if ((up_view || leaving) && look_up) label_up(px, w);
    int bands = m->post_fx >= 1 && m->post_fx <= 3, dots = m->ground_dots && !m->dots_no_sea;
    Box box;
    if ((!bands && !dots) || !view_box(px, w, h, &box)) return;
    if (bands) sky_bands(m, px, w, h, &box);
    if (dots) ground_dots(m, px, &box);
}

/* Look up. The view code sets the camera for the down view (3) to the
 * aircraft's heading, no roll and the pitch 0x8000: straight down (0x4000
 * is level). The up view is the down view with 0 there: straight up, the
 * game's own camera, so planes above are drawn as in any other view. */
static const uint8_t sig_down[] = {0xA1, 0, 0, 0xA3, 0, 0, 0xA1, 0, 0, 0xA3, 0, 0, 0xC7, 0x06, 0, 0, 0x00, 0x00, 0xEB, 0x84,
                                   0xC7, 0x06, 0, 0, 0x00, 0x80, 0xEB, 0xF0};
static const uint8_t any_down[sizeof sig_down] = {0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 0, 0, 0,
                                                  0, 0, 1, 1, 0, 1, 0, 0};
#define DOWN_PITCH 25          /* the high byte of 0x8000 in it */
static uint32_t down_at;
/* up_view: 1 = the down view looks up; leaving: frames left of that after
 * leaving it for another view */

static void apply_up(Machine *m) {
    size_t n = sizeof sig_down;
    uint32_t a = down_at;
    if (!a || !machine_sig_match(m->mem + a, sig_down, any_down, n) ||
        (m->mem[a + DOWN_PITCH] != 0x80 && m->mem[a + DOWN_PITCH] != 0x00)) {
        down_at = a = 0;
        for (uint32_t p = 0x500; p < 0xA0000 - n; p++)
            if (m->mem[p] == 0xA1 && machine_sig_match(m->mem + p, sig_down, any_down, n) &&
                (m->mem[p + DOWN_PITCH] == 0x80 || m->mem[p + DOWN_PITCH] == 0x00)) { down_at = a = p; break; }
        if (!a) return;
    }
    m->mem[a + DOWN_PITCH] = (up_view || leaving) && look_up ? 0x00 : 0x80;
}

/* Keys as the game gets them, from the keyboard, the hat or a button:
 * 5 (the number key or keypad 5, which the game takes as a second left
 * view) is the up view: the down view (3), looking up. 3 looks down again;
 * the other view keys choose the game's own views, and the down view keeps
 * looking up a moment longer (until the game has switched), so it does not
 * flash down on the way. */
static int key_filter(Machine *m, int sc, int ext, int down) {
    static int inject, alt;
    if (inject) return 0;
    /* ALT+P, the pause of the later games and of the START button: this game
     * takes only P, without ALT */
    if (sc == 0x38) alt = down;
    if (sc == 0x19 && !ext && down && alt) { inject = 1; machine_key(m, 0x38, 0, 0); inject = 0; alt = 0; }
    if (ext || !look_up || !machine_in_3d(m)) return 0;
    if (sc == 0x06 || sc == 0x4C) {
        if (down) { up_view = 1; leaving = 0; apply_up(m); }
        inject = 1; machine_key(m, 0x04, 0, down); inject = 0;
        return 1;
    }
    if (!down) return 0;
    if (sc == 0x04 || sc == 0x51) { up_view = 0; leaving = 0; apply_up(m); }
    else if ((sc >= 0x02 && sc <= 0x0A) || (sc >= 0x47 && sc <= 0x52 && sc != 0x4A && sc != 0x4E)) {
        if (up_view) { up_view = 0; leaving = 8; }
    }
    return 0;
}

/* The panel's view label (6 rows of white letters on grey under the
 * windscreen) says DOWN; while looking up it says UP, in the same letters.
 * Only where the game's own DOWN is on the screen. */
static const char *const lbl_down[6] = {
    "11110001110011000110110011", "11011011011011000110111011", "11011011011011010110111111",
    "11011011011001111100110111", "11011011011001101100110011", "11110001110000101000110011" };
static const char *const lbl_up[6] = {
    "11011011110", "11011011011", "11011011011", "11011011110", "11011011000", "01110011000" };
#define LBL_X 143
#define LBL_Y 116
#define GREY_RGBA 0xFF555555u
static void label_up(uint32_t *px, int w) {
    for (int r = 0; r < 6; r++)
        for (int x = 0; x < 26; x++)
            if (px[(LBL_Y + r) * w + LBL_X + x] != (lbl_down[r][x] == '1' ? 0xFFFFFFFFu : GREY_RGBA)) return;
    for (int r = 0; r < 6; r++)
        for (int x = 0; x < 26; x++) {
            int u = x - 7;
            px[(LBL_Y + r) * w + LBL_X + x] = u >= 0 && u < 11 && lbl_up[r][u] == '1' ? 0xFFFFFFFFu : GREY_RGBA;
        }
}

/* every frame: the moment after leaving the up view runs out; the camera
 * of the frame now going to the screen (ground dots) */
static void frame_shown(Machine *m) {
    if (leaving && !--leaving) apply_up(m);
    read_cam(m, &cam_shown);
}

/* the hat or right stick: up is 5, the up view */
static int look(Machine *m, int dir, int key) {
    (void)m;
    return look_up && dir == 3 ? 0x06 : key;
}

/* Battlehawks looks around with the number keys: 8 forward (9 forward
 * without the gunsight), 2 back, 3 down, 4 (and 5) left, 6 (and 7) right;
 * 1 is no view. The right stick and the hat: left and right (also
 * diagonally) to the sides, down to the rear, up and centre forward. */
static const int look_keys[9] = {0x07, 0x07, 0x09, 0x05, 0x05, 0x05, 0x03, 0x07, 0x09};

extern const GameView bh_view;

/* monitor=auto: the EGA monitor shows 200 lines, too few for the
 * high-resolution view (thin wings fall between them); the VGA monitor shows
 * 400. So VGA with that view, and EGA, as the game was mostly played, without */
static int monitor_ega(Machine *m) {
    const Config *c = host_config();
    return !m->hires || c->graphics > 0 || c->detail == 1;
}

const GameInfo GAME = {
    .name = "Battlehawks 1942 Enhanced",
    .short_name = "bh1942",
    .icon = icon_px,
    .icon_size = icon_px_size,
    .look_keys = look_keys,
    .post_render = picture,
    .post_always = 1,
    .look = look,
    .key_filter = key_filter,
    .frame_shown = frame_shown,
    .view = &bh_view,
    .view_help = "; High-resolution 3D view (needs graphics=vga; Ctrl+F4 switches it): the\n; horizon, aircraft, ships and smoke are drawn at 2, 3 or 4 times the\n; resolution; the cockpit stays as it is. 4 = 1280x800 (default), 0 = off: as\n; the game draws it, on an EGA monitor (with monitor=auto)\n",
    .menu = bh_menu,
    .menu_theme = "ice",
    .menu_custom = bh_menu_custom,
    .menu_actions = bh_menu_actions,
    .dots_help = "; Ground dots (an addition, not in the original): points fixed on the sea\n; that show your height above it when flying low. 1 = on, 0 = off (default).\n; Ctrl+D switches them during the game\n",
    .dots_spacing = 360,
    .post_help = "; Bands of colour in the sky in the flight view: 1 = white at the horizon,\n; dithered into the sky with the 16 EGA colours (default), 2 = subtle steps\n; into the game's sky colour, 3 = light at the horizon and deeper blue higher\n; up, 0 = the game's single sky colour\n",
    .exe = {"BH.EXE", NULL},
    .files_hint = " and the FDAT and SCREENS folders",
    .original = "Battlehawks 1942 (1988)",
    .ega_monitor = 1,
    .monitor_ega = monitor_ega,
    .monitor_auto = "mostly played (ega), but vga with\n; the high-resolution 3D view (hires)",
    .args_example = "v, or v l for low resolution",
    .default_mips = 3,
    .default_fps = 30,     /* fits 60, 120 and (as 28.8) 144 Hz monitors; see frame_estimate */
    .defaults = defaults,
    .ini_write = ini_write,
    .ini_read = ini_read,
    .build_args = build_args,
    .menu_joystick = 1,
    .scan = scan,
    .speaker_voice = speaker_voice,
};

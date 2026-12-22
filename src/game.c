/* Battlehawks 1942 Enhanced - game profile for the Lucasfilm WW2 Air Combat
 * core (see core/src/game.h). GPL-3.0-or-later. */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <math.h>
#include "game.h"
#include "icon.inc"
#include "machine.h"

/* Battlehawks asks for the graphics mode at start (E EGA, C CGA, V VGA or
 * MCGA, T Tandy) unless it is on the command line: "bh v". An extra "l"
 * gives the low-resolution mode, for slow machines (reference card). */
static const char *gfx_names[] = {"vga", "ega", "cga", "tandy"};
static const char gfx_letters[] = {'v', 'e', 'c', 't'};

/* PC speaker sounds played with a softer FM tone on the AdLib by default:
 * the original only has the speaker (and a Tandy path it never released) */
static void defaults(Config *c) { c->graphics = 0; c->detail = 0; c->speaker = 1; }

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
 * machine (estimate 24) 9 ticks, 26.3 frames per second, the speed the
 * program holds by default (frame_rate=26.3). Both editions also scale one
 * per-mission value with it. With a steady frame rate (frame_rate > 0) the
 * estimate follows the frame rate, as Their Finest Hour's does: 24 (what a
 * fast machine measured) up to 26.3 frames per second, the frame rate itself
 * above that, so the game neither holds itself back nor counts in frames it
 * does not get. */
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

static void scan(Machine *m) {
    classics_calibration(m);
    frame_estimate(m);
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
 * Sky pixels change that are joined (side by side or one above the other)
 * to a row of at least 6 of them, in a stretch of at least 50: the cockpit
 * art has single sky-coloured pixels and small light patches, apart from
 * the view, while the sky between the lines of the
 * gunsight and around the planes belongs to the view (a row of 6 alone
 * left them in the game's sky colour). So do small pockets of sky shut in
 * by them, with the view on all four sides. Without a horizon in the picture
 * the sky stays as it is. Only the picture changes, not the game. */
#define SKY_RGBA 0xFFFFFF55u /* EGA light cyan 85,255,255 */
#define SEA_RGBA 0xFFAA0000u /* EGA blue 0,0,170 */
#define WHITE_RGBA 0xFFFFFFFFu

static uint32_t rgb(int r, int g, int b) { return 0xFF000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r; }

static uint32_t band_colour(int mode, double d, int x, int y) {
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

static void sky_bands(Machine *m, uint32_t *px, int w, int h) {
    if (w != 320 || h != 200 || m->post_fx < 1 || m->post_fx > 3) return;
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
    /* the sky of the view: rows of 6 sky pixels or more, and every sky
     * pixel joined to them */
    static uint8_t sky[320 * 200];
    static int queue[320 * 200];
    int qn = 0;
    memset(sky, 0, sizeof sky);
    for (int y = 0; y < h; y++) {
        const uint32_t *row = px + y * w;
        for (int x = 0; x < w;) {
            if (row[x] != SKY_RGBA) { x++; continue; }
            int e = x;
            while (e < w && row[e] == SKY_RGBA) e++;
            if (e - x >= 6) for (int i = x; i < e; i++) { sky[y * w + i] = 1; queue[qn++] = y * w + i; }
            x = e;
        }
    }
    /* each such stretch of sky as a whole; a small one (under 50 pixels) is
     * the cockpit art (the light parts of the frosted side windows) */
    static uint8_t mark[320 * 200];
    memset(mark, 0, sizeof mark);
    int seeds = qn;
    for (int s0 = 0; s0 < seeds; s0++) {
        if (mark[queue[s0]]) continue;
        int q0 = qn, qe = qn;
        queue[qe++] = queue[s0]; mark[queue[s0]] = 1;
        for (int q = q0; q < qe; q++) {
            int i = queue[q], x = i % w, y = i / w;
            int nb[4] = {x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1};
            for (int k = 0; k < 4; k++)
                if (nb[k] >= 0 && !mark[nb[k]] && px[nb[k]] == SKY_RGBA) { mark[nb[k]] = 1; queue[qe++] = nb[k]; }
        }
        for (int q = q0; q < qe; q++) sky[queue[q]] = qe - q0 >= 50;
    }
    qn = seeds;
    /* small pockets of sky shut in by the gunsight or a plane, with the
     * view (sky or sea) on all four sides within 16 pixels */
    static uint8_t seen[320 * 200];
    memcpy(seen, mark, sizeof seen);
    for (int i0 = 0; i0 < w * h; i0++) {
        if (seen[i0] || px[i0] != SKY_RGBA) continue;
        int q0 = qn, qe = qn;
        queue[qe++] = i0; seen[i0] = 1;
        long sx = 0, sy = 0;
        for (int q = q0; q < qe; q++) {
            int i = queue[q], x = i % w, y = i / w;
            sx += x; sy += y;
            int nb[4] = {x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1};
            for (int k = 0; k < 4; k++)
                if (nb[k] >= 0 && !seen[nb[k]] && px[nb[k]] == SKY_RGBA) { seen[nb[k]] = 1; queue[qe++] = nb[k]; }
        }
        int nq = qe - q0;
        if (nq > 200) continue;
        int cx = (int)(sx / nq), cy = (int)(sy / nq), ok = 1;
        static const int dir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int k = 0; k < 4 && ok; k++) {
            int found = 0;
            for (int t = 1; t <= 16 && !found; t++) {
                int x = cx + dir[k][0] * t, y = cy + dir[k][1] * t;
                if (x < 0 || x >= w || y < 0 || y >= h) break;
                if (sky[y * w + x] == 1 || px[y * w + x] == SEA_RGBA) found = 1;
            }
            ok = found;
        }
        if (ok) for (int q = q0; q < qe; q++) sky[queue[q]] = 2;
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (!sky[y * w + x]) continue;
            double d = nx * (x + 0.5) + ny * (y + 0.5) + c;
            if (d < 60) px[y * w + x] = band_colour(m->post_fx, d, x, y);
        }
}

/* Battlehawks looks around with the number keys: 8 forward (9 forward
 * without the gunsight), 2 back, 3 down, 4 (and 5) left, 6 (and 7) right;
 * 1 is no view. The right stick and the hat: left and right (also
 * diagonally) to the sides, down to the rear, up and centre forward. */
static const int look_keys[9] = {0x07, 0x07, 0x09, 0x05, 0x05, 0x05, 0x03, 0x07, 0x09};

const GameInfo GAME = {
    .name = "Battlehawks 1942 Enhanced",
    .short_name = "bh1942",
    .icon = icon_px,
    .icon_size = icon_px_size,
    .look_keys = look_keys,
    .post_render = sky_bands,
    .post_help = "; Bands of colour in the sky in the flight view: 1 = white at the horizon,\n; dithered into the sky with the 16 EGA colours (default), 2 = subtle steps\n; into the game's sky colour, 3 = light at the horizon and deeper blue higher\n; up, 0 = the game's single sky colour\n",
    .exe = {"BH.EXE", NULL},
    .files_hint = " and the FDAT and SCREENS folders",
    .original = "Battlehawks 1942 (1988)",
    .ega_monitor = 1,
    .args_example = "v, or v l for low resolution",
    .default_mips = 3,
    .default_fps = 26.3,   /* the Classics edition's own pace on a fast machine: 236.7 Hz / 9 */
    .defaults = defaults,
    .ini_write = ini_write,
    .ini_read = ini_read,
    .build_args = build_args,
    .menu_joystick = 1,
    .scan = scan,
};

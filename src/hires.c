/* Battlehawks 1942 Enhanced - high-resolution 3D view. GPL-3.0-or-later.
 *
 * The game draws its 3D view in a buffer of one byte per pixel (256 x 96, a
 * colour of the palette each) and copies it to the VGA screen. In it are only
 *
 *  - the sky and the sea: two flat colours with the horizon between them.
 *    The horizon is worked out here from the camera, exact at any resolution;
 *  - pictures (aircraft, ships, smoke, splashes, explosions): scaled by
 *    distance and turned with the horizon. Each is drawn again from the large
 *    set of pictures (the game takes the small set far away), at the precise
 *    place and size (pc/sprites.h);
 *  - the rest (bullets, the gunsight, the frame of the cockpit): left as the
 *    game drew it.
 *
 * Every write to the buffer is attributed to one of these by the routine that
 * makes it. The program is the same family as Their Finest Hour (1989), see
 * BOB Enhanced. Offsets of the 1993 edition, segment 11A2; the routines are
 * found by their code and the variables are read from that code, so the 1988
 * edition works the same:
 *   1CC3  camera: position (32 bit each), heading, pitch, roll
 *   1F93  world point -> screen: [62AE], [62B0], and the scale by distance
 *   2825  sky and sea
 *   0128  draws a picture (x, y, scale / 256, far pointer, first colour)
 *   4D67  copies the buffer to the screen (present; game.c)
 * and 08B2:0004, which draws an aircraft or another object: picks the pictures */
#include "machine.h"
#include "game.h"
#include "bh.h"
#include "dots.h"
#include "sprites.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define VW_MAX 320
#define VH_MAX 200
#define MAX_SPRITES 512
#define MAX_POINTS 512
#define W 0x100

enum { OWN_OTHER = 0, OWN_BG = 1, OWN_SPRITE = 2 };
enum { ID_SKY = 0xFFFF, ID_SEA = 0xFFFE, ID_SPRITE = 0x8000 /* | colour */ };

typedef struct { int ix, iy; float x, y, z; } Point;    /* a projected object: the game's rounded place, the precise one */

typedef struct {
    uint16_t cs; uint32_t base;
    uint16_t o_proj_ret, o_bg, o_draw_in, o_draw_ret;
    uint32_t caller;
    uint16_t v_cam[3], v_mm[8], v_ms[8], v_plain, v_near, v_c, v_cs, v_s, v_ss, v_w, v_h, v_sq, v_k1, v_x, v_y, v_t1, v_t2, v_low;
    uint16_t v_sky, v_sea, v_R;
    uint16_t v_ox, v_oy, v_mir, v_ang;
    uint16_t v_ptr, v_ptrs, v_small, v_large, v_smallk, v_largek, v_div;
    uint16_t v_vofs, v_rows, v_words, v_buf, v_bufs;
} Vars;

typedef struct {
    int ok; uint64_t serial;
    int vw, vh, x0, y0, R;
    uint8_t buf[VW_MAX * VH_MAX], own[VW_MAX * VH_MAX];
    uint32_t pal[256];
    uint8_t sky, sea;
    int cam_ok; BhView cam;
    Sprite spr[MAX_SPRITES]; int ns;
} Frame;

typedef struct {
    int found;                  /* 1 = routines found, -1 = not supported, 0 = not yet */
    unsigned tries;
    Vars v;
    uint8_t bpmap[8192];
    Frame *cur, *pend_fr, *shown;   /* being drawn, being copied to the screen, on the screen */
    int cam_ok; BhView cam;
    SpriteCache *sprites;
    int spr_active;
    Point pts[MAX_POINTS]; int npts;
    struct { int16_t gx, gy; int n; uint32_t gen; float x, y; } follow[256];
    uint32_t gen;
    /* write tracking over both buffers */
    uint32_t lo, len, last;
    uint8_t pend[2]; uint32_t pend_at; uint8_t pold[2], ptag; int pending;
    uint8_t own[0x10000];
    /* compose */
    uint32_t low[320 * 200];
    uint16_t *hid; size_t hid_size; uint8_t *mask; size_t mask_size;
    uint64_t hid_serial; int hid_n; double hz[3];
    uint64_t frames, hits, misses;
    struct Look { uint32_t *out; uint64_t serial; int n, plain, bands, sources, dots, random, spacing, no_sea; } look;
    uint32_t made[320 * 200];
} Hires;

static uint16_t rd16(const Machine *m, uint32_t a) { return (uint16_t)(m->mem[a & 0xFFFFF] | m->mem[(a + 1) & 0xFFFFF] << 8); }
static int32_t rd32(const Machine *m, uint32_t a) { return (int32_t)((uint32_t)rd16(m, a) | (uint32_t)rd16(m, a + 2) << 16); }

/* -------------------------------------------------- finding the routines */
static long find(const Machine *m, uint32_t lo, uint32_t hi, const uint16_t *sig, size_t n) {
    if (hi > 0xA0000 - n) hi = 0xA0000 - (uint32_t)n;
    for (uint32_t a = lo; a < hi; a++) {
        if (m->mem[a] != sig[0]) continue;
        size_t i = 1;
        while (i < n && (sig[i] == W || m->mem[a + i] == sig[i])) i++;
        if (i == n) return (long)a;
    }
    return -1;
}
/* the 16-bit operand at a, if the opcode bytes before it are op */
static int operand(const Machine *m, uint32_t a, const uint8_t *op, int nop, uint16_t *out) {
    for (int i = 0; i < nop; i++) if (m->mem[a - (uint32_t)nop + (uint32_t)i] != op[i]) return 0;
    *out = rd16(m, a);
    return 1;
}
#define OPND(a, out, ...) do { static const uint8_t op_[] = {__VA_ARGS__}; \
    if (!operand(m, (a), op_, (int)sizeof op_, &(out))) return -1; } while (0)

static const uint16_t sig_cam[] = {0x55, 0x8B, 0xEC, 0x57, 0x56, 0x8B, 0x46, 0x06, 0xA3, W, W, 0x8B, 0x46, 0x08, 0xA3, W, W,
    0x8B, 0x46, 0x0A, 0xA3, W, W, 0x8B, 0x46, 0x0C, 0xA3, W, W, 0x8B, 0x46, 0x0E, 0xA3, W, W};
static const uint16_t sig_proj[] = {0x55, 0x8B, 0xEC, 0x57, 0x56, 0xC7, 0x06, W, W, 0x00, 0x00, 0xC7, 0x06, W, W, 0x00, 0x00,
    0x8B, 0x46, 0x06, 0x2B, 0x06, W, W, 0x8B, 0x56, 0x08, 0x1B, 0x16};
static const uint16_t sig_bg[] = {0x55, 0x8B, 0xEC, 0x1E, 0x56, 0x57, 0xFC, 0xA1, W, W, 0xA3, W, W, 0xA1, W, W, 0xA3, W, W,
    0x8B, 0x46, 0x06, 0xBF, W, W, 0x89, 0x3E};
static const uint16_t sig_draw[] = {0x55, 0x8B, 0xEC, 0x57, 0x56, 0x8B, 0x46, 0x06, 0xA3, W, W, 0x8B, 0x46, 0x08, 0xA3, W, W,
    0x8B, 0x46, 0x0A, 0xA3, W, W, 0x8B, 0x3E, W, W, 0x8B, 0x45, 0x0C};
static const uint16_t sig_caller[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x28, 0x57, 0x56, 0x8B, 0x5E, 0x0C, 0x8A, 0x87};

static int find_all(Hires *h, Machine *m) {
    Vars t, *v = &t;
    memset(v, 0, sizeof *v);
    uint32_t w = m->cpu.watch_lin;    /* the present routine, found by the profile's scan */
    if (!w || m->mem[w] != 0x55) return 0;
    long C = find(m, 0x500, 0xA0000, sig_cam, sizeof sig_cam / 2);
    long P = find(m, 0x500, 0xA0000, sig_proj, sizeof sig_proj / 2);
    long G = find(m, 0x500, 0xA0000, sig_bg, sizeof sig_bg / 2);
    long D = find(m, 0x500, 0xA0000, sig_draw, sizeof sig_draw / 2);
    long K = find(m, 0x500, 0xA0000, sig_caller, sizeof sig_caller / 2);
    if (C < 0 || P < 0 || G < 0 || D < 0 || K < 0) return -1;
    uint32_t c = (uint32_t)C, p = (uint32_t)P, g = (uint32_t)G, d = (uint32_t)D, k = (uint32_t)K;
    if (m->mem[k + 0x1EF] != 0x9A) return -1;
    v->cs = rd16(m, k + 0x1F2); v->base = (uint32_t)v->cs << 4;
    if (v->base + rd16(m, k + 0x1F0) != d) return -1;
    v->caller = k;
    OPND(c + 0x09, v->v_cam[0], 0xA3);
    OPND(c + 0x15, v->v_cam[1], 0xA3);
    OPND(c + 0x21, v->v_cam[2], 0xA3);
    /* depth from the three differences, sideways from two, up from three */
    static const uint16_t mo[8] = {0x9D, 0xCF, 0x102, 0x14F, 0x181, 0x1C5, 0x1F7, 0x22A}, so[8] = {0xB3, 0xE5, 0x118, 0x165, 0x197, 0x1DB, 0x20D, 0x240};
    for (int i = 0; i < 8; i++) { OPND(p + mo[i], v->v_mm[i], 0xF7, 0x26); OPND(p + so[i], v->v_ms[i], 0x33, 0x0E); }
    OPND(p + 0x276, v->v_low, 0xF7, 0x06);
    OPND(p + 0x2A0, v->v_plain, 0xF7, 0x06);
    OPND(p + 0x2A8, v->v_near, 0xF7, 0x06);
    OPND(p + 0x2D8, v->v_c, 0xF7, 0x26);
    OPND(p + 0x2E5, v->v_cs, 0x33, 0x06);
    OPND(p + 0x2F1, v->v_s, 0xF7, 0x26);
    OPND(p + 0x308, v->v_ss, 0x33, 0x06);
    OPND(p + 0x311, v->v_w, 0xA1);
    OPND(p + 0x319, v->v_x, 0x89, 0x16);
    OPND(p + 0x34F, v->v_sq, 0xF7, 0x06);
    OPND(p + 0x359, v->v_k1, 0x8B, 0x1E);
    OPND(p + 0x3A7, v->v_h, 0xA1);
    OPND(p + 0x3B2, v->v_y, 0x89, 0x16);
    OPND(p + 0x3EB, v->v_t1, 0x8A, 0x8F);
    OPND(p + 0x406, v->v_t2, 0x8A, 0x8F);
    if (m->mem[p + 0x38A] != 0xBB || rd16(m, p + 0x38B) != 0xE9 || m->mem[p + 0x429] != 0xCB) return -1;
    v->o_proj_ret = (uint16_t)(p + 0x429 - v->base);
    v->o_bg = (uint16_t)(g - v->base);
    OPND(g + 0x1C3, v->v_sky, 0xA0);
    OPND(g + 0x1C9, v->v_sea, 0x8A, 0x16);
    OPND(g + 0x99, v->v_R, 0x2B, 0x06);
    if (m->mem[d + 0x81] != 0xE8 || m->mem[d + 0x87] != 0xCB) return -1;
    v->o_draw_in = (uint16_t)(d + 0x81 - v->base); v->o_draw_ret = (uint16_t)(d + 0x87 - v->base);
    OPND(d + 0x19, v->v_ang, 0x8B, 0x3E);
    OPND(d + 0x50, v->v_ox, 0x88, 0x26);
    OPND(d + 0x65, v->v_oy, 0x88, 0x26);
    OPND(d + 0x8D, v->v_mir, 0xF7, 0x06);
    OPND(k + 0x12C, v->v_div, 0x8A, 0x84);
    OPND(k + 0x15C, v->v_smallk, 0x8B, 0x87);
    OPND(k + 0x16C, v->v_largek, 0x8B, 0x87);
    OPND(k + 0x183, v->v_small, 0x03, 0x06);
    OPND(k + 0x1A1, v->v_large, 0x03, 0x06);
    OPND(k + 0x1D9, v->v_ptr, 0x03, 0x1E);
    OPND(k + 0x1DD, v->v_ptrs, 0x8E, 0x06);
    OPND(w + 0x0D, v->v_vofs, 0x8B, 0x2E);
    OPND(w + 0x11, v->v_rows, 0x8B, 0x1E);
    OPND(w + 0x15, v->v_words, 0x8B, 0x16);
    OPND(w + 0x21, v->v_buf, 0x8B, 0x36);
    OPND(w + 0x25, v->v_bufs, 0x8E, 0x1E);
    h->v = *v;
    memset(h->bpmap, 0, sizeof h->bpmap);
    const uint16_t bps[] = {v->o_proj_ret, v->o_bg, v->o_draw_in, v->o_draw_ret};
    for (size_t i = 0; i < sizeof bps / sizeof bps[0]; i++) h->bpmap[bps[i] >> 3] |= (uint8_t)(1 << (bps[i] & 7));
    return 1;
}

/* ------------------------------------------------------------- the core */
static void hires_destroy(void *p) {
    Hires *h = p;
    if (!h) return;
    if (h->sprites) sprites_destroy(h->sprites);
    free(h->cur); free(h->shown); free(h->pend_fr); free(h->hid); free(h->mask);
    free(h);
}
static void *hires_create(void) {
    Hires *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    h->cur = calloc(1, sizeof(Frame)); h->shown = calloc(1, sizeof(Frame)); h->pend_fr = calloc(1, sizeof(Frame));
    h->sprites = sprites_create();
    if (!h->cur || !h->shown || !h->pend_fr || !h->sprites) { hires_destroy(h); return NULL; }
    h->gen = 1;
    return h;
}

static void attach(Hires *h, Machine *m) { m->cpu.bp_map = h->bpmap; m->cpu.bp_cs = h->v.cs; }
static void hires_detach(void *p, Machine *m) { (void)p; m->cpu.bp_cs = 0; m->cpu.sh_len = 0; }

static int hires_scan(void *p, Machine *m, int in_3d) {
    Hires *h = p;
    if (h->found > 0) {
        if (m->mem[h->v.base + h->v.o_draw_ret] == 0xCB && m->mem[h->v.base + h->v.o_bg] == 0x55) { attach(h, m); return 1; }
        h->found = 0;
    }
    if (!in_3d || m->vmode != 0x13) return 0;
    h->found = find_all(h, m);
    if (h->found > 0) attach(h, m);
    return h->found > 0;
}

static const char *hires_state(void *p) {
    Hires *h = p;
    if (!h) return "";
    return h->found < 0 ? "game version not supported" : h->found == 0 ? "waiting for flight" : "";
}

/* ----------------------------------------------------------- the camera */
static void read_view(const Vars *v, const Machine *m, uint32_t d, BhView *c) {
    double e[8];
#define SGN(o) (rd16(m, d + (o)) & 0x8000 ? -1.0 : 1.0)
    for (int i = 0; i < 8; i++) e[i] = rd16(m, d + v->v_mm[i]) / 65536.0 * SGN(v->v_ms[i]);
    for (int i = 0; i < 3; i++) c->pos[i] = rd32(m, d + v->v_cam[i]);
    c->M[0][0] = e[3];  c->M[0][1] = -e[4]; c->M[0][2] = 0;
    c->M[1][0] = -e[5]; c->M[1][1] = -e[6]; c->M[1][2] = e[7];
    c->M[2][0] = e[0];  c->M[2][1] = e[1];  c->M[2][2] = e[2];
    c->C = rd16(m, d + v->v_c) / 65536.0 * SGN(v->v_cs);
    c->S = rd16(m, d + v->v_s) / 65536.0 * SGN(v->v_ss);
#undef SGN
    int sq = rd16(m, d + v->v_sq) != 0;
    c->k1 = sq ? 1.0 : rd16(m, d + v->v_k1) / 256.0;
    c->k2 = sq ? 1.0 : 0xE9 / 256.0;
    c->ox = rd16(m, d + v->v_w) / 2; c->oy = rd16(m, d + v->v_h) / 2 - 16;
}

/* a point in the world -> the view, y upward */
static int project(const BhView *c, const double w[3], double up, double *x, double *y, double *z) {
    double q[3];
    for (int i = 0; i < 3; i++) q[i] = c->M[i][0] * (w[0] - c->pos[0]) + c->M[i][1] * (w[1] - c->pos[1]) + c->M[i][2] * (w[2] - c->pos[2]);
    *z = q[2];
    if (q[2] <= 0) return 0;
    double X = 160.0 * q[0] / q[2], Y = 160.0 * q[1] / q[2] + up;
    *x = X * c->C - Y * c->S + c->ox;
    *y = c->k1 * X * c->S + c->k2 * Y * c->C + c->oy;
    return 1;
}

/* f(x, row) = l[0] x + l[1] row + l[2], the distance above the horizon in
 * pixels; x and row in the view, R its last row. The game's horizon is the sea
 * 50 * 65536 inches ahead: a little lower the higher you fly */
static void horizon(const BhView *c, int R, double l[3]) {
    double k = c->k2, a = c->M[1][2], b = c->M[2][2];      /* of up and depth: how much they climb */
    double e = c->pos[2] / (50 * 65536.0) * (a < 0 ? -1 : 1), t = a - b * e;
    b += a * e; a = t;
    l[0] = -a * c->S; l[1] = -a * c->C / k;
    l[2] = a * c->S * c->ox + a * c->C / k * (R - c->oy) + 160.0 * b;
    double n = sqrt(l[0] * l[0] + l[1] * l[1]);
    if (n < 1e-6) { l[0] = l[1] = 0; l[2] = l[2] > 0 ? 1e6 : -1e6; return; }
    for (int i = 0; i < 3; i++) l[i] /= n;
}

/* ------------------------------------------------------------ pictures */
/* the projection returns: its arguments are still on the stack */
static void on_proj(Hires *h, Machine *m, CPU *c) {
    const Vars *v = &h->v;
    uint32_t d = (uint32_t)c->s[DS] << 4, sp = ((uint32_t)c->s[SS] << 4) + c->r[SP];
    if (rd16(m, d + v->v_plain) || h->npts >= MAX_POINTS) return;
    BhView cam; double w[3], x, y, z;
    read_view(v, m, d, &cam);
    for (uint32_t i = 0; i < 3; i++) w[i] = rd32(m, sp + 4 + 4 * i);
    if (!project(&cam, w, rd16(m, d + v->v_near) ? -2 : 0, &x, &y, &z)) return;
    int ix = (int16_t)rd16(m, d + v->v_x), iy = (int16_t)rd16(m, d + v->v_y);
    if (fabs(x - ix) > 2.5 || fabs(y - iy) > 2.5) { h->misses++; return; }
    h->hits++;
    h->pts[h->npts++] = (Point){ix, iy, (float)x, (float)y, (float)z};
}

/* The outside camera keeps the aircraft it follows on the same pixel, but
 * aims in small jerks that the game's rounding hides. An object that has
 * stayed on the pixel in the middle of the view for a while is kept at its
 * mean place. */
static void steady(Hires *h, int obj, int gx, int gy, int mid, float *x, float *y) {
    if (abs(gx - mid) > 1) { h->follow[obj].n = 0; return; }
    int same = h->follow[obj].n && h->follow[obj].gx == gx && h->follow[obj].gy == gy && h->gen - h->follow[obj].gen <= 1;
    if (!same) { h->follow[obj].n = 0; h->follow[obj].x = *x; h->follow[obj].y = *y; }
    h->follow[obj].gx = (int16_t)gx; h->follow[obj].gy = (int16_t)gy;
    if (!same || h->follow[obj].gen != h->gen) {
        if (h->follow[obj].n < 1000) h->follow[obj].n++;
        h->follow[obj].x += (*x - h->follow[obj].x) / 24.f;
        h->follow[obj].y += (*y - h->follow[obj].y) / 24.f;
        h->follow[obj].gen = h->gen;
    }
    float w = (h->follow[obj].n - 8) / 16.f;
    w = w < 0.f ? 0.f : w > 1.f ? 1.f : w;
    *x += (h->follow[obj].x - *x) * w; *y += (h->follow[obj].y - *y) * w;
}

/* scale / 4 for a distance, without the steps of the game's tables */
static float smooth_scale(const Machine *m, uint32_t t1, uint32_t t2, float z) {
    if (z >= 65536.f) {
        int hi = (int)(z / 65536.f);
        if (hi > 254) return 0;
        const uint8_t *tb = m->mem + t2 + hi;
        return (float)tb[0] + ((float)tb[1] - (float)tb[0]) * (z / 65536.f - (float)hi);
    }
    /* the table holds whole numbers, far away the same one a few times: the
     * mean of the entries around */
    float at = z / 256.f, sum = 0, wt = 0, r = at < 60.f ? 1.f + at / 30.f : 3.f;
    for (int i = (int)ceilf(at - r); i <= at + r; i++) {
        if (i < 0 || i > 255) continue;
        float w = r - fabsf((float)i - at);
        sum += w * m->mem[t1 + (uint32_t)i]; wt += w;
    }
    return wt > 0 ? sum / wt : 0;
}

/* a picture is about to be drawn */
static void on_sprite(Hires *h, Machine *m, CPU *c) {
    const Vars *v = &h->v;
    Frame *f = h->cur;
    h->spr_active = 0;
    if (!hires_aircraft || f->ns >= MAX_SPRITES) return;
    uint32_t ss = (uint32_t)c->s[SS] << 4, d = (uint32_t)c->s[DS] << 4;
    uint16_t bp = c->r[BP];
#define ARG(o) rd16(m, ss + (uint16_t)(bp + (o)))
    int gx = (int16_t)ARG(6), gy = (int16_t)ARG(8), sc = ARG(0xA);
    uint16_t po = ARG(0xC), pseg = ARG(0xE), cb = ARG(0);
    uint32_t ret = ((uint32_t)ARG(4) << 4) + ARG(2), data = ((uint32_t)pseg << 4) + po;
    if (sc < 1 || data < 0x500 || data >= 0xA0000) return;
    Sprite *s = &f->spr[f->ns];
    memset(s, 0, sizeof *s);
    s->img = -1;
    s->ox = (int8_t)m->mem[d + v->v_ox]; s->oy = (int8_t)m->mem[d + v->v_oy];
    float scale = sc / 256.f, px = (float)gx, py = (float)gy;
    const Point *pt = NULL;
    for (int i = h->npts - 1; i >= 0 && !pt; i--) if (h->pts[i].ix == gx && h->pts[i].iy == gy) pt = &h->pts[i];
    if (pt) { px = pt->x; py = pt->y; }
#define LOC(o) rd16(m, ss + (uint16_t)(cb - (o)))
    if (ret == v->caller + 0x1F4) {
        /* 08B2:0004: the scale without the steps, and the same picture in the large set */
        int kind = ARG(-2), type = ARG(-4), sc0 = rd16(m, ss + (uint16_t)(cb + 0xA)), twice = sc == 2 * sc0, idx = LOC(0xC);
        int div = m->mem[d + (uint16_t)(v->v_div + type)];
        if (pt && div && (sc == sc0 || twice)) {
            float t = smooth_scale(m, d + v->v_t1, d + v->v_t2, pt->z) * 4.f / (float)div;
            if (fabsf(t - (float)sc0) <= 1.f + 8.f / (float)div) scale = t * (twice ? 2.f : 1.f) / 256.f;
        }
        uint32_t tab = ((uint32_t)rd16(m, d + v->v_ptrs) << 4) + rd16(m, d + v->v_ptr);
        int16_t word = (int16_t)rd16(m, d + (uint16_t)(LOC(2) + 2 * rd16(m, d + LOC(0x1C))));
        int small = word < 0 ? rd16(m, d + v->v_small) : rd16(m, d + (uint16_t)(v->v_smallk + 2 * kind));
        int large = word < 0 ? rd16(m, d + v->v_large) : rd16(m, d + (uint16_t)(v->v_largek + 2 * kind));
        int li = idx - small + large;
        if (small && large && twice && idx == (word & 0x7FFF) + small && idx < 4096 && li >= 0 && li < 4096 && tab < 0x9C000 &&
            rd16(m, tab + 4u * (uint32_t)idx) == po && rd16(m, tab + 4u * (uint32_t)idx + 2) == pseg) {
            uint32_t a = ((uint32_t)rd16(m, tab + 4u * (uint32_t)li + 2) << 4) + rd16(m, tab + 4u * (uint32_t)li);
            if (a >= 0x500 && a < 0x9FF00) s->img = sprites_get(h->sprites, m->mem + a, 0xA0000 - a > 16384 ? 16384 : 0xA0000 - a, &s->key);
            /* the same view, twice as large */
            if (s->img >= 0) { scale *= 0.5f; s->ox *= 2.f; s->oy *= 2.f; }
        }
        if (pt) steady(h, rd16(m, ss + (uint16_t)(cb + 0xC)) & 0xFF, gx, gy, (int)rd16(m, d + v->v_w) / 2, &px, &py);
    }
    if (s->img < 0) s->img = sprites_get(h->sprites, m->mem + data, 0xA0000 - data > 16384 ? 16384 : 0xA0000 - data, &s->key);
    if (s->img < 0) return;
    s->x = px + 0.5f;
    s->row = (float)rd16(m, d + v->v_R) - py + 0.5f;
    s->scale = scale;
    uint16_t angle = rd16(m, d + rd16(m, d + v->v_ang));
    float w = angle * 6.2831853f / 65536.f;
    s->turned = angle != 0; s->c = cosf(w); s->s = sinf(w);
    s->mirror = (rd16(m, d + v->v_mir) & 0x8000) != 0;
    for (int i = 0; i < 16; i++) s->cmap[i] = (uint8_t)(i + ARG(0x10));
    f->ns++;
    h->spr_active = 1;
}

static void hires_breakpoint(void *p, Machine *m, CPU *c) {
    Hires *h = p;
    if (h->found <= 0) return;
    uint16_t ip = c->ip;
    if (ip == h->v.o_proj_ret) on_proj(h, m, c);
    else if (ip == h->v.o_bg) { read_view(&h->v, m, (uint32_t)c->s[DS] << 4, &h->cam); h->cam_ok = 1; }
    else if (ip == h->v.o_draw_in) on_sprite(h, m, c);
    else if (ip == h->v.o_draw_ret) h->spr_active = 0;
}

/* ------------------------------------------------------- write tracking */
/* the write before this one: a byte or a word, seen afterwards. A second
 * byte that did not change may not have been written */
static void resolve(Hires *h, const Machine *m) {
    if (!h->pending) return;
    h->pending = 0;
    uint32_t i = h->pend_at;
    h->own[i] = h->ptag;
    if (i + 1 < h->len && (h->ptag == OWN_BG || m->mem[h->lo + i + 1] != h->pold[1])) h->own[i + 1] = h->ptag;
}
static void hires_data_write(void *p, Machine *m, CPU *c, uint32_t a) {
    Hires *h = p;
    resolve(h, m);
    h->pend_at = a - h->lo; h->pold[1] = m->mem[a + 1]; h->pending = 1;
    h->ptag = c->s[CS] != h->v.cs ? OWN_OTHER : h->spr_active ? OWN_SPRITE : (uint16_t)(c->ip - h->v.o_bg) < 0x3F8 ? OWN_BG : OWN_OTHER;
}

/* -------------------------------------------------------------- present */
static void hires_present(void *p, Machine *m, CPU *c) {
    Hires *h = p;
    const Vars *v = &h->v;
    if (h->found <= 0 && m->vmode == 0x13 && h->tries++ % 30 == 0) {
        /* switched on in flight: look for the routines now, not at the next scan */
        h->found = find_all(h, m);
        if (h->found > 0) attach(h, m);
    }
    if (h->found <= 0 || m->vmode != 0x13) return;
    uint32_t d = (uint32_t)c->s[DS] << 4, a = ((uint32_t)rd16(m, d + v->v_bufs) << 4) + rd16(m, d + v->v_buf);
    int rows = rd16(m, d + v->v_rows), vw = rd16(m, d + v->v_words) * 2;
    uint32_t size = (uint32_t)rows * (uint32_t)vw;
    Frame *f = h->cur;
    f->ok = 0;
    resolve(h, m);
    if (rows <= 0 || rows > VH_MAX || vw <= 0 || vw > VW_MAX || a + size > 0xA0000 || rd16(m, d + v->v_low)) { m->cpu.sh_len = 0; h->len = 0; goto reset; }
    if (h->len && a >= h->lo && a + size <= h->lo + h->len && h->cam_ok) {
        uint16_t vofs = rd16(m, d + v->v_vofs);
        f->vw = vw; f->vh = rows; f->x0 = vofs % 320; f->y0 = vofs / 320; f->R = rd16(m, d + v->v_R);
        memcpy(f->buf, m->mem + a, size);
        memcpy(f->own, h->own + (a - h->lo), size);
        for (int i = 0; i < 256; i++) f->pal[i] = m->palette_rgba[i & m->dac_mask];
        f->sky = m->mem[d + v->v_sky]; f->sea = m->mem[d + v->v_sea];
        f->cam_ok = h->cam_ok; f->cam = h->cam;
        f->ok = 1; f->serial = ++h->frames;
        Frame *t = h->pend_fr; h->pend_fr = f; h->cur = t;
    }
    {   /* two buffers in turn: follow the writes to both */
        uint32_t o = h->last ? h->last : a, lo = a < o ? a : o, hi = (a < o ? o : a) + size;
        if (hi - lo > sizeof h->own || hi > 0xA0000) { lo = a; hi = a + size; }
        if (lo != h->lo || hi - lo != h->len) { h->lo = lo; h->len = hi - lo; memset(h->own, 0, sizeof h->own); }
        h->last = a;
        m->cpu.sh_lo = h->lo; m->cpu.sh_len = h->len;
    }
reset:
    h->cur->ns = 0; h->cur->ok = 0;
    h->cam_ok = 0; h->spr_active = 0; h->npts = 0;
    if (!++h->gen) h->gen = 1;
}

/* the present routine has returned: its frame is on the screen */
static void hires_present_done(void *p, Machine *m, CPU *c) {
    Hires *h = p; (void)m; (void)c;
    if (!h->pend_fr->ok) return;
    Frame *t = h->shown; h->shown = h->pend_fr; h->pend_fr = t;
    h->pend_fr->ok = 0;
}

/* -------------------------------------------------------------- compose */
/* ground dots (pc/dots.h) on the sea */
typedef struct { const Frame *f; int n; uint32_t *px; int stride, w, h; const uint8_t *mask; float dark; } DotCtx;
static void dot_emit(void *p, double wx, double wy, double r, double alpha) {
    DotCtx *d = p;
    double w[3] = {wx, wy, 0}, x, y, z;
    if (!project(&d->f->cam, w, 0, &x, &y, &z) || z < 24) return;
    float hx = (float)((x + 0.5) * d->n), hy = (float)((d->f->R - y + 0.5) * d->n);
    if (hx < -8 || hy < -8 || hx > d->w + 8 || hy > d->h + 8) return;
    dots_disc(d->px, d->stride, d->w, d->h, d->mask, hx, hy, (float)(r * 160.0 / z * d->n), (float)alpha, d->dark);
}

static int hires_compose(void *p, Machine *m, int n, uint32_t *out) {
    Hires *h = p;
    Frame *f = h->shown;
    if (h->found <= 0 || !f->ok || m->vmode != 0x13 || n < 2 || n > 4) return 0;
    int w, hh;
    if (!machine_render(m, h->low, &w, &hh) || w != 320 || hh != 200) return 0;
    const int OW = 320 * n;
    /* does the screen still show this frame, or the next one that is being
     * copied over it? Not when a map or menu has just been opened: the game
     * keeps the 3D view in memory. And the colours must be those of the frame */
    const Frame *nx = h->pend_fr->ok && h->pend_fr->vw == f->vw && h->pend_fr->vh == f->vh && h->pend_fr->x0 == f->x0 && h->pend_fr->y0 == f->y0 ? h->pend_fr : f;
    const uint8_t *vram = m->mem + 0xA0000;
    int bad = 0, tot = 0;
    for (int row = 0; row < f->vh && f->y0 + row < 200; row += 3)
        for (int col = row % 5; col < f->vw; col += 5) {
            int i = row * f->vw + col; uint8_t v = vram[(f->y0 + row) * 320 + f->x0 + col];
            tot++;
            bad += ((m->palette_rgba[f->buf[i] & m->dac_mask] ^ f->pal[f->buf[i]]) & 0xFFFFFF) != 0 || (v != f->buf[i] && v != nx->buf[i]);
        }
    /* paused, or asking something: the view stands still, with a box over part of it */
    const int live = machine_in_3d(m), plain = tot > 0 && bad * (live ? 10 : 3) > tot;   /* only enlarged */
    if (plain && !live) return 0;
    /* The app asks for the picture at every refresh of the monitor, several
     * times per frame of the game: only the rows where something changed are
     * drawn again (hires_keep: the picture is still in out) */
    uint8_t todo[200];
    int view;
    {
        struct Look l; memset(&l, 0, sizeof l);
        l.out = out; l.serial = f->serial; l.n = n; l.plain = plain; l.bands = m->post_fx; l.sources = m->hires_sources;
        l.dots = m->ground_dots; l.random = m->dots_random; l.spacing = m->dots_spacing; l.no_sea = m->dots_no_sea;
        struct Look o = h->look; o.serial = l.serial;
        int all = !m->hires_keep || memcmp(&l, &o, sizeof l) != 0, rows = 0;
        view = all || f->serial != h->look.serial;
        for (int y = f->y0; y < f->y0 + f->vh && y < 200 && !view; y++) view = memcmp(h->made + y * 320, h->low + y * 320, 320 * 4) != 0;
        for (int y = 0; y < 200; y++) {
            todo[y] = (uint8_t)(all || (view && y >= f->y0 && y < f->y0 + f->vh) || memcmp(h->made + y * 320, h->low + y * 320, 320 * 4));
            rows += todo[y];
        }
        if (!rows) return 1;
        h->look = l;
        memcpy(h->made, h->low, sizeof h->made);
    }
    for (int y = 0; y < 200; y++) {
        if (!todo[y]) continue;
        uint32_t *dst = out + (size_t)y * (size_t)n * (size_t)OW, *q = dst;
        for (int x = 0; x < 320; x++) for (int k = 0; k < n; k++) *q++ = h->low[y * 320 + x];
        for (int k = 1; k < n; k++) memcpy(dst + (size_t)k * (size_t)OW, dst, (size_t)OW * 4);
    }
    if (plain || !view) return 1;
    const int HW = f->vw * n, HH = f->vh * n;
    const size_t need = (size_t)HW * (size_t)HH;
    if (need > h->hid_size) { free(h->hid); h->hid = malloc(need * 2); h->hid_size = h->hid ? need : 0; if (!h->hid) return 1; }
    uint16_t *hid = h->hid;
    const double k = 1.0 / n;
    if (h->hid_serial != f->serial || h->hid_n != n) {
        double *l = h->hz;
        horizon(&f->cam, f->R, l);
        for (int y = 0; y < HH; y++) {
            uint16_t *r = hid + (size_t)y * (size_t)HW;
            double v = l[0] * (0.5 * k - 0.5) + l[1] * ((y + 0.5) * k - 0.5) + l[2], dx = l[0] * k;
            for (int x = 0; x < HW; x++) r[x] = v + dx * x > 0 ? ID_SKY : ID_SEA;
        }
        for (int i = 0; i < f->ns; i++) sprites_draw_map(h->sprites, &f->spr[i], hid, ID_SPRITE, HW, HH, n);
        h->hid_serial = f->serial; h->hid_n = n;
    }
    int dots = m->ground_dots && !m->dots_no_sea && f->cam.pos[2] > 0;
    if (dots && need > h->mask_size) { free(h->mask); h->mask = malloc(need); h->mask_size = h->mask ? need : 0; if (!h->mask) dots = 0; }
    if (dots) memset(h->mask, 0, need);
    const int bands = m->post_fx >= 1 && m->post_fx <= 3 ? m->post_fx : 0;
    for (int y = 0; y < HH; y++) {
        const int row = y / n, sy = f->y0 + row;
        if (sy >= 200) break;
        uint32_t *dst = out + (size_t)(sy * n + y % n) * (size_t)OW + f->x0 * n;
        const uint16_t *r = hid + (size_t)y * (size_t)HW;
        const double dv = h->hz[1] * ((y + 0.5) * k - 0.5) + h->hz[2];
        for (int col = 0; col < f->vw; col++) {
            const int i = row * f->vw + col;
            const uint8_t v = vram[sy * 320 + f->x0 + col];
            /* (what another part of the program put on the screen stays) */
            if (f->own[i] == OWN_OTHER || (v != f->buf[i] && v != nx->buf[i])) continue;
            for (int x = col * n; x < (col + 1) * n; x++) {
                const uint16_t id = r[x];
                uint32_t c;
                if (id == ID_SKY) {
                    c = f->pal[f->sky];
                    if (bands) { double e = h->hz[0] * ((x + 0.5) * k - 0.5) + dv; if (e < 60) c = bh_sky_colour(bands, e, x * 2 / n, y * 2 / n); }
                } else if (id == ID_SEA) {
                    c = f->pal[f->sea];
                    if (dots) h->mask[(size_t)y * (size_t)HW + (size_t)x] = 1;
                } else c = f->pal[id & 0xFF];
                if (m->hires_sources) {
                    uint32_t t = id == ID_SKY || id == ID_SEA ? 0x00C000u : 0xC0C000u;
                    c = ((c >> 1) & 0x7F7F7F) + ((t >> 1) & 0x7F7F7F) + 0xFF000000u;
                }
                dst[x] = c;
            }
        }
    }
    if (dots) {
        DotsCfg cfg;
        dots_defaults(&cfg, 1.0 / 12);   /* the world is in inches */
        cfg.size *= 2;                   /* as far apart and as large as in 320 x 200 (game.c) */
        cfg.spacing = m->dots_spacing > 0 ? m->dots_spacing * 12.0 : cfg.spacing * 3;
        if (!m->dots_random) cfg.jitter = 0;
        int vis = (200 - f->y0) * n < HH ? (200 - f->y0) * n : HH;
        DotCtx d = {f, n, out + (size_t)f->y0 * (size_t)n * (size_t)OW + f->x0 * n, OW, HW, vis, h->mask, cfg.dark};
        dots_ground(&cfg, f->cam.pos[0], f->cam.pos[1], f->cam.pos[2], dot_emit, &d);
    }
    return 1;
}

static void hires_debug(void *p, Machine *m, FILE *out) {
    Hires *h = p; (void)m;
    Frame *f = h->shown;
    fprintf(out, "[hires] found=%d cs=%04X frames=%llu points hit=%llu miss=%llu | shown: ok=%d view %dx%d at %d,%d R=%d pictures=%d sky=%d sea=%d\n",
        h->found, h->v.cs, (unsigned long long)h->frames, (unsigned long long)h->hits, (unsigned long long)h->misses, f->ok, f->vw, f->vh, f->x0, f->y0, f->R, f->ns, f->sky, f->sea);
}

const GameView bh_view = {
    .create = hires_create,
    .destroy = hires_destroy,
    .scan = hires_scan,
    .detach = hires_detach,
    .present = hires_present,
    .present_done = hires_present_done,
    .breakpoint = hires_breakpoint,
    .data_write = hires_data_write,
    .compose = hires_compose,
    .debug = hires_debug,
    .state = hires_state,
};

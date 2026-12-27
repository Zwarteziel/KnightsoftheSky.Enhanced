/* Knights of the Sky Enhanced - high-resolution 3D view. GPL-3.0-or-later.
 *
 * The game draws its picture in a buffer of 320 x 200 colour numbers: first
 * the sky and the ground, then the polygons, lines and dots of the
 * landscape, clouds and aeroplanes from far to near, then the cockpit and
 * texts over them. The buffer is copied to the screen when it is done.
 *
 * A polygon is not a list of corners here but a set of edges. Each edge marks
 * the least and the greatest x on the picture lines it crosses, and the
 * filler paints from the one to the other. That works at any resolution: this
 * module notes the edges, computed again in floating point from the game's
 * own 3D points, with the colour the game fills them with, and draws them in
 * the same order at n times the size.
 *
 * The core notes for each pixel of the buffer which code wrote it last
 * (cpu.wo_*). Pixels written by the 3D drawing segment come from here; all
 * others (cockpit, gun sight, texts) are the game's own, only enlarged.
 *
 * Offsets in FLIGHT.EXE as unpacked, GOG's build; the last build (update
 * kots.zip) has the same code 1DEh further on, with its data elsewhere:
 *   03E2  finished picture to the screen; 043B before the copy, 044A after
 *   893E  takes an edge into the polygon (SI = its record)
 *   8A0A  fills the polygon (colour on the stack)
 *   98AF  makes an edge record (BP) of two corners (DI, BX = number * 8)
 *   9BB6  a dot (BX = its projected corner); BA0B draws it
 *   9DD6  the line of the horizon in shades, back at A0F3
 *   A13E  looking steeply up or down: one colour (AX) everywhere
 *   A152  the bands of sky and ground (DI = camera matrix)
 *   BA14  sets the colour of lines; BA1D draws a line (SI = its record)
 * Data (GOG): corners in camera space at B726 (16 bytes: x, y, z, 32 bit),
 * projected at C726 (8 bytes), edge records at 367C and 561A (24 bytes),
 * view rectangle 5DA6-5DAC, its centre 5DAE, 5DB0. x = 256 X / Z + centre.
 *
 * Ground dots (pc/dots.h, ini ground_dots=1, an addition): the camera is at
 * 961A, 969E, 976C (x, height, z; 32 bit, about 1.3 feet a unit) with its
 * matrix r (Q15, DI at A152 and A13E) and the zoom f at 54F0. With v = point
 * minus camera: X = v.r0 / 2, Y = -v.r1 * 3/8, Z = -v.r2 * f. The other way
 * round this tells of every corner whether it lies on the ground; dots go on
 * the bare ground and on polygons that lie flat on it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dots.h"
#include "game.h"
#include "kots.h"
#include "light.h"

#define MAX_ITEMS 4096
#define MAX_EDGES 24576
#define NREC 1024                 /* edge records per table */
#define ANY 0x100
#define GROUND 255
#define NEAR_Z 65536.0            /* the game cuts edges off at this depth */

typedef struct { double x0, y0, x1, y1; uint8_t ok, cut, gnd; float dist; } Edge;   /* gnd = lies on the ground: 1 a field, the sea.., 2 the ground itself; cut: 1 = the first, 2 = the second end was cut off; dist = how far away, in units, 0 = not known */
enum { IT_POLY, IT_LINE, IT_DOT, IT_ALL };
typedef struct { uint8_t kind, col, gnd; uint32_t first; int n; float dist; } Item;
typedef struct { int ok; double x, y, z, r[9], f, ox, oy; int fix; double q[9], d[3]; } Cam;   /* fix: see camera() */
typedef struct {
    int ok; uint64_t serial;
    int x0, y0, x1, y1;                    /* view rectangle, inclusive */
    uint8_t own[64000], buf[64000];        /* 1 = drawn by the 3D code; the colours */
    Item it[MAX_ITEMS]; int ni;
    Edge ed[MAX_EDGES]; int ne;
    Cam cam;
} Frame;

enum { K_EDGE, K_FILL, K_MAKE, K_DOTPOS, K_DOT, K_SHADE, K_SHADED, K_ALL, K_BANDS, K_COLOUR, K_LINE, K_SHOW, K_SHOWN, NK };
#define K0 (REPLAY_HOOK + REPLAY_HOOKS)               /* the other modules have the first ones */

typedef struct {
    int found;                             /* 1 = attached, -1 = not this program */
    uint32_t base; int tries;
    uint16_t v_pts, v_prj, v_rec, v_side, v_rect, v_org, v_seg, v_scale, v_bands, v_cx, v_cy, v_cz, drawcs;
    uint16_t *who;                         /* per pixel: who wrote it last */
    Frame *cur, *pend, *shown;
    Edge rec[NREC], side[NREC];
    uint32_t first;                        /* edges of the polygon being built */
    double cutp[4][2]; int ncut;
    uint8_t col; double dx, dy, dz; int dot_ok;
    uint8_t *haze; int map_light; float *glow_at, *haze_at;   /* see light.h: per pixel, GROUND = as far as the ground is there; per corner of the game's pixels */
    uint64_t frames, full;
    uint8_t *map, *gmap; size_t map_size;       /* gmap: gnd of what is there, for the dots */ uint64_t map_serial; int map_n;
    double *lo, *hi; int span;
    uint8_t keep[64000];                   /* pixels that were changed on the screen itself, or are not 3D */
    uint8_t *mask; size_t mask_size;       /* where dots may go in this picture */
    uint32_t low[320 * 200];
} Hires;

static uint16_t rd16(const Machine *m, uint32_t a) { return (uint16_t)(m->mem[a] | m->mem[a + 1] << 8); }
static int32_t rd32(const Machine *m, uint32_t a) { return (int32_t)(rd16(m, a) | (uint32_t)rd16(m, a + 2) << 16); }

/* ------------------------------------------------------------- attach */
/* the word at p + n, if the n bytes before it are op */
static int operand(const uint8_t *p, const uint8_t *op, int n, uint16_t *out) {
    if (memcmp(p, op, (size_t)n)) return 0;
    *out = (uint16_t)(p[n] | p[n + 1] << 8);
    return 1;
}
#define OPND(off, out, ...) do { static const uint8_t op_[] = {__VA_ARGS__}; \
    if (!operand(c + d + (off), op_, (int)sizeof op_, &(out))) return 0; } while (0)

static int attach(Hires *h, Machine *m, uint32_t base) {
    static const uint8_t show[] = {0x56, 0x2B, 0xC0, 0x50, 0x9A};
    const uint8_t *c = m->mem + base;
    uint32_t d = 0, s = 0; uint16_t t;
    for (d = 0; d < 0x800; d++)            /* the polygon filler */
        if (!memcmp(c + 0x8A0A + d, "\x55\x8B\xEC\x8B\x46\x06\x50\x9A", 8)) break;
    if (d == 0x800) return 0;
    for (s = 0x300; s < 0x600; s++) if (!memcmp(c + s, show, 5) && c[s + 0x59] == 0x8B && c[s + 0x68] == 0xCB) break;
    if (s == 0x600) return 0;
    h->drawcs = (uint16_t)(c[d + 0x8A14] | c[d + 0x8A15] << 8);
    /* FLIGHT.EXE unpacks itself and then adjusts its segments: not yet done */
    if (h->drawcs < base >> 4 || (h->drawcs - (base >> 4)) * 16u + (c[d + 0x8A12] | c[d + 0x8A13] << 8) != 0xBA14 + d) return 0;
    OPND(0x8A11, t, 0x9A);
    OPND(0x97A2, h->v_rec, 0x8D, 0x2E);
    OPND(0xA152, h->v_side, 0x8D, 0x3E);
    OPND(0x9530, h->v_pts, 0x8D, 0x3E);
    OPND(0x9534, h->v_prj, 0x8D, 0x2E);
    OPND(0x97F4, h->v_org, 0x03, 0x06);
    OPND(0xBBA2, h->v_seg, 0xA1);
    OPND(0x9F62, h->v_scale, 0xF7, 0x2E);
    OPND(0xA0BC, h->v_bands, 0x8B, 0x1E);
    OPND(0xA7AA, h->v_cx, 0xA1);
    OPND(0xA7E8, h->v_cy, 0xA1);
    OPND(0xA7BB, h->v_cz, 0xA1);
    OPND(0x893E, t, 0x8B, 0x44, 0x02, 0x09, 0x06);
    OPND(0x98AF, t, 0x8B, 0xF5, 0x8B, 0x85);
    OPND(0xBBFD - 4, h->v_rect, 0x3B, 0x06);
    if (h->v_org != h->v_rect + 8 || c[d + 0xA13E] != 0x50 || c[d + 0x9BB6] != 0x8B || c[d + 0xA0F3] != 0x83) return 0;
    if (c[d + 0xBA14] != 0x8B || c[d + 0xBA1D] != 0x8B || c[d + 0xBA0B] != 0x8B || c[d + 0x9DD6] != 0x55) return 0;
    static const uint16_t at[NK] = {0x893E, 0x8A0A, 0x98AF, 0x9BB6, 0xBA0B, 0x9DD6, 0xA0F3, 0xA13E, 0xA152, 0xBA14, 0xBA1D};
    for (int k = 0; k < K_SHOW; k++) m->cpu.hook_lin[K0 + k] = base + d + at[k];
    m->cpu.hook_lin[K0 + K_SHOW] = base + s + 0x59;
    m->cpu.hook_lin[K0 + K_SHOWN] = base + s + 0x68;
    m->cpu.hook_n = K0 + NK;
    h->base = base;
    m->cpu.wo_ip = h->who; m->cpu.wo_cs = h->drawcs; m->cpu.wo_tag = 0; m->cpu.wo_len = 0;
    h->first = 0; h->ncut = 0; h->cur->ni = h->cur->ne = 0; h->shown->ok = h->pend->ok = 0;
    return 1;
}

static void detach(void *v, Machine *m) {
    Hires *h = v;
    if (h->base) for (int k = 0; k < NK; k++) m->cpu.hook_lin[K0 + k] = 0;
    m->cpu.hook_n = K0;
    m->cpu.wo_len = 0; m->cpu.wo_tag = 0;
    h->base = 0; h->found = 0; h->tries = 0; h->shown->ok = h->pend->ok = 0;
}

/* from GameInfo.tick; base = the flight program's code, 0 = not flying */
void hires_look(Machine *m, uint32_t base) {
    Hires *h = m->hires;
    if (!h || h->base == base) return;
    if (h->base) detach(h, m);
    if (!base) { h->found = h->tries = 0; return; }
    if (h->found < 0) return;
    if (attach(h, m, base)) { h->found = 1; h->tries = 0; }
    else if (++h->tries > 5000) h->found = -1;   /* it may still be unpacking itself */
}

/* ------------------------------------------------------------- noting */
static Edge *edge_at(Hires *h, uint16_t a) {
    uint32_t k = (uint32_t)(uint16_t)(a - h->v_side) / 24;
    if (a >= h->v_side && a < h->v_side + 0x200 && (a - h->v_side) % 24 == 0) return &h->side[k];
    k = (uint32_t)(uint16_t)(a - h->v_rec) / 24;
    if (a >= h->v_rec && k < NREC && (a - h->v_rec) % 24 == 0) return &h->rec[k];
    return NULL;
}
static void add_edge(Hires *h, const Edge *e) {
    Frame *f = h->cur;
    if (f->ne < MAX_EDGES) f->ed[f->ne++] = *e; else h->full++;
}
static void add_item(Hires *h, int kind, int col, uint32_t first) {
    Frame *f = h->cur;
    uint8_t gnd = 3;
    float dist = 0; int nd = 0;
    for (uint32_t i = first; i < (uint32_t)f->ne; i++) { gnd &= f->ed[i].gnd; if (f->ed[i].dist > 0) { dist += f->ed[i].dist; nd++; } }
    if (f->ni < MAX_ITEMS) f->it[f->ni++] = (Item){(uint8_t)kind, (uint8_t)col, gnd, first, f->ne - (int)first, nd ? dist / (float)nd : 0}; else h->full++;
    h->first = (uint32_t)f->ne; h->ncut = 0;
}
static void add_single(Hires *h, int kind, int col, const Edge *e) {
    /* a polygon's edges are never interrupted by a line or a dot */
    uint32_t first = (uint32_t)h->cur->ne;
    add_edge(h, e);
    add_item(h, kind, col, first);
}

/* A replay is seen through a long lens, and there the game's rounding shows:
 * a corner p in its camera space becomes q p + d in that of replay.c. */
static void refine(const Cam *k, double *p) {
    if (!k->fix) return;
    double a = p[0], b = p[1], c = p[2];
    for (int i = 0; i < 3; i++) p[i] = k->q[i * 3] * a + k->q[i * 3 + 1] * b + k->q[i * 3 + 2] * c + k->d[i];
}

static void make_edge(Hires *h, Machine *m, CPU *c, uint32_t ds) {
    Edge *e = edge_at(h, CPU_W(c, BP));
    if (!e) return;
    double p[2][3], ox = (int16_t)rd16(m, ds + h->v_org), oy = (int16_t)rd16(m, ds + h->v_org + 2);
    uint16_t v[2] = {CPU_W(c, DI), CPU_W(c, BX)};
    for (int i = 0; i < 2; i++)
        for (int k = 0; k < 3; k++) p[i][k] = rd32(m, ds + (uint16_t)(h->v_pts + v[i] * 2 + k * 4));
    e->ok = 0; e->cut = 0; e->gnd = 0; e->dist = 0;
    const Cam *cm = &h->cur->cam;
    for (int i = 0; i < 2; i++) refine(cm, p[i]);
    if (cm->ok) {
        e->gnd = 1;
        for (int i = 0; i < 2; i++) {
            double up = cm->r[3] * p[i][0] / 0.5 - cm->r[4] * p[i][1] / 0.375 - cm->r[5] * p[i][2] / cm->f;
            up = up / 32768 + cm->y;         /* airfields and fields lie 4 to 9 below the ground itself */
            if (up > 3 || up < -11) e->gnd = 0;
        }
    }
    if (p[0][2] < NEAR_Z && p[1][2] < NEAR_Z) return;
    for (int i = 0; i < 2; i++)
        if (p[i][2] < NEAR_Z) {
            double *a = p[i], *b = p[1 - i], t = (NEAR_Z - a[2]) / (b[2] - a[2]);
            a[0] += (b[0] - a[0]) * t; a[1] += (b[1] - a[1]) * t; a[2] = NEAR_Z;
            e->cut = (uint8_t)(i + 1);
        }
    e->x0 = 256 * p[0][0] / p[0][2] + ox; e->y0 = 256 * p[0][1] / p[0][2] + oy;
    e->x1 = 256 * p[1][0] / p[1][2] + ox; e->y1 = 256 * p[1][1] / p[1][2] + oy;
    if (cm->ok) e->dist = (float)((p[0][2] + p[1][2]) / 2 / 32768 / cm->f);
    e->ok = 1;
}

static void refiner(Cam *k, const Machine *m, uint32_t ds) {
    const View *v = replay_view();
    k->fix = 0;
    if (!v) return;
    double g[9], n[9], w[9];                 /* world to camera: the game's (with the lens in it), the new one; the game's inverse */
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
        g[i * 3 + j] = (int16_t)rd16(m, ds + (uint16_t)(v->mat + (j * 3 + i) * 2));
        n[i * 3 + j] = v->r[j * 3 + i] * 32768 * (i == 0 ? 0.5 : i == 1 ? -0.375 : -v->f);
    }
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++)
        w[j * 3 + i] = g[(i + 1) % 3 * 3 + (j + 1) % 3] * g[(i + 2) % 3 * 3 + (j + 2) % 3] - g[(i + 1) % 3 * 3 + (j + 2) % 3] * g[(i + 2) % 3 * 3 + (j + 1) % 3];
    double det = g[0] * w[0] + g[1] * w[3] + g[2] * w[6], off[3] = {k->x - v->x, k->y - v->y, k->z - v->z};
    if (fabs(det) < 1e6) return;
    for (int i = 0; i < 3; i++) {
        k->d[i] = 0;
        for (int j = 0; j < 3; j++) {
            k->d[i] += n[i * 3 + j] * off[j];
            k->q[i * 3 + j] = (n[i * 3] * w[j] + n[i * 3 + 1] * w[3 + j] + n[i * 3 + 2] * w[6 + j]) / det;
        }
    }
    memcpy(k->r, v->r, sizeof k->r);
    k->f = v->f; k->x = v->x; k->y = v->y; k->z = v->z;
    k->fix = 1;
}

/* the camera of this picture; the sky and the ground are drawn first */
static void camera(Hires *h, Machine *m, CPU *c, uint32_t ds) {
    Cam *k = &h->cur->cam;
    for (int i = 0; i < 9; i++) k->r[i] = (int16_t)rd16(m, ds + (uint16_t)(CPU_W(c, DI) + i * 2)) / 32768.0;
    k->f = (int16_t)rd16(m, ds + h->v_scale) / 32768.0;
    k->x = rd32(m, ds + h->v_cx); k->y = rd32(m, ds + h->v_cy); k->z = rd32(m, ds + h->v_cz);
    k->ox = (int16_t)rd16(m, ds + h->v_org); k->oy = (int16_t)rd16(m, ds + h->v_org + 2);
    refiner(k, m, ds);
    k->ok = k->f > 1e-3 && k->y >= 0;
}

/* the game's own arithmetic at 9F48-A0B1, without the rounding */
static void bands(Hires *h, Machine *m, CPU *c, uint32_t ds) {
    double r[9], ox = (int16_t)rd16(m, ds + h->v_org), oy = (int16_t)rd16(m, ds + h->v_org + 2);
    for (int i = 0; i < 9; i++) r[i] = (int16_t)rd16(m, ds + (uint16_t)(CPU_W(c, DI) + i * 2)) / 32768.0;
    double f = (int16_t)rd16(m, ds + h->v_scale) / 32768.0;
    if (h->cur->cam.fix) { memcpy(r, h->cur->cam.r, sizeof r); f = h->cur->cam.f; }
    double D = (r[2] * r[2] + r[8] * r[8]) * f;
    if (fabs(D) < 1e-6) return;
    double x = -256 * (r[0] * r[2] + r[6] * r[8]) / 2 / D + ox;
    double y = 256 * (r[1] * r[2] + r[7] * r[8]) * 0.75 / 2 / D + oy + 1;
    double ex = 16000 * r[4], ey = 16000 * 0.75 * r[3];
    int n = CPU_W(c, CX) + 1;
    uint16_t t = rd16(m, ds + h->v_bands);
    if (n > 20) return;
    for (int i = 0; i < n; i++) {
        double a = (int16_t)rd16(m, ds + (uint16_t)(t + 2 + i * 2));
        /* Close to straight up or down the outermost bands end inside the view and
         * the game leaves its previous picture there: let them go on instead */
        if (n > 1 && (i == 0 || i == n - 1)) a += 20 * (a - (int16_t)rd16(m, ds + (uint16_t)(t + 2 + (i ? i - 1 : 1) * 2)));
        double bx = x - a * r[3], by = y + a * r[4];
        h->rec[i] = (Edge){bx - ex, by - ey, bx + ex, by + ey, 1, 0, 2};   /* the dots only come below the horizon */
        if (i) {
            const Edge *p = &h->rec[i - 1], *q = &h->rec[i];
            h->side[2 * i - 2] = (Edge){p->x0, p->y0, q->x0, q->y0, 1, 0, 2};
            h->side[2 * i - 1] = (Edge){p->x1, p->y1, q->x1, q->y1, 1, 0, 2};
        }
    }
}

static void show(Hires *h, Machine *m, uint32_t ds) {
    Frame *f = h->cur;
    uint32_t seg = (uint32_t)rd16(m, ds + h->v_seg) << 4;
    f->ok = 0;
    if (seg + 64000 > 0xA0000) m->cpu.wo_len = 0;
    else if (m->cpu.wo_len && m->cpu.wo_lo == seg) {
        f->x0 = (int16_t)rd16(m, ds + h->v_rect); f->y0 = (int16_t)rd16(m, ds + h->v_rect + 2);
        f->x1 = (int16_t)rd16(m, ds + h->v_rect + 4); f->y1 = (int16_t)rd16(m, ds + h->v_rect + 6);
        if (f->x0 >= 0 && f->y0 >= 0 && f->x1 < 320 && f->y1 < 200 && f->x0 < f->x1 && f->y0 < f->y1 && f->ni) {
            for (int i = 0; i < 64000; i++) f->own[i] = h->who[i] != 0xFFFF;
            memcpy(f->buf, m->mem + seg, 64000);
            f->serial = ++h->frames;
            f->ok = 1;
            Frame *t = h->pend; h->pend = f; h->cur = f = t;
        }
    } else {
        memset(h->who, 0xFF, 64000 * sizeof *h->who);
        m->cpu.wo_lo = seg; m->cpu.wo_len = 64000;
    }
    f->ni = f->ne = 0; h->first = 0; h->ncut = 0; f->cam.ok = f->cam.fix = 0;
}

void hires_hook(Machine *m, int k) {
    Hires *h = m->hires;
    if (!h || h->found <= 0) return;
    CPU *c = &m->cpu;
    uint32_t ds = (uint32_t)c->s[DS] << 4, sp = ((uint32_t)c->s[SS] << 4) + CPU_W(c, SP);
    const Edge *e;
    switch (k - K0) {
    case K_EDGE:
        if (!(e = edge_at(h, CPU_W(c, SI))) || !e->ok) break;
        add_edge(h, e);
        if (e->cut && h->ncut < 4) { h->cutp[h->ncut][0] = e->cut == 1 ? e->x0 : e->x1; h->cutp[h->ncut++][1] = e->cut == 1 ? e->y0 : e->y1; }
        break;
    case K_FILL:
        /* two edges cut off close to the eye: the piece between the cuts */
        if (h->ncut == 2) { Edge t = {h->cutp[0][0], h->cutp[0][1], h->cutp[1][0], h->cutp[1][1], 1, 0, 1}; add_edge(h, &t); }
        add_item(h, IT_POLY, rd16(m, sp + 4), h->first);
        break;
    case K_MAKE: make_edge(h, m, c, ds); break;
    case K_DOTPOS: {
        uint16_t v = (uint16_t)(CPU_W(c, BX) - h->v_prj);
        double p[3];
        for (int i = 0; i < 3; i++) p[i] = rd32(m, ds + (uint16_t)(h->v_pts + v * 2 + i * 4));
        refine(&h->cur->cam, p);
        h->dot_ok = p[2] >= NEAR_Z;
        if (h->dot_ok) {
            h->dz = h->cur->cam.ok ? p[2] / 32768 / h->cur->cam.f : 0;
            h->dx = 256 * p[0] / p[2] + (int16_t)rd16(m, ds + h->v_org);
            h->dy = 256 * p[1] / p[2] + (int16_t)rd16(m, ds + h->v_org + 2);
        }
        break;
    }
    case K_DOT: {
        double x = (int16_t)rd16(m, sp + 4), y = (int16_t)rd16(m, sp + 6);
        if (h->dot_ok && fabs(h->dx - x) < 1.5 && fabs(h->dy - y) < 1.5) { x = h->dx; y = h->dy; }
        Edge t = {x, y, x, y, 1, 0, 0, h->dot_ok ? (float)h->dz : 0};
        add_single(h, IT_DOT, rd16(m, sp + 8), &t);
        h->dot_ok = 0;
        break;
    }
    case K_SHADE: c->wo_tag = 0xFFFE; break;
    case K_SHADED: c->wo_tag = 0; break;
    case K_ALL: camera(h, m, c, ds); add_item(h, IT_ALL, CPU_W(c, AX), (uint32_t)h->cur->ne); break;
    case K_BANDS: camera(h, m, c, ds); bands(h, m, c, ds); break;
    case K_COLOUR: h->col = (uint8_t)CPU_W(c, AX); break;   /* AX, not always the stack */
    case K_LINE: if ((e = edge_at(h, CPU_W(c, SI))) && e->ok) add_single(h, IT_LINE, h->col, e); break;
    case K_SHOW: show(h, m, ds); break;
    case K_SHOWN:
        if (h->pend->ok) { Frame *t = h->shown; h->shown = h->pend; h->pend = t; h->pend->ok = 0; }
        break;
    }
}

/* ------------------------------------------------------------- drawing */
static void span_edge(Hires *h, double x0, double y0, double x1, double y1, int H, int *top, int *bot) {
    if (y0 > y1) { double t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (!(y1 >= 0) || !(y0 < H)) return;
    int a = y0 < 0 ? 0 : (int)y0, b = y1 >= H ? H - 1 : (int)y1;
    double k = y1 > y0 ? (x1 - x0) / (y1 - y0) : 0;
    if (a < *top) *top = a;
    if (b > *bot) *bot = b;
    for (int y = a; y <= b; y++) {
        /* where the edge enters and leaves this line of pixels */
        double ya = y > y0 ? y : y0, yb = y + 1 < y1 ? y + 1 : y1;
        double xa = y1 > y0 ? x0 + (ya - y0) * k : x0, xb = y1 > y0 ? x0 + (yb - y0) * k : x1;
        if (xa > xb) { double t = xa; xa = xb; xb = t; }
        if (xa < h->lo[y]) h->lo[y] = xa;
        if (xb > h->hi[y]) h->hi[y] = xb;
    }
}
/* thin = the least thickness: the game draws everything at least one of its
 * pixels thick; without this, an aeroplane far away or a wing seen from its
 * edge would be harder to see than in the original */
static void paint(Hires *h, uint8_t *map, uint8_t *gmap, int W_, int H, int top, int bot, uint8_t col, uint8_t gnd, uint8_t haze, double thin) {
    int more = (int)thin - (bot - top + 1);
    if (bot >= top && more > 0) {
        double a = 1e30, b = -1e30;
        for (int y = top; y <= bot; y++) { if (h->lo[y] < a) a = h->lo[y]; if (h->hi[y] > b) b = h->hi[y]; }
        top -= more / 2; bot += more - more / 2;
        if (top < 0) top = 0;
        if (bot >= H) bot = H - 1;
        for (int y = top; y <= bot; y++) { h->lo[y] = a; h->hi[y] = b; }
    }
    for (int y = top; y <= bot; y++) {
        double a = h->lo[y], b = h->hi[y];
        h->lo[y] = 1e30; h->hi[y] = -1e30;
        if (b >= a && b - a < thin - 1) { double c = (a + b) / 2; a = c - (thin - 1) / 2; b = c + (thin - 1) / 2; }
        if (!(b >= 0) || !(a < W_)) continue;
        int xa = a < 0 ? 0 : (int)a, xb = b >= W_ ? W_ - 1 : (int)b;
        if (xb >= xa) { memset(map + (size_t)y * W_ + xa, col, (size_t)(xb - xa + 1)); memset(gmap + (size_t)y * W_ + xa, gnd, (size_t)(xb - xa + 1)); if (haze != 254) memset(h->haze + (size_t)y * W_ + xa, haze, (size_t)(xb - xa + 1)); }
    }
}

/* the frame's list at n times the size; pixel (0, 0) = the view's corner */
static int draw(Hires *h, const Frame *f, int n) {
    int W_ = (f->x1 - f->x0 + 1) * n, H = (f->y1 - f->y0 + 1) * n;
    size_t need = (size_t)W_ * H;
    if (need > h->map_size) { free(h->map); free(h->gmap); free(h->haze); h->map = malloc(need); h->gmap = malloc(need); h->haze = malloc(need); h->map_size = h->map && h->gmap && h->haze ? need : 0; if (!h->map_size) return 0; }
    if (H > h->span) {
        free(h->lo); free(h->hi);
        h->lo = malloc((size_t)H * sizeof(double)); h->hi = malloc((size_t)H * sizeof(double));
        h->span = h->lo && h->hi ? H : 0;
    }
    if (!h->map || !h->span) return 0;
    for (int y = 0; y < H; y++) { h->lo[y] = 1e30; h->hi[y] = -1e30; }
    memset(h->map, 0, need); memset(h->gmap, 0, need);
    int light = light_on();
    if (light) memset(h->haze, GROUND, need);
    double ax = 0.5 - f->x0, ay = 0.5 - f->y0;    /* the game's pixel x covers x - 0.5 .. x + 0.5 */
    for (int i = 0; i < f->ni; i++) {
        const Item *it = &f->it[i];
        int top = H, bot = -1;
        if (it->kind == IT_ALL) { memset(h->map, it->col, need); memset(h->gmap, 2, need); if (light) memset(h->haze, GROUND, need); continue; }
        for (int k = 0; k < it->n; k++) {
            const Edge *e = &f->ed[it->first + (uint32_t)k];
            double x0 = (e->x0 + ax) * n, y0 = (e->y0 + ay) * n, x1 = (e->x1 + ax) * n, y1 = (e->y1 + ay) * n;
            if (it->kind == IT_POLY) { span_edge(h, x0, y0, x1, y1, H, &top, &bot); continue; }
            /* lines and dots: half a game pixel thick, dots three quarters */
            double r = it->kind == IT_DOT ? 0.375 * n : 0.25 * n, dx = x1 - x0, dy = y1 - y0, l = sqrt(dx * dx + dy * dy);
            double ux = l > 0 ? dx / l * r : r, uy = l > 0 ? dy / l * r : 0;
            double q[4][2] = {{x0 - ux - uy, y0 - uy + ux}, {x1 + ux - uy, y1 + uy + ux}, {x1 + ux + uy, y1 + uy - ux}, {x0 - ux + uy, y0 - uy - ux}};
            for (int j = 0; j < 4; j++) span_edge(h, q[j][0], q[j][1], q[(j + 1) & 3][0], q[(j + 1) & 3][1], H, &top, &bot);
        }
        paint(h, h->map, h->gmap, W_, H, top, bot, it->col, it->gnd, !light ? 254 : it->gnd ? GROUND : (uint8_t)light_haze(it->dist, IS_CLOUD(it->col)), it->kind == IT_POLY ? 0.5 * n : 1);
    }
    h->map_serial = f->serial; h->map_n = n; h->map_light = light;
    return 1;
}

/* one point of the ground, projected as the game does its corners */
typedef struct { const Frame *f; int n; uint32_t *px; int stride, w, h; const uint8_t *mask; float dark; } DotCtx;
static void dot_emit(void *v, double wx, double wz, double r, double alpha) {
    const DotCtx *d = v; const Cam *k = &d->f->cam;
    double a = wx - k->x, b = -k->y, c = wz - k->z;
    double Z = -(a * k->r[2] + b * k->r[5] + c * k->r[8]) * k->f;
    if (Z < 2) return;
    double x = 128 * (a * k->r[0] + b * k->r[3] + c * k->r[6]) / Z + k->ox;
    double y = -96 * (a * k->r[1] + b * k->r[4] + c * k->r[7]) / Z + k->oy;
    float px = (float)((x + 0.5 - d->f->x0) * d->n), py = (float)((y + 0.5 - d->f->y0) * d->n);
    if (px < -8 || py < -8 || px > d->w + 8 || py > d->h + 8) return;
    dots_disc(d->px, d->stride, d->w, d->h, d->mask, px, py, (float)(128 * r / Z * d->n), (float)alpha, d->dark);
}

static int is_water(uint32_t c) {
    int r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
    return b > r + 40 && b > g + 30;
}

/* The light at one row of corners of the game's pixels */
static void light_row(const Frame *f, double y, float *glow, float *haze) {
    const Cam *k = &f->cam;
    double Y = -(y - 0.5 - k->oy) / 96 * k->f;
    for (int i = 0; i <= f->x1 - f->x0 + 1; i++) {
        double X = (f->x0 + i - 0.5 - k->ox) / 128 * k->f, d[3];
        for (int j = 0; j < 3; j++) d[j] = X * k->r[j * 3] + Y * k->r[j * 3 + 1] - k->r[j * 3 + 2];
        light_ray(d, k->y, glow + i, haze + i);
    }
}

/* the picture by dawn or dusk: the 3D view from the tables of light.c, in
 * between the corners by interpolation; the rest a little darker */
static void lit(Hires *h, Machine *m, const Frame *f, int n, uint32_t *out) {
    int cols = f->x1 - f->x0 + 1, MW = cols * n, OW = 320 * n;
    const uint32_t *tab[256] = {0};
    if (!h->glow_at) { h->glow_at = malloc(2 * 321 * sizeof(float)); h->haze_at = malloc(2 * 321 * sizeof(float)); }
    if (!h->glow_at || !h->haze_at) return;
    light_cockpit(h->low, 64000);
    float *g[2] = {h->glow_at, h->glow_at + 321}, *z[2] = {h->haze_at, h->haze_at + 321};
    int cam = f->cam.ok;
    if (cam) light_row(f, f->y0, g[0], z[0]);
    for (int y = 0; y < 200; y++) {
        int in = y >= f->y0 && y <= f->y1;
        if (in && cam) light_row(f, y + 1, g[1], z[1]);
        for (int k = 0; k < n; k++) {
            uint32_t *dst = out + (size_t)(y * n + k) * OW;
            const uint8_t *src = in ? h->map + (size_t)((y - f->y0) * n + k) * MW : NULL, *hz = in ? h->haze + (src - h->map) : NULL;
            float t = (k + 0.5f) / n;
            for (int x = 0; x < 320; x++, dst += n) {
                int i = y * 320 + x, c = x - f->x0;
                if (!in || c < 0 || c >= cols || h->keep[i]) { for (int j = 0; j < n; j++) dst[j] = h->low[i]; continue; }
                float g0 = 0, g1 = 0, z0 = 0, z1 = 0;
                if (cam) {
                    g0 = g[0][c] + (g[1][c] - g[0][c]) * t; g1 = g[0][c + 1] + (g[1][c + 1] - g[0][c + 1]) * t;
                    z0 = z[0][c] + (z[1][c] - z[0][c]) * t; z1 = z[0][c + 1] + (z[1][c + 1] - z[0][c + 1]) * t;
                }
                float dg = (g1 - g0) / n, dz = (z1 - z0) / n;
                g0 += dg / 2; z0 += dz / 2;
                for (int j = 0; j < n; j++, g0 += dg, z0 += dz) {
                    int s = src[c * n + j] & m->dac_mask, a = hz[c * n + j];
                    if (!tab[s]) tab[s] = light_table(m, s);
                    uint32_t p = tab[s][(a == GROUND ? (int)z0 : a) * GLOWS + (int)g0];
                    if (m->hires_sources) p = ((p >> 1) & 0x7F7F7F) + 0xFF006000u;
                    dst[j] = p;
                }
            }
        }
        if (in && cam) { float *s = g[0]; g[0] = g[1]; g[1] = s; s = z[0]; z[0] = z[1]; z[1] = s; }
    }
}

static int compose(void *v, Machine *m, int n, uint32_t *out) {
    Hires *h = v; const Frame *f = h->shown;
    /* not machine_in_3d(): the replays and the shots after a victory have their
     * own loops; whether the screen still shows the frame is looked at below */
    if (h->found <= 0 || !f->ok || m->vmode != 0x13 || n < 2 || n > 4) return 0;
    int w, hh;
    if (!machine_render(m, h->low, &w, &hh) || w != 320 || hh != 200) return 0;
    int OW = 320 * n;
    for (int y = 0; y < 200; y++) {
        uint32_t *dst = out + (size_t)y * n * OW;
        for (int x = 0; x < 320; x++) for (int k = 0; k < n; k++) dst[x * n + k] = h->low[y * 320 + x];
        for (int k = 1; k < n; k++) memcpy(dst + (size_t)k * OW, dst, (size_t)OW * 4);
    }
    /* does the screen still show this frame (and not a map or a message)? */
    int bad = 0, tot = 0;
    for (int y = f->y0; y <= f->y1; y += 3)
        for (int x = f->x0 + y % 5; x <= f->x1; x += 5) {
            int i = y * 320 + x;
            if (!f->own[i]) continue;
            tot++;
            bad += ((h->low[i] ^ m->palette_rgba[f->buf[i] & m->dac_mask]) & 0xFFFFFF) != 0;
        }
    if (tot < 20 || bad * 20 > tot) return 1;
    if ((h->map_serial != f->serial || h->map_n != n || h->map_light != light_on()) && !draw(h, f, n)) return 1;
    int MW = (f->x1 - f->x0 + 1) * n, MH = (f->y1 - f->y0 + 1) * n;
    int dots = m->ground_dots && f->cam.ok;
    if (dots && (size_t)MW * MH > h->mask_size) { free(h->mask); h->mask = malloc((size_t)MW * MH); h->mask_size = h->mask ? (size_t)MW * MH : 0; dots = h->mask != NULL; }
    if (dots) memset(h->mask, 0, (size_t)MW * MH);
    uint8_t allow[256];
    for (int i = 0; dots && i < 256; i++) { int w = is_water(light_day(m)[i & m->dac_mask]); allow[i] = w ? m->dots_no_sea ? 0 : 3 : 2; }
    int light = light_on();
    if (light) {
        for (int i = 0; i < 64000; i++) h->keep[i] = !f->own[i] || ((h->low[i] ^ m->palette_rgba[f->buf[i] & m->dac_mask]) & 0xFFFFFF);
        lit(h, m, f, n, out);
    }
    for (int y = f->y0; y <= f->y1 && (!light || dots); y++)
        for (int k = 0; k < n; k++) {
            const uint8_t *src = h->map + (size_t)((y - f->y0) * n + k) * MW;
            uint32_t *dst = out + (size_t)(y * n + k) * OW;
            for (int x = f->x0; x <= f->x1; x++) {
                int i = y * 320 + x;
                /* a pixel that was changed on the screen itself stays as it is */
                if (light ? h->keep[i] : !f->own[i] || ((h->low[i] ^ m->palette_rgba[f->buf[i] & m->dac_mask]) & 0xFFFFFF)) continue;
                const uint8_t *s = src + (x - f->x0) * n;
                if (dots) {
                    size_t at = (size_t)(s - h->map);
                    for (int j = 0; j < n; j++) h->mask[at + j] = (h->gmap[at + j] & allow[s[j]]) != 0;
                }
                for (int j = 0; j < n && !light; j++) {
                    uint32_t p = m->palette_rgba[s[j] & m->dac_mask];
                    if (m->hires_sources) p = ((p >> 1) & 0x7F7F7F) + 0xFF006000u;
                    dst[x * n + j] = p;
                }
            }
        }
    if (dots) {
        DotsCfg c;
        dots_defaults(&c, 1.28);           /* feet in a unit: from the speed on the dial and the distance flown */
        if (!m->dots_random) c.jitter = 0;
        c.spacing = (m->dots_spacing ? m->dots_spacing : DOTS_SPACING) / 1.28;
        DotCtx d = {f, n, out + (size_t)f->y0 * n * OW + f->x0 * n, OW, MW, MH, h->mask, c.dark};
        dots_ground(&c, f->cam.x, f->cam.z, f->cam.y, dot_emit, &d);
    }
    return 1;
}

/* ------------------------------------------------------------- the rest */
static void destroy(void *v) {
    Hires *h = v;
    if (!h) return;
    free(h->who); free(h->cur); free(h->pend); free(h->shown); free(h->map); free(h->gmap); free(h->haze); free(h->glow_at); free(h->haze_at); free(h->mask); free(h->lo); free(h->hi); free(h);
}
static void *create(void) {
    Hires *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    h->who = malloc(64000 * sizeof *h->who);
    h->cur = calloc(1, sizeof(Frame)); h->pend = calloc(1, sizeof(Frame)); h->shown = calloc(1, sizeof(Frame));
    if (!h->who || !h->cur || !h->pend || !h->shown) { destroy(h); return NULL; }
    return h;
}
static const char *state(void *v) {
    Hires *h = v;
    return h->found < 0 ? "game version not supported" : h->found ? "on" : "";
}
static void debug(void *v, Machine *m, FILE *out) {
    Hires *h = v; const Frame *f = h->shown; (void)m;
    int own = 0, diff = 0, a = 0;
    if (f->ok && draw(h, f, 1)) {          /* at the game's own size: how much is the same? */
        for (int y = f->y0; y <= f->y1; y++)
            for (int x = f->x0; x <= f->x1; x++, a++)
                if (f->own[y * 320 + x]) { own++; diff += h->map[a] != f->buf[y * 320 + x]; }
        h->map_n = 0;
    }
    fprintf(out, "[hires] found=%d frames=%llu full=%llu shown ok=%d items=%d edges=%d view %d,%d-%d,%d own=%d differ at 1x=%d (%.1f%%)\n", h->found,
        (unsigned long long)h->frames, (unsigned long long)h->full, f->ok, f->ni, f->ne, f->x0, f->y0, f->x1, f->y1, own, diff, own ? 100.0 * diff / own : 0);
}

const GameView kots_view = {
    .create = create, .destroy = destroy, .detach = detach, .compose = compose, .debug = debug, .state = state,
};

/* Knights of the Sky Enhanced - the landscape further away.
 * GPL-3.0-or-later.
 *
 * far_detail=1: every object on the ground has two models. The game takes
 * the simple one beyond 2000 units (about 2500 feet); trees are then three
 * sticks. With this it keeps the full model. DX = the distance, AX = the
 * limit of the model at hand when they are compared.
 *
 * view_distance=1: the ground is a grid of squares of 8192 units. The game
 * draws 21 of them around the player (5 x 5 without the corners), and the
 * trees, houses and aerodromes of the nearest 9 only. This adds the corners,
 * what lies one square further, and the objects of all of them. The loops of
 * the game do the work: before their first square (the furthest come first)
 * its entry in the tables is filled in for each extra square in turn.
 * The limit is the game's 16-bit sums: nothing beyond 32767 units.
 *
 * hills=1: GROUND3D.RB holds two models of hills, objects 57 and 58, that no
 * square of the map uses. The Amiga version has the same two, up to twice as high,
 * and puts them on every square with neither a ground tile nor objects (a
 * quarter of the map). So does this, with the game's own models, but always
 * in the same places. The lists of objects 41 to 56 are empty in the map
 * files; they get the hills. Only the routine that draws a square is told
 * about them: for the rest of the game, which looks for things to hit or to
 * bomb, those squares stay empty. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "kots.h"

#include "light.h"
#include "shape.h"
#include "effects.h"
#include "traffic.h"

int far_detail = 1, view_distance = 1, hills = 1;

enum { LOD, NEAR, TILES, LOOP1, LOOP2, LOOP3, SQUARE, LISTED, DRAWN, OVER, UNDER };      /* + WORLD_HOOK */
static uint16_t t_dx, t_dz, t_idx, t_x, t_z, t_n, v_x, v_z, v_h, v_mat, v_zoom;
static uint16_t v_gseg, v_seg, v_x0, v_z0, far_ip; static uint32_t tiles, far_at; static int next_, calling;
static uint16_t v_box;             /* where the game keeps the box of the object it draws */
static int active, pos, count; static int8_t extra[32][2]; static uint8_t kept[6][2];
static uint32_t found;

static uint16_t rd(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void wr(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static const uint8_t *called(const uint8_t *call) { return call + 3 + (int16_t)rd(call + 1); }

/* ------------------------------------------------------------ the hills */
#define LISTS 0x1000            /* the lists of objects, after the 64 x 64 bytes that say which list a square has */
#define LIST 158                /* bytes: 8 boxes of 8 words, 7 limits and the root, 7 pairs of branches */
#define HILL_LIST 41
#define HILL_A 57               /* and 58 */

static const struct { int n; struct { int16_t object, x, z; } hill[3]; } groups[4] = {   /* from west to east */
    {3, {{57, -384, -272}, {57, 392, 2256}, {58, 992, 256}}},
    {2, {{58, -3000, -2720}, {57, 2400, 226}}},
    {3, {{58, -1000, -720}, {58, -300, -1720}, {57, 1400, 2726}}},
    {3, {{57, -600, 120}, {58, 400, 2026}, {57, 2200, 720}}},
};

static uint32_t mix(uint32_t h) {
    h *= 0x9E3779B1u; h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u;
    return h ^ h >> 16;
}
/* which list: no pattern, but the same in every flight. Each group of hills
 * is there VARIANTS times, with other heights: 100 (as in the PC's file) to
 * 200 (as on the Amiga) */
#define VARIANTS 4
static int list_of(unsigned square) { return HILL_LIST + (int)(mix(square) >> 28); }   /* 0 to 15 */
static const uint8_t heights[4][VARIANTS][3] = {
    {{100, 200, 150}, {200, 100, 125}, {125, 150, 200}, {175, 100, 100}},
    {{200, 100}, {100, 175}, {150, 125}, {125, 200}},
    {{200, 125, 100}, {125, 200, 150}, {100, 150, 200}, {150, 100, 175}},
    {{100, 200, 125}, {150, 125, 200}, {200, 150, 100}, {125, 100, 175}},
};

static void fill_lists(uint8_t *l) {
    for (int j = 0; j < 4 * VARIANTS; j++) {
        int g = j / VARIANTS;
        uint8_t *r = l + (HILL_LIST + j) * LIST;
        int n = groups[g].n;
        if (rd(r + 14) == (uint16_t)groups[g].hill[0].object && rd(r + 8) == heights[g][j % VARIANTS][0]) continue;   /* done */
        memset(r + 128, 0, LIST - 128);
        for (int i = 0; i < 8; i++) {
            uint8_t *b = r + i * 16;
            int used = i < n, x = used ? groups[g].hill[i].x : 0, z = used ? groups[g].hill[i].z : 0;
            const int w[8] = {x - 100, 0, z - 100, x + 100, used ? heights[g][j % VARIANTS][i] : 0, z + 100, 0, used ? groups[g].hill[i].object : -1};
            for (int k = 0; k < 8; k++) wr(b + k * 2, w[k]);
        }
        for (int i = 0; i < n - 1; i++) {    /* west of the limit: box i; east of it: the rest */
            wr(r + 128 + i * 2, groups[g].hill[i].x + 100);
            r[144 + i * 2] = (uint8_t)(0x80 | i);
            r[145 + i * 2] = (uint8_t)(i < n - 2 ? i + 1 : 0x80 | (i + 1));
        }
    }
}

/* Give the model the height and the colours of the hill that is about to be
 * drawn: the points, the planes of the faces (10 bytes: a normal and the
 * 32-bit product of it with a point, negative) and the colour at the end of
 * each face. The game's two greens stand out against the grass; these are
 * shades of the grass itself (see recolour), lighter towards the sun. */
#define FACES 11
static void shape_hill(uint8_t *seg, int object, int height) {
    static struct { int have; uint8_t plane[FACES * 10], point[FACES * 6]; } file[2][2];
    uint8_t *pair = seg + rd(seg + 2 + object * 2);
    double sx, sz;
    light_sun(&sx, &sz);
    for (int i = 0; i < 2; i++) {            /* the near and the far model */
        uint32_t at = rd(pair + i * 4 + 2);
        if (at + 300 > 0x10000) return;
        uint8_t *q = seg + at, *v = q + 8 + FACES * 14;
        if (rd(q + 4) != FACES || rd(q + 6) != FACES) return;
        if (!file[object - HILL_A][i].have) {   /* the model as it is in the file */
            int top = 0;
            for (int k = 0; k < FACES; k++) if ((int16_t)rd(v + k * 6 + 2) > top) top = (int16_t)rd(v + k * 6 + 2);
            if (top != 100) continue;
            memcpy(file[object - HILL_A][i].plane, q + 8, FACES * 10);
            memcpy(file[object - HILL_A][i].point, v, FACES * 6);
            file[object - HILL_A][i].have = 1;
        }
        const uint8_t *p = file[object - HILL_A][i].plane, *f = file[object - HILL_A][i].point;
        const uint8_t *face = v + FACES * 6 + 2 + rd(v + FACES * 6) * 2;   /* the edges, and where each face is */
        double up = height / 100.0;
        for (int k = 0; k < FACES; k++, p += 10, f += 6) {
            double a = (int16_t)rd(p), b = (int16_t)rd(p + 2) / up, c = (int16_t)rd(p + 4), d = (int32_t)(rd(p + 6) | (uint32_t)rd(p + 8) << 16);
            double l = sqrt(a * a + b * b + c * c), s = 16384 / l;
            int32_t e = (int32_t)lrint(d * s);
            uint8_t *to = q + 8 + k * 10;
            wr(to, (int)lrint(a * s)); wr(to + 2, (int)lrint(b * s)); wr(to + 4, (int)lrint(c * s));
            wr(to + 6, e); wr(to + 8, e >> 16);
            wr(v + k * 6 + 2, (int)lrint((int16_t)rd(f + 2) * up));
            uint8_t *col = seg + rd(face + k * 2);
            int shade = (int)floor(HILL_SHADES / 2.0 + (a * sx + c * sz) / l * 6);
            if (col[0] >= 3 && col[0] <= 8 && seg + 0xFFF0 > col) wr(col + 1 + col[0], 0xFF00 | (HILL_COLOUR + (shade < 0 ? 0 : shade >= HILL_SHADES ? HILL_SHADES - 1 : shade)));
        }
    }
}

/* The hills take time to draw. When a round is late the game makes its next
 * step longer, and the flight would go differently. So the processor is
 * (almost) infinitely fast while it is busy with a hill. */
static double kept_ips;
static void quick(Machine *m, int on) {
    if (on == (kept_ips > 0) || !m->in_slice) return;
    m->slice_t0 += (double)(m->cpu.icount - m->slice_ic0) / m->ips_run;   /* the time so far, at the old speed */
    m->slice_ic0 = m->cpu.icount;
    if (on) { kept_ips = m->ips_run; m->ips_run *= 50; } else { m->ips_run = kept_ips; kept_ips = 0; }
}

const double *world_frac(void) { return calling && next_ >= MAX_EXTRA ? traffic_frac() : NULL; }
const uint8_t *world_map(Machine *m) { return tiles ? m->mem + tiles : NULL; }
int world_quick(void) { return kept_ips > 0; }

int effects_water(Machine *m, int32_t x, int32_t z) {
    int s = (z >> 13) * 64 + (x >> 13);
    return tiles && s >= 0 && s < 4096 && m->mem[tiles + (uint32_t)s] >= 18 && m->mem[tiles + (uint32_t)s] <= 22;
}

void world_look(Machine *m, uint32_t base) {
    uint32_t *hook = m->cpu.hook_lin + WORLD_HOOK;
    if (base == found) return;
    found = base; active = 0; kept_ips = 0; shape_forget(); effects_reset(); traffic_reset(); tiles = 0; calling = 0;
    memset(hook, 0, WORLD_HOOKS * sizeof *hook);
    if (!base) return;
    static const uint8_t lod[] = {0x3B, 0xD0, 0x77, 0xF0, 0x8B, 0xF3}, loop[] = {0x83, 0x7E, 0xF2, 0x15, 0x7D}, near_[] = {0x83, 0x7E, 0x06, 0x0C, 0x7D, 0x03, 0xE9};
    v_mat = v_zoom = 0;
    for (uint32_t i = base + 0x5000; i < base + 0x9800; i++) {   /* where the view is set up */
        const uint8_t *p = m->mem + i;
        if (p[0] == 0xFF && p[1] == 0x36 && p[4] == 0xB8 && p[7] == 0x50 && p[8] == 0x9A && !memcmp(p + 13, "\x83\xC4\x04\xA1", 4) && p[19] == 0xA3) v_mat = rd(p + 5);
        if (!memcmp(p, "\xF7\xF1\xA3", 3) && p[5] == 0x8D && !memcmp(p + 9, "\x50\x8B\x46\x06\x50", 5)) v_zoom = rd(p + 3);
    }
    uint32_t l = 0, t = 0, o[3] = {0}; int n = 0;
    for (uint32_t i = base + 0x8000; i < base + 0xC000; i++) {
        const uint8_t *p = m->mem + i;
        if (!l && !memcmp(p, lod, sizeof lod)) l = i;
        if (memcmp(p, loop, sizeof loop)) continue;
        if (p[5] == 0x0C && !t) t = i;
        else if (p[5] == 0x16 && n < 3) o[n++] = i;
    }
    if (l) hook[LOD] = l;
    int drawn = l && m->mem[l + 0x35] == 0x5D && m->mem[l + 0x36] == 0xCB;   /* pop bp / retf */
    if (m->cpu.hook_n < WORLD_HOOK + WORLD_HOOKS) m->cpu.hook_n = WORLD_HOOK + WORLD_HOOKS;
    if (!t || n < 3 || !v_mat || !v_zoom) return;
    /* the routine for the ground of a square, for its list of objects, and
     * for drawing that list, with the tables they use */
    const uint8_t *g = called(m->mem + t + 10), *a = called(m->mem + o[0] + 10), *d = called(m->mem + o[0] + 20);
    if (memcmp(a + 0x18, near_, sizeof near_) || rd(g + 0xD) != 0x878B || rd(g + 0x34) != 0x878B || rd(g + 0x5B) != 0x848B || rd(g + 0x89) != 0x848B || rd(g + 0x8D) != 0x0603 ||
        g[0x92] != 0xA1 || rd(g + 0x99) != 0x848B || rd(g + 0x9D) != 0x0603 || rd(d + 0x62) != 0x8739) return;
    t_dx = rd(g + 0xF); t_dz = rd(g + 0x36); t_idx = rd(g + 0x5D); t_z = rd(g + 0x8B); v_z = rd(g + 0x8F); v_h = rd(g + 0x93); t_x = rd(g + 0x9B); v_x = rd(g + 0x9F); t_n = rd(d + 0x64);
    hook[TILES] = t; hook[LOOP1] = o[0]; hook[LOOP2] = o[1]; hook[LOOP3] = o[2];
    hook[NEAR] = (uint32_t)(a + 0x18 - m->mem);
    /* mov al,[es:bx+di] / here: mov [bp-4],al / cmp al,FF; and the end */
    static const uint8_t square[] = {0x26, 0x8A, 0x01, 0x88, 0x46, 0xFC, 0x3C, 0xFF, 0x74};
    /* les bx,[box] / mov ax,[es:bx+4] / add ax,[es:bx+0A] */
    v_box = 0;
    for (const uint8_t *p = m->mem + base; p < m->mem + base + 0xD000 && !v_box; p++)
        if (p[0] == 0xC4 && p[1] == 0x1E && !memcmp(p + 4, "\x26\x8B\x47\x04\x26\x03\x47\x0A", 8)) v_box = rd(p + 2);
    /* 0D before it: mov ax,[ground] / mov [segment],ax; 52h after it: call far draw */
    const uint8_t *vb = 0;
    if (v_box) for (vb = m->mem + base; !(vb[0] == 0xC4 && vb[1] == 0x1E && !memcmp(vb + 4, "\x26\x8B\x47\x04\x26\x03\x47\x0A", 8)); vb++) ;
    /* the loop over the squares goes on: mov bx,[bp+6] / shl bx,1 / mov word [bx+count],0 */
    if (drawn && vb && vb[-13] == 0xA1 && vb[-10] == 0xA3 && vb[0x52] == 0x9A && !memcmp(a + 0x15F, "\x8B\x5E\x06\xD1\xE3\xC7\x87", 7) && a[0xEB] == 0x03 && a[0xEC] == 0x06 && a[0xFF] == 0x03 && a[0x100] == 0x06) {
        v_gseg = rd(vb - 12); v_seg = rd(vb - 9); far_ip = rd(vb + 0x53); far_at = (uint32_t)(vb + 0x55 - m->mem);   /* the segment: read later, the program may not have been relocated yet */
        v_x0 = rd(a + 0xED); v_z0 = rd(a + 0x101);
        hook[OVER] = (uint32_t)(a + 0x15F - m->mem);
        /* before the aeroplanes over it: mov word [bp-4],0 / jmp */
        if (!memcmp(a + 0x124, "\xC7\x46\xFC\0\0\xEB\x03", 7)) hook[UNDER] = (uint32_t)(a + 0x124 - m->mem);
    }
    if (drawn && v_box && !memcmp(a + 0x94, square, sizeof square) && !memcmp(a + 0xCE, "\x5E\x5F\x8B\xE5\x5D\xCB", 6)) {
        hook[SQUARE] = (uint32_t)(a + 0x97 - m->mem); hook[LISTED] = (uint32_t)(a + 0xCE - m->mem); hook[DRAWN] = l + 0x35;
    }
}

/* can a ball around this point (from the camera) be in the picture? The game
 * draws with a matrix of its own, of the flight or of the replay, that has the
 * lens in it: X, Y, Z = v.m, with X / 2, -Y * 3/8 and -Z * f (hires.c). In the
 * picture (320 wide) when X is within 160/256 Z either way; Y with some room,
 * as its centre is not the same in every view */
static int in_view(const uint8_t *ds, double x, double y, double z, double ball) {
    double r[9];
    int mat = replay_matrix();
    if (!mat) return 1;
    for (int i = 0; i < 9; i++) r[i] = (int16_t)rd(ds + (uint16_t)(mat + i * 2)) / 32768.0;
    double X = fabs(x * r[0] + y * r[3] + z * r[6]), Y = fabs(x * r[1] + y * r[4] + z * r[7]), Z = x * r[2] + y * r[5] + z * r[8];
    double ff = r[2] * r[2] + r[5] * r[5] + r[8] * r[8];
    return Z + ball * sqrt(ff) > 0 && X < 0.64 * Z + ball * sqrt(0.25 + 0.41 * ff) && Y < 0.6 * Z + ball * sqrt(0.14 + 0.36 * ff);
}

/* The game works out all corners of every object of a square before it finds
 * out that it is not in the picture. How far an object of GROUND3D reaches
 * from its place is the first word of its nearest model; 0 = not known */
static int reach(const uint8_t *seg, int object) {
    int at = rd(seg + 2 + object * 2), model = at < 0xFF00 ? rd(seg + at + 2) : 0, r = model > 0 && model < 0xFFF0 ? rd(seg + model) : 0;
    return r < 3000 ? r : 0;
}

/* the objects of GROUND3D that stand in for a destroyed one: 21 to 33 and 35
 * to 39 houses, hangars and so on, 42 and 43 large buildings, 45 and 47
 * bridges, 50, 51, 54, 55, 61 and 62 lorries, guns and trains */
static int burns(int o) { return (o >= 21 && o <= 39 && o != 34) || o == 42 || o == 43 || o == 45 || o == 47 || o == 50 || o == 51 || o == 54 || o == 55 || o == 61 || o == 62; }

/* the squares around the game's 21, the furthest first */
static void squares(const uint8_t *ds) {
    double far_[32], x0 = (int16_t)rd(ds + v_x), z0 = (int16_t)rd(ds + v_z), h = (int16_t)rd(ds + v_h);
    count = 0;
    for (int x = -3; x <= 3; x++) for (int z = -3; z <= 3; z++) {
        if (abs(x) < 3 && abs(z) < 3 && abs(x * z) != 4) continue;
        double cx = x * 8192 + x0, cz = z * 8192 + z0, r = sqrt(cx * cx + cz * cz + h * h);
        if (r + 5800 > 32700 || count == 32 || !in_view(ds, cx, h, cz, 5800)) continue;   /* 5792 = the largest square, corner to centre */
        int i = count++;
        for (; i > 0 && far_[i - 1] < r; i--) { far_[i] = far_[i - 1]; memcpy(extra[i], extra[i - 1], 2); }
        far_[i] = r; extra[i][0] = (int8_t)x; extra[i][1] = (int8_t)z;
    }
}

void world_hook(Machine *m, int k) {
    CPU *c = &m->cpu;
    if (k == DRAWN) shape_drawn();
    if (k == LISTED || k == DRAWN) { quick(m, 0); return; }
    if (k == LOD) {
        if (m->cpu.hook_lin[WORLD_HOOK + DRAWN] && (uint32_t)c->s[ES] << 4 < 0x90000) {
            const uint8_t *arg = m->mem + ((uint32_t)c->s[SS] << 4) + (uint16_t)(CPU_W(c, BP) + 6);   /* object, x, y, z */
            int object = rd(arg);
            uint8_t *seg = m->mem + ((uint32_t)c->s[ES] << 4);
            uint32_t data = (uint32_t)c->s[DS] << 4;
            if ((effects || calling) && m->cpu.hook_lin[WORLD_HOOK + OVER] && (calling || rd(seg) == 7 || rd(seg) == 13) && data < 0x90000) {
                uint16_t ground = (uint16_t)rd(m->mem + data + v_gseg);
                uint8_t *room = m->mem + ((uint32_t)ground << 4);
                int x = (int16_t)rd(arg + 2), y = (int16_t)rd(arg + 4), z = (int16_t)rd(arg + 6), at = -1;
                if (rd(room) == 64 && (uint32_t)ground << 4 < 0x90000) {
                    if (calling && next_ >= MAX_EXTRA) at = traffic_model(room, next_ - MAX_EXTRA, x, y, z);
                    else if (calling) at = effects_extra(m, room, next_, x, y, z);
                    else if (object < 13) {     /* the caller has the record in [bp-2] */
                        const uint8_t *sf = m->mem + ((uint32_t)c->s[SS] << 4);
                        uint16_t r = rd(sf + (uint16_t)(rd(sf + CPU_W(c, BP)) - 2));
                        int off = r - smooth_records();
                        if (smooth_records() && off >= 0 && off % 0x7E == 0 && (rd(seg) == 7 ? object < 5 : rd(m->mem + data + r) == 7)) at = effects_model(m, room, off / 0x7E, m->mem + data + r, x, y, z);
                    }
                }
                if (at > 0) { c->s[ES] = ground; CPU_W(c, BX) = (uint16_t)at; CPU_W(c, AX) = 0x7FFF; quick(m, 1); return; }
                if (at == 0 || calling) { c->ip = (uint16_t)(c->ip + 0x35); return; }   /* nothing to see */
            }
            int r = data < 0x90000 && object < 64 && rd(seg) == 64 ? reach(seg, object) : 0;
            if (r && effects && burns(object) && m->cpu.hook_lin[WORLD_HOOK + OVER]) {   /* a destroyed building: remember where, for its smoke */
                const uint8_t *ds = m->mem + data;
                int x = (int16_t)rd(arg + 2), z = (int16_t)rd(arg + 6);
                if (abs(x) + abs(z) < 14000) effects_ruin(m, object, r, abs(x) + abs(z), x - (int16_t)rd(ds + v_x) + 4096 + (int32_t)(rd(ds + v_x0) | (uint32_t)rd(ds + (uint16_t)(v_x0 + 2)) << 16),
                    (int16_t)rd(arg + 4) - (int16_t)rd(ds + v_h), z - (int16_t)rd(ds + v_z) + 4096 + (int32_t)(rd(ds + v_z0) | (uint32_t)rd(ds + (uint16_t)(v_z0 + 2)) << 16));
            }
            /* our own trees and hills are higher than the game's */
            if (r && !in_view(m->mem + data, (int16_t)rd(arg + 2), (int16_t)rd(arg + 4), (int16_t)rd(arg + 6), r + 20 + (object < 2 || object == HILL_A || object == HILL_A + 1 ? 200 : 0))) { c->ip = (uint16_t)(c->ip + 0x35); return; }
            if (trees && object < 2 && rd(seg) == 64) {
                const uint8_t *fp = m->mem + ((uint32_t)c->s[DS] << 4) + v_box;
                int at = tree_model(seg, object, (int16_t)rd(arg + 2), (int16_t)rd(arg + 4), (int16_t)rd(arg + 6), rd(fp));
                if (at) { CPU_W(c, BX) = (uint16_t)at; CPU_W(c, AX) = 0x7FFF; quick(m, 1); return; }
            }
            if (hills && (object == HILL_A || object == HILL_A + 1) && rd(seg) == 64) {
                const uint8_t *fp = m->mem + ((uint32_t)c->s[DS] << 4) + v_box;
                int height = rd(m->mem + (((uint32_t)rd(fp + 2) << 4) + (uint16_t)(rd(fp) + 8)));
                if (height >= 100 && height <= 200) shape_hill(seg, object, height);
                quick(m, 1);
            }
        }
        if (far_detail && CPU_W(c, AX) == 2000) CPU_W(c, AX) = 0x7FFF;
        return;
    }
    uint32_t dl = (uint32_t)c->s[DS] << 4, sl = (uint32_t)c->s[SS] << 4;
    if (dl + 0x10000 > 0xA0000 || sl + 0x10000 > 0xA0000) return;
    uint8_t *ds = m->mem + dl, *f = m->mem + sl;
    uint16_t bp = CPU_W(c, BP);
    if (k == OVER || k == UNDER) {           /* square [bp+6] has been drawn: now what hangs over it, or drives there */
        if (calling) { CPU_W(c, SP) = (uint16_t)(CPU_W(c, SP) + 12); next_++; } else next_ = k == OVER ? 0 : MAX_EXTRA;
        calling = 0;
        int i = rd(f + (uint16_t)(bp + 6)) * 2, n;
        int32_t at[3], x0 = (int32_t)(rd(ds + v_x0) | (uint32_t)rd(ds + (uint16_t)(v_x0 + 2)) << 16), z0 = (int32_t)(rd(ds + v_z0) | (uint32_t)rd(ds + (uint16_t)(v_z0 + 2)) << 16);
        if (!(k == OVER ? effects : traffic) || i > 40) return;
        int32_t mx = x0 + 4096 + (int16_t)rd(ds + (uint16_t)(t_x + i)), mz = z0 + 4096 + (int16_t)rd(ds + (uint16_t)(t_z + i));
        if (k == OVER) n = effects_next(m, next_, mx, mz, at);
        else if ((n = traffic_next(m, world_map(m), next_ - MAX_EXTRA, mx, mz, at)) >= 0) n += MAX_EXTRA;
        if (n < 0) return;
        /* x0, z0: a corner of the square we are over; the game counts from the
         * middle. Call its own routine: object, x, y, z, angles, 0 */
        next_ = n; calling = 1;
        wr(ds + v_seg, rd(ds + v_gseg));
        uint16_t sp = (uint16_t)(CPU_W(c, SP) - 16);
        const int w[8] = {c->ip, c->s[CS], HILL_A, at[0] - x0 - 4096 + (int16_t)rd(ds + v_x), at[1] + (int16_t)rd(ds + v_h), at[2] - z0 - 4096 + (int16_t)rd(ds + v_z), 0, 0};
        for (int j = 0; j < 8; j++) wr(f + (uint16_t)(sp + j * 2), w[j]);
        CPU_W(c, SP) = sp; c->s[CS] = rd(m->mem + far_at); c->ip = far_ip;
        return;
    }
    if (k == SQUARE) {                       /* AL = the list of square BX, FF = none */
        uint32_t at = ((uint32_t)c->s[ES] << 4) + CPU_W(c, DI);
        uint16_t sq = CPU_W(c, BX);
        if (at >= 0x1000 && at < 0x90000) tiles = at - 0x1000;
        if (!hills || (CPU_W(c, AX) & 0xFF) != 0xFF || sq > 0xFFF || at < 0x1000 || at + LISTS + 64 * LIST > 0xA0000) return;
        if (m->mem[at - 0x1000 + sq] != 0xFF) return;   /* the ground tiles come before the lists */
        fill_lists(m->mem + at + LISTS);
        CPU_W(c, AX) = (uint16_t)((CPU_W(c, AX) & 0xFF00) | (list_of(sq)));
        quick(m, 1);
        return;
    }
    if (k == NEAR) {                         /* the objects of all squares, not only of 12 and up */
        int i = rd(f + (uint16_t)(bp + 6)) * 2;
        if (view_distance && i < 24 && in_view(ds, (int16_t)rd(ds + (uint16_t)(t_x + i)) + (int16_t)rd(ds + v_x), (int16_t)rd(ds + v_h), (int16_t)rd(ds + (uint16_t)(t_z + i)) + (int16_t)rd(ds + v_z), 5800))
            c->ip = (uint16_t)(c->ip + 9);
        return;
    }
    uint8_t *at = f + (uint16_t)(bp - 0xE), *tab[6] = {ds + t_dx, ds + t_dz, ds + t_idx, ds + t_x, ds + t_z, ds + t_n};
    if (!active) {
        if (rd(at) || !view_distance) return;
        squares(ds);
        if (!count) return;
        for (int i = 0; i < 6; i++) memcpy(kept[i], tab[i], 2);
        wr(tab[5], 0);                       /* the aeroplanes over the first square wait for their turn */
        active = 1; pos = 0;
    }
    if (pos < count) {
        int x = extra[pos][0], z = extra[pos][1]; pos++;
        wr(tab[0], x); wr(tab[1], z); wr(tab[2], z * 64 + x); wr(tab[3], x * 8192); wr(tab[4], z * 8192);
    } else {
        for (int i = 0; i < 6; i++) memcpy(tab[i], kept[i], 2);
        active = 0;
    }
    wr(at, 0);
}

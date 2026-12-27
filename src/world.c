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
 * The limit is the game's 16-bit sums: nothing beyond 32767 units. */
#include <math.h>
#include <string.h>
#include "kots.h"

int far_detail = 1, view_distance = 1;

enum { LOD, NEAR, TILES, LOOP1, LOOP2, LOOP3 };      /* + WORLD_HOOK */
static uint16_t t_dx, t_dz, t_idx, t_x, t_z, t_n, v_x, v_z, v_h, v_mat, v_zoom;
static int active, pos, count; static int8_t extra[32][2]; static uint8_t kept[6][2];
static uint32_t found;

static uint16_t rd(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void wr(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static const uint8_t *called(const uint8_t *call) { return call + 3 + (int16_t)rd(call + 1); }

void world_look(Machine *m, uint32_t base) {
    uint32_t *hook = m->cpu.hook_lin + WORLD_HOOK;
    if (base == found) return;
    found = base; active = 0;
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
}

/* can a ball around this point (from the camera) be in the picture? The
 * camera is that of hires.c: X = v.r0 / 2, Y = -v.r1 * 3/8, Z = -v.r2 * f,
 * in the picture (320 wide) when X is within 160/256 Z either way; Y with some
 * room, as its centre is not the same in every view */
static int in_view(const uint8_t *ds, double x, double y, double z, double ball) {
    double r[9], f = rd(ds + v_zoom) / 32768.0;
    for (int i = 0; i < 9; i++) r[i] = (int16_t)rd(ds + (uint16_t)(v_mat + i * 2)) / 32768.0;
    double X = fabs(x * r[0] + y * r[3] + z * r[6]) / 2, Y = fabs(x * r[1] + y * r[4] + z * r[7]) * 3 / 8, Z = -(x * r[2] + y * r[5] + z * r[8]) * f;
    return Z + ball * f > 0 && X < 0.64 * Z + ball * sqrt(0.25 + 0.41 * f * f) && Y < 0.6 * Z + ball * sqrt(0.14 + 0.36 * f * f);
}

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
    if (k == LOD) {
        if (far_detail && CPU_W(c, AX) == 2000) CPU_W(c, AX) = 0x7FFF;
        return;
    }
    uint32_t dl = (uint32_t)c->s[DS] << 4, sl = (uint32_t)c->s[SS] << 4;
    if (dl + 0x10000 > 0xA0000 || sl + 0x10000 > 0xA0000) return;
    uint8_t *ds = m->mem + dl, *f = m->mem + sl;
    uint16_t bp = CPU_W(c, BP);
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

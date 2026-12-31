/* Knights of the Sky Enhanced - explosions, smoke and earth. GPL-3.0-or-later.
 *
 * In the game a crash is one star that flickers between two shapes, smoke
 * and flak are two crossed plates, and a bullet that hits the ground just
 * disappears. Here they are bodies that grow, rise and cool down, made on the
 * spot (shape.c) from how long ago it happened.
 *
 * The game keeps all things that move in 32 records of 7Eh bytes: +00 what it
 * is (0 an aeroplane, 2 a bullet, 3 smoke, 6 a bomb that has gone off, 8
 * flak, FFFF nothing), +08 where, times 8, +14 its speed, +48 of an aeroplane:
 * 2 = crashed; 7 a balloon or an airship, +48: 1 = shot down, +68: 24h = an
 * observation balloon. This only reads them. What goes on after the game has cleared
 * the record (smoke that hangs on, earth thrown up by bullets) is kept here in
 * a list of its own and drawn with the square of land it is over. So is the
 * smoke of destroyed buildings: they have no record, world.c passes them on
 * when the game draws them. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "kots.h"
#include "shape.h"
#include "effects.h"

int effects = 1;

enum { NONE, CRASH, BOMB, FLAK, TRAIL, HIT, BALLOON, PLUME, RUIN };
static const int lasts[] = {0, 290, 46, 40, 15, 8, 400, 54, 0}; /* rounds, of 1/12 second at the default speed */
#define BURNS 230               /* so long smoke rises from a wreck */
#define FIRE FX_COLOUR          /* 6: from white to dark red */
#define SMOKE (FX_COLOUR + 6)   /* 8: from black to light grey */
#define EARTH (FX_COLOUR + 14)  /* 3 */
#define WATER (FX_COLOUR + 17)  /* 3 */

const uint8_t fx_rgb[FX_COLOURS][3] = {
    {255, 246, 206}, {255, 221, 110}, {250, 170, 52}, {228, 108, 30}, {164, 58, 24}, {92, 38, 26},
    {46, 43, 41}, {61, 58, 55}, {77, 74, 71}, {95, 92, 89}, {114, 111, 108}, {134, 132, 129}, {155, 154, 152}, {178, 178, 177},
    {70, 52, 34}, {98, 74, 48}, {126, 98, 66},
    {120, 152, 176}, {166, 192, 208}, {214, 228, 236},
};

typedef struct { int kind, water; /* TRAIL: 1, 2 = thin, thick smoke of an engine; BALLOON, PLUME: 1 = of an airship; RUIN: how large */ uint32_t seed; double born, until; int32_t at[3]; int again; } Fx;   /* again: also in the instant replay */
#define KEPT (MAX_EXTRA - MAX_FIRES)
static Fx slot[32], extra[MAX_EXTRA] /* from KEPT on: the ruins */, seen[32]; static double ruin_at[MAX_EXTRA], ruin_far[MAX_EXTRA]; static double seen_at[32]; static int prev[32], puffs[32]; static int32_t prev_at[32][3];
static uint32_t serial; static double round_at;

static uint32_t mix(uint32_t h) {
    h *= 0x9E3779B1u; h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u;
    return h ^ h >> 16;
}
static double rnd(uint32_t seed, int i) { return (mix(seed * 131 + (uint32_t)i) & 0xFFFF) / 65535.; }   /* 0 to 1 */

/* ---------------------------------------------------------- the pictures */
enum { P_FIRE, P_SMOKE, P_EARTH, P_WATER, P_SHARD };
typedef struct { double x, y, z, r, v, far_; int what; uint32_t seed; } Part;
static Part part[40]; static int parts, air;   /* air: not on the ground */

static void put(int what, double x, double y, double z, double r, double v, uint32_t seed) {
    if (parts == 40 || r < .7) return;
    double a = x - shape_eye[0], b = y - shape_eye[1], c = z - shape_eye[2];
    if (!air && what != P_SHARD && y < r * .3) y = r * .3;
    part[parts++] = (Part){x, y, z, r, v, a * a + b * b + c * c, what, seed};
}
static int nearer(const void *a, const void *b) { double d = ((const Part *)b)->far_ - ((const Part *)a)->far_; return d > 0 ? 1 : d < 0 ? -1 : 0; }

static void blob(const Part *p) {
    static const double t = 1.618034, u = .525731;
    static const int8_t f[20][3] = {{0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},{3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}};
    static const int8_t o[8][3] = {{0,1,2},{0,2,3},{0,3,4},{0,4,1},{5,2,1},{5,3,2},{5,4,3},{5,1,4}};
    const double v[12][3] = {{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
    const double w[6][3] = {{0,1,0},{1,0,0},{0,0,1},{-1,0,0},{0,0,-1},{0,-1,0}};
    int fine = p->r * p->r * 90000 > p->far_ && p->r > 4, nv = fine ? 12 : 6, n = fine ? 20 : 8;
    P3 q[12];
    double turn = rnd(p->seed, 9) * 6.28, c = cos(turn), s = sin(turn), mid[3] = {p->x, p->y, p->z};
    for (int i = 0; i < nv; i++) {
        double r = p->r * (.84 + .32 * rnd(p->seed, 20 + i)), x = fine ? v[i][0] * u : w[i][0], y = fine ? v[i][1] * u : w[i][1], z = fine ? v[i][2] * u : w[i][2];
        q[i] = (P3){p->x + r * (x * c - z * s), p->y + r * y, p->z + r * (x * s + z * c)};
        if (!air && q[i].y < 0) q[i].y = 0;
    }
    double e[3] = {shape_eye[0] - p->x, shape_eye[1] - p->y, shape_eye[2] - p->z}, l = sqrt(p->far_) + 1e-6;
    for (int i = 0; i < n; i++) {
        P3 g[3]; double m[3];
        for (int k = 0; k < 3; k++) g[k] = q[(fine ? f[i] : o[i])[k]];
        if (!shape_flat(g, 3, mid, m)) continue;
        double sun = shape_sun(m), front = (m[0] * e[0] + m[1] * e[1] + m[2] * e[2]) / l;
        int col;
        if (p->what == P_FIRE) {                /* hottest in the middle */
            int k = (int)floor((1 - p->v) * 5 + (front > .8 ? -.6 : front > .5 ? .2 : 1.1) + .5);
            col = FIRE + (k < 0 ? 0 : k > 5 ? 5 : k);
        } else if (p->what == P_SMOKE) {
            int k = (int)floor(p->v * 7 + .5 + sun * .7 + m[1] * .8);
            col = SMOKE + (k < 0 ? 0 : k > 7 ? 7 : k);
        } else {
            int k = (int)floor(1.1 + sun * .8 + m[1] * .8);
            col = (p->what == P_EARTH ? EARTH : WATER) + (k < 0 ? 0 : k > 2 ? 2 : k);
        }
        shape_put(g, 3, col);
    }
}

static void shard(const Part *p) {
    P3 g[3]; double m[3], a = p->v * 5 + rnd(p->seed, 1) * 6, b = p->v * 3 + rnd(p->seed, 2) * 6;
    for (int k = 0; k < 3; k++) {
        double w = a + k * 2.1, x = cos(w) * p->r, y = sin(w) * p->r;
        g[k] = (P3){p->x + x * cos(b), p->y + y, p->z + x * sin(b)};
    }
    if (shape_flat(g, 3, 0, m)) shape_put(g, 3, SMOKE);
}

static double ease(double x) { return x <= 0 ? 0 : 1 - exp(-x); }

/* a column of smoke from round `from` on that is fed until round `until` */
static void column(uint32_t s, double a, double from, double until, double tall, double wide, int n, double dark) {
    double life = tall > 200 ? 58 : 42, wx = .8, wz = .35;
    for (int j = 0; j < n; j++) {
        double phase = (a - from) / life + (double)j / n;
        int turn = (int)floor(phase);
        double f = phase - turn, born = a - f * life;
        if (born < from || born > until) continue;
        uint32_t h = s + (uint32_t)(turn * 16 + j) * 7;
        double r = wide * (.4 + .85 * sqrt(f)) * (f > .72 ? (1 - f) / .28 : 1);
        put(P_SMOKE, (rnd(h, 1) - .5) * 14 + wx * f * f * 90, 12 + tall * (.25 * f + .75 * pow(f, .8)), (rnd(h, 2) - .5) * 14 + wz * f * f * 90, r, dark + f * .5, h);
    }
}

static void crash(uint32_t s, double a, double until, int water) {
    if (a < 1.4) put(water ? P_WATER : P_FIRE, 0, 8, 0, 12 + 12 * a, 1.2, s);
    for (int i = 0; i < 7; i++) {                /* the ball of fire, or the fountain */
        double u = a - .5 * i, w = rnd(s, i) * 6.28, out = 6 + 20 * rnd(s, 10 + i);
        if (u < 0) continue;
        if (water) {
            double v = 13 + 9 * rnd(s, 20 + i), y = v * u - .75 * u * u;
            if (y >= -2) put(P_WATER, cos(w) * out * ease(u / 6), y, sin(w) * out * ease(u / 6), 5 + 7 * ease(u / 5), 0, s + (uint32_t)i);
            continue;
        }
        double r = (6 + 12 * ease(u / 2.2)) * (u > 11 ? 1 - (u - 11) / 8 : 1), heat = 1.05 - u / 9;
        put(heat > 0 ? P_FIRE : P_SMOKE, cos(w) * out * ease(u / 3), 7 + 26 * rnd(s, 30 + i) * ease(u / 4) + 2.1 * u, sin(w) * out * ease(u / 3), r, heat > 0 ? heat : .12 - heat * .2, s + (uint32_t)i);
    }
    for (int i = 0; i < 7; i++) {                /* pieces */
        double w = rnd(s, 40 + i) * 6.28, v = 4 + 6 * rnd(s, 50 + i), y = 3 + (8 + 7 * rnd(s, 60 + i)) * a - .62 * a * a;
        if (y > 0) put(P_SHARD, cos(w) * v * a, y, sin(w) * v * a, 3.2, a, s + 70 + (uint32_t)i);
    }
    if (water) { column(s, a, 5, until < 20 ? until : 20, 90, 14, 6, .7); return; }
    if (a > 5 && a < until - 30) for (int i = 0; i < 3; i++) {   /* the wreck burns */
        double q = floor(a * 1.5) + i * 50, w = i * 2.1 + rnd(s, 5);
        put(P_FIRE, cos(w) * 9, 4 + 4 * rnd(s, (int)q), sin(w) * 9, 6 + 5 * rnd(s, 100 + (int)q), .45 + .45 * rnd(s, 200 + (int)q), s + (uint32_t)q);
    }
    column(s, a, 4, until, 280, 20, 14, .14);
}

static void bomb(uint32_t s, double a, int water) {
    int e = water ? P_WATER : P_EARTH;
    if (a < 1.3) put(P_FIRE, 0, 6, 0, 10 + 10 * a, 1.2, s);
    for (int i = 0; i < 17; i++) {               /* a fountain: the higher, the nearer to the middle */
        double w = i * 2.4 + rnd(s, i), up = (i + .5) / 17, v = 7 + 13 * up + 3 * rnd(s, 20 + i), out = (1.15 - up) * (3.4 + 1.4 * rnd(s, 10 + i)), y = v * a - .85 * a * a;
        if (y > 0) put(e, cos(w) * out * a, y, sin(w) * out * a, (2.6 + 3 * rnd(s, 50 + i)) * (1 + .1 * a), 0, s + (uint32_t)i);
    }
    for (int i = 0; i < 3; i++) if (!water && a < 7) put(P_FIRE, (rnd(s, 30 + i) - .5) * 20, 6 + 3 * a, (rnd(s, 40 + i) - .5) * 20, 9 * (1 - a / 8), 1 - a / 7, s + 30 + (uint32_t)i);
    column(s, a, 2, 9, 80, 15, 12, water ? .75 : .3);
}

static void flak(uint32_t s, double a) {
    if (a < 1.6) put(P_FIRE, 0, 0, 0, 5 + 4 * a, 1.1 - a * .3, s);
    double g = ease(a / 2.2), end = a > 24 ? (40 - a) / 16 : 1;
    if (a > .7) for (int i = 0; i < 5; i++) {
        double w = i * 1.257 + rnd(s, i), out = (6 + 5 * rnd(s, 10 + i)) * g * (1 + a * .02);
        put(P_SMOKE, cos(w) * out, (rnd(s, 20 + i) - .5) * 15 * g, sin(w) * out, (4 + 6 * g + a * .12) * end, .02 + a * .012, s + (uint32_t)i);
    }
}

static void trail(uint32_t s, double a, int smoke) {
    if (smoke) { put(P_SMOKE, (rnd(s, 1) - .5) * 2, a * .4, (rnd(s, 2) - .5) * 2, (smoke > 1 ? 2.2 : 1.4) + a * (smoke > 1 ? .42 : .26), (smoke > 1 ? .02 : .3) + a * .035, s); return; }
    double r = (4 + 8 * ease(a / 4)) * (a > 8 ? (15 - a) / 7 : 1);
    if (a < 1.5) put(P_FIRE, 0, 0, 0, 3.5, .7, s);
    put(P_SMOKE, 0, a * .5, 0, r, .05 + a * .03, s);
    put(P_SMOKE, (rnd(s, 1) - .5) * 9, 2 + a * .8, (rnd(s, 2) - .5) * 9, r * .7, .08 + a * .03, s + 1);
}

/* the gas of a balloon, or of an airship, which lies north to south: the fire
 * runs from one place to both ends, then the rest of it burns on its way down */
static void balloon(uint32_t s, double a, int large) {
    int n = large ? 9 : 4;
    double half = large ? 112 : 24, fat = large ? 27 : 17, from = large ? -.35 + .7 * rnd(s, 1) : 0;
    for (int i = 0; i < n; i++) {
        double q = n > 1 ? 2. * i / (n - 1) - 1 : 0, u = a - fabs(q - from) * (large ? 7 : 1.5);   /* since it caught fire here */
        double r = fat * sqrt(1.12 - q * q * .8), sag = u > 0 ? (large ? 34 : 10) * ease(u / 14) * (fabs(q) - .4) : 0;
        if (u < 0) { put(P_SMOKE, 0, 0, q * half, r, .9, s + (uint32_t)i); continue; }
        double flick = floor(a * 1.5) + i * 50, grow = u < 3 ? 1 + .22 * u : 1.66 * exp(-(u - 3) / 11) + .5;
        double heat = u < 7 ? 1.05 - u * .07 : .35 + .45 * rnd(s, 200 + (int)flick);
        put(P_FIRE, (rnd(s, 300 + (int)flick) - .5) * 6, -sag + (u < 9 ? u : 9), q * half * (1 - .25 * ease(u / 20)), r * grow * (u > 7 ? .55 + .25 * rnd(s, 100 + (int)flick) : 1), heat, s + (uint32_t)(i + (u > 7 ? flick : 0)));
        if (large ? i % 2 : i < 3) if (u > 2) {      /* it falls out of its own smoke */
            double f = fmod(u * .11 + rnd(s, 60 + i), 1);
            put(P_SMOKE, (rnd(s, 70 + i) - .5) * fat, fat + (large ? 95 : 55) * f, q * half * .7, fat * (.6 + .6 * f) * (f > .7 ? (1 - f) / .3 : 1), .04 + .25 * f, s + 80 + (uint32_t)i);
        }
    }
    for (int i = 0; i < 6; i++) {
        double w = rnd(s, 40 + i) * 6.28, v = 5 + 6 * rnd(s, 50 + i), y = (4 + 6 * rnd(s, 60 + i)) * a - .5 * a * a;
        if (a < 26) put(P_SHARD, cos(w) * v * a, y, sin(w) * v * a + from * half, large ? 5 : 3.2, a, s + 70 + (uint32_t)i);
    }
}
static void plume(uint32_t s, double a, int large) {
    double r = (large ? 21 : 13) * (.6 + .9 * ease(a / 12)) * (a > 34 ? (54 - a) / 20 : 1);
    put(P_SMOKE, a * a * .012, a * .9, (rnd(s, 2) - .5) * (large ? 40 : 8), r, .03 + a * .012, s);
}

/* a destroyed building: it goes on burning, as in the game */
static void ruin(uint32_t s, double a, int size) {
    double tall = (100 + size * 1.5) * (.8 + .5 * rnd(s, 6)), wide = 6 + size * .11, life = 50 + tall * .06;
    if (tall > 460) tall = 460;
    if (wide > 36) wide = 36;
    if (a > 1) for (int i = 0; i < 2; i++) {
        double q = floor(a * 1.5) + i * 50, w = i * 3.1 + rnd(s, 5) * 6;
        put(P_FIRE, cos(w) * size * .2, size * (.14 + .1 * rnd(s, 300 + (int)fmod(q, 997))), sin(w) * size * .2, wide * (.45 + .35 * rnd(s, 100 + (int)fmod(q, 997))), .4 + .45 * rnd(s, 200 + (int)fmod(q, 997)), s + (uint32_t)fmod(q, 997));
    }
    for (int j = 0; j < 12; j++) {               /* the wind takes it, more and more */
        double phase = a / life + j / 12., f = phase - floor(phase), puff;
        if (a - f * life < 0) continue;
        uint32_t h = s + (uint32_t)((int64_t)floor(phase) * 16 + j) * 7;
        puff = wide * (.75 + .5 * rnd(h, 3)) * (.5 + 1.25 * sqrt(f)) * (f > .75 ? (1 - f) / .25 : 1);
        put(P_SMOKE, (rnd(h, 1) - .5) * wide * (1 + f) + tall * .62 * pow(f, 1.7), size * .12 + tall * pow(f, .8), (rnd(h, 2) - .5) * wide * (1 + f) + tall * .28 * pow(f, 1.7), puff, .02 + f * .62, h);
    }
}

static void hit(uint32_t s, double a, int water) {
    for (int i = 0; i < 5; i++) {
        double w = i * 1.26 + rnd(s, i), out = 1 + 3 * rnd(s, 10 + i), v = i ? 2.2 + 2 * rnd(s, 20 + i) : 5, y = v * a - .55 * a * a;
        if (y >= 0) put(water ? P_WATER : P_EARTH, cos(w) * out * a * .3, y, sin(w) * out * a * .3, i ? 2.2 : 3.4, 0, s + (uint32_t)i);
    }
}

/* the model of one of them */
static int model(uint8_t *seg, const Fx *f, double now, int x, int y, int z) {
    double a = now - f->born;
    shape_begin(x, y, z);
    parts = 0;
    air = f->kind == FLAK || f->kind == TRAIL || f->kind == BALLOON || f->kind == PLUME;
    switch (f->kind) {
    case CRASH: crash(f->seed, a, f->until, f->water); break;
    case BOMB: bomb(f->seed, a, f->water); break;
    case FLAK: flak(f->seed, a); break;
    case TRAIL: trail(f->seed, a, f->water); break;
    case HIT: hit(f->seed, a, f->water); break;
    case BALLOON: if (f->until > now) balloon(f->seed, a, f->water); break;
    case PLUME: plume(f->seed, a, f->water); break;
    case RUIN: ruin(f->seed, a, f->water); break;
    }
    qsort(part, (size_t)parts, sizeof part[0], nearer);
    for (int i = 0; i < parts; i++) if (part[i].what == P_SHARD) shard(&part[i]); else blob(&part[i]);
    return shape_write(seg, f->kind == CRASH ? 330 : f->kind == RUIN ? 470 : f->kind == BOMB || f->kind == BALLOON ? 160 : 60);
}

/* ---------------------------------------------------------- the records */
static uint16_t g16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static int32_t g32(const uint8_t *p) { return (int32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }

static int kind_of(const uint8_t *r) {
    int st = g16(r);
    if (st == 7) {                           /* a balloon; the replay knows only the model */
        int md = g16(r + 0x4C);
        return g16(r + 0x48) == 1 || md == 2 || md == 3 || md == 4 || md == 6 || md == 7 || (md >= 9 && md <= 12) ? BALLOON : NONE;
    }
    return st == 0 || st == 4 ? (g16(r + 0x48) == 2 ? CRASH : NONE) : st == 6 ? BOMB : st == 8 ? FLAK : st == 3 ? TRAIL : NONE;
}

static int airship(const uint8_t *r) { return g16(r + 0x68) != 0x24; }

static double clock_of(const Machine *m) { return m->time_us / (round_ticks * 1e6 / 60.876); }

static void keep(const Fx *f) {
    int old = 0;
    for (int i = 0; i < KEPT; i++) {
        if (!extra[i].kind) { extra[i] = *f; return; }
        /* no room: the oldest goes, but a burning wreck only for another one */
        if ((extra[i].kind == CRASH) < (extra[old].kind == CRASH) || ((extra[i].kind == CRASH) == (extra[old].kind == CRASH) && extra[i].born < extra[old].born)) old = i;
    }
    extra[old] = *f;
}

void effects_puff(Machine *m, int32_t x, int32_t y, int32_t z, int thick) {
    double now = clock_of(m);
    keep(&(Fx){TRAIL, 1 + thick, ++serial, now, now, {x, y, z}, 0});
}
void effects_blast(Machine *m, int32_t x, int32_t z) {
    double now = clock_of(m);
    keep(&(Fx){CRASH, 0, ++serial, now, BURNS, {x, 0, z}, 1});
}

/* A destroyed building at this place is drawn: smoke over it. The nearest
 * ones, and only while they are being drawn. */
void effects_ruin(Machine *m, int object, int reach, int far_, int32_t x, int32_t y, int32_t z) {
    double now = clock_of(m); int at = -1, last = KEPT;
    for (int i = KEPT; i < MAX_EXTRA; i++) {
        if (extra[i].kind && fabs(now - ruin_at[i]) > 3) extra[i].kind = NONE;
        if (extra[i].kind && labs((long)extra[i].at[0] - x) < 24 && labs((long)extra[i].at[2] - z) < 24) { extra[i].at[1] = y; ruin_at[i] = now; ruin_far[i] = far_; return; }
        if (!extra[i].kind) at = i;
        if (ruin_far[i] > ruin_far[last]) last = i;
    }
    if (at < 0) { if (far_ * 1.15 > ruin_far[last]) return; at = last; }
    /* just now, by a bomb or an aeroplane: the smoke has yet to rise */
    double born = -1000 - (double)(mix((uint32_t)(x * 31 + z)) & 255);
    for (int i = 0; i < 32 + KEPT; i++) {
        const Fx *f = i < 32 ? &slot[i] : &extra[i - 32];
        if ((f->kind == BOMB || f->kind == CRASH) && now - f->born < 12 && labs((long)f->at[0] - x) < 500 && labs((long)f->at[2] - z) < 500) born = f->born;
    }
    extra[at] = (Fx){RUIN, reach < 30 ? 30 : reach, mix((uint32_t)(x * 31 + z * 7 + object)), born, 1e18, {x, y, z}, 1};
    ruin_at[at] = now; ruin_far[at] = far_;
}

/* the moment that is being drawn */
static double shown(const Machine *m) { double now = clock_of(m); return now - round_at > 4 ? round_at - replay_ago() : now; }

/* once in every round of the flight, not in the instant replay */
void effects_round(Machine *m, const uint8_t *records, int rate) {
    double now = clock_of(m);
    if (now - round_at > 40 || now < round_at) for (int i = 0; i < 32; i++) prev[i] = 0xFFFF;
    round_at = now;
    for (int i = 0; i < KEPT; i++) if (extra[i].kind && (now - extra[i].born > lasts[extra[i].kind] || now < extra[i].born)) extra[i].kind = NONE;
    for (int i = 0; i < 32; i++) {
        const uint8_t *r = records + i * 0x7E;
        int k = kind_of(r), st = g16(r);
        int32_t at[3] = {g32(r + 8) >> 3, g32(r + 12) >> 3, g32(r + 16) >> 3};
        if (prev[i] == 2 && st != 2 && prev_at[i][1] < 60) {   /* a bullet, gone close to the ground */
            Fx f = {HIT, effects_water(m, prev_at[i][0], prev_at[i][2]), ++serial, now, now, {prev_at[i][0], 0, prev_at[i][2]}};
            keep(&f);
        }
        int same = slot[i].kind == k && (k == NONE || k == CRASH || k == BALLOON || (abs(at[0] - slot[i].at[0]) < 40 && abs(at[1] - slot[i].at[1]) < 40 && abs(at[2] - slot[i].at[2]) < 40));
        if (!same) {
            if (slot[i].kind && slot[i].kind != BALLOON) { slot[i].until = slot[i].kind == CRASH ? BURNS : now - slot[i].born; keep(&slot[i]); }
            slot[i] = (Fx){k, k == CRASH || k == BOMB ? effects_water(m, at[0], at[2]) : k == BALLOON ? airship(r) : 0, ++serial, now, 1e9, {0}};
        }
        int fell = slot[i].at[1] - at[1];
        memcpy(slot[i].at, at, sizeof at);
        if (k == BALLOON && slot[i].until > now) {
            double a = now - slot[i].born;
            if (at[1] <= 0) {                /* down: from here on it is a wreck like any other */
                for (int j = slot[i].water ? -1 : 0; j <= (slot[i].water ? 1 : 0); j++)   /* an airship is long */
                    keep(&(Fx){CRASH, effects_water(m, at[0], at[2] + j * 75), ++serial, now - (a > 1 ? 1 + abs(j) : 40), BURNS - 20 * abs(j), {at[0], 0, at[2] + j * 75}, 1});
                slot[i].until = now;
            } else if (a > 2 && ((++puffs[i] & 1) || fell > 20)) keep(&(Fx){PLUME, slot[i].water, ++serial, now, now, {at[0], at[1] + (slot[i].water ? 24 : 14), at[2]}, 1});
        }
        prev[i] = st;
        if (st == 2) {                       /* where it will be at the end of the next round, at most */
            int vy = (int16_t)g16(r + 0x16) / (rate < 1 ? 7 : rate) / 8;
            for (int a = 0; a < 3; a++) prev_at[i][a] = at[a] + (at[1] + vy <= 0 ? (int16_t)g16(r + 0x14 + a * 2) / (rate < 1 ? 7 : rate) / 8 : 0);
            if (at[1] + vy > 0) prev_at[i][1] = 1000;
        }
    }
}

/* the game is about to draw record n at (x, y, z) from the eye. The model, 0
 * = nothing to see, -1 = let the game draw its own */
int effects_model(Machine *m, uint8_t *seg, int n, const uint8_t *r, int x, int y, int z) {
    double now = clock_of(m);
    int k = kind_of(r);
    if (n < 0 || n > 31) return -1;
    if (now - round_at < 4 && slot[n].kind) return model(seg, &slot[n], now, x, y, z);
    if (k == BALLOON && g32(r + 12) >> 3 <= 0) return 0;
    if (k == BALLOON && slot[n].kind == BALLOON) {   /* the replay, and it is still known when it was hit */
        Fx f = slot[n]; double then = shown(m);
        f.until = 1e18;
        return model(seg, &f, then < f.born ? f.born : then, x, y, z);
    }
    if (!k && g16(r) == 7) return -1;
    if (!k) k = g16(r + 0x4C) == 3 || g16(r + 0x4C) == 4 ? CRASH : NONE;
    if (!k) return -1;
    /* the instant replay: count from when it is first seen */
    if (seen[n].kind != k || now - seen_at[n] > 3 || now < seen_at[n]) {
        int32_t at[3] = {g32(r + 8) >> 3, 0, g32(r + 16) >> 3};
        seen[n] = (Fx){k, k == CRASH || k == BOMB ? effects_water(m, at[0], at[2]) : k == BALLOON ? airship(r) : 0, (uint32_t)(at[0] * 31 + at[2]), now, 1e9, {0}};
    }
    seen_at[n] = now;
    return model(seg, &seen[n], now, x, y, z);
}

/* what is left of others: number i of those over the square around (x, z), -1 = no more */
int effects_next(const Machine *m, int i, int32_t x, int32_t z, int32_t *at) {
    int replay = clock_of(m) - round_at > 4;
    double now = shown(m);
    for (; i < MAX_EXTRA; i++) if (extra[i].kind && (!replay || (extra[i].again && extra[i].born <= now) || extra[i].kind == RUIN) && abs(extra[i].at[0] - x) <= 4096 && abs(extra[i].at[2] - z) <= 4096) { memcpy(at, extra[i].at, 12); return i; }
    return -1;
}
int effects_extra(Machine *m, uint8_t *seg, int i, int x, int y, int z) { return model(seg, &extra[i], extra[i].kind == RUIN ? clock_of(m) : shown(m), x, y, z); }

void effects_reset(void) {
    memset(slot, 0, sizeof slot); memset(extra, 0, sizeof extra); memset(seen, 0, sizeof seen);
    for (int i = 0; i < 32; i++) prev[i] = 0xFFFF;
    round_at = -1e9;
}

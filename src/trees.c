/* Knights of the Sky Enhanced - trees with a trunk and a crown. GPL-3.0-or-later.
 *
 * The trees of the PC version (objects 0 and 1 of GROUND3D.RB, three in a
 * row from west to east and from north to south) are two crossed triangles
 * each, in one dark green. The Amiga version has solid ones. These are our
 * own: firs and broad-leaved trees, each with its own height and girth, in
 * shades of green that follow the sun.
 *
 * Every time the game is about to draw such a row it gets a model made for
 * that moment, in a part of the file in memory that is put back as soon as
 * it has been drawn. So the model holds only what is turned towards the eye,
 * from back to front, and what is far away is simpler. A model:
 *   words: radius for the test whether it is in the picture, 0, points, 0
 *   points, 3 words each; edges: their number (word), 2 bytes each
 *   faces: number of edges, the edges, the colour; FF at the end */
#include <math.h>
#include <string.h>
#include "kots.h"
#include "light.h"

int trees = 1;

#define ROOM 2400
#define ROOM_AT 29571           /* objects 59 and up, far inside the file */
static uint8_t under[ROOM], *borrowed;

typedef struct { double x, y, z; } P3;
static int np, ne, nf; static P3 pt[250]; static uint8_t ed[250][2], face[1000];
static double eye[3], sun_x, sun_z;

static int point(double x, double y, double z) {
    for (int i = 0; i < np; i++) if (pt[i].x == x && pt[i].y == y && pt[i].z == z) return i;
    if (np >= 250) return 0;
    pt[np] = (P3){x, y, z};
    return np++;
}
static int edge(int a, int b) {
    if (a > b) { int t = a; a = b; b = t; }
    for (int i = 0; i < ne; i++) if (ed[i][0] == a && ed[i][1] == b) return i;
    if (ne >= 250) return 0;
    ed[ne][0] = (uint8_t)a; ed[ne][1] = (uint8_t)b;
    return ne++;
}

/* one flat face, if it is turned towards the eye; (cx, cz): the middle of the
 * tree; shades of the colour from base on, the darkest first */
static void add(const P3 *p, int n, double cx, double cz, int base, int shades) {
    double ax = p[1].x - p[0].x, ay = p[1].y - p[0].y, az = p[1].z - p[0].z;
    double bx = p[2].x - p[0].x, by = p[2].y - p[0].y, bz = p[2].z - p[0].z;
    double x = ay * bz - az * by, y = az * bx - ax * bz, z = ax * by - ay * bx, l = sqrt(x * x + y * y + z * z);
    if (l < 1e-6) return;
    double mx = 0, mz = 0;
    for (int i = 0; i < n; i++) { mx += p[i].x / n; mz += p[i].z / n; }
    if (x * (mx - cx) + z * (mz - cz) < 0) l = -l;                     /* outwards */
    x /= l; y /= l; z /= l;
    if (x * (eye[0] - p[0].x) + y * (eye[1] - p[0].y) + z * (eye[2] - p[0].z) <= 0) return;
    if (nf + n + 3 > (int)sizeof face) return;
    int s = (int)floor(shades * (.42 + .42 * (x * sun_x + z * sun_z) + .3 * y));
    int k[8];
    for (int i = 0; i < n; i++) k[i] = point(rint(p[i].x), rint(p[i].y), rint(p[i].z));
    face[nf++] = (uint8_t)n;
    for (int i = 0; i < n; i++) face[nf++] = (uint8_t)edge(k[i], k[(i + 1) % n]);
    face[nf++] = (uint8_t)(base + (s < 0 ? 0 : s >= shades ? shades - 1 : s));
}

/* the sides between two rings of n points around (cx, cz); r1 = 0: a point */
static void rings(double cx, double cz, int n, double turn, double r0, double y0, double r1, double y1, int base, int shades) {
    for (int i = 0; i < n; i++) {
        double a = turn + 2 * M_PI * i / n, b = turn + 2 * M_PI * (i + 1) / n;
        P3 p[4] = {{cx + r0 * cos(a), y0, cz + r0 * sin(a)}, {cx + r0 * cos(b), y0, cz + r0 * sin(b)},
                   {cx + r1 * cos(b), y1, cz + r1 * sin(b)}, {cx + r1 * cos(a), y1, cz + r1 * sin(a)}};
        if (r0 == 0) { p[1] = p[2]; p[2] = p[3]; }
        add(p, r1 == 0 || r0 == 0 ? 3 : 4, cx, cz, base, shades);
    }
}

static uint32_t mix(uint32_t h) {
    h *= 0x9E3779B1u; h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u;
    return h ^ h >> 16;
}

static void tree(double cx, double cz, uint32_t h, int detail) {
    double tall = .80 + (h & 31) / 31. * .32, wide = .85 + (h >> 5 & 31) / 31. * .3, turn = (h >> 10 & 63) / 10.;
    int fir = (h >> 16 & 7) < 3;
    if (detail) rings(cx, cz, detail > 1 ? 4 : 3, turn, 8 * wide, 0, 6 * wide, (fir ? 46 : 84) * tall, TREE_COLOUR, 2);
    if (fir) {
        int c = TREE_COLOUR + 2, n = detail > 1 ? 6 : detail ? 5 : 4;
        if (detail) {
            rings(cx, cz, n, turn, 60 * wide, 34 * tall, 0, 178 * tall, c, 5);
            rings(cx, cz, n, turn + .5, 43 * wide, 112 * tall, 0, 256 * tall, c, 5);
        } else rings(cx, cz, n, turn, 56 * wide, 20 * tall, 0, 256 * tall, c, 5);
    } else {
        int c = TREE_COLOUR + 7, n = detail > 1 ? 6 : 5;
        if (detail > 1) {
            rings(cx, cz, n, turn, 34 * wide, 62 * tall, 66 * wide, 112 * tall, c, 5);
            rings(cx, cz, n, turn, 66 * wide, 112 * tall, 54 * wide, 186 * tall, c, 5);
            rings(cx, cz, n, turn, 54 * wide, 186 * tall, 0, 236 * tall, c, 5);
        } else {
            rings(cx, cz, n, turn, detail ? 40 * wide : 26 * wide, (detail ? 62 : 20) * tall, 64 * wide, 132 * tall, c, 5);
            rings(cx, cz, n, turn, 64 * wide, 132 * tall, 0, 236 * tall, c, 5);
        }
    }
}

static void wr(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* seg: the file in memory; (x, y, z): the row, seen from the eye; which: the
 * same number every time for the same row. Returns where the model is */
int tree_model(uint8_t *seg, int object, int x, int y, int z, uint32_t which) {
    double d2 = (double)x * x + (double)y * y + (double)z * z;
    int detail = d2 < 3500. * 3500 ? 2 : d2 < 9000. * 9000 ? 1 : 0;
    eye[0] = -x; eye[1] = -y; eye[2] = -z;
    light_sun(&sun_x, &sun_z);
    np = ne = nf = 0;
    /* the row from back to front; the middle one is always in between */
    int back = (object ? eye[2] : eye[0]) > 0 ? -1 : 1;
    for (int i = 0; i < 3; i++) {
        int at = back * (1 - i);
        uint32_t h = mix(which * 4 + (uint32_t)(at + 1));
        double off = at * 128 + (int)(h >> 20 & 31) - 16, side = (int)(h >> 25 & 63) - 32;
        tree(object ? side : off, object ? off : side, h, detail);
    }
    int size = 8 + np * 6 + 2 + ne * 2 + nf + 1;
    if (size > ROOM || !nf) return 0;
    uint8_t *q = seg + ROOM_AT;
    if (!borrowed) { memcpy(under, q, ROOM); borrowed = q; }
    wr(q, 310); wr(q + 2, 0); wr(q + 4, np); wr(q + 6, 0); q += 8;
    for (int i = 0; i < np; i++, q += 6) { wr(q, (int)pt[i].x); wr(q + 2, (int)pt[i].y); wr(q + 4, (int)pt[i].z); }
    wr(q, ne); q += 2;
    memcpy(q, ed, (size_t)ne * 2); q += ne * 2;
    memcpy(q, face, (size_t)nf); q[nf] = 0xFF;
    return ROOM_AT;
}

void tree_drawn(void) {
    if (borrowed) memcpy(borrowed, under, ROOM);
    borrowed = 0;
}
void tree_forget(void) { borrowed = 0; }   /* another program is in memory */

/* the colours, by day: two browns, five greens of firs, five of leaves */
const uint8_t tree_rgb[TREE_COLOURS][3] = {
    {62, 46, 30}, {92, 70, 46},
    {26, 50, 30}, {31, 59, 34}, {37, 69, 38}, {44, 79, 42}, {52, 90, 47},
    {40, 66, 22}, {48, 78, 25}, {57, 91, 28}, {68, 104, 33}, {80, 117, 39},
};

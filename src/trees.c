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
 * from back to front, and what is far away is simpler. */
#include <math.h>
#include <string.h>
#include "kots.h"
#include "light.h"
#include "shape.h"

int trees = 1;

/* the sides between two rings of n points around (cx, cz); r1 = 0: a point */
static void rings(double cx, double cz, int n, double turn, double r0, double y0, double r1, double y1, int base, int shades) {
    for (int i = 0; i < n; i++) {
        double a = turn + 2 * M_PI * i / n, b = turn + 2 * M_PI * (i + 1) / n;
        P3 p[4] = {{cx + r0 * cos(a), y0, cz + r0 * sin(a)}, {cx + r0 * cos(b), y0, cz + r0 * sin(b)},
                   {cx + r1 * cos(b), y1, cz + r1 * sin(b)}, {cx + r1 * cos(a), y1, cz + r1 * sin(a)}};
        if (r0 == 0) { p[1] = p[2]; p[2] = p[3]; }
        shape_face(p, r1 == 0 || r0 == 0 ? 3 : 4, cx, cz, base, shades);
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

/* seg: the file in memory; (x, y, z): the row, seen from the eye; which: the
 * same number every time for the same row. Returns where the model is */
int tree_model(uint8_t *seg, int object, int x, int y, int z, uint32_t which) {
    double d2 = (double)x * x + (double)y * y + (double)z * z;
    int detail = d2 < 3500. * 3500 ? 2 : d2 < 9000. * 9000 ? 1 : 0;
    shape_begin(x, y, z);
    const double *eye = shape_eye;
    /* the row from back to front; the middle one is always in between */
    int back = (object ? eye[2] : eye[0]) > 0 ? -1 : 1;
    for (int i = 0; i < 3; i++) {
        int at = back * (1 - i);
        uint32_t h = mix(which * 4 + (uint32_t)(at + 1));
        double off = at * 128 + (int)(h >> 20 & 31) - 16, side = (int)(h >> 25 & 63) - 32;
        tree(object ? side : off, object ? off : side, h, detail);
    }
    return shape_write(seg, 310);
}

/* the colours, by day: two browns, five greens of firs, five of leaves */
const uint8_t tree_rgb[TREE_COLOURS][3] = {
    {62, 46, 30}, {92, 70, 46},
    {26, 50, 30}, {31, 59, 34}, {37, 69, 38}, {44, 79, 42}, {52, 90, 47},
    {40, 66, 22}, {48, 78, 25}, {57, 91, 28}, {68, 104, 33}, {80, 117, 39},
};

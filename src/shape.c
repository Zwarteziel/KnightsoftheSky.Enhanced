/* Knights of the Sky Enhanced - models made on the spot. GPL-3.0-or-later.
 *
 * trees.c and effects.c describe a model face by face; what is turned away
 * from the eye is left out. shape_write puts it in the memory of the game, in
 * a part of GROUND3D.RB that is put back when it has been drawn. A model:
 *   words: radius for the test whether it is in the picture, 0, points, 0
 *   points, 3 words each; edges: their number (word), 2 bytes each
 *   faces: number of edges, the edges, the colour; FF at the end */
#include <math.h>
#include <string.h>
#include "light.h"
#include "shape.h"

#define ROOM 3400
#define ROOM_AT 29571           /* objects 59 and up, far inside the file */
static uint8_t under[ROOM], *borrowed;

static int np, ne, nf; static P3 pt[250]; static uint8_t ed[250][2], face[1200];
double shape_eye[3]; static double sun_x, sun_z;
#define eye shape_eye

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
void shape_face(const P3 *p, int n, double cx, double cz, int base, int shades) {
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

/* seen from the eye the model is at (x, y, z); world: x east, y up, z south */
void shape_begin(int x, int y, int z) {
    eye[0] = -x; eye[1] = -y; eye[2] = -z;
    light_sun(&sun_x, &sun_z);
    np = ne = nf = 0;
}

/* a convex body around (cx, cy, cz): a face with any order of the corners;
 * the colour is given. Returns 0 if it cannot be seen */
int shape_flat(const P3 *p, int n, const double *mid, double *normal) {
    double ax = p[1].x - p[0].x, ay = p[1].y - p[0].y, az = p[1].z - p[0].z;
    double bx = p[2].x - p[0].x, by = p[2].y - p[0].y, bz = p[2].z - p[0].z;
    double x = ay * bz - az * by, y = az * bx - ax * bz, z = ax * by - ay * bx, l = sqrt(x * x + y * y + z * z);
    if (l < 1e-6) return 0;
    if (mid && x * (p[0].x - mid[0]) + y * (p[0].y - mid[1]) + z * (p[0].z - mid[2]) < 0) l = -l;
    normal[0] = x / l; normal[1] = y / l; normal[2] = z / l;
    double e = normal[0] * (eye[0] - p[0].x) + normal[1] * (eye[1] - p[0].y) + normal[2] * (eye[2] - p[0].z);
    if (!mid && e < 0) { normal[0] = -normal[0]; normal[1] = -normal[1]; normal[2] = -normal[2]; e = -e; }
    (void)n;
    return e > 0;
}
double shape_sun(const double *n) { return n[0] * sun_x + n[2] * sun_z; }

void shape_put(const P3 *p, int n, int colour) {
    int k[8];
    if (nf + n + 3 > (int)sizeof face || np + n > 250 || ne + n > 250 || n > 8) return;
    for (int i = 0; i < n; i++) k[i] = point(rint(p[i].x), rint(p[i].y), rint(p[i].z));
    face[nf++] = (uint8_t)n;
    for (int i = 0; i < n; i++) face[nf++] = (uint8_t)edge(k[i], k[(i + 1) % n]);
    face[nf++] = (uint8_t)colour;
}

static void wr(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* seg: GROUND3D.RB in memory. Returns where the model is, 0 = nothing */
int shape_write(uint8_t *seg, int radius) {
    int size = 8 + np * 6 + 2 + ne * 2 + nf + 1;
    if (size > ROOM || !nf) return 0;
    uint8_t *q = seg + ROOM_AT;
    if (!borrowed) { memcpy(under, q, ROOM); borrowed = q; }
    wr(q, radius); wr(q + 2, 0); wr(q + 4, np); wr(q + 6, 0); q += 8;
    for (int i = 0; i < np; i++, q += 6) { wr(q, (int)pt[i].x); wr(q + 2, (int)pt[i].y); wr(q + 4, (int)pt[i].z); }
    wr(q, ne); q += 2;
    memcpy(q, ed, (size_t)ne * 2); q += ne * 2;
    memcpy(q, face, (size_t)nf); q[nf] = 0xFF;
    return ROOM_AT;
}

void shape_drawn(void) {
    if (borrowed) memcpy(borrowed, under, ROOM);
    borrowed = 0;
}
void shape_forget(void) { borrowed = 0; }   /* another program is in memory */

/* Knights of the Sky Enhanced - lorries on the roads. GPL-3.0-or-later.
 *
 * On the Amiga lorries drive along the roads; the PC version only has columns
 * that stand still, as targets of a mission. Here lorries drive too, alone or
 * up to six in a row: green ones west of the front, grey ones east of it. The
 * game does not know about them. With traffic_hits=1 your bullets (three) or a
 * bomb destroy one; its wreck stays by the side of the road for the rest of the
 * flight, and the others drive on. It does not count for a mission or a score.
 *
 * The map is 64 x 64 squares of 8192 units, x to the east and z to the south,
 * with the number of a ground tile for each. Tiles 23 to 43 have a road: from
 * the middle of one side to the middle of another, straight or by way of the
 * middle of the square. A column follows the road, picks a turn where there is
 * a choice, and turns round where the road ends (the sea, the trenches, the
 * edge of the map). They all move once a round, as the aeroplanes do; the
 * pictures in between and the instant replay count back from there. */
#include <math.h>
#include <string.h>
#include "kots.h"
#include "shape.h"
#include "traffic.h"
#include "effects.h"

int traffic = 1, traffic_hits = 1;
#define COLUMNS 600
#define NEAR 14000                           /* from the player: further away they are too small to see */
#define NEARBY 160
enum { N, E, S, W };                         /* the sides of a square; the opposite one is ^ 2 */
#define P(a, b) (1 << ((a) * 4 + (b)) | 1 << ((b) * 4 + (a)))
#define ROADS 23
static const uint16_t road[21] = {           /* which sides are joined */
    P(N, S), P(E, W), P(N, W), P(N, E), P(E, S), P(S, W), P(N, S), P(E, W),
    P(N, S) | P(E, W) | P(N, W) | P(N, E) | P(E, S) | P(S, W),
    P(N, S) | P(N, W) | P(S, W), P(N, S) | P(N, E) | P(E, S), P(E, W) | P(N, W) | P(N, E), P(E, W) | P(S, W) | P(E, S),
    P(S, W) | P(N, S), P(N, S) | P(E, S), P(E, W) | P(N, E), P(E, W) | P(N, W),
    P(N, S), P(E, W), P(N, W), P(S, W)};
static const int8_t dx[4] = {0, 1, 0, -1}, dz[4] = {-1, 0, 1, 0};

typedef struct { int16_t sq; uint8_t in, out; } Leg;       /* sq -1 = none */
typedef struct { Leg leg[4]; double s, speed; uint32_t seed; uint8_t n, east; } Column;   /* leg 0 comes next, 1 is where the first lorry is, s along it; 2 and 3 before */
static Column col[COLUMNS]; static int cols, made;
static struct { int16_t c, k; double x, z, ax, az, far_; } nearby[NEARBY]; static int nears;
static double seen_at;                       /* when the last round was */
static double frac[3];
static int rounds, dead_at[COLUMNS][6]; static uint8_t holes[COLUMNS][6];     /* round of its end, 0 = it drives; bullets in it */
#define WRECKS 64
static struct { double x, z, ax, az; int born; uint8_t east; } wreck[WRECKS]; static int wrecks;   /* in nearby[] as k = -1, -2, ... */
static struct { int kind, spent; double at[3], v[3]; } shot[32];

static uint32_t mix(uint32_t h) {
    h *= 0x9E3779B1u; h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u;
    return h ^ h >> 16;
}
static int joined(const uint8_t *map, int sq, int side) {  /* the sides that can be reached from this one, 4 bits */
    int t = map[sq] - ROADS;
    /* lists 37 and 38: a column of the game's own stands on the road here */
    return t < 0 || t > 20 || map[0x1000 + sq] == 37 || map[0x1000 + sq] == 38 ? 0 : road[t] >> (side * 4) & 15;
}
static int middle(const uint8_t *map, int sq) { int t = map[sq]; return t >= 31 && t <= 35; }

static double length(const uint8_t *map, const Leg *l) {
    return l->in == (l->out ^ 2) || middle(map, l->sq) ? 8192 : 5792.6;
}
static void along(const uint8_t *map, const Leg *l, double s, double *x, double *z) {
    double cx = (l->sq & 63) * 8192 + 4096, cz = (l->sq >> 6) * 8192 + 4096;
    double ax = dx[l->in] * 4096, az = dz[l->in] * 4096, bx = dx[l->out] * 4096, bz = dz[l->out] * 4096, t = s / length(map, l);
    if (l->in != (l->out ^ 2) && middle(map, l->sq)) {
        if (t < .5) { bx = 0; bz = 0; t *= 2; } else { ax = 0; az = 0; t = t * 2 - 1; }
    }
    *x = cx + ax + (bx - ax) * t; *z = cz + az + (bz - az) * t;
}

/* the place s along the way of a column, s = 0 where leg 1 begins; 0 = it has not been there */
static int way(const uint8_t *map, const Column *c, double s, double *x, double *z) {
    int l = 1;
    if (s >= length(map, &c->leg[1])) { s -= length(map, &c->leg[1]); l = 0; }
    while (s < 0) {
        if (++l > 3 || c->leg[l].sq < 0) return 0;
        s += length(map, &c->leg[l]);
    }
    along(map, &c->leg[l], s, x, z);
    return 1;
}

/* where the road goes on after leg l */
static Leg onward(const uint8_t *map, const Leg *l, uint32_t h) {
    int x = (l->sq & 63) + dx[l->out], z = (l->sq >> 6) + dz[l->out], to = 0, in = l->out ^ 2, sq = z * 64 + x;
    if (x >= 0 && x < 64 && z >= 0 && z < 64) to = joined(map, sq, in);
    if (!to) { sq = l->sq; in = l->out; to = joined(map, sq, in); }        /* the road ends: back again */
    if (!to) to = 1 << l->in;
    int n = 0, out = l->in;
    for (int i = 0; i < 4; i++) if (to >> i & 1) n++;
    n = (int)(h % (unsigned)n);
    for (int i = 0; i < 4; i++) if (to >> i & 1 && n-- == 0) out = i;
    return (Leg){(int16_t)sq, (uint8_t)in, (uint8_t)out};
}

static void make(const uint8_t *map) {
    int west[64], east[64], last = -1;       /* the squares next to the trenches (tiles 10 to 17) in each row */
    for (int z = 0; z < 64; z++) {
        west[z] = 64; east[z] = -1;
        for (int x = 0; x < 64; x++) if (map[z * 64 + x] >= 10 && map[z * 64 + x] <= 17) { if (x < west[z]) west[z] = x; east[z] = x; }
        if (east[z] >= 0 && last < 0) for (int i = 0; i < z; i++) { west[i] = west[z]; east[i] = east[z]; }
        if (east[z] < 0 && last >= 0) { west[z] = west[last]; east[z] = east[last]; }
        if (east[z] >= 0) last = z;
    }
    cols = 0;
    if (last < 0) return;
    for (int sq = 0; sq < 4096 && cols < COLUMNS; sq++) {
        uint32_t h = mix((uint32_t)sq * 7 + 3);
        int in = (int)(h >> 8 & 3), to = 0, x = sq & 63, z = sq >> 6;
        if (h % 4 || (x >= west[z] && x <= east[z])) continue;
        for (int i = 0; i < 4 && !to; i++) { in = (in + 1) & 3; to = joined(map, sq, in); }
        if (!to) continue;
        Column *c = &col[cols++];
        memset(c, 0, sizeof *c);
        int out = (int)(h >> 10 & 3);
        while (!(to >> out & 1)) out = (out + 1) & 3;
        c->leg[1] = (Leg){(int16_t)sq, (uint8_t)in, (uint8_t)out};
        c->leg[2].sq = c->leg[3].sq = -1;
        c->seed = h; c->east = x > east[z];
        c->n = (uint8_t)((h >> 12) % 5 < 2 ? 1 : 2 + (h >> 16) % 5);
        c->speed = 3.4 + (h >> 20 & 255) / 255. * 1.2;     /* about 25 miles an hour; an aeroplane does 17 */
        c->s = 700 + (h >> 4 & 0xFFF) / 4095. * (length(map, &c->leg[1]) - 700);
        c->leg[0] = onward(map, &c->leg[1], mix(h));
    }
}

void traffic_reset(void) {
    cols = made = nears = wrecks = rounds = 0; seen_at = -1e9;
    memset(dead_at, 0, sizeof dead_at); memset(holes, 0, sizeof holes); memset(shot, 0, sizeof shot);
}

/* how long ago, in rounds, is what is drawn now? */
static double ago(const Machine *m) {
    return m->time_us - seen_at > 400e3 ? replay_ago() : 1 - smooth_part();
}

/* the k-th lorry: on the right of the road, and round the corners */
static int place_of(const uint8_t *map, const Column *c, int k, double back, double *x, double *z, double *ax, double *az) {
    double s = c->s - c->speed * back - k * 86 - (mix(c->seed + (uint32_t)k) & 15), px[3], pz[3];
    for (int i = 0; i < 3; i++) if (!way(map, c, s + (i - 1) * 24, &px[i], &pz[i])) return 0;
    double a = px[2] - px[0], b = pz[2] - pz[0], l = sqrt(a * a + b * b);
    if (l < 1) return 0;                     /* just turning round */
    a /= l; b /= l;
    *x = (px[0] + 2 * px[1] + px[2]) / 4 - b * 8.5; *z = (pz[0] + 2 * pz[1] + pz[2]) / 4 + a * 8.5;
    *ax = a; *az = b;
    return 1;
}

static void near_by(int c, int k, double dx_, double dz_) {
    double d = dx_ * dx_ + dz_ * dz_;
    int j = nears++;                         /* the furthest first */
    for (; j > 0 && nearby[j - 1].far_ < d; j--) nearby[j] = nearby[j - 1];
    nearby[j].c = (int16_t)c; nearby[j].k = (int16_t)k; nearby[j].far_ = d;
}

/* once in every round of the flight; (px, pz): the player */
void traffic_round(Machine *m, const uint8_t *map, double px, double pz) {
    if (!traffic || !map) return;
    if (!made) { make(map); made = 1; }
    seen_at = m->time_us; rounds++;
    nears = 0;
    for (int i = 0; i < cols; i++) {
        Column *c = &col[i];
        c->s += c->speed;
        double l = length(map, &c->leg[1]), x, z, ax, az;
        if (c->s >= l) {
            c->s -= l;
            memmove(c->leg + 1, c->leg, 3 * sizeof c->leg[0]);
            c->seed = mix(c->seed + 1);
            c->leg[0] = onward(map, &c->leg[1], c->seed >> 7);
        }
        along(map, &c->leg[1], c->s, &x, &z);
        if (fabs(x - px) > NEAR || fabs(z - pz) > NEAR) continue;
        for (int k = 0; k < c->n && nears < NEARBY; k++) {
            if (dead_at[i][k] && rounds - dead_at[i][k] > 80) continue;       /* the replay goes back 64 rounds */
            if (place_of(map, c, k, 0, &x, &z, &ax, &az)) near_by(i, k, x - px, z - pz);
        }
    }
    for (int i = 0; i < wrecks && nears < NEARBY; i++)
        if (fabs(wreck[i].x - px) <= NEAR && fabs(wreck[i].z - pz) <= NEAR) near_by(0, -1 - i, wreck[i].x - px, wreck[i].z - pz);
}

/* ------------------------------------------------------------ to hit one */
static void destroy(Machine *m, int c, int k, double x, double z, double ax, double az) {
    double turn = (mix(col[c].seed + (uint32_t)k * 77) & 255) / 255. - .5;
    if (wrecks == WRECKS) { memmove(wreck, wreck + 1, sizeof wreck - sizeof wreck[0]); wrecks--; }
    wreck[wrecks].x = x - az * 13; wreck[wrecks].z = z + ax * 13;             /* off the road, for the others */
    wreck[wrecks].ax = ax * cos(turn) - az * sin(turn); wreck[wrecks].az = ax * sin(turn) + az * cos(turn);
    wreck[wrecks].born = rounds; wreck[wrecks].east = col[c].east;
    effects_blast(m, (int32_t)wreck[wrecks].x, (int32_t)wreck[wrecks].z);
    wrecks++;
    dead_at[c][k] = rounds;
}

static void destroyed(Machine *m, int n, int east) {
    char s[40];
    if (n == 1) snprintf(s, sizeof s, "%s Truck", east ? "German" : "Allied"); else snprintf(s, sizeof s, "%d %s Trucks", n, east ? "German" : "Allied");
    damage_say(m, s, "Destroyed!");
}

/* the nearest that the way from p to q comes to a lorry at (x, z), below its roof */
static double passes(const double *p, const double *q, double x, double z) {
    double best = 1e9;
    for (int i = 0; i <= 16; i++) {
        double t = i / 16., y = p[1] + (q[1] - p[1]) * t, a = p[0] + (q[0] - p[0]) * t - x, b = p[2] + (q[2] - p[2]) * t - z;
        if (y < 30 && y > -4 && a * a + b * b < best) best = a * a + b * b;
    }
    return sqrt(best);
}

/* after traffic_round: records of the game, the number of the player, its rounds in a second */
void traffic_shots(Machine *m, const uint8_t *records, int me, int rate) {
    if (!traffic || !traffic_hits || !made) return;
    const uint8_t *map = world_map(m);
    if (!map) return;
    if (rate < 1) rate = 7;
    for (int i = 0; i < 32; i++) {
        const uint8_t *r = records + i * 0x7E;
        int kind = (int16_t)(r[0] | r[1] << 8), was = shot[i].kind, mine = (int16_t)(r[0x48] | r[0x49] << 8) == me;
        double p[3], from[3], to[3], reach;
        int blown = 0, east = 0;
        for (int a = 0; a < 3; a++) p[a] = (int32_t)(r[8 + a * 4] | r[9 + a * 4] << 8 | r[10 + a * 4] << 16 | (uint32_t)r[11 + a * 4] << 24) / 8.;
        if (kind == 6 && was != 6) { reach = 100; memcpy(from, p, sizeof p); memcpy(to, p, sizeof p); from[1] = to[1] = 0; }
        else if (was == 2 && !shot[i].spent) {                               /* a bullet of the player, that flies or has just gone into the ground */
            reach = 32; memcpy(from, shot[i].at, sizeof p);
            for (int a = 0; a < 3; a++) to[a] = kind == 2 ? p[a] : from[a] + shot[i].v[a];
        } else reach = 0;
        if (reach) for (int n = 0; n < nears; n++) {
            int c = nearby[n].c, k = nearby[n].k;
            double x, z, ax, az;
            if (k < 0 || dead_at[c][k] || !place_of(map, &col[c], k, 0, &x, &z, &ax, &az) || passes(from, to, x, z) > reach) continue;
            if (reach > 50) { destroy(m, c, k, x, z, ax, az); blown++; east = col[c].east; continue; }
            shot[i].spent = 1;
            if (++holes[c][k] >= 3) { destroy(m, c, k, x, z, ax, az); destroyed(m, 1, col[c].east); }
            else damage_say(m, col[c].east ? "You Hit a" : "You Hit an", col[c].east ? "German Truck" : "Allied Truck");
            break;
        }
        if (blown) destroyed(m, blown, east);
        if (kind != 2 || !mine) { shot[i].kind = kind == 2 ? 0 : kind; shot[i].spent = 0; continue; }
        if (was != 2) shot[i].spent = 0;
        shot[i].kind = 2; memcpy(shot[i].at, p, sizeof p);
        for (int a = 0; a < 3; a++) shot[i].v[a] = (int16_t)(r[0x14 + a * 2] | r[0x15 + a * 2] << 8) / (double)rate / 8;
    }
}

/* number i or later over the square around (x, z), -1 = no more */
int traffic_next(Machine *m, const uint8_t *map, int i, int32_t x, int32_t z, int32_t *at) {
    if (!traffic || !map || !made) return -1;
    double back = ago(m);
    for (; i < nears; i++) {
        double a, b, ax, az;
        int k = nearby[i].k, c = nearby[i].c;
        if (k < 0) {
            if (rounds - back < wreck[-1 - k].born) continue;
            a = wreck[-1 - k].x; b = wreck[-1 - k].z; ax = wreck[-1 - k].ax; az = wreck[-1 - k].az;
        } else if ((dead_at[c][k] && rounds - back >= dead_at[c][k]) || !place_of(map, &col[c], k, back, &a, &b, &ax, &az)) continue;
        if (a < x - 4096 || a >= x + 4096 || b < z - 4096 || b >= z + 4096) continue;
        nearby[i].x = a; nearby[i].z = b; nearby[i].ax = ax; nearby[i].az = az;
        at[0] = (int32_t)floor(a); at[1] = 0; at[2] = (int32_t)floor(b);
        frac[0] = a - at[0]; frac[1] = 0; frac[2] = b - at[2];
        return i;
    }
    return -1;
}
/* what was lost when the place was rounded */
const double *traffic_frac(void) { return frac; }

/* ------------------------------------------------------------ the lorry
 * colours of the game's own palette for the green ones, of the smoke in
 * effects.c for the grey ones; from dark to light */
static const uint8_t green[3][3] = {{160, 159, 164}, {29, 28, 27}, {FX_COLOUR + 7, FX_COLOUR + 7, FX_COLOUR + 7}};       /* body, canvas, windscreen */
static const uint8_t grey[3][3] = {{FX_COLOUR + 8, FX_COLOUR + 9, FX_COLOUR + 10}, {FX_COLOUR + 9, FX_COLOUR + 10, FX_COLOUR + 11}, {FX_COLOUR + 7, FX_COLOUR + 7, FX_COLOUR + 7}};
static const uint8_t black[3][3] = {{FX_COLOUR + 6, FX_COLOUR + 6, FX_COLOUR + 7}, {FX_COLOUR + 6, FX_COLOUR + 7, FX_COLOUR + 8}, {FX_COLOUR + 6, FX_COLOUR + 6, FX_COLOUR + 6}};   /* burnt out */
#define TYRE (FX_COLOUR + 6)
static double ax, az;                        /* where its bonnet points */
static const uint8_t (*paint)[3];
static P3 at_(double x, double y, double z) { return (P3){x * ax - z * az, y, x * az + z * ax}; }

static void side(P3 *p, int n, const P3 *mid, const uint8_t *c) {
    double o[3] = {mid->x, mid->y, mid->z}, v[3];
    if (!shape_flat(p, n, o, v)) return;
    double s = .5 + .3 * shape_sun(v) + .35 * v[1];
    shape_put(p, n, c[s < .42 ? 0 : s < .72 ? 1 : 2]);
}
/* from x0 to x1, y0 to y1, z to either side; at the top it is narrower */
static void box(double x0, double x1, double y0, double y1, double z, double top, const uint8_t *c, const uint8_t *front, const uint8_t *back) {
    P3 v[8], mid = at_((x0 + x1) / 2, (y0 + y1) / 2, 0);
    for (int i = 0; i < 8; i++) v[i] = at_(i & 1 ? x1 : x0, i & 2 ? y1 : y0, (i & 4 ? 1 : -1) * (i & 2 ? top : z));
    static const uint8_t f[5][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}, {2, 3, 7, 6}};
    for (int i = 0; i < 5; i++) { P3 p[4]; for (int j = 0; j < 4; j++) p[j] = v[f[i][j]]; side(p, 4, &mid, i == 3 && front ? front : i == 2 && back ? back : c); }
}
static void wheel(double x, double z) {
    P3 p[6], mid = at_(x, 4, 0);
    for (int i = 0; i < 6; i++) p[i] = at_(x + 4.4 * cos(i * M_PI / 3), 4 + 4 * sin(i * M_PI / 3), z);
    static const uint8_t c[3] = {TYRE, TYRE, TYRE};
    side(p, 6, &mid, c);
}

int traffic_model(uint8_t *seg, int i, int x, int y, int z) {
    if (i < 0 || i >= nears) return 0;
    int burnt = nearby[i].k < 0;
    double far_ = sqrt((double)x * x + (double)y * y + (double)z * z);
    ax = nearby[i].ax; az = nearby[i].az;
    paint = burnt ? black : col[nearby[i].c].east ? grey : green;
    shape_begin(x, y, z);
    /* the parts stand in a row: those on the far side of the eye first */
    double e = shape_eye[0] * ax + shape_eye[2] * az;
    for (int n = 0; n < 3; n++) {
        int part = e > 0 ? n : 2 - n;
        if (part == 0) {                     /* the load, under canvas, open at the back */
            if (burnt) box(-26, 0, 1, 7, 7, 6, paint[0], 0, 0);
            else if (far_ < 5000) {
                box(-26, 0, 5, 10, 7, 7, paint[0], 0, 0);
                box(-26, 0, 10, 17, 7, 6.5, paint[1], 0, paint[2]);
                box(-26, 0, 17, 22, 6.5, 3, paint[1], 0, 0);
            } else box(-26, 0, 4, 21, 7, 4.5, paint[1], 0, 0);
        } else if (part == 1) {              /* the cab, lower than the load */
            box(2, 12, burnt ? 1 : 4, 11, 6.5, burnt ? 5 : 6.5, paint[0], 0, 0);
            if (burnt) continue;
            box(2, far_ < 5000 ? 11 : 12, 11, 17, 6, 5.5, paint[0], paint[2], 0);
        } else if (far_ < 9000) box(12, 25, burnt ? 1 : 4, burnt ? 8 : 11, 4.5, 4, paint[0], 0, 0);
    }
    if (far_ < 3500 && !burnt) for (int s = -1; s <= 1; s += 2) { wheel(-17, s * 7.6); wheel(18, s * 7.6); }
    return shape_write(seg, 34);
}

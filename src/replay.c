/* Knights of the Sky Enhanced - the instant replay. GPL-3.0-or-later.
 *
 * The replay (after a victory, or R) has a loop of its own without any wait:
 * it showed 2.6 seconds of flight in 0.7. Its rounds now last as long as they
 * did in flight, with a picture on every tick.
 *
 * The flight is kept in 64 blocks of 32 records of 24 bytes: +00 state, +02
 * +04 +06 angles, +08 x (32 bit), +0C y (16), +0E z (32), the positions in
 * whole units (an eighth of what the flight model has).
 *   E8F0  start of a round             EBBE  the block has been put in the records
 *   ED18  the camera has been placed: 961A, 969E, 976C and the angles
 *         [bp-2], [bp-3E] and the distance [bp-38], which sets the lens
 *   ED99  the picture is on the screen
 *   90AD  (for every object) its place in camera space is known
 * Ways to look ([bp+0A]): 0 from where the aeroplane was 10 rounds ago (the
 * one after a victory), 1 from where it will be, 2 from the ground, 3 from
 * behind it towards the other.
 *
 * The camera always looks straight at an aeroplane, through a lens that makes
 * it as large at any distance. So all rounding shows: a unit is up to four
 * pixels, and the angles come from a table with steps of a third of a degree.
 * Here the path is a smooth curve (a cubic B-spline) through the rounded
 * places, the camera is worked out without rounding, and what is lost when
 * both are handed to the game is made up for: per object at 90AD, and for the
 * camera in hires.c (replay_view). The rounds themselves stay as they were. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "kots.h"
#include "quat.h"

#define NOBJ 32
#define OBJ 0x7E
#define RREC 24
#define RBLK (NOBJ * RREC)
#define TURN (3.14159265358979 / 32768)

enum { LOADED, AIM, PLACE };                 /* + REPLAY_HOOK */
static uint16_t v_ring, r_back, obj;         /* where the program keeps the blocks' segment; from ED99 back to E8F0; the records */
static uint16_t v_x, v_y, v_z, v_place;
static int rstep; static double rt0;         /* the picture of this round, 0 = the game's own; when the round began */
static int newest, bob, bob_was;             /* the last block written; an angle that goes on with every picture */
static double ago[10];                       /* mode 3: the camera's heading in the last pictures */
static double frac[NOBJ][3]; static int32_t whole[NOBJ][3];
static View view; static int viewing;

static uint16_t g16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void p16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static int32_t g32(const uint8_t *p) { return (int32_t)(g16(p) | (uint32_t)g16(p + 2) << 16); }
static void p32(uint8_t *p, int32_t v) { p16(p, v & 0xFFFF); p16(p + 2, (int)((uint32_t)v >> 16)); }
static int has(const uint8_t *p, const char *s, int n) {   /* '?' = anything */
    for (int i = 0; i < n; i++) if (s[i] != '?' && p[i] != (uint8_t)s[i]) return 0;
    return 1;
}

const View *replay_view(void) { return viewing ? &view : NULL; }

void replay_look(Machine *m, uint32_t base, uint16_t records) {
    uint32_t *hook = m->cpu.hook_lin, a = 0, b = 0, loaded = 0, aim = 0, eye = 0, place = 0;
    const uint8_t *c = m->mem + base;
    obj = records; rstep = 0; rt0 = 0; viewing = 0;
    memset(hook + REPLAY_HOOK, 0, REPLAY_HOOKS * sizeof *hook);
    if (!base) return;
    for (uint32_t i = 0xE000; i < 0xF800 && !b; i++) {
        if (!a) { if (has(c + i, "\xA1??\x89\x46\xEA\xC7\x46\xE8\0\0\x89\x46\xD0\xC7\x46\xCE\0\0\xB8\0\x03\xF7\x6E\xBC", 25)) a = i; }
        else if (has(c + i, "\x26\x8B\x47\x08\x26\x8B\x57\x0A\xA3??\x89\x16??\x26\x8B\x47\x0C\x99\xA3??\x89\x16??\x26\x8B\x47\x0E\x26\x8B\x57\x10\xA3", 36)) eye = eye ? eye : i;
        else if (has(c + i, "\x83\x7E\x0A\x03\x74\x03\xE9", 7)) loaded = i;
        else if (has(c + i, "\x8D\x46\xEC\x50\xFF\x76\xFE\xFF\x76\xC2\x2B\xC0\x50\x9A", 14)) aim = i;
        else if (has(c + i, "\x9A????\xFF\x46\xBA\x8B\x46\xBC\x40\x25\x3F\0", 15)) b = i + 5;
    }
    if (!b) return;
    v_ring = g16(c + a + 1); r_back = (uint16_t)(b - a);
    hook[SMOOTH_HOOKS - 2] = base + a;
    hook[SMOOTH_HOOKS - 1] = base + b;
    for (uint32_t i = 0x8800; i < 0x9800 && !place; i++)
        if (has(c + i, "\x8D\x06??\x50\x8D\x06??\x50\x8D\x06??\x50\x9A????\x83\xC4\x06", 23)) place = i;
    if (!eye || !loaded || !aim || !place) return;
    v_x = g16(c + eye + 9); v_y = g16(c + eye + 21); v_z = g16(c + eye + 36);
    if (g16(c + eye + 13) != v_x + 2 || g16(c + eye + 25) != v_y + 2 || g16(c + eye + 40) != v_z + 2) return;   /* 32 bits each */
    v_place = g16(c + place + 2); view.mat = g16(c + place + 7);
    hook[REPLAY_HOOK + LOADED] = base + loaded;
    hook[REPLAY_HOOK + AIM] = base + aim;
    hook[REPLAY_HOOK + PLACE] = base + place + 20;
    if (m->cpu.hook_n < REPLAY_HOOK + REPLAY_HOOKS) m->cpu.hook_n = REPLAY_HOOK + REPLAY_HOOKS;
}

/* ------------------------------------------------------------ the path */
static const uint8_t *record(const uint8_t *ring, int at, int i) { return ring + (at & 63) * RBLK + i * RREC; }
static void place_of(const uint8_t *r, double *p) { p[0] = g32(r + 8); p[1] = (int16_t)g16(r + 12); p[2] = g32(r + 14); }

/* is this the same thing moving on from block at - 1 to block at? */
static int goes_on(const uint8_t *ring, int at, int i) {
    if (((at - 1 - newest) & 63) == 0) return 0;     /* the oldest block */
    const uint8_t *a = record(ring, at - 1, i), *b = record(ring, at, i);
    double p[3], q[3];
    if (g16(a) != g16(b) || g16(b) == 0xFFFF) return 0;
    place_of(a, p); place_of(b, q);
    for (int k = 0; k < 3; k++) if (fabs(q[k] - p[k]) > 500) return 0;
    return 1;
}

static void weights(double t, double *w) {
    double s = 1 - t;
    w[0] = s * s * s / 6; w[1] = (3 * t * t * t - 6 * t * t + 4) / 6; w[2] = (3 * s * s * s - 6 * s * s + 4) / 6; w[3] = t * t * t / 6;
}

/* what lies in block at was rounded to whole units: the weighted mean with up
 * to two blocks on either side is much nearer to where it really was */
static void place_near(const uint8_t *ring, int at, int i, double *p) {
    int reach = 0;
    while (reach < 2 && goes_on(ring, at - reach, i) && goes_on(ring, at + reach + 1, i)) reach++;
    static const double w[3][3] = {{1}, {0.5, 0.25}, {0.375, 0.25, 0.0625}};
    double q[3];
    p[0] = p[1] = p[2] = 0;
    for (int k = -reach; k <= reach; k++) {
        place_of(record(ring, at + k, i), q);
        for (int j = 0; j < 3; j++) p[j] += q[j] * w[reach][abs(k)];
    }
}

/* the place a part t of the way from block at - 1 to at; 0 = it was not there */
static int path(const uint8_t *ring, int at, int i, double t, double *p) {
    double v[4][3], w[4];
    place_of(record(ring, at, i), p);
    if (!goes_on(ring, at, i)) return 0;
    int before = goes_on(ring, at - 1, i), after = goes_on(ring, at + 1, i);
    weights(t, w);
    for (int k = 0; k < 4; k++) place_near(ring, at - 2 + k, i, v[k]);
    for (int k = 0; k < 3; k++) {
        if (!before) v[0][k] = 2 * v[1][k] - v[2][k];
        if (!after) v[3][k] = 2 * v[2][k] - v[1][k];
        p[k] = v[0][k] * w[0] + v[1][k] * w[1] + v[2][k] * w[2] + v[3][k] * w[3];
    }
    return 1;
}

/* its attitude: the game's own matrix of the three angles (85AD), without its table */
static Quat attitude(const uint8_t *r) {
    double h = (int16_t)g16(r + 2) * TURN, p = (int16_t)g16(r + 4) * TURN, b = (int16_t)g16(r + 6) * TURN;
    double s1 = sin(h), c1 = cos(h), s3 = sin(p), c3 = cos(p), s2 = sin(b), c2 = cos(b);
    double a[9] = {c2 * c1 - s2 * s3 * s1, c2 * s3 * s1 + s2 * c1, -c3 * s1, -s2 * c3, c2 * c3, s3, s2 * s3 * c1 + c2 * s1, s2 * s1 - c2 * s3 * c1, c3 * c1};
    return quat_of(a);
}
static double like(Quat *q, Quat p) {        /* of q and -q, the same attitude, the one near p */
    double d = q->w * p.w + q->x * p.x + q->y * p.y + q->z * p.z;
    if (d < 0) { q->w = -q->w; q->x = -q->x; q->y = -q->y; q->z = -q->z; d = -d; }
    return d;
}
static void turned(const uint8_t *ring, int at, int i, double t, double *o) {
    Quat q[4], n = {0};
    double w[4];
    for (int k = 0; k < 4; k++) q[k] = attitude(record(ring, at - 2 + k, i));
    weights(t, w);
    if (like(&q[2], q[1]) < 0.7) { quat_matrix(q[t < 0.5 ? 1 : 2], o); return; }   /* more than a quarter turn in a round */
    if (!goes_on(ring, at - 1, i) || like(&q[0], q[1]) < 0.7) q[0] = (Quat){2 * q[1].w - q[2].w, 2 * q[1].x - q[2].x, 2 * q[1].y - q[2].y, 2 * q[1].z - q[2].z};
    if (!goes_on(ring, at + 1, i) || like(&q[3], q[2]) < 0.7) q[3] = (Quat){2 * q[2].w - q[1].w, 2 * q[2].x - q[1].x, 2 * q[2].y - q[1].y, 2 * q[2].z - q[1].z};
    for (int k = 0; k < 4; k++) { n.w += q[k].w * w[k]; n.x += q[k].x * w[k]; n.y += q[k].y * w[k]; n.z += q[k].z * w[k]; }
    quat_matrix(n, o);
}

/* ---------------------------------------------------------- the rounds */
static int pictures(void) { return round_ticks < 3 ? 3 : round_ticks > 10 ? 10 : round_ticks; }
#define LOC(o) (fr + (uint16_t)(bp + (o)))
#define FRAME uint8_t *fr = m->mem + ((uint32_t)c->s[SS] << 4); uint16_t bp = CPU_W(c, BP); \
    int at = g16(LOC(-0x44)) & 63, count = g16(LOC(-0x46)), mode = (int16_t)g16(LOC(10)), who = g16(LOC(6)), other = g16(LOC(8))

void replay_round(Machine *m, int shown, uint8_t *ds) {
    CPU *c = &m->cpu;
    FRAME;
    int n = pictures();
    (void)ds; (void)who; (void)other;
    if (!shown) {
        if (count == 0) rstep = 0;
        if (rstep) return;                   /* sent back here when a picture was shown */
        double now = m->time_us, due = rt0 + n * TICK;
        if (count && sleep_until(m, due)) return;
        rt0 = count && now - due < TICK / 2 ? due : now;
        if (!count) { newest = mode == 0 ? at - 11 : at - 1; bob_was = g16(LOC(-0x40)); }
        else bob_was = bob;
        bob = g16(LOC(-0x40));
        if (count && smooth_on) rstep = 1;
    } else {
        viewing = 0;
        if (!rstep) return;
        if (rstep < n && sleep_until(m, rt0 + rstep * TICK)) return;
        if (rstep == n) { rstep = 0; return; }
        rstep++;
        c->ip = (uint16_t)(c->ip - r_back);  /* draw again */
        p16(LOC(-0x40), bob);
    }
}

static void loaded(uint8_t *ds, const uint8_t *ring, int at, double t, int last) {
    for (int i = 0; i < NOBJ; i++) {
        uint8_t *to = ds + (uint16_t)(obj + i * OBJ);
        int st = g16(record(ring, at, i));
        double p[3], o[9];
        int moves = path(ring, at, i, t, p);
        /* new smoke: not before the aeroplane has come there */
        if (!moves && st == 3 && !last) p16(to, 0xFFFF);
        for (int k = 0; k < 3; k++) { whole[i][k] = (int32_t)lrint(p[k]); frac[i][k] = p[k] - whole[i][k]; }
        if (!moves) continue;
        for (int k = 0; k < 3; k++) p32(to + 8 + k * 4, whole[i][k] * 8);
        turned(ring, at, i, t, o);
        for (int k = 0; k < 9; k++) {
            int v = (int)lrint(o[k] * 32767);
            p16(to + 0x1C + k * 2, v);
            p16(to + 0x2E + (k % 3 * 3 + k / 3) * 2, v);
        }
    }
}

static void aim(uint8_t *ds, uint8_t *fr, uint16_t bp, const uint8_t *ring, int at, int count, int mode, int who, int other, double t) {
    int n = pictures(), look = mode == 3 ? other : who;
    double p[3], q[3], d[3], yaw;
    path(ring, at, look, t, q);
    if (mode == 0 || mode == 1) path(ring, mode ? at + 10 : at - 10, who, t, p);
    else if (mode == 3) {
        /* 200 behind the one, seen from the other, and swaying: from the heading of a round ago follows this one */
        double w[3], b = (bob_was + (int16_t)(bob - bob_was) * t) * TURN;
        path(ring, at, who, t, w);
        if (!count) ago[0] = (int16_t)g16(LOC(-2)) * TURN;
        for (int k = count || who == other ? 1 : 40; k; k--)   /* the game starts with any heading */ {
            yaw = count ? ago[n - 1] : ago[0];
            p[0] = w[0] + 200 * sin(yaw) + 40 * cos(b); p[1] = w[1] + 40 * sin(b); p[2] = w[2] + 200 * cos(yaw);
            yaw = p[0] != q[0] || p[2] != q[2] ? atan2(p[0] - q[0], p[2] - q[2]) : yaw;
            if (!count) for (int i = 0; i < 10; i++) ago[i] = yaw;
        }
        if (count) { memmove(ago + 1, ago, 9 * sizeof *ago); ago[0] = yaw; }
    } else { p[0] = g32(ds + v_x); p[1] = g32(ds + v_y); p[2] = g32(ds + v_z); }
    if (p[1] < 8) p[1] = 8;
    for (int k = 0; k < 3; k++) d[k] = p[k] - q[k];
    if (d[0] == 0 && d[2] == 0) return;
    yaw = atan2(d[0], d[2]);
    double far_ = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), pitch = atan2(-d[1], far_);   /* not the level distance: so does the game */
    if (mode == 3) far_ *= 0.75;
    far_ = far_ < 128 ? 128 : far_ > 4096 ? 4096 : far_;
    double s1 = sin(yaw), c1 = cos(yaw), s3 = sin(pitch), c3 = cos(pitch);
    view.x = p[0]; view.y = p[1]; view.z = p[2]; view.f = 128 / far_;
    double r[9] = {c1, s1 * s3, s1 * c3, 0, c3, -s3, -s1, c1 * s3, c1 * c3};
    memcpy(view.r, r, sizeof r);
    viewing = 1;
    p32(ds + v_x, (int32_t)lrint(p[0])); p32(ds + v_y, (int32_t)lrint(p[1])); p32(ds + v_z, (int32_t)lrint(p[2]));
    p16(LOC(-2), (int)lrint(yaw / TURN)); p16(LOC(-0x3E), (int)lrint(pitch / TURN)); p16(LOC(-0x38), (int)lrint(far_));
}

/* which of the records is drawn here, or its shadow? */
static void place(uint8_t *ds, const uint8_t *fr, uint16_t bp) {
    int from = (uint16_t)(g16(LOC(14)) - obj - 0x1C), i = from / OBJ, shadow = 0;
    if (from % OBJ || i >= NOBJ) {
        int dx = (int16_t)g16(LOC(8)), dz = (int16_t)g16(LOC(12));
        shadow = 1;
        for (i = 0; i < NOBJ; i++)
            if (g16(ds + (uint16_t)(obj + i * OBJ)) != 0xFFFF && whole[i][0] - g32(ds + v_x) == dx && whole[i][2] - g32(ds + v_z) == dz) break;
        if (i == NOBJ) return;
    }
    for (int k = 0; k < 3; k++) {
        double v = 0;
        for (int j = 0; j < 3; j++) if (j != 1 || !shadow) v += frac[i][j] * (int16_t)g16(ds + (uint16_t)(view.mat + (j * 3 + k) * 2));
        p32(ds + (uint16_t)(v_place + k * 4), g32(ds + (uint16_t)(v_place + k * 4)) + (int32_t)lrint(v));
    }
}

void replay_hook(Machine *m, int k) {
    CPU *c = &m->cpu;
    uint32_t dl = (uint32_t)c->s[DS] << 4;
    uint8_t *ds = m->mem + dl;
    if (!smooth_on || dl + 0x10000 > 0xA0000) return;
    if (k == PLACE) { if (viewing) place(ds, m->mem + ((uint32_t)c->s[SS] << 4), CPU_W(c, BP)); return; }
    FRAME;
    uint32_t ring = (uint32_t)g16(ds + v_ring) << 4;
    if (ring + 64 * RBLK > 0xA0000 || who >= NOBJ || other >= NOBJ) return;
    int n = pictures();
    double t = rstep ? (double)rstep / n : 1;
    if (k == LOADED) loaded(ds, m->mem + ring, at, t, !rstep || rstep == n);
    else aim(ds, fr, bp, m->mem + ring, at, count, mode, who, other, t);
}

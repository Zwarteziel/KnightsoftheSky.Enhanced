/* Knights of the Sky Enhanced - smooth motion. GPL-3.0-or-later.
 *
 * The flight program (Rev. 2) runs one round of its main loop per 3 ticks of
 * the 60.9 Hz timer, 20 times a second:
 *
 *   0039  wait until 3 ticks have passed
 *   0050  time step from a table (DS:0160), 1 or 4 rounds of the flight model
 *   013C  draw the picture (far call)
 *   0141  next round
 *
 * Its flight model works in whole numbers: with smaller steps the changes
 * per step are rounded away (at 60 steps a second an aeroplane no longer
 * reaches take-off speed). So the flight model is left exactly as it is, and
 * the picture is drawn three times per round: with every aeroplane a third,
 * two thirds and the whole way from where it was to where it is. The first
 * two are drawn on borrowed data: the program's whole data segment is put
 * back afterwards, so the game goes on as if they had never been drawn. The
 * picture is up to two ticks (33 ms) later than in the original.
 *
 * Flight speed. The time step table does not follow the clock: the faster the
 * PC, the faster the game. In game seconds per second: about 1.0 on a 286 at
 * 8 MHz, 1.8 at 2 MIPS, 2.7 at 4 MIPS and 2.9 at the limit of 3 ticks. With
 * round_ticks above 3 a round is held that much longer, but told it took 3
 * ticks: the same steps, only slower, with a picture on every tick.
 *
 * The instant replay (after a victory, or R) has a loop of its own without
 * any wait: it showed 2.6 seconds of flight in 0.7. Its rounds now last as
 * long as they did in flight, with the same pictures in between. The flight
 * is kept in 64 blocks of 32 records of 24 bytes: +00 state, +02 +04 +06
 * angles, +08 x (32 bit), +0C y (16), +0E z (32), the positions / 8.
 *   E8F0  start of a round of the replay    ED99  its picture is on the screen
 *
 * The aeroplanes, bullets (state 2) and puffs of smoke (3) share one table.
 * A record (DS:9CB6 in GOG's build, 32 of 7Eh bytes):
 *   +00 state, 0 = the player, 1 = others, -1 = none    +02 +04 +06 heading, pitch, roll
 *   +08 +0C +10 position (32 bit)   +14 +16 +18 speed
 *   +1C rotation matrix, 3 x 3 in 1/32768ths   +2E the same, transposed */
#include <math.h>
#include <string.h>
#include "kots.h"

int smooth_on = 1, round_ticks = 3, rudder_key;

#define NOBJ 32
#define OBJ 0x7E
#define W 0x100
/* The game's tick in microseconds (timer count 19600). Not read from the
 * timer: the sound driver runs that faster while some sounds play, and
 * counts the game's ticks itself. */
#define TICK (19600 * 1e6 / 1193182.0)
enum { H_ROUND, H_DRAW, H_DRAWN, H_REPLAY, H_REPLAYED, HOOKS };
typedef char hooks_fit[HOOKS == SMOOTH_HOOKS ? 1 : -1];

static uint32_t base; static uint16_t obj;   /* the program's code, the records in its data */
static int steps = 3;                        /* pictures in this round */
static int step;                             /* 0 = not drawing in between, else the picture being drawn */
static double t0;                            /* when this round began */
static uint8_t truth[0x10000], was[NOBJ * OBJ];
static int have_was;
static int end_now;                          /* see smooth_end_flight */
/* the replay */
#define RREC 24
#define RBLK (NOBJ * RREC)
static uint16_t v_ring, r_back;              /* where the program keeps the blocks' segment; from ED99 back to E8F0 */
static int rstep; static double rt0;         /* as step and t0 */
static uint8_t ring_true[RBLK], cam_true[RREC];
static uint16_t rturn[2], rturn_was[2];      /* two angles of the camera: this round's and the last one's */

static int find_replay(Machine *m);
static uint16_t g16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void p16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static int32_t g32(const uint8_t *p) { return (int32_t)(g16(p) | (uint32_t)g16(p + 2) << 16); }
static void p32(uint8_t *p, int32_t v) { p16(p, v & 0xFFFF); p16(p + 2, (int)((uint32_t)v >> 16)); }

static int match(const uint8_t *p, const uint16_t *s, int n) {
    for (int i = 0; i < n; i++) if (s[i] != W && p[i] != s[i]) return 0;
    return 1;
}

/* FLIGHT.EXE unpacks itself, so its code is looked for when the timer first
 * runs in it; until then smooth_attach only notes where it was loaded. */
static int find_loop(Machine *m) {
    static const uint16_t wait[] = {0x83, 0x7E, 0xFE, 0x03, 0x73, 0x11, 0x9A};
    static const uint16_t draw[] = {0x9A, W, W, W, W, 0x83, 0x3E, 0x4A, 0x01, 0x00, 0x74};
    static const uint16_t recs[] = {0xB8, 0x7E, 0x00, 0xF7, 0x2E, 0x4C, 0x01, 0x05, W, W, 0x89, 0x46, 0xFC};
    const uint8_t *c = m->mem + base;
    if (!match(c + 0x39, wait, 7) || !match(c + 0x13C, draw, 11)) return 0;
    uint32_t f = ((uint32_t)g16(c + 0x13F) << 4) + g16(c + 0x13D);   /* the drawing routine */
    if (f >= 0xA0000) return 0;
    for (int i = 0; i < 0x20; i++)
        if (match(m->mem + f + i, recs, 13)) { obj = g16(m->mem + f + i + 8); break; }
    return obj != 0;
}

void smooth_detach(Machine *m) {
    base = 0; obj = 0; step = 0; have_was = 0; t0 = 0; rstep = 0; rt0 = 0; end_now = 0;
    for (int i = 0; i < HOOKS; i++) m->cpu.hook_lin[i] = 0;
    m->cpu.watch_lin = 0;
}

void smooth_attach(Machine *m, uint16_t seg) {
    smooth_detach(m);
    base = (uint32_t)seg << 4;
}

uint32_t smooth_base(void) { return obj ? base : 0; }
uint16_t smooth_records(void) { return obj; }
static double moved;                         /* the last round of the flight or of a replay */
int smooth_still(const Machine *m) { return obj && m->time_us > moved + 300e3; }

/* from GameInfo.tick: find the main loop once the program has unpacked itself */
void smooth_look(Machine *m) {
    if (!base || obj || !find_loop(m)) return;
    m->cpu.hook_lin[H_ROUND] = base + 0x50;
    m->cpu.hook_lin[H_DRAW] = base + 0x13C;
    m->cpu.hook_lin[H_DRAWN] = base + 0x141;
    if (m->cpu.hook_n < HOOKS) m->cpu.hook_n = HOOKS;
    find_replay(m);
    m->cpu.watch_lin = base + 0x13C;         /* the core's "in the 3D view" */
}

/* ---------------------------------------------------------- in between */
typedef struct { double w, x, y, z; } Quat;

static Quat quat(const uint8_t *p) {
    double a[9]; Quat q;
    for (int i = 0; i < 9; i++) a[i] = (int16_t)g16(p + i * 2) / 32767.0;
    double tr = a[0] + a[4] + a[8];
    if (tr > 0) { double s = sqrt(tr + 1) * 2; q = (Quat){s / 4, (a[7] - a[5]) / s, (a[2] - a[6]) / s, (a[3] - a[1]) / s}; }
    else if (a[0] > a[4] && a[0] > a[8]) { double s = sqrt(fmax(1 + a[0] - a[4] - a[8], 1e-9)) * 2; q = (Quat){(a[7] - a[5]) / s, s / 4, (a[1] + a[3]) / s, (a[2] + a[6]) / s}; }
    else if (a[4] > a[8]) { double s = sqrt(fmax(1 + a[4] - a[0] - a[8], 1e-9)) * 2; q = (Quat){(a[2] - a[6]) / s, (a[1] + a[3]) / s, s / 4, (a[5] + a[7]) / s}; }
    else { double s = sqrt(fmax(1 + a[8] - a[0] - a[4], 1e-9)) * 2; q = (Quat){(a[3] - a[1]) / s, (a[2] + a[6]) / s, (a[5] + a[7]) / s, s / 4}; }
    return q;
}

static int det_ok(const uint8_t *p) {   /* a rotation (right-handed)? */
    double a[9];
    for (int i = 0; i < 9; i++) a[i] = (int16_t)g16(p + i * 2) / 32767.0;
    double d = a[0] * (a[4] * a[8] - a[5] * a[7]) - a[1] * (a[3] * a[8] - a[5] * a[6]) + a[2] * (a[3] * a[7] - a[4] * a[6]);
    return d > 0.98 && d < 1.02;
}

static void turn(uint8_t *to, const uint8_t *a, const uint8_t *b, double t) {
    if (!memcmp(a + 0x1C, b + 0x1C, 18) || !det_ok(a + 0x1C) || !det_ok(b + 0x1C)) return;
    Quat p = quat(a + 0x1C), q = quat(b + 0x1C);
    double s = p.w * q.w + p.x * q.x + p.y * q.y + p.z * q.z < 0 ? -t : t, r = 1 - t;
    Quat n = {p.w * r + q.w * s, p.x * r + q.x * s, p.y * r + q.y * s, p.z * r + q.z * s};
    double l = sqrt(n.w * n.w + n.x * n.x + n.y * n.y + n.z * n.z);
    if (l < 0.5) return;
    double w = n.w / l, x = n.x / l, y = n.y / l, z = n.z / l;
    double o[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y),
                   2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
                   2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)};
    for (int i = 0; i < 9; i++) {
        int v = (int)lrint(o[i] * 32767);
        p16(to + 0x1C + i * 2, v);
        p16(to + 0x2E + (i % 3 * 3 + i / 3) * 2, v);
    }
}

static void between(uint8_t *ds, double t) {
    for (int i = 0; i < NOBJ; i++) {
        const uint8_t *a = was + i * OBJ, *b = truth + obj + i * OBJ;
        uint8_t *to = ds + obj + i * OBJ;
        int st = g16(b), fresh = g16(a) != st;
        if (st == 0xFFFF) continue;
        int32_t d[3]; int far_off = 0;
        if (st == 2) {
            /* a bullet moves its speed / DS:02E2 per round; if this one did
             * not, it was fired in this round: let it leave the gun now */
            int rate = g16(ds + 0x2E2); if (rate < 1) rate = 7;
            for (int k = 0; k < 3; k++) {
                int32_t v = (int16_t)g16(b + 0x14 + k * 2) / rate;
                int32_t off = (int32_t)((uint32_t)g32(b + 8 + k * 4) - (uint32_t)g32(a + 8 + k * 4)) - v;
                if (off > 200 || off < -200) fresh = 1;
            }
            if (fresh) {
                for (int k = 0; k < 3; k++) p32(to + 8 + k * 4, g32(b + 8 + k * 4) - (int32_t)lrint((int16_t)g16(b + 0x14 + k * 2) / (double)rate * (1 - t)));
                continue;
            }
        }
        if (st == 3 && (fresh || memcmp(a + 8, b + 8, 12))) { p16(to, 0xFFFF); continue; }   /* new smoke: not before the aeroplane has come there */
        if (fresh) continue;
        for (int k = 0; k < 3; k++) {
            d[k] = (int32_t)((uint32_t)g32(b + 8 + k * 4) - (uint32_t)g32(a + 8 + k * 4));
            if (d[k] > 4000 || d[k] < -4000) far_off = 1;   /* put somewhere else, not flown there */
        }
        if (far_off) continue;
        for (int k = 0; k < 3; k++) {
            p32(to + 8 + k * 4, g32(a + 8 + k * 4) + (int32_t)lrint(d[k] * t));
            p16(to + 2 + k * 2, g16(a + 2 + k * 2) + (int)lrint((int16_t)(g16(b + 2 + k * 2) - g16(a + 2 + k * 2)) * t));
        }
        turn(to, a, b, t);
    }
}

static void prepare(Machine *m, uint8_t *ds) {
    (void)m;
    between(ds, (double)step / steps);
    /* a key is acted on once, with the last picture (it draws on the real data) */
    p16(ds + 0x2C0, 0); ds[0x2C2] = 0; p16(ds + 0x2C4, 0);
}

/* 1 = the program sleeps until then (or an interrupt; it comes back here) */
static int sleep_until(Machine *m, double t) {
    if (m->time_us >= t || !(m->cpu.fl & F_IF)) return 0;
    m->idle_until = t;
    m->cpu.halted = 1;
    return 1;
}

/* Q: DS:014A not 0 ends the main loop, and 9 is what the game puts there
 * itself when the player has landed and switched the engine off. Not in a
 * head-to-head game, where the other side has to be told. */
int smooth_end_flight(Machine *m) {
    if (!base || !obj) return 0;
    (void)m; end_now = 1;
    return 1;
}
static void end_flight(Machine *m, uint8_t *ds) {
    const uint8_t *c = m->mem + base;
    end_now = 0;
    if (c[0xE6] != 0x83 || c[0xE7] != 0x3E || g16(ds + g16(c + 0xE8))) return;   /* cmp word [head-to-head],0 */
    if (!g16(ds + 0x14A)) p16(ds + 0x14A, 9);
}

/* ---------------------------------------------------------- the replay */
static int find_replay(Machine *m) {
    static const uint16_t top[] = {0xA1, W, W, 0x89, 0x46, 0xEA, 0xC7, 0x46, 0xE8, 0, 0, 0x89, 0x46, 0xD0, 0xC7, 0x46, 0xCE, 0, 0, 0xB8, 0, 3, 0xF7, 0x6E, 0xBC};
    static const uint16_t end[] = {0x9A, W, W, W, W, 0xFF, 0x46, 0xBA, 0x8B, 0x46, 0xBC, 0x40, 0x25, 0x3F, 0};
    const uint8_t *c = m->mem + base;
    uint32_t a = 0, b = 0;
    for (uint32_t i = 0xE000; i < 0xF800 && !b; i++) {
        if (!a && match(c + i, top, 25)) a = i;
        else if (a && match(c + i, end, 15)) b = i + 5;
    }
    if (!b) return 0;
    v_ring = g16(c + a + 1); r_back = (uint16_t)(b - a);
    m->cpu.hook_lin[H_REPLAY] = base + a;
    m->cpu.hook_lin[H_REPLAYED] = base + b;
    return 1;
}

static uint16_t mix16(uint16_t a, uint16_t b, double t) { return (uint16_t)(a + (int)lrint((int16_t)(b - a) * t)); }

/* one record between two of the replay's; 0 = not the same thing moving on */
static int rmix(uint8_t *to, const uint8_t *a, const uint8_t *b, double t) {
    int32_t d[3] = {(int32_t)((uint32_t)g32(b + 8) - (uint32_t)g32(a + 8)), (int16_t)(g16(b + 12) - g16(a + 12)), (int32_t)((uint32_t)g32(b + 14) - (uint32_t)g32(a + 14))};
    if (g16(a) != g16(b) || g16(b) == 0xFFFF) return 0;
    for (int k = 0; k < 3; k++) if (d[k] > 500 || d[k] < -500) return 0;
    p32(to + 8, g32(a + 8) + (int32_t)lrint(d[0] * t));
    p16(to + 12, g16(a + 12) + (int)lrint(d[1] * t));
    p32(to + 14, g32(a + 14) + (int32_t)lrint(d[2] * t));
    int turn = 0;   /* close to straight up or down the angles jump, though the aeroplane does not */
    for (int k = 1; k < 4; k++) { int v = (int16_t)(g16(b + k * 2) - g16(a + k * 2)); if (v > 0x2000 || v < -0x2000) turn = 1; }
    for (int k = 1; k < 4; k++) p16(to + k * 2, turn ? g16((t < 0.5 ? a : b) + k * 2) : mix16(g16(a + k * 2), g16(b + k * 2), t));
    return 1;
}

static void replay_hook(Machine *m, int k, uint8_t *ds) {
    CPU *c = &m->cpu;
    uint8_t *fr = m->mem + ((uint32_t)c->s[SS] << 4);
    uint16_t bp = CPU_W(c, BP);
#define LOC(o) (fr + (uint16_t)(bp + (o)))
    uint32_t ring = (uint32_t)g16(ds + v_ring) << 4;
    int at = g16(LOC(-0x44)) & 63, count = g16(LOC(-0x46)), mode = (int16_t)g16(LOC(10)), who = g16(LOC(6));
    int cam = mode == 0 ? (at - 10) & 63 : mode == 1 ? (at + 10) & 63 : -1;
    int n = round_ticks < 3 ? 3 : round_ticks > 10 ? 10 : round_ticks;
    double now = m->time_us;
    if (ring + 64 * RBLK > 0xA0000 || who >= NOBJ) return;
    uint8_t *cur = m->mem + ring + at * RBLK, *eye = cam < 0 ? NULL : m->mem + ring + cam * RBLK + who * RREC;
    if (k == H_REPLAY) {
        if (count == 0) rstep = 0;
        if (rstep) return;                   /* sent back here by H_REPLAYED */
        double due = rt0 + n * TICK;
        if (count && sleep_until(m, due)) return;
        rt0 = count && now - due < TICK / 2 ? due : now;
        rturn[0] = g16(LOC(-2)); rturn[1] = g16(LOC(-0x40));
        if (!count || !smooth_on) { memcpy(rturn_was, rturn, sizeof rturn); return; }
        memcpy(ring_true, cur, RBLK);
        if (eye) memcpy(cam_true, eye, RREC);
        rstep = 1;
    } else {
        if (!rstep) return;
        if (rstep < n && sleep_until(m, rt0 + rstep * TICK)) return;
        memcpy(cur, ring_true, RBLK);
        if (eye) memcpy(eye, cam_true, RREC);
        if (rstep == n) { rstep = 0; memcpy(rturn_was, rturn, sizeof rturn); return; }
        rstep++;
        c->ip = (uint16_t)(c->ip - r_back);  /* draw again */
    }
    double t = (double)rstep / n;
    p16(LOC(-2), mix16(rturn_was[0], rturn[0], t));
    p16(LOC(-0x40), mix16(rturn_was[1], rturn[1], t));
    if (rstep == n) return;
    const uint8_t *was_blk = m->mem + ring + ((at - 1) & 63) * RBLK;
    for (int i = 0; i < NOBJ; i++) {
        const uint8_t *a = was_blk + i * RREC, *b = ring_true + i * RREC;
        if (!rmix(cur + i * RREC, a, b, t) && g16(b) == 3) p16(cur + i * RREC, 0xFFFF);
    }
    if (eye) rmix(eye, m->mem + ring + ((cam - 1) & 63) * RBLK + who * RREC, cam_true, t);
#undef LOC
}

void smooth_hook(Machine *m, int k) {
    CPU *c = &m->cpu;
    uint32_t dl = (uint32_t)c->s[DS] << 4;
    uint8_t *ds = m->mem + dl;
    if (dl + 0x10000 > 0xA0000) return;
    double now = m->time_us;
    if (k == H_ROUND || k == H_REPLAY) moved = m->time_us;
    if (k >= H_REPLAY) { replay_hook(m, k, ds); return; }
    switch (k) {
    case H_ROUND: {
        if (end_now) end_flight(m, ds);
        int n = round_ticks < 3 ? 3 : round_ticks > 10 ? 10 : round_ticks;
        double due = t0 + n * TICK;
        if (n > 3 && sleep_until(m, due)) break;
        if (n > 3) {
            /* 3 ticks, or in proportion when the processor could not keep up */
            int took = (int)lrint((now - t0) / TICK), dt = took <= n ? 3 : (took * 3 + n / 2) / n;
            p16(m->mem + ((uint32_t)c->s[SS] << 4) + (uint16_t)(CPU_W(c, BP) - 2), t0 > 0 && dt < 10 ? dt : t0 > 0 ? 10 : 3);
        }
        t0 = n > 3 && now - due < TICK / 2 ? due : now;   /* no drift */
        steps = n;
        /* The rudder works in every round that finds its key. The game takes
         * one key per round and throws the rest away, so offer one per round
         * instead of waiting for the keyboard's repeat. */
        if (rudder_key) {
            uint8_t *b = m->mem + 0x400;
            uint16_t head = g16(b + 0x1A), tail = g16(b + 0x1C);
            if (head == tail) {
                p16(b + tail, rudder_key << 8 | (rudder_key == 0x33 ? ',' : '.'));
                tail = (uint16_t)(tail + 2);
                p16(b + 0x1C, tail >= 0x3E ? 0x1E : tail);
            }
        }
        break;
    }
    case H_DRAW:
        if (step) break;                     /* sent here by H_DRAWN */
        if (m->log_level >= 2) {             /* tests: the flight must be the same with and without */
            uint32_t h = 2166136261u;
            for (int i = 0; i < NOBJ * OBJ; i++) h = (h ^ ds[obj + i]) * 16777619u;
            machine_logf(m, 2, "round: %08x pos %d %d %d speed %d\n", (unsigned)h, g32(ds + obj + 8), g32(ds + obj + 12), g32(ds + obj + 16), (int16_t)g16(ds + obj + 0x18));
        }
        if (!smooth_on || !have_was) { memcpy(was, ds + obj, sizeof was); have_was = smooth_on; break; }
        memcpy(truth, ds, sizeof truth);
        step = 1;
        prepare(m, ds);
        break;
    case H_DRAWN:
        if (!step) break;
        /* The next picture one timer tick after this one: sleep until then.
         * After the last picture the game (or H_ROUND) waits itself. */
        if (step < steps && sleep_until(m, t0 + step * TICK)) break;
        if (step < steps) {
            memcpy(ds, truth, sizeof truth);
            if (++step < steps) prepare(m, ds);
            c->ip = (uint16_t)(c->ip - 5);   /* draw again */
            if (step == steps) memcpy(was, truth + obj, sizeof was);
        } else step = 0;
        break;
    }
}

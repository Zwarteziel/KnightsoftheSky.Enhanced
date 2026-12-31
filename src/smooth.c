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
 * The instant replay has a loop of its own: replay.c.
 *
 * The aeroplanes, bullets (state 2) and puffs of smoke (3) share one table.
 * A record (DS:9CB6 in GOG's build, 32 of 7Eh bytes):
 *   +00 state, 0 = the player, 1 = others, -1 = none    +02 +04 +06 heading, pitch, roll
 *   +08 +0C +10 position (32 bit)   +14 +16 +18 speed
 *   +1C rotation matrix, 3 x 3 in 1/32768ths   +2E the same, transposed */
#include <math.h>
#include <string.h>
#include "kots.h"
#include "effects.h"
#include "traffic.h"
#include "quat.h"

int smooth_on = 1, round_ticks = 3, rudder_key;
float rudder_axis;                          /* -1 left to 1 right: an analog rudder */

#define NOBJ 32
#define OBJ 0x7E
#define W 0x100
enum { H_ROUND, H_DRAW, H_DRAWN, H_REPLAY, H_REPLAYED, HOOKS };
typedef char hooks_fit[HOOKS == SMOOTH_HOOKS ? 1 : -1];

static uint32_t base; static uint16_t obj;   /* the program's code, the records in its data */
static int steps = 3;                        /* pictures in this round */
static int step;                             /* 0 = not drawing in between, else the picture being drawn */
static double t0;                            /* when this round began */
static uint8_t truth[0x10000], was[NOBJ * OBJ];
static int have_was;
static void draw_fast(Machine *m, int on);
static int end_now;                          /* see smooth_end_flight */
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
    draw_fast(m, 0);
    base = 0; obj = 0; step = 0; have_was = 0; t0 = 0; end_now = 0;
    replay_look(m, 0, 0);
    damage_look(m, 0, 0);
    for (int i = 0; i < HOOKS; i++) m->cpu.hook_lin[i] = 0;
    m->cpu.watch_lin = 0;
}

void smooth_attach(Machine *m, uint16_t seg) {
    smooth_detach(m);
    base = (uint32_t)seg << 4;
}

uint32_t smooth_base(void) { return obj ? base : 0; }
uint16_t smooth_records(void) { return obj; }
double smooth_part(void) { return step && steps ? (double)step / steps : 1; }
static double moved;                         /* the last round of the flight or of a replay */
int smooth_still(const Machine *m) { return obj && m->time_us > moved + 300e3; }

/* A picture over the trenches, with aeroplanes and anti-aircraft fire around,
 * takes a processor of 40 MIPS up to 30 ms, and there is a tick (16.4 ms) for
 * each. So the pictures get a faster one; the flight model does not notice. It
 * goes by m->ips, which the core lowers on a PC that cannot keep up. */
#define DRAW_FAST 3
static int drawing;
static void draw_fast(Machine *m, int on) {
    if (on == drawing) return;
    drawing = on;
    if (!m->in_slice) return;
    m->slice_t0 += (double)(m->cpu.icount - m->slice_ic0) / m->ips_run;   /* the time so far, at the old speed */
    m->slice_ic0 = m->cpu.icount;
    m->ips_run = m->ips * (on ? DRAW_FAST : 1);
}
void smooth_slice(Machine *m) { if (drawing && !world_quick()) m->ips_run = m->ips * DRAW_FAST; }

/* from GameInfo.tick: find the main loop once the program has unpacked itself */
void smooth_look(Machine *m) {
    if (!base || obj || !find_loop(m)) return;
    m->cpu.hook_lin[H_ROUND] = base + 0x50;
    m->cpu.hook_lin[H_DRAW] = base + 0x13C;
    m->cpu.hook_lin[H_DRAWN] = base + 0x141;
    if (m->cpu.hook_n < HOOKS) m->cpu.hook_n = HOOKS;
    replay_look(m, base, obj);
    damage_look(m, base, obj);
    m->cpu.watch_lin = base + 0x13C;         /* the core's "in the 3D view" */
}

/* ---------------------------------------------------------- in between */
static Quat quat(const uint8_t *p) {
    double a[9];
    for (int i = 0; i < 9; i++) a[i] = (int16_t)g16(p + i * 2) / 32767.0;
    return quat_of(a);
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
    double o[9];
    quat_matrix(n, o);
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
int sleep_until(Machine *m, double t) {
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

void smooth_hook(Machine *m, int k) {
    CPU *c = &m->cpu;
    uint32_t dl = (uint32_t)c->s[DS] << 4;
    uint8_t *ds = m->mem + dl;
    if (dl + 0x10000 > 0xA0000) return;
    double now = m->time_us;
    if (k == H_ROUND || k == H_REPLAY) moved = m->time_us;
    if (k >= H_REPLAY) {
        uint16_t ip = c->ip;
        replay_round(m, k == H_REPLAYED, ds);
        draw_fast(m, k == H_REPLAY || c->ip != ip);   /* or sent back to draw again */
        return;
    }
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
        int rudder = rudder_key;
        /* an analog rudder: the key in part of the rounds, all with full rudder */
        static float share;
        float part = rudder_axis < 0 ? -rudder_axis : rudder_axis;
        if (part < 0.05f) share = 0;
        else if (!rudder && (share += part) >= 0.999f) { share -= 1; rudder = rudder_axis < 0 ? 0x33 : 0x34; }
        if (rudder) {
            uint8_t *b = m->mem + 0x400;
            uint16_t head = g16(b + 0x1A), tail = g16(b + 0x1C);
            if (head == tail) {
                p16(b + tail, rudder << 8 | (rudder == 0x33 ? ',' : '.'));
                tail = (uint16_t)(tail + 2);
                p16(b + 0x1C, tail >= 0x3E ? 0x1E : tail);
            }
        }
        break;
    }
    case H_DRAW:
        draw_fast(m, 1);
        if (step) break;                     /* sent here by H_DRAWN */
        flight_round(ds, (uint16_t)(obj + g16(ds + 0x14C) * OBJ));
        effects_round(m, ds + obj, g16(ds + 0x2E2));
        damage_round(m, ds);
        {
            const uint8_t *r = ds + (uint16_t)(obj + g16(ds + 0x14C) * OBJ);
            traffic_round(m, world_map(m), g32(r + 8) / 8., g32(r + 16) / 8.);
            traffic_shots(m, ds + obj, (int16_t)g16(ds + 0x14C), (int16_t)g16(ds + 0x2E2));
        }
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
        draw_fast(m, 0);
        if (!step) break;
        /* The next picture one timer tick after this one: sleep until then.
         * After the last picture the game (or H_ROUND) waits itself. */
        if (step < steps && sleep_until(m, t0 + step * TICK)) break;
        if (step < steps) {
            memcpy(ds, truth, sizeof truth);
            if (++step < steps) prepare(m, ds);
            c->ip = (uint16_t)(c->ip - 5);   /* draw again */
            draw_fast(m, 1);
            c->watch_hits++;                 /* a picture too: the fps in the title bar */
            if (step == steps) memcpy(was, truth + obj, sizeof was);
        } else step = 0;
        break;
    }
}

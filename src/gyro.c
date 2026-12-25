/* Knights of the Sky Enhanced - the gyroscope of a rotary engine (gyro=1).
 * GPL-3.0-or-later.
 *
 * The manual says that a rotary engine pulls the aeroplane to one side, but
 * the game does not do it: its flight model (img 411E in GOG's build) knows
 * of each type only the thrust and the weight. This adds it, for the player:
 *
 *   - nose up in a left turn, nose down in a right turn; pulling up also
 *     swings the nose to the right, pushing down to the left
 *   - a slow bank to the right while the engine runs, which has to be held
 *     against. It fades out towards 20 degrees: letting go gives a wide turn,
 *     not a dive
 *
 * The engine turns clockwise as the pilot sees it. In the DH 2 it sits
 * behind him the other way round, so there everything is mirrored.
 *
 * The hook is where the model has worked out how far the aeroplane turns in
 * this round, before it does so (1/65536ths of a circle, in the frame at BP):
 *   -36 roll, to the left    -28 pitch, nose up    -14 yaw, to the left
 * Without exact.c the model loses a small steady roll in its rounding: then it
 * is made larger, saved up and given in portions of about 0.7 degrees. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kots.h"

int gyro_on, gyro_strength = 100;               /* gyro=, gyro_strength= in per cent */
static double saved;
static int seen = -1;                           /* the player's type in this flight; -1 not known yet, -2 head to head */

/* Horse power for the weight, the Camel = 1, from the tables in the manual;
 * 0 = no rotary engine. In the game's order (record +76). */
static const float strength[26] = {
    -0.79f,                            /* DH 2, a pusher */
    0, 0, 0, 0, 0, 0, 0, 0,            /* Albatros C3 C10 D2 D3 D5, Aviatik, Dorand, Fokker D7 */
    1.0f, 0.97f, 0.81f,                /* Fokker D8, Dr 1, Eindekker */
    0, 0,                              /* Halberstadt, LVG */
    0.86f, 1.0f, 1.0f,                 /* Nieuport 11 17 27 */
    0, 0, 0,                           /* Pfalz, RE 8, SE 5a */
    1.0f, 0.74f, 1.0f, 1.0f,           /* Sopwith Camel, Pup, Snipe, Triplane */
    0, 0,                              /* Spad 7 13 */
};

static int g16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }
static void p16(uint8_t *p, double v) { int i = (int)lrint(v); if (i > 32767) i = 32767; if (i < -32767) i = -32767; p[0] = (uint8_t)i; p[1] = (uint8_t)(i >> 8); }

/* base = the flight program's code, 0 = not there (yet) */
void gyro_look(Machine *m, uint32_t base) {
    static uint32_t done;
    if (base == done && (!base || m->cpu.hook_lin[GYRO_HOOK])) return;
    done = base; saved = 0; seen = -1;
    m->cpu.hook_lin[GYRO_HOOK] = 0; exact_look(m, 0);
    if (!base) return;
    const uint8_t *c = m->mem + base;
    for (uint32_t i = 0x3000; i < 0x7000; i++)   /* mov ax,... / push ax / push [bp-36] / push [bp-28] / push [bp-14] / call far */
        if (c[i] == 0xB8 && !memcmp(c + i + 3, "\x50\xFF\x76\xCA\xFF\x76\xD8\xFF\x76\xEC\x9A", 11)) {
            m->cpu.hook_lin[GYRO_HOOK] = base + i;
            if (m->cpu.hook_n <= GYRO_HOOK) m->cpu.hook_n = GYRO_HOOK + 1;
            exact_look(m, base + i);
            return;
        }
}

int flight_alone(Machine *m, uint32_t base) {
    uint32_t dl = (uint32_t)m->cpu.s[DS] << 4;
    const uint8_t *c = m->mem + base;
    return base && dl + 0x10000 <= 0xA0000 && c[0xE6] == 0x83 && c[0xE7] == 0x3E && !g16(m->mem + dl + (uint16_t)g16(c + 0xE8));
}

static void pull(Machine *m, uint16_t obj);

/* what to say when it is switched on or off in flight */
const char *gyro_status(void) {
    static char s[96];
    if (!gyro_on) return "Gyroscope off";
    if (seen == -2) return "Gyroscope on: no effect head to head";
    if (seen >= 0 && (seen >= 26 || strength[seen] == 0)) return "Gyroscope on: no effect, this plane has no rotary engine";
    snprintf(s, sizeof s, "Gyroscope on (strength %d%%)", gyro_strength);
    return s;
}

void gyro_hook(Machine *m, uint32_t base, uint16_t obj) {
    CPU *c = &m->cpu;
    uint8_t *fr = m->mem + ((uint32_t)c->s[SS] << 4);
    uint16_t bp = CPU_W(c, BP);
    if (!flight_alone(m, base)) { saved = 0; seen = -2; return; }
    seen = g16(m->mem + ((uint32_t)c->s[DS] << 4) + (uint16_t)(g16(fr + (uint16_t)(bp + 6)) + 0x76));
    if (gyro_on) pull(m, obj); else saved = 0;
    exact_turn(m->mem + ((uint32_t)c->s[DS] << 4) + (uint16_t)g16(fr + (uint16_t)(bp + 6)), g16(fr + (uint16_t)(bp - 0x14)), g16(fr + (uint16_t)(bp - 0x28)), g16(fr + (uint16_t)(bp - 0x36)));
}

static void pull(Machine *m, uint16_t obj) {
    CPU *c = &m->cpu;
    uint32_t dl = (uint32_t)c->s[DS] << 4, sl = (uint32_t)c->s[SS] << 4;
    if (dl + 0x10000 > 0xA0000 || sl + 0x10000 > 0xA0000) return;
    uint8_t *ds = m->mem + dl;
#define LOC(o) (m->mem + sl + (uint16_t)(CPU_W(c, BP) + (o)))
    if ((uint16_t)g16(LOC(6)) != (uint16_t)(obj + g16(ds + 0x14C) * 0x7E)) return;        /* only the player */
    const uint8_t *o = ds + (uint16_t)g16(LOC(6));
    int type = g16(o + 0x76), throttle = g16(o + 0x46);
    if (type < 0 || type >= 26 || strength[type] == 0) { saved = 0; return; }
    if (throttle <= 0 || g16(o + 0x6E) <= 0                                                /* engine off, no fuel */
        || g16(o + 0x74)                                                                  /* the game is landing it */
        || g16(o + 0xE) < 0 || (g16(o + 0xE) == 0 && (uint16_t)g16(o + 0xC) <= 0x20)) { saved = 0; return; }   /* on the ground */
    double side = strength[type] < 0 ? -1 : 1, s = fabs(strength[type]) * (throttle > 100 ? 100 : throttle) / 100.0 * gyro_strength / 100.0;
    double pitch = g16(LOC(-0x28)), yaw = g16(LOC(-0x14)), k = 0.2 * s * side;
    double bank = atan2(-g16(o + 0x1E), g16(o + 0x24)) * 57.29578 * side;                  /* to the side it pulls to */
    if (fabs(bank) < 90 && s > (drift_fix ? 0 : 0.15)) {
        double f = 1 - bank / 20;
        saved += (drift_fix ? 4 * s : 10 + 8 * s) * (f < 0 ? 0 : f > 1 ? 1 : f);
        if (saved >= (drift_fix ? 1 : 120)) { double d = floor(saved); p16(LOC(-0x36), g16(LOC(-0x36)) - d * side); saved -= d; }
    }
    p16(LOC(-0x28), pitch + k * yaw);
    p16(LOC(-0x14), yaw - k * pitch);
#undef LOC
}

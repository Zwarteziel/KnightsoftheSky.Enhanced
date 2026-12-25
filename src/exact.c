/* Knights of the Sky Enhanced - the drift of the flight model (drift_fix=1).
 * GPL-3.0-or-later.
 *
 * The flight model (img 411E in GOG's build, only used for the player) turns
 * the speed and the attitude with whole-number matrices, 20 times a second,
 * and always rounds down. The lost bits add up to a pull towards fixed points
 * of the compass: with the stick let go an aeroplane flies straight to the
 * east, but turns away on most other headings, and one side turns faster
 * than the other, which side depending on the heading.
 *
 * This does the same sums without that loss: the three products of the speed
 * are rounded to the nearest, and the attitude is kept in floating point
 * from round to round; the game gets its rounded copy. As soon as the game
 * has put another attitude in the record (on the ground, a new flight) that
 * one is taken over. The formulas and all forces remain the game's own.
 *
 *   turn        the model has its three angles for this round (gyro.c's hook)
 *   turn - 526, - 4FF, - 8    the calls that turn a speed: vector, matrix
 *   turn + 7E   the new matrix and its mirror are in the record */
#include <math.h>
#include <string.h>
#include "kots.h"

int drift_fix = 1;

static double att[9]; static int16_t given[9]; static int have, fresh;

static int g16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }
static void p16(uint8_t *p, int v) { if (v > 32767) v = 32767; if (v < -32767) v = -32767; p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

void exact_look(Machine *m, uint32_t turn) {
    static const int at[EXACT_HOOKS] = {-0x526, -0x4FF, -8, 0x7E};
    have = fresh = 0;
    for (int i = 0; i < EXACT_HOOKS; i++) m->cpu.hook_lin[EXACT_HOOK + i] = 0;
    if (!turn) return;
    const uint8_t *c = m->mem + turn;
    for (int i = 0; i < 3; i++) if (c[at[i]] != 0x9A || memcmp(c + at[i], c + at[0], 3) || memcmp(c + at[i] + 5, "\x83\xC4\x04", 3)) return;   /* the segment may still have to be filled in by the loader */
    if (memcmp(c + 0x7E, "\x8B\x5E\x06", 3)) return;
    for (int i = 0; i < EXACT_HOOKS; i++) m->cpu.hook_lin[EXACT_HOOK + i] = turn + at[i];
    if (m->cpu.hook_n < EXACT_HOOK + EXACT_HOOKS) m->cpu.hook_n = EXACT_HOOK + EXACT_HOOKS;
}

/* rows of length 1 at right angles, right-handed */
static int square(double *a) {
    double *x = a, *y = a + 3, *z = a + 6, l = sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    if (l < 0.5) return 0;
    for (int i = 0; i < 3; i++) z[i] /= l;
    double d = y[0] * z[0] + y[1] * z[1] + y[2] * z[2];
    for (int i = 0; i < 3; i++) y[i] -= d * z[i];
    l = sqrt(y[0] * y[0] + y[1] * y[1] + y[2] * y[2]);
    if (l < 0.5) return 0;
    for (int i = 0; i < 3; i++) y[i] /= l;
    double n[3] = {y[1] * z[2] - y[2] * z[1], y[2] * z[0] - y[0] * z[2], y[0] * z[1] - y[1] * z[0]};
    if (n[0] * x[0] + n[1] * x[1] + n[2] * x[2] < 0.5) return 0;
    memcpy(x, n, sizeof n);
    return 1;
}

/* turn by the angles of this round: rec = the player's record */
void exact_turn(const uint8_t *rec, int yaw, int pitch, int roll) {
    fresh = 0;
    if (!drift_fix) { have = 0; return; }
    int same = have;
    for (int i = 0; i < 9 && same; i++) same = g16(rec + 0x1C + i * 2) == given[i];
    if (!same) for (int i = 0; i < 9; i++) att[i] = g16(rec + 0x1C + i * 2) / 32767.0;
    const double u = 3.14159265358979323846 / 32768;
    double sy = sin(yaw * u), cy = cos(yaw * u), sp = sin(pitch * u), cp = cos(pitch * u), sr = sin(roll * u), cr = cos(roll * u);
    double t[9] = {cr * cy - sr * sp * sy, sr * cy + cr * sp * sy, -cp * sy, -sr * cp, cr * cp, sp, cr * sy + sr * sp * cy, sr * sy - cr * sp * cy, cp * cy}, n[9];
    if (!square(att)) { have = 0; return; }
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) n[i * 3 + j] = t[i * 3] * att[j] + t[i * 3 + 1] * att[3 + j] + t[i * 3 + 2] * att[6 + j];
    memcpy(att, n, sizeof att);
    have = fresh = square(att);
}

void exact_hook(Machine *m, int k, int on) {
    CPU *c = &m->cpu;
    if (!drift_fix || !on) { have = fresh = 0; return; }
    uint32_t dl = (uint32_t)c->s[DS] << 4, sl = (uint32_t)c->s[SS] << 4;
    if (dl + 0x10000 > 0xA0000 || sl + 0x10000 > 0xA0000) return;
    uint8_t *ds = m->mem + dl;
    if (k < 3) {                             /* in place of the call */
        const uint8_t *s = m->mem + sl;
        uint16_t sp = CPU_W(c, SP);
        uint8_t *v = ds + (uint16_t)g16(s + sp);
        const uint8_t *a = ds + (uint16_t)g16(s + (uint16_t)(sp + 2));
        int x[3]; for (int i = 0; i < 3; i++) x[i] = g16(v + i * 2);
        for (int j = 0; j < 3; j++)
            p16(v + j * 2, (int)lrint((x[0] * (double)g16(a + j * 2) + x[1] * (double)g16(a + 6 + j * 2) + x[2] * (double)g16(a + 12 + j * 2)) / 32768));
        c->ip = (uint16_t)(c->ip + 5);
        return;
    }
    if (!fresh) return;
    fresh = 0;
    uint8_t *rec = ds + (uint16_t)g16(m->mem + sl + (uint16_t)(CPU_W(c, BP) + 6));
    for (int i = 0; i < 9; i++) {
        given[i] = (int16_t)lrint(att[i] * 32767);
        p16(rec + 0x1C + i * 2, given[i]);
        p16(rec + 0x2E + (i % 3 * 3 + i / 3) * 2, given[i]);
    }
}

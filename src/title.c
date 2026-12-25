/* Knights of the Sky Enhanced - the title screen's aeroplanes.
 * GPL-3.0-or-later.
 *
 * TITLE.EXE (the same file in every version) lets three aeroplanes fly past
 * between the credits. Each follows a path of FRAMEn.FRM: records of six
 * words, x y z and three angles, one per picture, a z above 4Fh ends it. The
 * loop has no wait: a fast PC shows over 400 records a second and the
 * aeroplane is gone in less than one. Here a record lasts two timer ticks
 * (30 a second, about a 386), with a picture in between when smooth=1.
 *
 * Offsets in the unpacked program:
 *   02B1  next record      02B4  top of the loop: stop when a key was pressed
 *   0322  the picture is on the screen
 *   [bp-12] number of the record   [bp-18] far pointer to the path */
#include <math.h>
#include <string.h>
#include "kots.h"

#define TICK (19600 * 1e6 / 1193182.0)
#define TICKS 2                              /* per record; the picture in between makes use of there being two */
#define NEXT 0x2B1
#define TOP 0x2B4
#define SHOWN 0x322
#define END_Z 0x4F

static uint32_t base;
static int found, between;                   /* between: the picture halfway to the next record is on the screen */
static double t0;
static uint8_t keep[12];
static int fire;                             /* a joystick button is held */

void title_detach(Machine *m) {
    if (found) m->cpu.hook_lin[0] = 0;
    base = 0; found = between = 0; t0 = 0; fire = 0;
}
void title_attach(Machine *m, uint16_t seg) { title_detach(m); base = (uint32_t)seg << 4; }

/* from GameInfo.tick: wait for the program to have unpacked itself */
void title_look(Machine *m) {
    static const uint8_t next[] = {0xFF, 0x46, 0xEE, 0x83, 0x3E, 0x88, 0x01, 0x00}, shown[] = {0xEB, 0x8D, 0xE9, 0x10, 0xFF};
    if (!base) return;
    /* The title only stops for a key. A button of the gamepad (A) or the
     * joystick does as well now: when let go, or the menu would see it held */
    if (m->joy_buttons & 3) fire = 1;
    else if (fire) { fire = 0; machine_key(m, 0x01, 0, 1); machine_key(m, 0x01, 0, 0); }
    if (found) return;
    if (memcmp(m->mem + base + NEXT, next, sizeof next) || memcmp(m->mem + base + SHOWN, shown, sizeof shown)) return;
    m->cpu.hook_lin[0] = base + SHOWN;
    found = 1;
}

static int g(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }

void title_hook(Machine *m) {
    CPU *c = &m->cpu;
    if (!found) return;
    const uint8_t *fr = m->mem + ((uint32_t)c->s[SS] << 4);
    uint16_t bp = CPU_W(c, BP);
    int n = g(fr + (uint16_t)(bp - 0x12));
    uint32_t path = ((uint32_t)(uint16_t)g(fr + (uint16_t)(bp - 0x16)) << 4) + (uint16_t)g(fr + (uint16_t)(bp - 0x18));
    if (n < 0 || n > 4000 || path + (n + 2) * 12 > 0xA0000) return;
    uint8_t *rec = m->mem + path + n * 12;
    double now = m->time_us, last = (smooth_on ? 1 : TICKS) * TICK;      /* how long a picture stays */
    if (now > t0 + last + 5 * TICK) t0 = now;                  /* the first one of a flight */
    if (now < t0 + last && (c->fl & F_IF)) { m->idle_until = t0 + last; c->halted = 1; return; }   /* comes back here */
    t0 += last;
    if (between) { memcpy(rec, keep, 12); between = 0; return; }
    const uint8_t *nx = rec + 12;
    if (!smooth_on || g(nx + 4) > END_Z) return;
    memcpy(keep, rec, 12);
    for (int k = 0; k < 6; k++) {
        int d = (int16_t)(g(nx + k * 2) - g(rec + k * 2));
        if (k > 2 && (d > 0x2000 || d < -0x2000)) d = 0;       /* angles jump near the vertical */
        int v = g(rec + k * 2) + (int)lrint(d / 2.0);
        rec[k * 2] = (uint8_t)v; rec[k * 2 + 1] = (uint8_t)(v >> 8);
    }
    between = 1;
    c->ip = (uint16_t)(c->ip - (SHOWN - TOP));                 /* draw this record once more */
}

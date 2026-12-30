/* Knights of the Sky Enhanced - damage to the engine (engine_damage=1).
 * GPL-3.0-or-later.
 *
 * On the Amiga a hit can damage your engine: it then gives 80 per cent of its
 * power, and 40 after a second one. The PC version has neither. Here it can
 * be switched on. A hit that breaks nothing else (seven in eight) has one
 * chance in six to be in the engine:
 *
 *   1  damaged: no more than 80 per cent, and it misses now and then
 *   2  crippled: no more than 40 per cent, and it misses often
 *   3  dead: it stops and does not start again
 *
 * The engine of an opponent you hit can only be damaged: with less power the
 * game lets him drive on along the ground for ever. All of it is done with the
 * throttle in the record of the aeroplane (+46, 0 = engine off, 100 = full),
 * so the thrust, the sound, the instruments and the pull of a rotary engine
 * follow by themselves. Not head to head: the other computer would not know. */
#include <stdlib.h>
#include <string.h>
#include "kots.h"
#include "effects.h"

#define OBJ 0x7E
#define NOBJ 32
int engine_damage;                           /* engine_damage= */
static uint8_t state[NOBJ];                  /* 0 = whole, 1 to 3 as above */
static const int most[4] = {100, 80, 40, 0};
static int want, wrote, miss, next_miss, puffs; static int32_t last[NOBJ][3];

static int g16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }
static int32_t g32(const uint8_t *p) { return (int32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }
static void p16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static int pick(int n) { return (int)(light_dice() % (unsigned)n); }

void engine_reset(void) { memset(state, 0, sizeof state); want = wrote = -1; miss = next_miss = puffs = 0; }
int engine_state(void) { return state[0]; }

/* aeroplane i was hit and nothing else broke. What has become of its engine, 0 = nothing */
int engine_hit(int i, int me) {
    if (!engine_damage || i < 0 || i >= NOBJ || state[i] >= (i == me ? 3 : 1) || pick(6)) return 0;
    if (i == me) next_miss = 6;
    return ++state[i];
}

/* once in a round */
void engine_round(Machine *m, uint8_t *records, int me) {
    if (!engine_damage) return;
    puffs++;
    for (int i = 0; i < NOBJ; i++) {
        uint8_t *r = records + i * OBJ;
        int kind = g16(r), t = g16(r + 0x46), s = state[i];
        if (!s) continue;
        if (kind != (i == me ? 0 : 1)) { state[i] = 0; continue; }     /* somebody else has this record now */
        if (g16(r + 0x48) == 2) continue;                            /* crashed */
        if (i != me) {
            if (t > most[s]) p16(r + 0x46, most[s]);
        } else if (g16(r + 0x74) && s < 3) { wrote = want = t; miss = 0; }      /* the automatic landing: the game leads it down along a line */
        else {
            if (g16(r + 0x74)) {             /* but not without an engine. The game stops it like this too */
                p16(r + 0x74, 0);
                damage_say(m, "No Automatic Landing", "With a Dead Engine");
            }
            if (t != wrote) {                /* the player moved it */
                int by = t - wrote;
                want = wrote > 0 && miss && (by == 10 || by == -10) ? want + by : t;
                if (t == 0) miss = 0;
            }
            if (want > most[s]) want = most[s];
            if (t > 0 && s < 3) {
                if (miss) miss--;
                else if (--next_miss <= 0) { miss = 3 + pick(4); next_miss = s == 1 ? 90 + pick(120) : 25 + pick(45); }
            } else miss = 0;
            int v = miss && want > 10 ? 10 : want;
            if (v != t) p16(r + 0x46, v);
            if (s == 3 && t == 30 && !wrote) damage_say(m, "Your Engine Is Dead:", "It Won't Start");
            wrote = v;
        }
        /* smoke, just behind where it is seen now: that is on the way from the last round to this one */
        int32_t at[3];
        for (int a = 0; a < 3; a++) {
            int32_t p = g32(r + 8 + a * 4) >> 3, d = p - last[i][a];
            at[a] = last[i][a] - (abs(d) < 60 ? d : 0); last[i][a] = p;
        }
        if (at[1] > 14 && (s > 1 || (i == me && miss) || (puffs & 1))) effects_puff(m, at[0], at[1], at[2], s > 1 || (i == me && miss));
    }
}

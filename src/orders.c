/* Knights of the Sky Enhanced - the time of a mission. GPL-3.0-or-later.
 *
 * The orders of a mission in the campaign have a date. On the Amiga they have
 * a time as well, made up for each mission, and the colour of the sky goes
 * with it. The PC version has no time. Here it gets one: most missions are by
 * day, some at daybreak and some at dusk, when the sun rises and sets over
 * the front in that month. light.c gives the flight that light.
 *
 * GAME.EXE writes "Orders: " and the date into a text of 34 bytes in the
 * frame, [bp-22], and then draws that in the middle of a narrow box. With a
 * time behind it "Orders: " no longer fits, so it goes, as on the Amiga. */
#include <stdio.h>
#include <string.h>
#include "kots.h"
#include "light.h"

static uint32_t base; static double looked;
static int kind, given;                 /* of the last orders */

/* minutes after midnight, in the middle of the month (Greenwich time) */
static const int rises[12] = {465, 425, 370, 300, 250, 225, 240, 280, 325, 370, 420, 460};
static const int sets[12] = {980, 1030, 1075, 1125, 1170, 1200, 1195, 1145, 1080, 1015, 965, 945};

static uint16_t rd(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static int has(const uint8_t *p, const char *s, int n) {   /* '?' = anything */
    for (int i = 0; i < n; i++) if (s[i] != '?' && p[i] != (uint8_t)s[i]) return 0;
    return 1;
}

void orders_program(Machine *m, const char *name, uint16_t seg) {
    m->cpu.hook_lin[ORDERS_HOOK] = 0;
    base = !strcmp(name, "GAME.EXE") ? (uint32_t)seg << 4 : 0;
    if (base) given = 0;
    looked = 0;
}

/* GAME.EXE unpacks itself: look until it is there */
void orders_look(Machine *m) {
    if (!base || m->cpu.hook_lin[ORDERS_HOOK] || m->time_us < looked) return;
    looked = m->time_us + 100e3;
    for (uint32_t i = base + 0x9000; i < base + 0xD000 && i < 0x9F000; i++)
        if (has(m->mem + i, "\xB8??\x50\x8D\x46\xDE\x50\x9A????\x83\xC4\x04\x8D\x46\xC6\x50\xB8??\x50\x9A????\x83\xC4\x04\x50\x8D\x46\xDE\x50\x9A????\x83\xC4\x04\x8D\x46\xDE", 48)) {
            m->cpu.hook_lin[ORDERS_HOOK] = i + 45;
            if (m->cpu.hook_n <= ORDERS_HOOK) m->cpu.hook_n = ORDERS_HOOK + 1;
            return;
        }
}

/* the text is complete */
void orders_hook(Machine *m) {
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    CPU *c = &m->cpu;
    uint32_t at = ((uint32_t)c->s[SS] << 4) + (uint16_t)(CPU_W(c, BP) - 0x22);
    if (at + 0x22 > 0xA0000) return;
    char text[40];
    memcpy(text, m->mem + at, 0x22); text[0x22] = 0;
    if (strncmp(text, "Orders: ", 8)) return;
    const char *date = text + 8, *mon = NULL;
    for (int i = 0; i < 12; i++) if (!strncmp(date, months + i * 3, 3)) mon = months + i * 3;
    int month = mon ? (int)(mon - months) / 3 : 5;
    uint32_t r = light_dice() % 100, s = light_dice();
    int minutes;
    kind = r < 70 ? 0 : r < 85 ? 1 : 2;
    if (kind == 1) minutes = rises[month] + (int)(s % 41);
    else if (kind == 2) minutes = sets[month] - (int)(s % 41);
    else { int from = rises[month] + 120; minutes = from + (int)(s % (unsigned)(sets[month] - 120 - from)); }
    minutes -= minutes % 5;
    given = 1;
    if (!light_by_orders()) return;
    int hour = minutes / 60 % 12;
    char out[48];
    int n = snprintf(out, sizeof out, "%s  %d:%02d %s", date, hour ? hour : 12, minutes % 60, minutes < 720 ? "AM" : "PM");
    if (n < 0x22) memcpy(m->mem + at, out, (size_t)n + 1);
    machine_logf(m, 0, "orders: %s, light %d\n", out, kind);
}

int orders_light(const Machine *m) { (void)m; return given ? kind : 0; }

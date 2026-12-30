/* Knights of the Sky Enhanced - what was hit. GPL-3.0-or-later.
 *
 * One hit in eight breaks something: the routine at 40C6 (GOG's build) sets a
 * bit in +7C of the aeroplane's record, and from then on the controls do less
 * (3FE1). The nine bits: no more left / right with the ailerons, up / down
 * with the elevator, left / right with the rudder; or ailerons, elevator or
 * rudder that move one degree at most. The game has a message for each, but
 * shows it for ten rounds (0.8 s), and the next harmless bullet replaces it
 * sooner than that. Of an opponent it only says that you hit him.
 *
 * Here the message tells what no longer works, and whether it was a bullet or
 * a shell; it stays for three seconds, and harmless hits do not replace it.
 * For an opponent it tells which part broke. Nothing about the damage itself
 * is changed: only the texts, which are written over the game's own nine in
 * its data (the program reads those again for each flight). */
#include <stdio.h>
#include <string.h>
#include "host.h"
#include "kots.h"

#define OBJ 0x7E
#define NOBJ 32
#define SLOT 128
#define SHOWN 3e6                            /* microseconds */
int damage_reports = 1;

static uint16_t v_text, v_table, t_light, t_winged, slot[3], obj, v_player;   /* +2 of v_text: the text being shown, +4: rounds left */
static int at, flak, them = -1, had, mine, i_had; static uint8_t *data;
static double until;

static const char *const lost[9] = {
    "Left Aileron Gone: Can't Roll Left", "Right Aileron Gone: Can't Roll Right",
    "Elevator Cable Cut: Can't Pull Up", "Elevator Cable Cut: Can't Push Down",
    "Rudder Cable Cut: No Left Rudder", "Rudder Cable Cut: No Right Rudder",
    "Ailerons Wrecked: Hardly Any Roll", "Elevator Wrecked: Hardly Any Pitch", "Rudder Wrecked: Hardly Any Yaw"};
static const char *const part[9] = {
    "Left Aileron", "Right Aileron", "Elevator", "Elevator", "Rudder", "Rudder", "Ailerons", "Elevator", "Rudder"};

static uint16_t g16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void p16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static int has(const uint8_t *p, const char *s, int n) {   /* '?' = anything */
    for (int i = 0; i < n; i++) if (s[i] != '?' && p[i] != (uint8_t)s[i]) return 0;
    return 1;
}

/* once per flight, when the program has unpacked itself; base 0 = it is gone */
void damage_look(Machine *m, uint32_t base, uint16_t records) {
    const uint8_t *c = m->mem + base;
    uint32_t hit = 0, wing = 0;
    m->cpu.hook_lin[DAMAGE_HOOK] = 0;
    v_text = 0; slot[0] = 0; them = -1; mine = 0; until = 0; at = 0; obj = records; data = 0;
    engine_reset();
    if (!base) return;
    for (uint32_t i = 0x2000; i < 0x5000; i++) {
        if (has(c + i, "\x83\x3F\0\x75\x0C\x8B\x5E\xFE\xD1\xE3\x8B\x87??\xA3??\xEB\x0E\x8B\x5E\x06\x83\x3F\0\x75\x06\xC7\x06????", 33)) hit = i;
        if (has(c + i, "\xA1??\x39\x47\x48\x74\x03\xE9??\x8B\x5E\xE8\x83\x7F\x68\x24\x75\x08\xC7\x06????\xEB", 27)) wing = i;
    }
    if (!hit || !wing || !has(c + hit - 0x33, "\x55\x8B\xEC\x83\xEC\x02\x9A", 7)) return;
    v_table = g16(c + hit + 12); v_text = g16(c + hit + 15); t_light = g16(c + hit + 31);
    v_player = g16(c + wing + 1); t_winged = g16(c + wing + 24);
    if (g16(c + hit + 29) != v_text || g16(c + wing + 22) != v_text) { v_text = 0; return; }
    m->cpu.hook_lin[DAMAGE_HOOK] = base + hit - 0x33;
}

/* where the nine texts are: one piece of the data, 400 bytes */
static int room(const uint8_t *ds) {
    uint16_t lo = 0xFFFF, hi = 0;
    if (slot[0]) return 1;
    for (int i = 0; i < 9; i++) {
        uint16_t p = g16(ds + (uint16_t)(v_table + i * 2));
        if (p < 0x100 || p > 0xFE00 || ds[p] != 0x93) return 0;
        if (p < lo) lo = p;
        if (p > hi) hi = p;
    }
    if (hi - lo > 1000 || hi + strlen((const char *)ds + hi) < lo + 2u + 3 * SLOT) return 0;
    for (int k = 0; k < 3; k++) {
        slot[k] = (uint16_t)(lo + 2 + k * SLOT);
        for (int i = 0; i < 9; i++) if (g16(ds + (uint16_t)(v_table + i * 2)) == slot[k]) slot[k]++;
    }
    return 1;
}

static void say(uint8_t *ds, const char *a, const char *b) {   /* another place each time: that is how the game sees a new text */
    at = (at + 1) % 3;
    snprintf((char *)ds + slot[at], SLOT - 1, "\x93%s\n\x93%s", a, b);
    p16(ds + v_text, slot[at]);
}
static int ours(uint16_t p) { return p == slot[0] || p == slot[1] || p == slot[2]; }

/* a hit: at the start of the routine, still in the frame of who called it */
void damage_hook(Machine *m) {
    CPU *c = &m->cpu;
    uint32_t dl = (uint32_t)c->s[DS] << 4, sl = (uint32_t)c->s[SS] << 4;
    if (!v_text || dl + 0x10000 > 0xA0000 || sl + 0x10000 > 0xA0000) return;
    const uint8_t *ds = m->mem + dl, *ss = m->mem + sl, *back = m->mem + ((uint32_t)c->s[CS] << 4) + g16(ss + CPU_W(c, SP));
    int rec = (uint16_t)(g16(ss + (uint16_t)(CPU_W(c, SP) + 4)) - obj), me = g16(ds + v_player);
    int shell = has(back, "\x83\xC4\x02\x8B\x5E?\xC7\x47\x58\0\0", 11);
    if (rec % OBJ || rec / OBJ >= NOBJ) return;
    if (rec / OBJ == me) { flak = shell; if (!mine) i_had = g16(ds + (uint16_t)(obj + rec + 0x7C)); mine = 1; return; }
    if (shell || g16(ds + (uint16_t)(obj + rec)) != 1) return;   /* 1: an aeroplane, 4: a balloon */
    int from = (uint16_t)(g16(ss + (uint16_t)(CPU_W(c, BP) - 0x2A)) - obj);   /* the bullet */
    if (from % OBJ || from / OBJ >= NOBJ || g16(ds + (uint16_t)(obj + from + 0x48)) != me) return;
    if (them != rec) had = g16(ds + (uint16_t)(obj + rec + 0x7C));
    them = rec;
}

void damage_say(Machine *m, const char *a, const char *b) {
    if (damage_reports && data && v_text && room(data)) { say(data, a, b); until = m->time_us + SHOWN; return; }
    char s[100];                             /* the game's own texts have to stay as they are */
    snprintf(s, sizeof s, "%s %s", a, b);
    host_status(s);
}

/* hits that broke nothing else: the engine? */
static int engines(Machine *m, const uint8_t *ds) {
    int me = g16(ds + v_player), n, told = 0;
    if (them >= 0 && g16(ds + (uint16_t)(obj + them + 0x7C)) == had && engine_hit(them / OBJ, me)) {
        damage_say(m, "You Winged 'em!", "Engine Damaged");
        them = -1; told = 1;
    }
    if (mine && g16(ds + (uint16_t)(obj + me * OBJ + 0x7C)) == i_had && (n = engine_hit(me, me))) {
        damage_say(m, flak ? "Hit by Flak!" : "You've Been Hit!", n == 1 ? "Engine Damaged: Less Power" : n == 2 ? "Engine Crippled: Hardly Any Power" : "Engine Dead: Find a Place to Land");
        told = 1;
    }
    mine = 0;
    return told;
}

/* once in a round, before the picture is drawn */
void damage_round(Machine *m, uint8_t *ds) {
    data = ds;
    if (!v_text) return;
    if (engine_damage && flight_alone(m, smooth_base())) {
        int told = engines(m, ds);
        engine_round(m, ds + obj, g16(ds + v_player));
        if (told) return;
    }
    mine = 0;
    if (!damage_reports) { them = -1; return; }
    if (!room(ds)) return;
    uint16_t text = g16(ds + v_text), shown = g16(ds + v_text + 2);
    double now = m->time_us;
    int broke = 0;
    if (them >= 0) { broke = g16(ds + (uint16_t)(obj + them + 0x7C)) & ~had; them = -1; }
    if (text == t_winged && broke) {
        int b = 0;
        while (b < 8 && !(broke >> b & 1)) b++;
        char s[60];
        snprintf(s, sizeof s, "%s Damaged", part[b]);
        say(ds, "You Winged 'em!", s);
        until = now + SHOWN;
        return;
    }
    if (text != shown) {
        const char *by = flak ? "Hit by Flak!" : "You've Been Hit!";
        for (int i = 0; i < 9; i++) if (text == g16(ds + (uint16_t)(v_table + i * 2))) {
            say(ds, by, lost[i]);
            until = now + SHOWN;
            return;
        }
        if (text == t_light || text == t_winged) {
            if (ours(shown) && now < until) p16(ds + v_text, shown);   /* a harmless hit: the other text is worth more */
            else if (text == t_light && flak) { say(ds, by, "But Not Seriously..."); until = 0; }
            text = g16(ds + v_text);
        }
    }
    if (ours(text) && text == shown && now < until && (int16_t)g16(ds + v_text + 4) < 2) p16(ds + v_text + 4, 2);
}

/* Knights of the Sky Enhanced - the mouse points at the buttons of the menus.
 * GPL-3.0-or-later.
 *
 * The game takes a mouse for a kind of joystick: a push moves the light one
 * button on. Its menu library does keep the rectangle of every button, though,
 * and a queue of events in which "light button n" exists. So the pointer of
 * Windows lights the button under it and the left button chooses it (Enter).
 * The right one is Escape, except where that does more than go back.
 *
 * ID, GAME and DS have that library (offsets from "mov ax,[count]" in the
 * routine that looks for a button at a point, the same in all versions):
 *   buttons of 18 bytes: flags (1 = not now), x0, y0, x1, y1, neighbours
 *   +1F7 "is the queue empty", asked all the time: the hook
 *   events: 0, key   5, number of a button among those that count now
 * The menus of FLIGHT (after a replay, head to head) are texts with codes:
 *   8B n 07 0C = colour of button n when lit, 8F w h = box at this place
 *   [bp+0E] = the lit button, [bp-4] = 1 when it is chosen */
#include <string.h>
#include "game.h"
#include "host.h"
#include "kots.h"

enum { NONE, TITLE, MENUS, FLIGHT };
static int where = MENUS, id_exe; static double looked, flight_menu;
static uint16_t v_count, v_items, v_cur, v_rd, v_wr, v_queue;
static int px, py, moved, held, click, back; static double pressed;
static struct { int id, x, y, w, h; } box[16]; static int nbox, text;

static uint16_t rd(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void wr(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* from GameInfo.program_loaded */
void mouse_program(Machine *m, const char *name) {
    where = !strcmp(name, "FLIGHT.EXE") ? FLIGHT : !strcmp(name, "TITLE.EXE") ? TITLE :
            !strcmp(name, "ID.EXE") || !strcmp(name, "GAME.EXE") || !strcmp(name, "DS.EXE") ? MENUS : NONE;
    id_exe = !strcmp(name, "ID.EXE");
    m->cpu.hook_lin[MOUSE_HOOK] = m->cpu.hook_lin[MOUSE_HOOK + 1] = 0;
    looked = 0; flight_menu = -1e9; moved = click = back = 0; nbox = 0; text = -1;
}

/* from GameInfo.mouse_menu: 1 = the pointer points, 0 = as in flight */
int mouse_menu(const Machine *m) { return where != FLIGHT || m->time_us < flight_menu + 300e3; }

/* from GameInfo.mouse_at: the place in the picture (0..1) and the buttons */
void mouse_at(Machine *m, double fx, double fy, int buttons) {
    int x = (int)(fx * 320), y = (int)(fy * 200);
    if (x != px || y != py) { px = x; py = y; moved = 1; }
    int down = buttons & ~held, up = held & ~buttons;
    held = buttons;
    if (where == TITLE) {                    /* on release, as with the joystick (title.c) */
        if (up & 3) { machine_key(m, 0x01, 0, 1); machine_key(m, 0x01, 0, 0); }
        return;
    }
    if (down & 1) click = 1; else if (down & 2) back = 1;
    if (down & 3) pressed = m->time_us;
}

static int is_library(const uint8_t *p) {
    static const uint8_t mul[] = {0xB8, 0x12, 0x00, 0xF7, 0x6E};
    return p[0] == 0xA1 && p[3] == 0x39 && p[4] == 0x46 && !memcmp(p + 0xB, mul, sizeof mul) && p[0x13] == 0xF6 && p[0x14] == 0x87 && p[0x17] == 1 &&
           p[0x177] == 0xA3 && p[0x1F7] == 0xA1 && p[0x1FA] == 0x39 && p[0x1FB] == 0x06 && p[0x1FE] == 0x74 &&
           p[0x2B0] == 0xD1 && p[0x2B1] == 0xE0 && p[0x2B2] == 0xD1 && p[0x2B4] == 0x05;
}
static const uint8_t sel[] = {0x83, 0x7E, 0x0C, 0x00, 0x7E, 0x5F, 0x83, 0x7E, 0xFA, 0x00, 0x74, 0x09, 0xF6, 0x46, 0x0E, 0x0F};
static const uint8_t box_[] = {0x8B, 0x5E, 0x0A, 0x8A, 0x47, 0x01, 0x2A, 0xE4, 0x50, 0x8A, 0x07, 0x50, 0xFF, 0x76, 0xF6, 0xFF, 0x76, 0xF8, 0xFF, 0x36};

/* from GameInfo.tick: the programs unpack themselves first */
void mouse_look(Machine *m) {
    uint32_t *hook = m->cpu.hook_lin + MOUSE_HOOK;
    if (m->cpu.hook_n <= MOUSE_HOOK + 1) m->cpu.hook_n = MOUSE_HOOK + 2;
    if ((click || back) && m->time_us > pressed + 500e3) click = back = 0;       /* nobody asked */
    if ((where != MENUS && where != FLIGHT) || m->time_us < looked + 100e3) return;
    looked = m->time_us;
    if (where == MENUS) {
        if (hook[0] && is_library(m->mem + hook[0] - 0x1F7)) return;
        hook[0] = 0;
        for (uint32_t i = 0x600; i < 0x9FC00; i++) {
            const uint8_t *p = m->mem + i;
            if (*p != 0xA1 || !is_library(p)) continue;
            v_count = rd(p + 1); v_items = rd(p + 0x15); v_cur = rd(p + 0x178);
            v_rd = rd(p + 0x1F8); v_wr = rd(p + 0x1FC); v_queue = rd(p + 0x2B5);
            hook[0] = i + 0x1F7;
            return;
        }
        return;
    }
    if (hook[0] && hook[1] && !memcmp(m->mem + hook[0], sel, sizeof sel) && !memcmp(m->mem + hook[1], box_, sizeof box_)) return;
    hook[0] = hook[1] = 0;
    for (uint32_t i = 0x600; i < 0x9FC00; i++) {
        if (m->mem[i] == sel[0] && !memcmp(m->mem + i, sel, sizeof sel)) hook[0] = i;
        if (m->mem[i] == box_[0] && !memcmp(m->mem + i, box_, sizeof box_)) hook[1] = i;
    }
}

static void push(uint8_t *ds, int type, int v) {
    int w = (int16_t)rd(ds + v_wr), next = w + 1 >= 20 ? 0 : w + 1;
    if (w < 0 || w > 19 || next == rd(ds + v_rd)) return;
    wr(ds + (uint16_t)(v_queue + w * 4), type); wr(ds + (uint16_t)(v_queue + w * 4 + 2), v);
    wr(ds + v_wr, next);
}

static void library(Machine *m, uint8_t *ds) {
    int n = rd(ds + v_count), live = 0, at = -1;
    if (!moved && !click && !back) return;
    for (int i = 0; i < n && i < 30; i++) {
        const uint8_t *p = ds + (uint16_t)(v_items + i * 18);
        if (p[0] & 1) continue;
        if (at < 0 && px >= (int16_t)rd(p + 2) && py >= (int16_t)rd(p + 4) && px <= (int16_t)rd(p + 6) && py <= (int16_t)rd(p + 8)) at = live;
        live++;
    }
    if ((moved || click) && at >= 0 && at != rd(ds + (id_exe ? 0x168 : v_cur))) push(ds, 5, at);
    if (click && at < 0) list_click(px, py);
    /* a picture without buttons waits for a key; where a name is typed the
     * buttons are there, but none counts: Enter is left to the keyboard */
    if (click && (at >= 0 || !n)) push(ds, 0, 0x1C0D);
    /* not in a menu on its own: Escape does nothing there, or erases a pilot */
    if (back && (!n || live < n)) push(ds, 0, 0x011B);
    moved = click = back = 0;
}

void mouse_hook(Machine *m, int k) {
    CPU *c = &m->cpu;
    uint8_t *ds = m->mem + ((uint32_t)c->s[DS] << 4), *f = m->mem + ((uint32_t)c->s[SS] << 4);
    uint16_t bp = CPU_W(c, BP);
    if (where == MENUS) { if (!k) library(m, ds); return; }
    if (where != FLIGHT) return;
    if (k) {                                 /* a box is drawn */
        const uint8_t *p = ds + (uint16_t)(rd(f + (uint16_t)(bp + 0xA)) - 5);
        if (p[0] != 0x8B || p[4] != 0x8F) return;
        int i = 0;
        while (i < nbox && box[i].id != p[1]) i++;
        if (i == 16) return;
        if (i == nbox) nbox++;
        box[i].id = p[1]; box[i].w = p[5]; box[i].h = p[6];
        box[i].x = (int16_t)rd(f + (uint16_t)(bp - 8)); box[i].y = (int16_t)rd(f + (uint16_t)(bp - 10));
        return;
    }
    if (text != rd(f + (uint16_t)(bp + 0xA))) { text = rd(f + (uint16_t)(bp + 0xA)); nbox = 0; }     /* another menu */
    if (m->time_us > flight_menu + 300e3) moved = click = 0;                    /* it has just come up */
    flight_menu = m->time_us;
    for (int i = 0; i < nbox && (moved || click); i++)
        if (px >= box[i].x && px < box[i].x + box[i].w && py >= box[i].y && py < box[i].y + box[i].h) {
            wr(f + (uint16_t)(bp + 0xE), box[i].id);
            if (click) wr(f + (uint16_t)(bp - 4), 1);
            break;
        }
    if (nbox) moved = click = back = 0;
}

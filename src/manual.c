/* Knights of the Sky Enhanced - F1 opens the player's own manual at the
 * question about the squadron insignia (ID.EXE). GPL-3.0-or-later.
 *
 * The question itself is not touched: the player looks the answer up. Up and
 * down walk through its list of squadrons, see below. The
 * manual is not included; Steam's copy has it as Manual.pdf in the game's
 * folder. In that scan the insignia start at page 61 of the PDF (page 62 in
 * print). Programs known to take a page number get it, others just open the
 * file. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "hle.h"
#include "kots.h"

static char manual[1024];                    /* manual= */
static int page = 61;                        /* manual_page= */
static int asking, hint; static double since, shown;

/* GOG's copy comes with a question that takes any answer: GOG has switched the
 * check off in its own ID.EXE. Only for that very file the screen, which does
 * nothing there, is passed by itself: Select is pressed on whatever line is
 * lit. All other copies ask as ever, and there this changes nothing. */
#define CRC_ID_GOG 0x2167A61Fu
static int skip_gog = 1, skipping;            /* skip_gog_question= */

void manual_ini_write(FILE *f) {
    fprintf(f,
        "; The manual, which F1 opens at the question about the squadron insignia. Empty =\n"
        "; Manual.pdf next to this program, in the game folder or the two folders above it\n"
        "manual=%s\n"
        "; The page of the PDF where the insignia start (61 in the manual of the Steam copy)\n"
        "manual_page=%d\n"
        "; Only GOG's copy: 1 = pass the question by itself, as any answer is good there\n"
        "; (default), 0 = show it. The copies of Steam and on disk always ask\n"
        "skip_gog_question=%d\n", manual, page, skip_gog);
}
int manual_ini_read(const char *k, const char *v) {
    if (!strcmp(k, "manual")) snprintf(manual, sizeof manual, "%s", v);
    else if (!strcmp(k, "skip_gog_question")) skip_gog = atoi(v) != 0;
    else if (!strcmp(k, "manual_page")) { page = atoi(v); if (page < 1) page = 1; }
    else return 0;
    return 1;
}

static int there(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }

static int find(const Machine *m, char *out, size_t n) {
    static const char *const names[] = {"Manual.pdf", "manual.pdf", "MANUAL.PDF"};
    static const char *const below[] = {"", "/..", "/../_manual", "/../..", "/_manual"};
    if (manual[0]) { snprintf(out, n, "%s", manual); return there(out); }
    for (int i = 0; i < 3; i++) { host_path(names[i], out, n); if (there(out)) return 1; }
    for (int d = 0; d < 5; d++)
        for (int i = 0; i < 3; i++) { snprintf(out, n, "%s%s/%s", m->gamedir, below[d], names[i]); if (there(out)) return 1; }
    return 0;
}

#if defined(KOTS_WINDOW) && defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>
static int has(const wchar_t *s, const wchar_t *part) { return StrStrIW(s, part) != NULL; }
static int open_file(const char *path) {
    wchar_t w[1400], full[1400], exe[1024] = L"", url[4400], args[4600] = L"";
    DWORD n = 1024, un = 4300;
    /* the core's paths are UTF-8 or in the system's code page */
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, w, 1400) && !MultiByteToWideChar(CP_ACP, 0, path, -1, w, 1400)) return 0;
    if (!GetFullPathNameW(w, 1400, full, NULL)) return 0;
    if (AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, L".pdf", L"open", exe, &n) == S_OK) {
        const wchar_t *name = PathFindFileNameW(exe);
        if (has(name, L"msedge") || has(name, L"chrome") || has(name, L"firefox") || has(name, L"brave") || has(name, L"vivaldi") || has(name, L"opera")) {
            if (UrlCreateFromPathW(full, url, &un, 0) == S_OK) _snwprintf(args, 4600, L"\"%ls#page=%d\"", url, page);
        } else if (has(name, L"acro") || has(name, L"foxit") || has(name, L"pdfxedit")) _snwprintf(args, 4600, L"/A \"page=%d\" \"%ls\"", page, full);
        else if (has(name, L"sumatra")) _snwprintf(args, 4600, L"-page %d \"%ls\"", page, full);
        args[4599] = 0;
        if (args[0] && (INT_PTR)ShellExecuteW(NULL, NULL, exe, args, NULL, SW_SHOWNORMAL) > 32) return 1;
    }
    return (INT_PTR)ShellExecuteW(NULL, L"open", full, NULL, NULL, SW_SHOWNORMAL) > 32;
}
#elif defined(KOTS_WINDOW)
#include <SDL3/SDL.h>
static int open_file(const char *path) { char u[1500]; snprintf(u, sizeof u, "file://%s", path); return SDL_OpenURL(u); }
#else
static int open_file(const char *path) { fprintf(stderr, "[manual] %s page %d\n", path, page); return 1; }
#endif

/* ---- up and down in the list of squadrons
 *
 * The game only has buttons, side by side: Previous, Next and Select. Up and
 * down (arrow keys, the gamepad's stick and cross, a joystick) now walk through
 * the list; Select is then lit, so that Enter or the fire button takes the
 * chosen one. Left and right still go along the buttons, but from here too:
 * the game itself often counts one push of the stick as two.
 *
 * ID.EXE 01F8, the top of its loop (the same in all versions):
 *   [bp-6] line in the list, 0-15   [bp-8] last key, 0FFFFh = none; any key
 *   draws the buttons and the list again   DS:0168 lit button, 2 = Select */
#define T_NONE 0xFFFF
#define LIST_Y 19
typedef struct { int key, pad, last, steps; double next; } Way;
static int line_to = -1;                     /* a line that was clicked */
static Way across, along; static double list_looked;       /* the buttons, the list */

static int g16(const uint8_t *p) { return p[0] | p[1] << 8; }
static void p16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static void walk(const Machine *m, Way *w, int stick) {
    int dir = w->key ? w->key : w->pad ? w->pad : stick;
    if (dir != w->last) { w->last = dir; if (dir) { w->steps += dir; w->next = m->time_us + 400e3; } }
    else if (dir && m->time_us >= w->next) { w->steps += dir; w->next = m->time_us + 120e3; }
}

/* the directions of the stick, the cross and the keys, and the game sees a
 * stick at rest (joy_menu_tap in the core) */
static void ways(Machine *m) {
    float x = m->joy_axis[0], y = m->joy_axis[1];
    int lie = fabsf(x) >= fabsf(y);
    walk(m, &across, lie && fabsf(x) > 0.5f ? (x < 0 ? -1 : 1) : 0);
    walk(m, &along, !lie && fabsf(y) > 0.5f ? (y < 0 ? -1 : 1) : 0);
    for (int a = 0; a < 2; a++) m->jm_dir[a] = m->joy_axis[a] > 0.5f ? 1 : m->joy_axis[a] < -0.5f ? -1 : 0;
    m->jm_left = 0; m->jm_next_us = 1e18;
}

/* ---- all other menus
 *
 * They look at the joystick only once in 0.15 s, so that a push was often
 * missed or counted twice. They take the arrow keys as well, and never lose
 * one: a push of the stick or the cross is passed on as such a key. */
static int menus;

static void tap(Machine *m, int sc) { machine_key(m, sc, 1, 1); machine_key(m, sc, 1, 0); }

static void menu_look(Machine *m) {
    ways(m);
    for (; across.steps < 0; across.steps++) tap(m, 0x4B);
    for (; across.steps > 0; across.steps--) tap(m, 0x4D);
    for (; along.steps < 0; along.steps++) tap(m, 0x48);
    for (; along.steps > 0; along.steps--) tap(m, 0x50);
}

static void list_look(Machine *m) {
    static const uint8_t code[] = {0x8B, 0x46, 0xF8, 0x3D, 0xFF, 0xFF, 0x74, 0x57, 0x3D, 0x1B, 0x01, 0x74, 0x52, 0x3D, 0x0D, 0x1C};
    uint32_t at = m->cpu.hook_lin[LIST_HOOK];
    if (m->cpu.hook_n <= LIST_HOOK) m->cpu.hook_n = LIST_HOOK + 1;
    if (skipping > 1) return;
    if (!at || memcmp(m->mem + at, code, sizeof code)) {
        m->cpu.hook_lin[LIST_HOOK] = 0;
        if (m->time_us < list_looked + (skipping ? 10000 : 100000)) return;
        list_looked = m->time_us;
        for (uint32_t i = 0x600; i < 0x9FF00; i++)
            if (m->mem[i] == code[0] && !memcmp(m->mem + i, code, sizeof code)) { m->cpu.hook_lin[LIST_HOOK] = i; break; }
        return;
    }
    ways(m);
}

void list_hook(Machine *m) {
    CPU *c = &m->cpu;
    if (!asking) return;
    uint8_t *f = m->mem + ((uint32_t)c->s[SS] << 4), *ds = m->mem + ((uint32_t)c->s[DS] << 4);
    uint16_t bp = CPU_W(c, BP);
    if (skipping == 1) {                     /* Enter on Select, then wait at the end of the answer's animation */
        p16(ds + 0x168, 2); p16(f + (uint16_t)(bp - 8), 0x1C0D);
        m->cpu.hook_lin[LIST_HOOK] += 0x3C1 - 0x1F8;
        skipping = 2;
        return;
    }
    if (skipping) { p16(f + (uint16_t)(bp - 6), g16(f + (uint16_t)(bp - 0x0E))); return; }   /* its 18 steps are over */
    if (!along.steps && !across.steps && line_to < 0) return;
    if (g16(f + (uint16_t)(bp - 8)) != T_NONE) return;          /* the game has a key of its own first */
    int line = (int16_t)g16(f + (uint16_t)(bp - 6)), button = (int16_t)g16(ds + 0x168);
    int to = line + along.steps, lit = along.steps ? 2 : button + across.steps;
    if (line_to >= 0) { to = line_to; lit = 2; }
    along.steps = across.steps = 0; line_to = -1;
    to = to < 0 ? 0 : to > 15 ? 15 : to;
    lit = lit < 0 ? 0 : lit > 2 ? 2 : lit;
    if (line < 0 || line > 15 || button < 0 || button > 2 || (to == line && lit == button)) return;
    p16(f + (uint16_t)(bp - 6), to);
    p16(f + (uint16_t)(bp - 8), 0x4800);
    p16(ds + 0x168, lit);
}

/* from mouse.c: a click in the list, 16 lines of 8 pixels. 1 = it was */
int list_click(int x, int y) {
    if (!asking || x < 10 || x > 143 || y < LIST_Y || y >= LIST_Y + 128) return 0;
    line_to = (y - LIST_Y) / 8;
    return 1;
}

/* a press counts at once, also when it is over before the next tick */
static void press(const Machine *m, Way *w, int *held, int d, int down) {
    if (!down) { if (*held == d) *held = 0; return; }
    if (*held == d) return;
    *held = d;
    if (w->last != d) { w->last = d; w->steps += d; w->next = m->time_us + 400e3; }
}

/* from GameInfo.key_filter: 1 = the key was for us */
int list_key(Machine *m, int sc, int down) {
    Way *w = sc == 0x48 || sc == 0x50 ? &along : &across;
    int d = sc == 0x48 || sc == 0x4B ? -1 : sc == 0x50 || sc == 0x4D ? 1 : 0;
    if (!asking || !d) return 0;
    press(m, w, &w->key, d, down);
    return 1;
}

/* from GameInfo.pad: the cross. In flight it has keys of its own (ini
 * [gamepad]), except in the flight program's menus, such as after a replay.
 * A release goes where the press went. */
int list_pad(Machine *m, int button, int down) {
    static int ours;
    static const uint8_t key[4] = {0x48, 0x50, 0x4B, 0x4D};
    if (button < 11 || button > 14) return 0;                    /* SDL_GAMEPAD_BUTTON_DPAD_UP, DOWN, LEFT, RIGHT */
    int bit = 1 << (button - 11), d = button & 1 ? -1 : 1, list = asking || menus;
    Way *w = button < 13 ? &along : &across;
    if (!down) {
        press(m, w, &w->pad, d, 0);
        int was = ours & bit; ours &= ~bit;
        return was != 0;
    }
    if (!list && !smooth_still(m)) return 0;
    ours |= bit;
    if (list) press(m, w, &w->pad, d, 1); else tap(m, key[button - 11]);
    return 1;
}

/* from GameInfo.program_loaded */
void manual_program(Machine *m, const char *name) {
    menus = !strcmp(name, "GAME.EXE") || !strcmp(name, "DS.EXE");
    asking = !strcmp(name, "ID.EXE"); hint = 0; since = shown = m->time_us;
    memset(&across, 0, sizeof across); memset(&along, 0, sizeof along); list_looked = 0; line_to = -1; m->cpu.hook_lin[LIST_HOOK] = 0;
    m->jm_next_us = 0;
    skipping = 0;
    if (!asking) return;
    int gog = crc_dos(m, name) == CRC_ID_GOG;          /* takes any answer: no need to point out the key */
    skipping = gog && skip_gog; hint = !gog;
}

/* from GameInfo.tick: the hint stays for the first quarter of a minute */
void manual_look(Machine *m) {
    if (asking) list_look(m); else if (menus) menu_look(m);
    if (!asking || !hint || m->time_us < shown) return;
    if (m->time_us > since + 15e6) { hint = 0; return; }
    host_status("F1 opens the manual: look up the squadron insignia");
    shown = m->time_us + 2e6;
}

/* from GameInfo.key: 1 = the key was for us */
int manual_key(Machine *m, int down, int repeat) {
    if (!asking) return 0;
    if (!down || repeat) return 1;
    char p[1400];
    hint = 0;
    if (!find(m, p, sizeof p)) host_status(manual[0] ? "The manual was not found: see manual= in the ini file" : "No Manual.pdf found: put the manual in the game folder");
    else host_status(open_file(p) ? "The manual is open: the insignia are on pages 62 to 72" : "The manual could not be opened");
    return 1;
}

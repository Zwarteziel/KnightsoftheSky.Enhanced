/* Knights of the Sky Enhanced - game profile for ZWZ.DOS.Enhanced.Core (see
 * core/game.h). GPL-3.0-or-later.
 *
 * Knights of the Sky (MicroProse, 1990/1991). KNIGHTS.COM loads the graphics
 * and sound drivers and starts the other programs in turn: SU (set-up), DS
 * (disk check), TITLE, ID (the question from the manual), GAME (menus) and
 * FLIGHT. Its options: /J joystick, /M mouse, /K keyboard only, /G<graphics>
 * (M = VGA/MCGA, E, T, C) and /A<sound> (I = IBM, N = none, T = Tandy, A =
 * AdLib, R = MT-32, E = enhanced IBM). */
#include <string.h>
#include <stdlib.h>
#include "game.h"
#include "host.h"
#include "kots.h"
#include "icon.inc"

static int colours = 1;
static int speed = 60;       /* flight_speed= */
static int in_flight;
static double quit_t;        /* when Q was pressed the first time */

/* flight_speed= as timer ticks per round of the flight model */
static const struct { int percent, ticks; } speeds[] = {{100, 3}, {75, 4}, {60, 5}, {50, 6}, {43, 7}, {38, 8}};
#define NSPEEDS ((int)(sizeof speeds / sizeof speeds[0]))
static void set_speed(int percent) {
    int best = 0;
    for (int i = 1; i < NSPEEDS; i++) if (abs(speeds[i].percent - percent) < abs(speeds[best].percent - percent)) best = i;
    speed = speeds[best].percent; round_ticks = speeds[best].ticks;
}

/* The views: 1 front, 2 back, 3 left, 4 right. For the right stick and the
 * hat: right, up-right, up, up-left, left, down-left, down, down-right,
 * forward. */
static const int look_keys[9] = {0x05, 0x05, 0x02, 0x04, 0x04, 0x03, 0x03, 0x03, 0x02};

/* gamepad: SDL_GamepadButton numbers (game code does not include SDL) */
enum { PAD_X = 2, PAD_Y = 3, PAD_BACK = 4, PAD_START = 6, PAD_LB = 9, PAD_RB = 10, PAD_UP = 11, PAD_DOWN = 12, PAD_LEFT = 13, PAD_RIGHT = 14 };

static void defaults(Config *c) {
    c->sound = 1;
    c->hires = 4;
    set_speed(60);
    strcpy(c->pad[PAD_X], "O");          /* engine on/off */
    strcpy(c->pad[PAD_Y], "U");          /* free a jammed gun */
    strcpy(c->pad[PAD_BACK], "SPACE");   /* map */
    strcpy(c->pad[PAD_START], "ALT+P");  /* pause */
    strcpy(c->pad[PAD_LB], "COMMA");     /* rudder left */
    strcpy(c->pad[PAD_RB], "PERIOD");    /* rudder right */
    strcpy(c->pad[PAD_UP], "F2");        /* tactical view */
    strcpy(c->pad[PAD_DOWN], "L");       /* land */
    strcpy(c->pad[PAD_LEFT], "F4");      /* chase plane */
    strcpy(c->pad[PAD_RIGHT], "1");      /* cockpit */
    strcpy(c->stk[2], "O");
    strcpy(c->stk[3], "2/1");
}

/* Ctrl+T: the time of day.
 * Ctrl+G: the gyroscope of rotary engines on / off. Ctrl+E: damage to the engine.
 * Ctrl+F11 / Ctrl+F12: slower / faster (the core would change the speed of
 * the processor, which is no use here) */
static int key(Machine *m, int sdl, int down, int repeat, int mods) {
    if (sdl == 58 && !(mods & 0x3C3)) return manual_key(m, down, repeat);   /* F1 without Ctrl, Shift or Alt */
    if (sdl == 10 && (mods & 0xC0) && !(mods & 0x303) && in_flight) {   /* Ctrl+G */
        if (!down || repeat) return 1;
        gyro_on = !gyro_on;
        host_ini_set("game", "gyro", gyro_on ? "1" : "0");
        host_status(gyro_status());
        return 1;
    }
    if (sdl == 8 && (mods & 0xC0) && !(mods & 0x303) && in_flight) {   /* Ctrl+E */
        if (!down || repeat) return 1;
        engine_damage = !engine_damage;
        host_ini_set("game", "engine_damage", engine_damage ? "1" : "0");
        if (!engine_damage) engine_reset();
        host_status(!engine_damage ? "Engine damage off" : !smooth_base() ? "Engine damage needs Rev. 2 of the game" : flight_alone(m, smooth_base()) ? "Engine damage on" : "Engine damage on: no effect head to head");
        return 1;
    }
    if (sdl == 23 && (mods & 0xC0) && !(mods & 0x303)) {   /* Ctrl+T */
        if (down && !repeat) light_next(in_flight);
        return 1;
    }
    if ((sdl != 68 && sdl != 69) || !(mods & 0xC0)) return 0;   /* SDL_SCANCODE_F11, F12; SDL_KMOD_CTRL */
    if (!down || repeat) return 1;
    int i = 0; while (speeds[i].percent != speed) i++;
    if (sdl == 68 && i < NSPEEDS - 1) i++;
    if (sdl == 69 && i > 0) i--;
    set_speed(speeds[i].percent);
    char t[48];
    snprintf(t, sizeof t, "%d", speed); host_ini_set("game", "flight_speed", t);
    snprintf(t, sizeof t, "Flight speed %d%%", speed); host_status(t);
    return 1;
}

static void ini_write(FILE *f, const Config *c) {
    (void)c;
    fprintf(f,
        "; Smooth motion: 1 = the aeroplanes and the view move at 60 pictures a second\n"
        "; (default), 0 = the original 20. The flight model is the same in both.\n"
        "smooth=%d\n"
        "; Speed of the flight in percent: 100, 75, 60, 50, 43 or 38. The game runs\n"
        "; faster on a faster PC, up to 100 (a 386 or better). For comparison: a 286\n"
        "; at 8 MHz comes to about 35, a fast 286 to about 60. Default 60. Ctrl+F11 and\n"
        "; Ctrl+F12 change it while you fly. Leave mips at 40\n"
        "flight_speed=%d\n"
        "; Colours of the landscape: 1 = softer earth, sea and field colours instead of\n"
        "; the hard EGA colours (default), 0 = the original colours\n"
        "colours=%d\n"
        "; Rotary engines: 1 = they act as a gyroscope, as the manual says: the aeroplane\n"
        "; pulls to one side, the nose rises in a left turn and drops in a right turn.\n"
        "; 0 = the original flight model, which does not do this (default). Ctrl+G switches\n"
        "; it while you fly\n"
        "gyro=%d\n"
        "; How strong, in per cent: 100 = normal (default), 200 = twice as strong, 0 to 300\n"
        "gyro_strength=%d\n"
        "; Repair of a rounding error in the flight model: 1 = with the stick let go the\n"
        "; aeroplane flies straight on every heading, and turns as fast to the left as to\n"
        "; the right (default). Speed and climb no longer depend on the heading either.\n"
        "; 0 = the original, which drifts\n"
        "drift_fix=%d\n"
        "; Trees, houses and other objects keep their full shape at a distance: 1 = yes\n"
        "; (default), 0 = the original, where far trees are three sticks\n"
        "far_detail=%d\n"
        "; See further: 1 = more of the land, and trees, houses and aerodromes at up to\n"
        "; about twice the distance (default), 0 = the original\n"
        "view_distance=%d\n"
        "; Low hills in open country: 1 = yes (default), 0 = no. The models are in the\n"
        "; game's own files, but only the Amiga version used them. You cannot hit them\n"
        "hills=%d\n"
        "; Trees: 1 = firs and broad-leaved trees with a trunk and a crown (default),\n"
        "; 0 = the original, two crossed triangles\n"
        "trees=%d\n"
        "; Explosions, smoke and flak: 1 = fire, smoke that rises and stays, earth and\n"
        "; water thrown up by bombs and bullets (default), 0 = the original stars\n"
        "effects=%d\n"
        "; When something of your aeroplane breaks: tell what no longer works, for three\n"
        "; seconds, and when you damage an opponent: tell which part. Only the messages\n"
        "; change. 0 = the original messages\n"
        "damage_reports=%d\n"
        "; Lorries that drive on the roads, green ones west of the front and grey ones east\n"
        "; of it, as in the Amiga version. 0 = none\n"
        "traffic=%d\n"
        "; Three bullets or a bomb destroy one of them: 1 = yes (default), 0 = they cannot\n"
        "; be hit. It does not count for a mission or your score\n"
        "traffic_hits=%d\n"
        "; Damage to the engine, not in the original: 1 = a hit can damage your engine or\n"
        "; that of an opponent. It loses power, misses and smokes; yours can stop for\n"
        "; good. 0 = off (default). Ctrl+E switches it while you fly. Not head to head\n"
        "engine_damage=%d\n", smooth_on, speed, colours, gyro_on, gyro_strength, drift_fix, far_detail, view_distance, hills, trees, effects, damage_reports, traffic, traffic_hits, engine_damage);
    fprintf(f,
        "; Version 1 of the game without its update (kots.zip): 1 = offer to download it\n"
        "; at the start (default), 0 = do not ask\n"
        "offer_update=%d\n", offer_update);
    light_ini_write(f);
    manual_ini_write(f);
    mt32_ini_write(f);
}
static int ini_read(Config *c, const char *k, const char *v) {
    (void)c;
    if (!strcmp(k, "smooth")) { smooth_on = atoi(v) != 0; return 1; }
    if (!strcmp(k, "flight_speed")) { set_speed(atoi(v)); return 1; }
    if (!strcmp(k, "drift_fix")) { drift_fix = atoi(v) != 0; return 1; }
    if (!strcmp(k, "far_detail")) { far_detail = atoi(v) != 0; return 1; }
    if (!strcmp(k, "view_distance")) { view_distance = atoi(v) != 0; return 1; }
    if (!strcmp(k, "traffic")) { traffic = atoi(v) != 0; return 1; }
    if (!strcmp(k, "traffic_hits")) { traffic_hits = atoi(v) != 0; return 1; }
    if (!strcmp(k, "engine_damage")) { engine_damage = atoi(v) != 0; return 1; }
    if (!strcmp(k, "damage_reports")) { damage_reports = atoi(v) != 0; return 1; }
    if (!strcmp(k, "effects")) { effects = atoi(v) != 0; return 1; }
    if (!strcmp(k, "trees")) { trees = atoi(v) != 0; return 1; }
    if (!strcmp(k, "hills")) { hills = atoi(v) != 0; return 1; }
    if (!strcmp(k, "gyro_strength")) { gyro_strength = atoi(v); if (gyro_strength < 0) gyro_strength = 0; if (gyro_strength > 300) gyro_strength = 300; return 1; }
    if (!strcmp(k, "gyro")) { gyro_on = atoi(v) != 0; return 1; }
    if (!strcmp(k, "colours")) { colours = atoi(v) != 0; return 1; }
    if (!strcmp(k, "offer_update")) { offer_update = atoi(v) != 0; return 1; }
    if (light_ini_read(k, v)) return 1;
    if (manual_ini_read(k, v)) return 1;
    return mt32_ini_read(k, v);
}

static void build_args(const Config *c, int joy, char *out, size_t n) {
    snprintf(out, n, "/M%s /GM /A%c", joy ? " /J" : "", mt32_start(c) ? 'R' : c->sound == 3 ? 'E' : c->sound ? 'A' : 'N');
}

static void dos_setup(Machine *m) {
    char note[160];
    int k = kots_patch(m, note, sizeof note);
    machine_logf(m, 0, "game version: %s\n", k == KOTS_REV1 ? "1 (459.01)" : k == KOTS_UNKNOWN ? "unknown" : k == KOTS_REV2 ? "Rev. 2" : "Rev. 2 (updated)");
    if (note[0]) host_status(note);
    mt32_setup(m);
}

/* The set-up program asks for the centre and the upper left of the joystick,
 * confirmed with button 1, and the lower right, confirmed with button 2. It
 * waits for the button without reading the stick, so the core's own answer
 * (joy_autocal, paced by the stick being read) does not start. */
static int cal_on, cal_step; static double cal_t; static uint64_t cal_reads;

static void calibrate(Machine *m) {
    static const float pos[3] = {0, -1, 1};
    if (m->joy_reads == cal_reads) { cal_t = m->time_us; return; }
    if (m->time_us - cal_t > 150000) { cal_step++; cal_t = m->time_us; }
    if (cal_step >= 9) { cal_on = 0; machine_joystick(m, 0, 0, -2, -2, 0); return; }
    int t = cal_step / 3;
    machine_joystick(m, pos[t], pos[t], -2, -2, cal_step % 3 == 1 ? (t == 2 ? 2 : 1) : 0);
}

static void program_loaded(Machine *m, const char *name, uint16_t seg) {
    cal_on = !strcmp(name, "SU.EXE"); cal_step = 0; cal_t = m->time_us; cal_reads = m->joy_reads;
    in_flight = !strcmp(name, "FLIGHT.EXE");
    rudder_key = 0; quit_t = 0;
    title_detach(m);
    manual_program(m, name);
    mouse_program(m, name);
    orders_program(m, name, seg);
    if (in_flight) light_flight(m);
    if (in_flight) smooth_attach(m, seg); else smooth_detach(m);
    if (!strcmp(name, "TITLE.EXE")) title_attach(m, seg);
}

/* The landscape is drawn with colours 0-15, which the game leaves at the 16
 * EGA colours, next to its own VGA tints. The cockpit uses 0, 4, 5, 7, 8 and
 * 15 of them too, so only others are changed, only in flight and only while
 * they still have the EGA value. */
static void recolour(Machine *m) {
    static const struct { uint8_t i, ega[3], rgb[3]; } tab[] = {
        {1, {0, 0, 42}, {30, 66, 112}},      /* sea, rivers */
        {2, {0, 42, 0}, {62, 112, 44}},      /* bright grass */
        {6, {42, 21, 0}, {128, 96, 60}},     /* earth of the aerodromes */
        {10, {21, 63, 21}, {112, 150, 70}},
        {14, {63, 63, 21}, {206, 188, 104}}, /* ripe fields */
    };
    for (size_t k = 0; k < sizeof tab / sizeof tab[0]; k++) {
        const uint8_t *d = m->dac[tab[k].i], *c = tab[k].rgb;
        if (memcmp(d, tab[k].ega, 3)) continue;
        uint32_t rgba = 0xFF000000u | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
        uint32_t ega = 0xFF000000u;
        for (int b = 2; b >= 0; b--) ega = ega | (uint32_t)(d[b] << 2 | d[b] >> 4) << (b * 8);
        m->palette_rgba[tab[k].i] = in_flight && colours ? rgba : ega;
    }
    /* the hills: shades of the grass (230), in colours the game leaves black */
    static const uint8_t grass[3] = {14, 24, 6};
    if (!in_flight || memcmp(m->dac[230], grass, 3)) return;
    for (int k = 0; k < HILL_SHADES; k++) {
        const uint8_t *d = m->dac[HILL_COLOUR + k];
        if (d[0] | d[1] | d[2]) continue;
        double f = .82 + .07 * k;
        uint32_t c = 0xFF000000u;
        for (int b = 0; b < 3; b++) c |= (uint32_t)((grass[b] << 2 | grass[b] >> 4) * f + .5) << (b * 8);
        m->palette_rgba[HILL_COLOUR + k] = c;
    }
    for (int k = 0; k < FX_COLOURS; k++) {
        const uint8_t *d = m->dac[FX_COLOUR + k], *c = fx_rgb[k];
        if (!(d[0] | d[1] | d[2])) m->palette_rgba[FX_COLOUR + k] = 0xFF000000u | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
    }
    for (int k = 0; k < TREE_COLOURS; k++) {
        const uint8_t *d = m->dac[TREE_COLOUR + k], *c = tree_rgb[k];
        if (!(d[0] | d[1] | d[2])) m->palette_rgba[TREE_COLOUR + k] = 0xFF000000u | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
    }
}

/* a setting changed in the settings menu; the game is held, so what the next
 * picture needs is done here */
static void menu_changed(Machine *m, const char *section, const char *k) {
    (void)section;
    if (!strcmp(k, "engine_damage") && !engine_damage) engine_reset();
    if (!strcmp(k, "mt32_volume")) mt32_volume_changed(m);
    recolour(m);
    light_palette(m, in_flight);
}

static const char *menu_note(const char *section, const char *key, const char *value) { (void)section; return mt32_note(key, value); }
static int rudder(Machine *m, float r) { (void)m; rudder_axis = in_flight ? r : 0; return 1; }

extern const GameView kots_view;

static void hook(Machine *m, int k) { if (k == MT32_HOOK) mt32_hook(m); else if (k == DAMAGE_HOOK) damage_hook(m); else if (k == ORDERS_HOOK) orders_hook(m); else if (k >= WORLD_HOOK && k < WORLD_HOOK + WORLD_HOOKS) world_hook(m, k - WORLD_HOOK); else if (k >= REPLAY_HOOK && k < REPLAY_HOOK + REPLAY_HOOKS) replay_hook(m, k - REPLAY_HOOK); else if (k == LIST_HOOK) list_hook(m); else if (k == MOUSE_HOOK || k == MOUSE_HOOK + 1) mouse_hook(m, k - MOUSE_HOOK); else if (k == GYRO_HOOK) gyro_hook(m, smooth_base(), smooth_records());
    else if (k >= EXACT_HOOK && k < EXACT_HOOK + EXACT_HOOKS) exact_hook(m, k - EXACT_HOOK, flight_alone(m, smooth_base()));
    else if (!in_flight) title_hook(m); else if (k < SMOOTH_HOOKS) smooth_hook(m, k); else hires_hook(m, k); }

static int tick(Machine *m) {
    if (cal_on) calibrate(m);
    mt32_look(m);
    manual_look(m);
    mouse_look(m);
    orders_look(m);
    if (in_flight) { smooth_look(m); smooth_slice(m); } else title_look(m);
    gyro_look(m, in_flight ? smooth_base() : 0);
    world_look(m, in_flight ? smooth_base() : 0);
    hires_look(m, in_flight ? smooth_base() : 0);
    recolour(m);
    light_palette(m, in_flight);
    return 0;
}

/* The game only knows + and - next to the digits; the numeric keypad's (and
 * with them the gamepad triggers and a throttle lever, which the core turns
 * into those) are passed on as these. */
static int key_filter(Machine *m, int sc, int ext, int down) {
    if (list_key(m, sc, down)) return 1;
    if (!ext && in_flight && sc == 0x10 && !(m->mem[0x417] & 0x0C)) {   /* Q, twice; the game knows only Alt+Q, which leaves for DOS */
        static int held;
        if (!down) { held = 0; return 1; }
        if (held) return 1;
        held = 1;
        if (quit_t > 0 && m->time_us >= quit_t && m->time_us < quit_t + 3e6) {
            quit_t = 0;
            host_status(smooth_end_flight(m) ? "Flight ended" : "Ending the flight needs Rev. 2 of the game");
        } else { quit_t = m->time_us; host_status("Press Q again to end the flight"); }
        return 1;
    }
    if (!ext && in_flight && (sc == 0x33 || sc == 0x34)) {   /* rudder: see smooth.c */
        if (down) rudder_key = sc; else if (rudder_key == sc) rudder_key = 0;
        return 1;
    }
    if (ext || !in_flight || (sc != 0x4A && sc != 0x4E)) return 0;
    machine_key(m, sc == 0x4A ? 0x0C : 0x0D, 0, down);
    return 1;
}

const GameInfo GAME = {
    .name = "Knights of the Sky Enhanced",
    .short_name = "kots",
    .exe = {"KNIGHTS.COM", NULL},
    .files_hint = ", FLIGHT.EXE and GAME.CAT",
    .original = "Knights of the Sky (1990/1991)",
    .ega_monitor = 0,
    .look_keys = look_keys,
    .args_example = "/M /J /GM /AA",
    .default_mips = 40,
    .default_fps = 0,
    .fps_by_clock = 1,
    .fps_help = "; Not used by this game: see smooth=\n",
    .mips_help = "; Speed of the emulated processor in million instructions per second (default 40).\n; The pictures get three times as much. Below about 20 it cannot draw those of\n; smooth=1 in time and the motion becomes uneven. For a slower game use flight_speed\n",
    .menu_joystick = 1,
    .icon = icon_px,
    .icon_size = icon_px_size,
    .defaults = defaults,
    .key = key,
    .ini_write = ini_write,
    .ini_older = light_older,
    .ini_read = ini_read,
    .build_args = build_args,
    .menu = kots_menu,
    .menu_changed = menu_changed,
    .menu_custom = kots_menu_custom,
    .menu_actions = kots_menu_actions,
    .menu_note = menu_note,
    .rudder = rudder,
    .dos_setup = dos_setup,
    .program_loaded = program_loaded,
    .addr_hook = hook,
    .view = &kots_view,
    .view_help = "; The 3D view in high resolution: 4 = 1280 x 800 (default), 3, 2, or 0 = the\n"
                 "; original 320 x 200. The cockpit and the texts stay as they are.\n"
                 "; Ctrl+F4 switches it on and off\n",
    .dots_help = "; Ground dots (an addition, not in the original): points fixed on the ground\n"
                 "; that show your height above it when flying low. Only with the high-resolution\n"
                 "; 3D view. 1 = on, 0 = off (default). Ctrl+D switches them during the game\n",
    .dots_spacing = DOTS_SPACING,
    .tick = tick,
    .key_filter = key_filter,
    .pad = list_pad,
    .mouse_menu = mouse_menu,
    .mouse_at = mouse_at,
};

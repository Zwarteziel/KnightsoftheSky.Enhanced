/* Knights of the Sky Enhanced - shared between the files of the game code.
 * GPL-3.0-or-later. */
#ifndef KOTS_H
#define KOTS_H
#include <stdio.h>
#include "game.h"
#include "machine.h"

/* patch.c: Rev. 2 from the player's own KOTS.ZIP */
enum { KOTS_UNKNOWN, KOTS_REV1, KOTS_REV2, KOTS_REV2_PATCHED, KOTS_REV2_FLIGHT };
uint32_t crc_dos(Machine *m, const char *name);       /* CRC-32 of a file as the game sees it, 0 = not there */
int kots_patch(Machine *m, char *note, size_t n);

/* offer.c: asks the player and fetches kots.zip. NULL = no (n = 0) or it
 * failed (n = -1); kots_offer_failed then says so */
extern int offer_update;
uint8_t *kots_offer(size_t *n);
void kots_offer_failed(const char *gamedir);

/* manual.c: F1 opens the manual at the question about the insignia */
void manual_ini_write(FILE *f);
int manual_ini_read(const char *k, const char *v);
void manual_program(Machine *m, const char *name);
void manual_look(Machine *m);
int manual_key(Machine *m, int down, int repeat);
void list_hook(Machine *m);
int list_key(Machine *m, int sc, int down);
int list_pad(Machine *m, int button, int down);

/* smooth.c: pictures in between the game's own 20 per second */
/* The game's tick in microseconds (timer count 19600). Not read from the
 * timer: the sound driver runs that faster while some sounds play, and
 * counts the game's ticks itself. */
#define TICK (19600 * 1e6 / 1193182.0)
extern int smooth_on;
extern int round_ticks;     /* timer ticks per round of the flight model: 3 = the original on a fast PC */
int smooth_end_flight(Machine *m);   /* the flight ends at the next round, as after a landing; 0 = not possible now */
extern float rudder_axis;   /* an analog rudder, -1 left to 1 right */
extern int rudder_key;      /* scancode of the rudder key held, 0 = none */
#define SMOOTH_HOOKS 5       /* hooks 0-4 are smooth.c's */
void smooth_attach(Machine *m, uint16_t load_seg);   /* FLIGHT.EXE was loaded */
void smooth_detach(Machine *m);
void smooth_look(Machine *m);
void smooth_slice(Machine *m);                       /* before each piece of work of the processor */
void smooth_hook(Machine *m, int k);
uint32_t smooth_base(void);                          /* the flight program's code once found, else 0 */
int smooth_still(const Machine *m);                  /* in the flight program, but not flying: a menu, the map */
uint16_t smooth_records(void);                       /* and the table of aeroplanes in its data */

int sleep_until(Machine *m, double t);               /* 1 = the program sleeps until then and comes back here */

/* replay.c: the instant replay */
#define REPLAY_HOOK (WORLD_HOOK + WORLD_HOOKS)
#define REPLAY_HOOKS 4
void flight_round(const uint8_t *ds, uint16_t records);
double smooth_part(void);                            /* how far this picture is on the way to the present round, 0 to 1 */
typedef struct { double x, y, z, r[9], f; uint16_t mat; } View;   /* the camera without rounding; mat = where the game keeps its own matrix */
double replay_ago(void);                             /* the replay shows what happened so many rounds before the end */
int replay_matrix(void);                             /* where the game keeps the matrix it draws with, 0 = not found */
const View *replay_view(void);                       /* NULL = not drawing a replay */
void replay_look(Machine *m, uint32_t base, uint16_t obj);
void replay_round(Machine *m, int shown, uint8_t *ds);
void replay_hook(Machine *m, int k);

/* gyro.c: the pull of a rotary engine */
#define GYRO_HOOK SMOOTH_HOOKS
extern int gyro_on, gyro_strength;
const char *gyro_status(void);
void gyro_look(Machine *m, uint32_t base);
void gyro_hook(Machine *m, uint32_t base, uint16_t obj);

/* exact.c: the flight model without its drift */
#define EXACT_HOOK (GYRO_HOOK + 1)
#define EXACT_HOOKS 4
extern int drift_fix;
void exact_look(Machine *m, uint32_t turn);
void exact_turn(const uint8_t *rec, int yaw, int pitch, int roll);
void exact_hook(Machine *m, int k, int on);
int flight_alone(Machine *m, uint32_t base);         /* in flight and not head to head */

/* title.c: the pace of the aeroplanes on the title screen */
void title_attach(Machine *m, uint16_t load_seg);
void title_detach(Machine *m);
void title_look(Machine *m);
void title_hook(Machine *m);

int list_click(int x, int y);                         /* manual.c */
/* mouse.c: the mouse in the menus */
void mouse_program(Machine *m, const char *name);
void mouse_look(Machine *m);
void mouse_hook(Machine *m, int k);
int mouse_menu(const Machine *m);
void mouse_at(Machine *m, double fx, double fy, int buttons);

/* mt32.c: the Roland MT-32 */
#define LIST_HOOK (EXACT_HOOK + EXACT_HOOKS)          /* manual.c */
#define MOUSE_HOOK (LIST_HOOK + 1)                     /* mouse.c, 2 */
#define MT32_HOOK (MOUSE_HOOK + 2)
void mt32_ini_write(FILE *f);
int mt32_ini_read(const char *k, const char *v);
int mt32_start(const Config *c);
void mt32_setup(Machine *m);
void mt32_look(Machine *m);
void mt32_volume_changed(Machine *m);
const char *mt32_note(const char *key, const char *value);   /* for the settings menu: are the ROM files there */
void mt32_hook(Machine *m);

/* damage.c: what was hit */
#define DAMAGE_HOOK (MT32_HOOK + 1)
extern int damage_reports;
void damage_look(Machine *m, uint32_t base, uint16_t records);
void damage_hook(Machine *m);
void damage_round(Machine *m, uint8_t *ds);
void damage_say(Machine *m, const char *a, const char *b);   /* two lines in the place of the game's messages, for three seconds */

/* engine.c: damage to the engine */
extern int engine_damage;
void engine_reset(void);
int engine_state(void);
int engine_hit(int i, int me);
void engine_round(Machine *m, uint8_t *records, int me);

/* orders.c: the time of a mission */
#define ORDERS_HOOK (DAMAGE_HOOK + 1)
void orders_program(Machine *m, const char *name, uint16_t seg);
void orders_look(Machine *m);
void orders_hook(Machine *m);
int orders_light(const Machine *m);                  /* for the flight that begins: 0 = by day, 1 = daybreak, 2 = dusk */

/* world.c: the landscape further away */
#define WORLD_HOOK (ORDERS_HOOK + 1)
#define WORLD_HOOKS 11
extern int far_detail, view_distance, hills;
#define HILL_COLOUR 215         /* colours 215-220: not used by the game in flight */
#define HILL_SHADES 6
/* trees.c */
#define TREE_COLOUR 176         /* and these too */
#define TREE_COLOURS 12
/* effects.c */
#define FX_COLOUR 188           /* to 207 */
#define FX_COLOURS 20
extern int traffic, traffic_hits;                    /* traffic.c */
extern int effects; extern const uint8_t fx_rgb[FX_COLOURS][3];
extern int trees; extern const uint8_t tree_rgb[TREE_COLOURS][3];
int tree_model(uint8_t *seg, int object, int x, int y, int z, uint32_t which);
void world_look(Machine *m, uint32_t base);
void world_hook(Machine *m, int k);
const double *world_frac(void);                      /* of what is being drawn: what was lost when its place was rounded, or NULL */
const uint8_t *world_map(Machine *m);                /* the tiles of the map, and 1000h on the lists of objects; NULL = not known */
int world_quick(void);                               /* the processor is at its fastest: a hill, a tree */

/* light.c: the time of day */
void light_flight(const Machine *m);
int light_by_orders(void);                           /* time_of_day=mission */
uint32_t light_dice(void);
void light_older(int from);
void light_next(int in_flight);
void light_palette(Machine *m, int in_flight);
void light_ini_write(FILE *f);
int light_ini_read(const char *k, const char *v);

#define DOTS_SPACING 200                              /* feet between the ground dots */
/* hires.c: the 3D view at up to 1280 x 800 */
void hires_look(Machine *m, uint32_t base);
void hires_hook(Machine *m, int k);                  /* hooks REPLAY_HOOK + REPLAY_HOOKS and up */
/* menu.c: the game's settings in the settings menu */
extern const MenuItem kots_menu[];
extern const char kots_menu_custom[], kots_menu_actions[];

#endif

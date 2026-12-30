/* Knights of the Sky Enhanced - time of day. GPL-3.0-or-later.
 *
 * In the game it is always a sunny afternoon. Here a flight can also start at
 * daybreak or at dusk; time_of_day in the ini file, Ctrl+T in the game.
 *
 * The sky is drawn in bands with colours of their own (246 at the horizon to
 * 252), and so are the clouds (221-223) and most of the landscape. In high
 * resolution hires.c knows of every pixel what it is, so there the sky gets
 * the colours below, brighter towards the sun, and everything else the light
 * of the hour, fading into the colour of the horizon with the distance; the
 * cockpit is a little darker. At 320 x 200 only the colours that the cockpit
 * does not use are changed, without sun and haze.
 *
 * The haze in the distance can be switched off. By day it is
 * the only change, and without it the picture is the game's own.
 *
 * Only what is seen changes. The sun is in the east (+x) or in the west. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "game.h"
#include "host.h"
#include "kots.h"
#include "light.h"

typedef struct {
    float sky[7][3], hor[3], glow[3], land[3], thing[3], cloud[3];   /* red, green, blue */
    float sat, haze, cockpit, sun, strength;      /* haze: units to 63%; sun: which way, from east to south */
} Hour;
enum { DAY, DAWN, DUSK, RANDOM, MISSION, WAYS };
static const char *const ini_name[] = {"day", "dawn", "dusk", "random", "mission"}, *const title[] = {"day", "dawn", "dusk"};
static const Hour hours[] = {
    {.land = {1, 1, 1}, .thing = {1, 1, 1}, .cloud = {1, 1, 1}, .sat = 1, .haze = 16000, .cockpit = 1},   /* the colours of the sky are the game's */
    {{{.96f, .74f, .56f}, {.93f, .70f, .60f}, {.85f, .67f, .65f}, {.74f, .64f, .69f}, {.62f, .61f, .72f}, {.51f, .57f, .73f}, {.42f, .53f, .73f}},
     {.93f, .76f, .62f}, {1.f, .82f, .48f}, {.88f, .78f, .76f}, {.95f, .85f, .80f}, {1.02f, .80f, .76f}, .80f, 9000, .92f, .15f, .8f},
    {{{.90f, .45f, .24f}, {.82f, .40f, .28f}, {.68f, .35f, .34f}, {.52f, .31f, .38f}, {.38f, .28f, .41f}, {.27f, .25f, .42f}, {.17f, .20f, .38f}},
     {.62f, .36f, .32f}, {1.f, .58f, .20f}, {.55f, .49f, .58f}, {.68f, .58f, .62f}, {.78f, .50f, .50f}, .72f, 14000, .74f, 3.0f, .85f},
};
static int wanted = MISSION, orders, now = DAY, hazy = 1;
static uint32_t day[256], *table[256], of_table[256]; static uint8_t built[256]; static int of_hour;

/* by day, when nothing else shows it: an afternoon sun in the south-west */
void light_sun(double *x, double *z) { double a = now == DAY ? 2.2 : hours[now].sun; *x = cos(a); *z = sin(a); }
int light_on(void) { return now * 2 + hazy; }
const uint32_t *light_day(const Machine *m) { (void)m; return day; }

static float ch(uint32_t c, int i) { return (float)(c >> (i * 8) & 255) / 255; }
static uint32_t pack(const float *o) {
    uint32_t q = 0xFF000000u;
    for (int i = 0; i < 3; i++) { int v = (int)(o[i] * 255 + .5f); q |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << (i * 8); }
    return q;
}
static int landscape(int c) { return c == 1 || c == 2 || c == 6 || c == 10 || c == 14 || c == 146 || c == 147 || c == 153 || (c >= HILL_COLOUR && c < HILL_COLOUR + HILL_SHADES) || (c >= TREE_COLOUR && c < TREE_COLOUR + TREE_COLOURS) || (c >= FX_COLOUR && c < FX_COLOUR + FX_COLOURS) || (c >= 224 && c < SKY0); }

static uint32_t shade(const Hour *h, int col, float haze, float glow) {
    float o[3];
    int by_day = h == &hours[DAY];
    if (by_day && ((col >= SKY0 && col <= SKY1) || haze <= 0)) return day[col];
    if (col >= SKY0 && col <= SKY1) {
        int b = col - SKY0;
        for (int i = 0; i < 3; i++) o[i] = h->sky[b][i] + (h->glow[i] - h->sky[b][i]) * glow * (1 - (float)b / 7);
        return pack(o);
    }
    const float *t = IS_CLOUD(col) ? h->cloud : landscape(col) ? h->land : h->thing;
    float lum = .3f * ch(day[col], 0) + .59f * ch(day[col], 1) + .11f * ch(day[col], 2);
    for (int i = 0; i < 3; i++) {
        float far_ = by_day ? ch(day[SKY0], i) : h->hor[i] + (h->glow[i] - h->hor[i]) * glow;
        o[i] = col >= FX_COLOUR && col < FX_COLOUR + 6 ? ch(day[col], i) : (lum + (ch(day[col], i) - lum) * h->sat) * t[i];   /* fire gives its own light */
        o[i] += (far_ - o[i]) * haze;
    }
    return pack(o);
}

const uint32_t *light_table(const Machine *m, int col) {
    (void)m;
    static uint32_t horizon;
    if (of_hour != now || horizon != day[SKY0]) { memset(built, 0, sizeof built); of_hour = now; horizon = day[SKY0]; }
    if (built[col] && of_table[col] == day[col]) return table[col];
    if (!table[col] && !(table[col] = malloc(HAZES * GLOWS * sizeof(uint32_t)))) abort();
    for (int f = 0; f < HAZES; f++) for (int g = 0; g < GLOWS; g++)
        table[col][f * GLOWS + g] = shade(&hours[now], col, (float)f / (HAZES - 1), hours[now].strength * (float)g / (GLOWS - 1));
    built[col] = 1; of_table[col] = day[col];
    return table[col];
}

int light_haze(double dist, int cloud) { return !hazy ? 0 : (int)((1 - exp(-dist / hours[now].haze)) * (cloud ? .5 : 1) * (HAZES - 1) + .5); }

void light_ray(const double *d, double height, float *glow, float *haze) {
    const Hour *h = &hours[now];
    float x = (float)d[0], y = (float)d[1], z = (float)d[2], l = 1 / sqrtf(x * x + y * y + z * z);
    static float sx, sz, of = -1;
    if (of != h->sun) { sx = cosf(h->sun); sz = sinf(h->sun); of = h->sun; }
    float c = (x * sx + z * sz) * l;
    c = c > 0 ? c * c : 0;
    *glow = c * c * c * (GLOWS - 1);
    y *= l;
    float e = y < -1e-5f ? (float)height / (-y * h->haze) : 99;
    *haze = !hazy ? 0 : (e > 12 ? 1 : 1 - expf(-e)) * (HAZES - 1);
}

void light_cockpit(uint32_t *px, int n) {
    static uint8_t lut[3][256]; static int of;
    if (now == DAY) return;
    if (of != now) {
        const Hour *h = &hours[now];
        for (int i = 0; i < 3; i++) for (int v = 0; v < 256; v++) lut[i][v] = (uint8_t)(v * h->cockpit * (.5f + .5f * h->land[i] / h->land[0] / 1.1f));
        of = now;
    }
    for (int i = 0; i < n; i++) px[i] = 0xFF000000u | (uint32_t)lut[2][px[i] >> 16 & 255] << 16 | (uint32_t)lut[1][px[i] >> 8 & 255] << 8 | lut[0][px[i] & 255];
}

/* the map keeps its colours; it is known by its greens (209-213). The flight
 * goes on behind it */
static int is_map(const Machine *m) {
    static int map; static double at;
    if (m->time_us >= at && m->time_us < at + 10e3) return map;
    int n = 0;
    at = m->time_us;
    if (m->vmode == 0x13 && !m->planar)
        for (int i = 0; i < 64000; i += 61) n += m->mem[0xA0000 + i] >= 209 && m->mem[0xA0000 + i] <= 213;
    return map = n > 100;                     /* of 1050 */
}

/* every tick, after the game's palette has been made: note the colours of the
 * day, and change those that only the 3D view uses */
void light_palette(Machine *m, int in_flight) {
    static int is; static uint32_t put[256];
    static const uint8_t top[2][3] = {{0, 38, 63}, {0, 33, 55}};   /* colour 252 in the palettes of the flight */
    int on = in_flight && now && (!memcmp(m->dac[SKY1], top[0], 3) || !memcmp(m->dac[SKY1], top[1], 3)) && !is_map(m) ? now : 0;
    for (int i = 0; i < 256; i++) {
        uint32_t c = m->palette_rgba[i];
        int new_ = (!is || c != put[i]) && c != day[i];
        if (new_) day[i] = c;                 /* the game has changed it */
        if (new_ || on != is) put[i] = on && ((i >= SKY0 && i <= SKY1) || IS_CLOUD(i) || landscape(i)) ?
            shade(&hours[on], i, i >= 224 && i < SKY0 ? (float)(i - 224) / 22 : 0, .3f * hours[on].strength) : day[i];
        m->palette_rgba[i] = put[i];
    }
    is = on;
}

uint32_t light_dice(void) {
    static uint64_t seed;
    if (!seed) seed = (uint64_t)time(NULL) * 1000003 + (uint64_t)clock();
    uint64_t z = seed += 0x9E3779B97F4A7C15u;   /* splitmix64 */
    z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9u; z = (z ^ z >> 27) * 0x94D049BB133111EBu;
    return (uint32_t)((z ^ z >> 31) >> 8);
}
static void choose(void) { now = wanted == RANDOM ? (int)(light_dice() % 3) : wanted == MISSION ? orders : wanted; }
void light_flight(const Machine *m) { orders = orders_light(m); choose(); }   /* a flight begins */
int light_by_orders(void) { return wanted == MISSION; }
/* before 1.8.0 "day" was the default, not somebody's choice */
void light_older(int from) { if (from < 1008000 && wanted == DAY) { wanted = MISSION; choose(); } }

void light_next(int in_flight) {              /* Ctrl+T */
    char t[80];
    wanted = (wanted + 1) % WAYS;
    choose();
    host_ini_set("game", "time_of_day", ini_name[wanted]);
    if (wanted == RANDOM && in_flight) snprintf(t, sizeof t, "Time of day: random for every flight (now %s)", title[now]);
    else if (wanted == MISSION && in_flight) snprintf(t, sizeof t, "Time of day: as in the mission orders (now %s)", title[now]);
    else if (wanted == MISSION) strcpy(t, "Time of day: as in the mission orders");
    else if (wanted == RANDOM) strcpy(t, "Time of day: random for every flight");
    else snprintf(t, sizeof t, "Time of day: %s", title[now]);
    host_status(t);
}

void light_ini_write(FILE *f) {
    fprintf(f,
        "; Time of day. mission (default) = the orders of a mission in the World War I\n"
        "; campaign give a time, most often by day, sometimes at daybreak or at dusk, and\n"
        "; the light of the flight goes with it; other flights are by day. Or for every\n"
        "; flight: day = the sunny afternoon of the original, dawn, dusk, or random = one\n"
        "; of these three. Ctrl+T switches it. At its best with the high-resolution 3D\n"
        "; view; it only changes what you see\n"
        "time_of_day=%s\n"
        "; Haze in the distance: 1 = on (default), 0 = off. Only with the high-resolution\n"
        "; 3D view\n"
        "haze=%d\n", ini_name[wanted], hazy);
}
int light_ini_read(const char *k, const char *v) {
    if (!strcmp(k, "haze")) { hazy = atoi(v) != 0; return 1; }
    if (strcmp(k, "time_of_day")) return 0;
    wanted = DAY;
    for (int i = 0; i < WAYS; i++) if (!strcmp(v, ini_name[i])) wanted = i;
    choose();
    return 1;
}

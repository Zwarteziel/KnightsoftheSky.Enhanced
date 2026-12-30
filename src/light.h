/* Knights of the Sky Enhanced - time of day. GPL-3.0-or-later. */
#ifndef LIGHT_H
#define LIGHT_H
#include <stdint.h>
#include "machine.h"
#define GLOWS 24                  /* steps towards the sun */
#define HAZES 64                  /* steps into the distance */
#define SKY0 246                  /* the bands of the sky, from the horizon up */
#define SKY1 252
#define IS_CLOUD(c) ((c) >= 221 && (c) <= 223)
int light_on(void);               /* 0 = the game's own daylight without haze, else a number for this light */
int light_haze(double dist, int cloud);              /* a distance in units as 0 .. HAZES - 1 */
/* for a direction (world: x east, y up, z south; any length) and the height
 * above the ground: how near to the sun, how hazy the ground there */
void light_ray(const double *d, double height, float *glow, float *haze);
const uint32_t *light_table(const Machine *m, int col);   /* [haze * GLOWS + glow] */
void light_cockpit(uint32_t *px, int n);
const uint32_t *light_day(const Machine *m);         /* the colours by day */
void light_sun(double *x, double *z);   /* where the sun is: east, south */
#endif

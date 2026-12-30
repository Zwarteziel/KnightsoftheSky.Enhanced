/* Knights of the Sky Enhanced - explosions, smoke and earth. GPL-3.0-or-later. */
#ifndef EFFECTS_H
#define EFFECTS_H
#include "machine.h"
#define MAX_EXTRA 60
void effects_round(Machine *m, const uint8_t *records, int rate);
int effects_model(Machine *m, uint8_t *seg, int n, const uint8_t *r, int x, int y, int z);
int effects_next(const Machine *m, int i, int32_t x, int32_t z, int32_t *at);
int effects_extra(Machine *m, uint8_t *seg, int i, int x, int y, int z);
int effects_water(Machine *m, int32_t x, int32_t z);   /* world.c: is it over water */
void effects_reset(void);
void effects_puff(Machine *m, int32_t x, int32_t y, int32_t z, int thick);   /* smoke of a damaged engine */
void effects_blast(Machine *m, int32_t x, int32_t z);             /* a lorry goes up */
#endif

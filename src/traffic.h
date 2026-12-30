/* Knights of the Sky Enhanced - lorries on the roads. GPL-3.0-or-later. */
#ifndef TRAFFIC_H
#define TRAFFIC_H
#include "machine.h"
void traffic_reset(void);
void traffic_round(Machine *m, const uint8_t *map, double x, double z);   /* map: the tiles, then the lists of objects */
int traffic_next(Machine *m, const uint8_t *map, int i, int32_t x, int32_t z, int32_t *at);
void traffic_shots(Machine *m, const uint8_t *records, int me, int rate);
const double *traffic_frac(void);
int traffic_model(uint8_t *seg, int i, int x, int y, int z);
#endif

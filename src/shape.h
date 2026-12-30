/* Knights of the Sky Enhanced - models made on the spot. GPL-3.0-or-later. */
#ifndef SHAPE_H
#define SHAPE_H
#include <stdint.h>
typedef struct { double x, y, z; } P3;
extern double shape_eye[3];
void shape_begin(int x, int y, int z);
void shape_face(const P3 *p, int n, double cx, double cz, int base, int shades);
int shape_flat(const P3 *p, int n, const double *mid, double *normal);   /* mid 0: seen from both sides */
double shape_sun(const double *normal);
void shape_put(const P3 *p, int n, int colour);
int shape_write(uint8_t *seg, int radius);
void shape_drawn(void);
void shape_forget(void);
#endif

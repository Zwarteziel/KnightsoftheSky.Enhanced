/* Knights of the Sky Enhanced - rotations. GPL-3.0-or-later. */
#ifndef QUAT_H
#define QUAT_H
#include <math.h>
typedef struct { double w, x, y, z; } Quat;

static inline Quat quat_of(const double *a) {
    Quat q; double tr = a[0] + a[4] + a[8];
    if (tr > 0) { double s = sqrt(tr + 1) * 2; q = (Quat){s / 4, (a[7] - a[5]) / s, (a[2] - a[6]) / s, (a[3] - a[1]) / s}; }
    else if (a[0] > a[4] && a[0] > a[8]) { double s = sqrt(fmax(1 + a[0] - a[4] - a[8], 1e-9)) * 2; q = (Quat){(a[7] - a[5]) / s, s / 4, (a[1] + a[3]) / s, (a[2] + a[6]) / s}; }
    else if (a[4] > a[8]) { double s = sqrt(fmax(1 + a[4] - a[0] - a[8], 1e-9)) * 2; q = (Quat){(a[2] - a[6]) / s, (a[1] + a[3]) / s, s / 4, (a[5] + a[7]) / s}; }
    else { double s = sqrt(fmax(1 + a[8] - a[0] - a[4], 1e-9)) * 2; q = (Quat){(a[3] - a[1]) / s, (a[2] + a[6]) / s, (a[5] + a[7]) / s, s / 4}; }
    return q;
}

static inline void quat_matrix(Quat n, double *o) {
    double l = sqrt(n.w * n.w + n.x * n.x + n.y * n.y + n.z * n.z), w = n.w / l, x = n.x / l, y = n.y / l, z = n.z / l;
    double r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y),
                   2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
                   2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)};
    for (int i = 0; i < 9; i++) o[i] = r[i];
}
#endif

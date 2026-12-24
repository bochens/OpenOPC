/* A run with test spheres of one known size: finds the spheres among all
 * particles, says which size each colour gives, and works out the spacing of
 * the light sheets and the brightness of every sensor. */
#ifndef TRIO_SPHERES_H
#define TRIO_SPHERES_H
#include "link.h"
#include "scatter.h"

#define SPHERES_ENOUGH 800     /* particles with all three signals */
#define SPHERES_LEAST 150      /* spheres that a result needs */
#define SPHERES_MS 180000u     /* longest run */
#define SIZE_WITHIN 0.1f       /* a check passes if every colour finds the size this well */
#define TIME_WITHIN 0.015f     /* and the flight times fit this well */

typedef struct {
    const char *wrong;         /* why there is no result. NULL: there is one */
    float like_um;             /* these spheres look like this size instead. 0: no */
    int seen, kept;            /* particles with three signals, and those that are spheres */
    float um[COLOURS];         /* size from the brightness in each colour, with the present numbers */
    float late[2];             /* flight time / expected one, with the present numbers */
    bool passed, storable;
    link_calibration_t next;   /* the new numbers */
} spheres_result_t;

void spheres_begin(int size, const link_calibration_t *present); /* size: row of trio_spheres */
void spheres_add(const particle *p, float speed);
int spheres_seen(void);
void spheres_end(spheres_result_t *r);
#endif

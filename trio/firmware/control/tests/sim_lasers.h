/* Trio's laser circuit, simulated: cover switches, electronic fuses, drivers,
 * lasers and the photodiode at the beam trap. */
#ifndef SIM_LASERS_H
#define SIM_LASERS_H
#include "lasers.h"

/* What can break */
typedef enum {
    F_NONE,
    F_SWITCH1, F_SWITCH2,            /* a cover switch stuck closed */
    F_LINE_OK, F_LINE_MID, F_LINE_OK_LOW, F_LINE_MID_LOW, /* cover lines stuck */
    F_FUSE_ON,                       /* an electronic fuse that never opens */
    F_FUSE_BLOWN,
    F_FUSE_LINE,
    F_CLAMP_OPEN, F_CLAMP_SHUT,
    F_CURRENT_UP, F_CURRENT_DOWN,    /* 25% off */
    F_CURRENT_FULL,                  /* the driver gives all it can */
    F_SENSE,                         /* the current reading is stuck at zero */
    F_SUPPLY_UP, F_SUPPLY_DOWN,
    F_DIODE,                         /* the laser is broken: no current */
    F_TEMP_OPEN, F_TEMP_HOT,
    F_TRAP_GONE, F_TRAP_BRIGHT,
    F_STRAY, F_SILENT,
    F_COUNT
} fault_t;
extern const char *const fault_names[F_COUNT];

typedef struct {
    lasers_in_t in;                  /* what the processor reads */
    bool open1, open2;               /* cover switches */
    bool jumper[LASERS], unplugged;  /* resistors instead of lasers */
    float set[LASERS], supply[LASERS], ma[LASERS], warm[LASERS], fade[LASERS];
    float pass[LASERS];           /* share of the beam that gets past a gauge pin */
    float threshold[LASERS];
    float input_v;
    fault_t fault;
    int at;                          /* the laser that has the fault */
    uint64_t rng;
} plant_t;
extern plant_t plant;
extern const float volts_per_ma[LASERS]; /* trap signal */

/* -0.5 to 0.5 */
float noise(void);
int pick(int n);
/* Everything sound, cover closed, jumpers on, 14.4 V */
void plant_start(uint64_t seed);
void plant_ms(const lasers_out_t *out);
#endif

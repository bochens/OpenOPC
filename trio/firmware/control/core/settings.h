/* Trio's settings that survive power-off, for the control processor. */
#ifndef TRIO_SETTINGS_H
#define TRIO_SETTINGS_H
#include "lasers.h"
#include "link.h"

#define SETTINGS_MAGIC 0x54524933u /* change it when the struct changes */

typedef struct {
    uint32_t magic;
    float speed;                  /* m/s at the lasers */
    float speed_factor;           /* k in speed = k sqrt(2 pressure / density) */
    float flow_scale;             /* sample flow: cm3/s per Pa at 25 C */
    float pump_start_v;
    float laser_ma[LASERS];       /* used for measuring */
    float violet_v, violet_v_per_c; /* the violet sensor's supply: volts at 25 C, and per degree */
    float calibrated;             /* 1 after checking with test particles and a flow meter */
    float autostart;              /* 1: measure after every power-up */
    float interval_s, raw, density; /* passed on to the counter, see link.h */
    lasers_cfg_t lasers;
    float aim_ref_v[LASERS];      /* trap signal at the aiming current with the blank pin, which touches no sheet. 0: not measured */
    uint32_t aim_step;            /* see link_guide_t. The next three belong to this step */
    uint32_t aim_turn, aim_far;
    int32_t aim_side;             /* last height: -1 too high, 1 too low, 0 unknown */
    link_calibration_t calibration; /* from test spheres. Its done holds everything that is done */
    uint32_t crc;
} settings_t;

void settings_defaults(settings_t *c);
/* Takes stored bytes. Falls back to defaults and returns false if they are
 * damaged, missing, or hold a value that is not allowed. */
bool settings_load(settings_t *c, const void *stored);
void settings_seal(settings_t *c); /* before storing */

/* What a user may change by name. The laser limits are not among them. */
typedef struct {
    const char *name;
    uint16_t offset;
    float min, max;
    const char *help;
} setting_t;
extern const setting_t setting_list[];
extern const int setting_count;
const setting_t *setting_find(const char *name);
float setting_get(const settings_t *c, const setting_t *it);
/* NULL if taken, else why not */
const char *setting_set(settings_t *c, const setting_t *it, float v);
const char *settings_limit(settings_t *c, int laser, float ma);
#endif

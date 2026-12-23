/* Settings that survive power-off. */
#ifndef OPC_CONFIG_H
#define OPC_CONFIG_H
#include "laser.h"
#include <stdbool.h>
#include <stdint.h>

#define CONFIG_MAGIC 0x4F504E33u /* change it when the struct changes */

typedef struct {
    uint32_t magic;
    laser_cfg_t laser;
    float air_speed;         /* m/s to hold */
    float sheet_um;          /* thickness of the light, 1/e2 */
    float fan_v;             /* to start with */
    float interval_s;        /* time per result */
    uint32_t particles;      /* particles_t in sizing.h: which size table */
    float size_scale;        /* measured / calculated pulse height */
    float gain_ratio;
    float threshold_sigma;
    float threshold_min_na;
    float density;           /* of the particles, g/cm3, for PM */
    float unseen_mass;       /* mass too small to see / PM1 that was seen */
    uint32_t size_calibrated, flow_calibrated;
    uint32_t crc;
} config_t;

void config_defaults(config_t *c);
/* Takes stored bytes. Falls back to defaults and returns false if they are
 * damaged, missing, or hold a value that is not allowed. */
bool config_load(config_t *c, const void *stored);
void config_seal(config_t *c);   /* set magic and crc before storing */

/* Settings that a user may change by name. The stored laser light is not among
 * them. */
typedef struct {
    const char *name;
    uint16_t offset;
    bool whole;              /* a whole number, stored as uint32_t */
    float min, max;
} config_item_t;
extern const config_item_t config_items[];
extern const int config_item_count;
float config_get(const config_t *c, const config_item_t *it);
const config_item_t *config_find(const char *name);
const char *config_set(config_t *c, const config_item_t *it, float v);
#endif

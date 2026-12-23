/* Settings that survive power-off. */
#ifndef OPC_CONFIG_H
#define OPC_CONFIG_H
#include "laser.h"
#include <stdbool.h>
#include <stdint.h>

#define CONFIG_MAGIC 0x4F504D32u /* change it when the struct changes */

typedef struct {
    uint32_t magic;
    laser_cfg_t laser;
    float interval_s;        /* time per result */
    uint32_t autostart;      /* 1: measure after every power-up */
    uint32_t particles;      /* particles_t in sizing.h: which size table */
    float size_scale;        /* measured / calculated pulse height */
    float gain_ratio;
    float threshold_sigma;
    float threshold_min_na;
    float flow_cm3_s;        /* sampled air, when scatter signals last scatter_us */
    float scatter_us;          /* 0: not measured with a flow meter yet */
    uint32_t size_calibrated;
    float board_warmth;      /* share of the board's warmth in the air sensor, see climate.h */
    uint32_t crc;
} config_t;

void config_defaults(config_t *c);
/* Takes stored bytes. Falls back to defaults and returns false if they are
 * damaged, missing, or hold a value that is not allowed. */
bool config_load(config_t *c, const void *stored);
void config_seal(config_t *c);   /* set magic and crc before storing */

/* Settings that a user may change by name. What "laser store" and "flow" store
 * is not among them. */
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

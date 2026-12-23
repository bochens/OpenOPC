/* Settings that survive power-off. */
#ifndef OPC_CONFIG_H
#define OPC_CONFIG_H
#include <stdbool.h>
#include <stdint.h>

#define CONFIG_MAGIC 0x4F504337u /* change it when the struct changes */

typedef struct {
    uint32_t magic;
    float flow_target;       /* cm3/s */
    float flow_r1, flow_r2;  /* see sensors.h */
    float pump_start_v;      /* the pump should turn at this voltage */
    float pump_normal_v;     /* see pump.h. 0 = not stored */
    float interval_s;        /* time per result */
    float laser_ma;          /* current used for measuring */
    float laser_limit_ma;
    float laser_limit_mw;    /* measured power at the limit, 0 = not measured */
    float stray_ref_na, stray_ref_ma;
    uint32_t monitor;        /* monitor_t in laser.h */
    uint32_t monitor_n;
    uint32_t particles;      /* particles_t in sizing.h: which size table */
    uint32_t hold_light;     /* 1: trim the laser current to keep its light steady */
    uint32_t autostart;      /* 1: measure after every power-up */
    float monitor_ma[9], monitor_v[9];
    float size_scale;        /* measured / calculated pulse height */
    float gain_ratio;
    float threshold_sigma;
    float threshold_min_na;
    uint32_t size_calibrated, flow_calibrated;
    uint32_t crc;
} config_t;

void config_defaults(config_t *c);
/* Takes stored bytes. Falls back to defaults and returns false if they are
 * damaged, missing, or hold a value that is not allowed. */
bool config_load(config_t *c, const void *stored);
void config_seal(config_t *c);   /* set magic and crc before storing */

/* Settings that a user may change by name. Laser limits are not among them. */
typedef struct {
    const char *name;
    uint16_t offset;
    float min, max;
    const char *help;
} config_item_t;
extern const config_item_t config_items[];
extern const int config_item_count;
float config_get(const config_t *c, const config_item_t *it);
const config_item_t *config_find(const char *name);
const char *config_set(config_t *c, const config_item_t *it, float v);
#endif

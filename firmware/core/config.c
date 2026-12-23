#include "config.h"
#include "laser.h"
#include "pump.h"
#include "sensors.h"
#include "sizing.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

const config_item_t config_items[] = {
    {"flow", offsetof(config_t, flow_target), 0.5f, 1.5f, "sample flow to hold, cm3/s"},
    {"flow_r1", offsetof(config_t, flow_r1), 10, 1000, "flow tube: Pa per cm3/s"},
    {"flow_r2", offsetof(config_t, flow_r2), 0, 20, "flow tube: Pa per (cm3/s)^2"},
    {"pump_start", offsetof(config_t, pump_start_v), PUMP_MIN_V, PUMP_MAX_V, "pump voltage to start at"},
    {"pump_normal", offsetof(config_t, pump_normal_v), 0, PUMP_MAX_V, "pump voltage when all is well, 0 = not stored"},
    {"interval", offsetof(config_t, interval_s), 1, 3600, "seconds per result"},
    {"laser_ma", offsetof(config_t, laser_ma), LASER_MIN_MA, LASER_HW_MAX_MA, "laser current for measuring"},
    {"monitor", offsetof(config_t, monitor), 0, 2, "trap photodiode: 0 undecided, 1 fitted, 2 not fitted"},
    {"hold_light", offsetof(config_t, hold_light), 0, 1, "1: keep the light steady with the photodiode"},
    {"particles", offsetof(config_t, particles), 0, PARTICLE_KINDS - 1, "size table: 0 calibration spheres, 1 outdoor air"},
    {"size_scale", offsetof(config_t, size_scale), 0.02f, 20, "measured / calculated pulse height"},
    {"gain_ratio", offsetof(config_t, gain_ratio), 12, 20, "high gain / low gain"},
    {"sigma", offsetof(config_t, threshold_sigma), 4, 20, "threshold in noise widths"},
    {"min_na", offsetof(config_t, threshold_min_na), 0.1f, 100, "lowest threshold, nA"},
    {"autostart", offsetof(config_t, autostart), 0, 1, "1: measure after every power-up, without a command"},
    {"size_calibrated", offsetof(config_t, size_calibrated), 0, 1, "1 after checking with spheres"},
    {"flow_calibrated", offsetof(config_t, flow_calibrated), 0, 1, "1 after checking with a flow meter"},
};
const int config_item_count = sizeof config_items / sizeof config_items[0];

/* Whole numbers, stored as uint32_t */
static bool is_whole(const config_item_t *it)
{
    return it->offset == offsetof(config_t, monitor) ||
           it->offset == offsetof(config_t, hold_light) ||
           it->offset == offsetof(config_t, particles) ||
           it->offset == offsetof(config_t, autostart) ||
           it->offset == offsetof(config_t, size_calibrated) ||
           it->offset == offsetof(config_t, flow_calibrated);
}

float config_get(const config_t *c, const config_item_t *it)
{
    const char *p = (const char *)c + it->offset;
    return is_whole(it) ? (float)*(const uint32_t *)(const void *)p
                       : *(const float *)(const void *)p;
}

const config_item_t *config_find(const char *name)
{
    for (int i = 0; i < config_item_count; i++)
        if (!strcmp(name, config_items[i].name))
            return &config_items[i];
    return NULL;
}

const char *config_set(config_t *c, const config_item_t *it, float v)
{
    if (!(v >= it->min && v <= it->max))
        return "value out of range";
    if (it->offset == offsetof(config_t, laser_ma) && v > c->laser_limit_ma)
        return "above the laser limit";
    char *p = (char *)c + it->offset;
    if (is_whole(it))
        *(uint32_t *)(void *)p = (uint32_t)v;
    else
        *(float *)(void *)p = v;
    if (it->offset == offsetof(config_t, flow_target) || it->offset == offsetof(config_t, flow_r1) ||
        it->offset == offsetof(config_t, flow_r2))
        c->pump_normal_v = 0; /* it belongs to one flow */
    return NULL;
}

void config_defaults(config_t *c)
{
    memset(c, 0, sizeof *c);
    c->magic = CONFIG_MAGIC;
    c->flow_target = 1.0f;
    c->flow_r1 = FLOW_R1_DEFAULT;
    c->flow_r2 = FLOW_R2_DEFAULT;
    c->pump_start_v = PUMP_START_V;
    c->hold_light = 1;
    c->interval_s = 10;
    c->laser_ma = LASER_DEFAULT_LIMIT_MA;
    c->laser_limit_ma = LASER_DEFAULT_LIMIT_MA;
    c->particles = PARTICLES_AIR;
    c->size_scale = 1;
    c->gain_ratio = 16;
    c->threshold_sigma = 6;
    c->threshold_min_na = 0.2f;
}

static uint32_t crc32(const void *data, uint32_t n)
{
    const uint8_t *b = data;
    uint32_t crc = 0xFFFFFFFFu;
    while (n--) {
        crc ^= *b++;
        for (int k = 0; k < 8; k++)
            crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

void config_seal(config_t *c)
{
    c->magic = CONFIG_MAGIC;
    c->crc = crc32(c, offsetof(config_t, crc));
}

bool config_load(config_t *c, const void *stored)
{
    memcpy(c, stored, sizeof *c);
    bool ok = c->magic == CONFIG_MAGIC && c->crc == crc32(c, offsetof(config_t, crc));
    ok = ok && laser_check_limit(c->laser_limit_ma, c->laser_limit_mw) == NULL;
    ok = ok && isfinite(c->stray_ref_na) && isfinite(c->stray_ref_ma);
    _Static_assert(sizeof c->monitor_ma / sizeof(float) == MONITOR_POINTS, "size");
    ok = ok && c->monitor_n <= MONITOR_POINTS;
    for (uint32_t i = 0; ok && i < c->monitor_n; i++)
        ok = isfinite(c->monitor_ma[i]) && c->monitor_v[i] >= MONITOR_MIN_V &&
             (i == 0 || c->monitor_ma[i] > c->monitor_ma[i - 1]);
    for (int i = 0; ok && i < config_item_count; i++) {
        float v = config_get(c, &config_items[i]);
        ok = v >= config_items[i].min && v <= config_items[i].max;
    }
    ok = ok && c->laser_ma <= c->laser_limit_ma;
    if (!ok)
        config_defaults(c);
    return ok;
}

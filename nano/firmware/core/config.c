#include "config.h"
#include "fan.h"
#include "sizing.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

#define AT(field) offsetof(config_t, field)
const config_item_t config_items[] = {
    {"laser_ohm", AT(laser.ohm), false, LASER_R_MIN, LASER_R_MAX},
    {"air_speed", AT(air_speed), false, 0.5f, 1.6f},
    {"sheet_um", AT(sheet_um), false, 10, 60},
    {"fan_v", AT(fan_v), false, FAN_MIN_V, FAN_MAX_V},
    {"interval", AT(interval_s), false, 1, 3600},
    {"particles", AT(particles), true, 0, PARTICLE_KINDS - 1},
    {"size_scale", AT(size_scale), false, 0.02f, 20},
    {"gain_ratio", AT(gain_ratio), false, 12, 20},
    {"sigma", AT(threshold_sigma), false, 4, 20},
    {"min_na", AT(threshold_min_na), false, 0.02f, 20},
    {"density", AT(density), false, 0.5f, 5},
    {"unseen_mass", AT(unseen_mass), false, 0, 5},
    {"size_calibrated", AT(size_calibrated), true, 0, 1},
    {"flow_calibrated", AT(flow_calibrated), true, 0, 1},
};
const int config_item_count = sizeof config_items / sizeof config_items[0];

float config_get(const config_t *c, const config_item_t *it)
{
    const char *p = (const char *)c + it->offset;
    return it->whole ? (float)*(const uint32_t *)(const void *)p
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
    char *p = (char *)c + it->offset;
    if (it->whole)
        *(uint32_t *)(void *)p = (uint32_t)v;
    else
        *(float *)(void *)p = v;
    if (it->offset == AT(laser.ohm)) /* another current: the light must be found again */
        c->laser.ref_ma = 0;
    return NULL;
}

void config_defaults(config_t *c)
{
    memset(c, 0, sizeof *c);
    c->magic = CONFIG_MAGIC;
    c->laser.ohm = LASER_R_MAX;
    c->air_speed = 1.1f;
    c->sheet_um = 21;
    c->fan_v = FAN_START_V;
    c->interval_s = 10;
    c->particles = PARTICLES_AIR;
    c->size_scale = 1;
    c->gain_ratio = 16;
    c->threshold_sigma = 6;
    c->threshold_min_na = 0.05f;
    c->density = 1.65f; /* usual for dry outdoor particles */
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
    ok = ok && laser_cfg_ok(&c->laser);
    for (int i = 0; ok && i < config_item_count; i++) {
        float v = config_get(c, &config_items[i]);
        ok = v >= config_items[i].min && v <= config_items[i].max;
    }
    if (!ok)
        config_defaults(c);
    return ok;
}

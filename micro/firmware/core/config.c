#include "air.h"
#include "config.h"
#include "sizing.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

#define AT(field) offsetof(config_t, field)
const config_item_t config_items[] = {
    {"interval", AT(interval_s), false, 1, 3600},
    {"autostart", AT(autostart), true, 0, 1},
    {"particles", AT(particles), true, 0, PARTICLE_KINDS - 1},
    {"size_scale", AT(size_scale), false, 0.02f, 20},
    {"gain_ratio", AT(gain_ratio), false, 12, 20},
    {"sigma", AT(threshold_sigma), false, 4, 20},
    {"min_na", AT(threshold_min_na), false, 0.05f, 20},
    {"size_calibrated", AT(size_calibrated), true, 0, 1},
    {"board_warmth", AT(board_warmth), false, 0, 1},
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
    return NULL;
}

void config_defaults(config_t *c)
{
    memset(c, 0, sizeof *c);
    c->magic = CONFIG_MAGIC;
    c->interval_s = 10;
    c->particles = PARTICLES_AIR;
    /* The size table is for 8.5 mW. 10 mA above its threshold a usual diode
     * gives 7.5 mW. */
    c->size_scale = 0.88f;
    c->gain_ratio = HIGH_GAIN;
    c->threshold_sigma = 5.8f;
    c->threshold_min_na = 0.1f;
    c->board_warmth = 0.13f;
    c->flow_cm3_s = AIR_CM3_S;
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
    ok = ok && c->flow_cm3_s >= AIR_MIN_CM3_S && c->flow_cm3_s <= AIR_MAX_CM3_S &&
         c->scatter_us >= 0 && c->scatter_us < 40;
    for (int i = 0; ok && i < config_item_count; i++) {
        float v = config_get(c, &config_items[i]);
        ok = v >= config_items[i].min && v <= config_items[i].max;
    }
    if (!ok)
        config_defaults(c);
    return ok;
}

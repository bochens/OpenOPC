#include "settings.h"
#include "air.h"
#include "bias.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

#define AT(x) offsetof(settings_t, x)
const setting_t setting_list[] = {
    {"speed", AT(speed), 60, 90, "air speed at the lasers, m/s"},
    {"speed_factor", AT(speed_factor), 0.8f, 1.2f, "from test particles: real / calculated air speed"},
    {"flow_scale", AT(flow_scale), 0.002f, 0.2f, "from a flow meter: sample flow in cm3/s per Pa"},
    {"pump_start", AT(pump_start_v), PUMP_MIN_V, 8, "pump voltage to start at"},
    {"green_ma", AT(laser_ma[GREEN]), 0, 133, "laser current for measuring, 0 = off"},
    {"red_ma", AT(laser_ma[RED]), 0, 150, "the same for red"},
    {"violet_ma", AT(laser_ma[VIOLET]), 0, 287, "the same for violet"},
    {"hold_light", AT(lasers.hold_light), 0, 1, "1: keep each laser's light steady"},
    {"violet_v", AT(violet_v), BIAS_MIN_V, BIAS_MAX_V, "supply of the violet sensor at 25 C, V"},
    {"violet_v_per_c", AT(violet_v_per_c), 0, 0.5f, "and for each degree above, V"},
    {"calibrated", AT(calibrated), 0, 1, "1 after checking with test particles and a flow meter"},
    {"autostart", AT(autostart), 0, 1, "1: measure after every power-up, without a command"},
    {"interval", AT(interval_s), 1, 3600, "seconds per result"},
    {"raw", AT(raw), 0, 1e6f, "keep the raw signals of one in this many particles on the card, 0 = none"},
    {"density", AT(density), 0.5f, 5, "g/cm3, for particles without a flight time while too few others have one"},
};
const int setting_count = sizeof setting_list / sizeof setting_list[0];

static bool is_bool(const setting_t *it) { return it->offset == AT(lasers.hold_light); }

float setting_get(const settings_t *c, const setting_t *it)
{
    const char *p = (const char *)c + it->offset;
    return is_bool(it) ? (float)*(const bool *)(const void *)p : *(const float *)(const void *)p;
}

const setting_t *setting_find(const char *name)
{
    for (int i = 0; i < setting_count; i++)
        if (!strcmp(name, setting_list[i].name))
            return &setting_list[i];
    return NULL;
}

static const char *current_fits(const settings_t *c, int k, float ma)
{
    if (ma == 0)
        return NULL;
    if (ma < 25)
        return "too little for this laser. 0 switches it off";
    return ma > c->lasers.limit_ma[k] ? "above this laser's limit" : NULL;
}

const char *setting_set(settings_t *c, const setting_t *it, float v)
{
    if (!(v >= it->min && v <= it->max))
        return "value out of range";
    for (int k = 0; k < LASERS; k++)
        if (it->offset == AT(laser_ma) + (size_t)k * sizeof(float) && current_fits(c, k, v))
            return current_fits(c, k, v);
    char *p = (char *)c + it->offset;
    if (is_bool(it))
        *(bool *)(void *)p = v != 0;
    else
        *(float *)(void *)p = v;
    return NULL;
}

const char *settings_limit(settings_t *c, int k, float ma)
{
    if (!(ma >= laser_drivers[k].low_ma && ma <= laser_drivers[k].full_ma))
        return "outside what the board can give this laser";
    c->lasers.limit_ma[k] = ma;
    c->laser_ma[k] = fminf(c->laser_ma[k], ma);
    return NULL;
}

void settings_defaults(settings_t *c)
{
    memset(c, 0, sizeof *c);
    c->speed = 80;
    c->speed_factor = 1;
    c->flow_scale = 0.078f; /* 2.1 cm3/s at 27 Pa */
    c->pump_start_v = PUMP_START_V;
    c->violet_v = BIAS_MIN_V; /* low gain until the sensor's own value is known */
    c->violet_v_per_c = 0.15f;
    static const float limit[LASERS] = {120, 130, 260};
    for (int k = 0; k < LASERS; k++) {
        c->lasers.limit_ma[k] = limit[k];
        c->laser_ma[k] = laser_drivers[k].low_ma;
    }
    c->lasers.hold_light = true;
    c->interval_s = 10;
    c->raw = 100;
    c->density = 1.5f;
    c->calibration.version = LINK_VERSION;
    c->calibration.gap[0] = c->calibration.gap[1] = 1;
    for (int i = 0; i < 3 * 6; i++)
        c->calibration.gain[i / 6][i % 6] = 1;
}

static uint32_t crc32(const void *data, size_t n)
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

void settings_seal(settings_t *c)
{
    c->magic = SETTINGS_MAGIC;
    c->crc = crc32(c, AT(crc));
}

static bool lasers_fit(const settings_t *c)
{
    const lasers_cfg_t *l = &c->lasers;
    bool ok = l->stray >= 0 && isfinite(l->stray);
    for (int k = 0; ok && k < LASERS; k++) {
        ok = l->limit_ma[k] >= laser_drivers[k].low_ma && l->limit_ma[k] <= laser_drivers[k].full_ma &&
             !current_fits(c, k, c->laser_ma[k]) && isfinite(l->stray_ma[k]) && l->points[k] >= 0 &&
             l->points[k] <= LASERS_POINTS;
        for (int i = 0; ok && i < l->points[k]; i++)
            ok = isfinite(l->point_ma[k][i]) && l->point_v[k][i] > 0 && isfinite(l->point_v[k][i]) &&
                 (i == 0 || l->point_ma[k][i] > l->point_ma[k][i - 1]);
    }
    return ok;
}

bool settings_load(settings_t *c, const void *stored)
{
    memcpy(c, stored, sizeof *c);
    bool ok = c->magic == SETTINGS_MAGIC && c->crc == crc32(c, AT(crc));
    for (int i = 0; ok && i < setting_count; i++) {
        float v = setting_get(c, &setting_list[i]);
        ok = v >= setting_list[i].min && v <= setting_list[i].max;
    }
    for (int k = 0; ok && k < LASERS; k++)
        ok = c->aim_ref_v[k] >= 0 && c->aim_ref_v[k] < 100;
    ok = ok && lasers_fit(c) && link_calibration_ok(&c->calibration) && c->aim_step <= LASERS * PINS && c->aim_turn < TURNS;
    if (!ok)
        settings_defaults(c);
    return ok;
}

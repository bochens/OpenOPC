#include "sim_lasers.h"
#include <math.h>
#include <string.h>

plant_t plant;

const char *const fault_names[F_COUNT] = {
    "none", "switch 1 stuck closed", "switch 2 stuck closed", "COVER_OK stuck high", "COVER_MID stuck high",
    "COVER_OK stuck low", "COVER_MID stuck low", "electronic fuse stuck on", "electronic fuse blown", "fault line low",
    "clamp open", "clamp shut", "current 25% too high", "current 25% too low", "driver at full current",
    "current reading stuck at 0", "supply 1.5 V too high", "supply 1.5 V too low", "laser burnt out", "temperature sensor open",
    "laser too hot", "trap photodiode fell off", "trap 2.5 times as bright", "stray light", "data processor silent"};

float noise(void)
{
    plant.rng = plant.rng * 6364136223846793005u + 1442695040888963407u;
    return (float)(plant.rng >> 40) / (float)(1 << 24) - 0.5f;
}
int pick(int n) { return (int)((noise() + 0.5f) * (float)n) % n; }
static bool has(fault_t f, int k) { return plant.fault == f && plant.at == k; }

static const float typical[LASERS] = {30, 65, 50} /* data sheets */;
const float volts_per_ma[LASERS] = {0.0040f, 0.0055f, 0.0025f};

void plant_start(uint64_t seed)
{
    memset(&plant, 0, sizeof plant);
    plant.rng = seed * 7919 + 1;
    plant.input_v = 14.4f;
    memcpy(plant.threshold, typical, sizeof typical);
    for (int k = 0; k < LASERS; k++) {
        plant.jumper[k] = true;
        plant.fade[k] = 1;
        plant.pass[k] = 1;
    }
}

void plant_ms(const lasers_out_t *out)
{
    bool en = out->enable;
    bool sw1 = !plant.open1 || plant.fault == F_SWITCH1, sw2 = !plant.open2 || plant.fault == F_SWITCH2;
    bool arm = en && sw1 && sw2;
    bool clamp = plant.fault == F_CLAMP_OPEN ? false : plant.fault == F_CLAMP_SHUT ? true : !arm;
    float trap = 0.004f + 0.0005f * noise(), stray = 0.01f + 0.002f * noise();
    for (int k = 0; k < LASERS; k++) {
        const laser_driver_t *d = &laser_drivers[k];
        float rail = d->supply_v + (has(F_SUPPLY_UP, k) ? 1.5f : has(F_SUPPLY_DOWN, k) ? -1.5f : 0);
        rail = fminf(rail, plant.input_v - 0.4f);
        bool on = (arm || has(F_FUSE_ON, k)) && !has(F_FUSE_BLOWN, k);
        plant.supply[k] += ((on ? rail : 0) - plant.supply[k]) / (on ? 3.0f : 40.0f);
        plant.set[k] += ((clamp ? 0 : out->set_v[k] * d->ma_per_v) - plant.set[k]) / (clamp ? 1.0f : 31.3f * 1.08f);
        float top = plant.jumper[k] ? d->full_ma : d->low_ma;
        float ma = plant.set[k] * top / d->full_ma;
        if (has(F_CURRENT_UP, k))
            ma *= 1.25f;
        if (has(F_CURRENT_DOWN, k))
            ma *= 0.75f;
        if (has(F_CURRENT_FULL, k))
            ma = top;
        if (plant.supply[k] < 4 || has(F_DIODE, k))
            ma = 0;
        plant.ma[k] = ma;
        plant.in.current_ma[k] = has(F_SENSE, k) ? 0 : fmaxf(0, ma + 1.5f + 0.6f * noise());
        plant.in.laser_v[k] = plant.supply[k] + 0.05f * noise();
        plant.in.fuse_ok[k] = !has(F_FUSE_LINE, k) && plant.input_v > 9.7f; /* the fuses lose their own supply */
        float hot = has(F_TEMP_HOT, k) ? 65 : 30 + plant.warm[k];
        float r = expf(3435 * (1 / (hot + 273.15f) - 1 / 298.15f));
        plant.in.temp_ratio[k] = plant.unplugged || has(F_TEMP_OPEN, k) ? 1 : r / (1 + r);
        float light = plant.unplugged ? 0 : fmaxf(0, ma - plant.threshold[k] * expf(plant.warm[k] / 90)) * plant.fade[k];
        trap += light * plant.pass[k] * volts_per_ma[k] * (plant.fault == F_TRAP_GONE ? 0 : plant.fault == F_TRAP_BRIGHT ? 2.5f : 1);
        stray += (plant.pass[k] < 1 ? 0.02f : 0.0003f) * light; /* a pin in the beam shines */
    }
    plant.in.cover_ok = plant.fault == F_LINE_OK || (arm && plant.fault != F_LINE_OK_LOW);
    plant.in.cover_mid = plant.fault == F_LINE_MID || ((sw1 ? en : !sw2) && plant.fault != F_LINE_MID_LOW);
    plant.in.clamped = clamp && plant.input_v > 3;
    plant.in.input_v = plant.input_v;
    plant.in.trap_v = trap;
    plant.in.trap_full = trap > 3;
    plant.in.stray = stray + (plant.fault == F_STRAY ? 0.1f : 0);
    plant.in.samples_alive = plant.fault != F_SILENT;
}

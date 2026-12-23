#include "sensors.h"
#include <math.h>

/* Over two bytes, as Sensirion sends it */
static uint8_t crc8(const uint8_t *b)
{
    uint8_t crc = 0xFF;
    for (int i = 0; i < 2; i++) {
        crc ^= b[i];
        for (int k = 0; k < 8; k++)
            crc = (uint8_t)(crc & 0x80 ? (crc << 1) ^ 0x31 : crc << 1);
    }
    return crc;
}

bool sdp_parse(const uint8_t b[9], float *pa, float *temp_c)
{
    for (int i = 0; i < 9; i += 3)
        if (crc8(b + i) != b[i + 2])
            return false;
    int16_t dp = (int16_t)(b[0] << 8 | b[1]);
    int16_t t = (int16_t)(b[3] << 8 | b[4]);
    int16_t scale = (int16_t)(b[6] << 8 | b[7]);
    if (scale != 240) /* a different sensor model is fitted */
        return false;
    *pa = (float)dp / scale;
    *temp_c = (float)t / 200.0f;
    return true;
}

static uint16_t u16(const uint8_t *b) { return (uint16_t)(b[1] << 8 | b[0]); }
static int16_t s16(const uint8_t *b) { return (int16_t)u16(b); }

void bme_parse_cal(bme_cal_t *c, const uint8_t a[26], const uint8_t b[7])
{
    c->t1 = u16(a);
    c->t2 = s16(a + 2);
    c->t3 = s16(a + 4);
    c->p1 = u16(a + 6);
    c->p2 = s16(a + 8);
    c->p3 = s16(a + 10);
    c->p4 = s16(a + 12);
    c->p5 = s16(a + 14);
    c->p6 = s16(a + 16);
    c->p7 = s16(a + 18);
    c->p8 = s16(a + 20);
    c->p9 = s16(a + 22);
    c->h1 = a[25];
    c->h2 = s16(b);
    c->h3 = b[2];
    c->h4 = (int16_t)((int8_t)b[3] * 16 | (b[4] & 0x0F));
    c->h5 = (int16_t)((int8_t)b[5] * 16 | b[4] >> 4);
    c->h6 = (int8_t)b[6];
}

/* The formulas are the double precision ones in the BME280 data sheet. */
bool bme_parse(const bme_cal_t *c, const uint8_t r[8], float *temp_c, float *pa,
               float *rh)
{
    int32_t ap = r[0] << 12 | r[1] << 4 | r[2] >> 4;
    int32_t at = r[3] << 12 | r[4] << 4 | r[5] >> 4;
    int32_t ah = r[6] << 8 | r[7];
    if (at == 0x80000 || ap == 0x80000 || c->p1 == 0)
        return false;

    double v1 = (at / 16384.0 - c->t1 / 1024.0) * c->t2;
    double d = at / 131072.0 - c->t1 / 8192.0;
    double fine = v1 + d * d * c->t3;
    *temp_c = (float)(fine / 5120.0);

    v1 = fine / 2.0 - 64000.0;
    double v2 = v1 * v1 * c->p6 / 32768.0;
    v2 += v1 * c->p5 * 2.0;
    v2 = v2 / 4.0 + c->p4 * 65536.0;
    v1 = (c->p3 * v1 * v1 / 524288.0 + c->p2 * v1) / 524288.0;
    v1 = (1.0 + v1 / 32768.0) * c->p1;
    if (v1 == 0)
        return false;
    double p = 1048576.0 - ap;
    p = (p - v2 / 4096.0) * 6250.0 / v1;
    v1 = c->p9 * p * p / 2147483648.0;
    v2 = p * c->p8 / 32768.0;
    *pa = (float)(p + (v1 + v2 + c->p7) / 16.0);

    double h = fine - 76800.0;
    h = (ah - (c->h4 * 64.0 + c->h5 / 16384.0 * h)) *
        (c->h2 / 65536.0 *
         (1.0 + c->h6 / 67108864.0 * h * (1.0 + c->h3 / 67108864.0 * h)));
    h *= 1.0 - c->h1 * h / 524288.0;
    *rh = (float)(h > 100 ? 100 : h < 0 ? 0 : h);
    return true;
}

bool sht_parse(const uint8_t b[6], bool sht3x, float *temp_c, float *rh)
{
    if (crc8(b) != b[2] || crc8(b + 3) != b[5])
        return false;
    float part = (float)(b[3] << 8 | b[4]) / 65535.0f;
    float h = sht3x ? 100.0f * part : -6.0f + 125.0f * part;
    *temp_c = -45.0f + 175.0f * (float)(b[0] << 8 | b[1]) / 65535.0f;
    *rh = h > 100 ? 100 : h < 0 ? 0 : h;
    return true;
}

float ntc_celsius(float ratio)
{
    if (!(ratio > 0.03f && ratio < 0.97f))
        return NAN;
    float r = ratio / (1.0f - ratio); /* resistance / 10k */
    return 1.0f / (1.0f / 298.15f + logf(r) / 3435.0f) - 273.15f;
}

float flow_cm3_s(float sensor_pa, float temp_c, float air_pa, float r1, float r2)
{
    /* The sensor is calibrated at 966 hPa and measures by moving a little air,
     * so its reading scales with air pressure (Sensirion, "Signal
     * compensation" application note). */
    float dp = sensor_pa * 96600.0f / air_pa;
    float t = temp_c + 273.15f;
    /* Sutherland's formula for the viscosity of air */
    float mu = powf(t / 298.15f, 1.5f) * (298.15f + 110.4f) / (t + 110.4f);
    float rho = air_pa / 101325.0f * 298.15f / t;
    float a = r1 * mu, b = r2 * rho, sign = dp < 0 ? -1.0f : 1.0f;
    dp *= sign;
    float q = b > 1e-6f ? (sqrtf(a * a + 4 * b * dp) - a) / (2 * b) : dp / a;
    return sign * q;
}

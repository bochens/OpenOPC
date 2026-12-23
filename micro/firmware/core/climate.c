#include "climate.h"
#include <math.h>

bool bmp581_parse(const uint8_t b[6], float *temp_c, float *pa)
{
    int32_t t = (int32_t)((uint32_t)b[2] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[0] << 8);
    uint32_t p = (uint32_t)b[5] << 16 | (uint32_t)b[4] << 8 | b[3];
    float c = (float)(t / 256) / 65536.0f, pressure = (float)p / 64.0f;
    /* the range of the data sheet. Without a measurement it gives 7F7F7F */
    if (!(c >= -40 && c <= 85 && pressure >= 30000 && pressure <= 125000))
        return false;
    *temp_c = c;
    *pa = pressure;
    return true;
}

float thermistor_c(float ratio)
{
    if (!(ratio > 0.02f && ratio < 0.98f))
        return NAN;
    float r = 1.0f / ratio - 1.0f; /* resistance / 47k */
    return 1.0f / (1.0f / 298.15f + logf(r) / 4075.0f) - 273.15f;
}

float air_celsius(float thermistor, float board, float warmth)
{
    return thermistor - warmth * (board - thermistor);
}

bool too_hot(bool was, float board_c)
{
    return was ? !(board_c < 70) : board_c >= 75;
}

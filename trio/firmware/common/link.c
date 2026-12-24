#include "link.h"
#include <string.h>

_Static_assert(sizeof(link_sensors_t) == 16 && sizeof(link_air_t) == 100, "both processors must agree");

static uint16_t crc16(uint16_t crc, uint8_t byte) /* CCITT */
{
    crc ^= (uint16_t)(byte << 8);
    for (int k = 0; k < 8; k++)
        crc = (uint16_t)(crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1);
    return crc;
}

int link_feed(link_t *l, uint8_t byte)
{
    uint32_t n = l->n++;
    if (n == 0) {
        if (byte != 0xA5)
            l->n = 0;
        l->crc = 0xFFFF;
        return 0;
    }
    if (n < 4u + l->length || n < 4)
        l->crc = crc16(l->crc, byte);
    if (n == 1) {
        l->type = byte;
        l->length = 0;
    } else if (n == 2) {
        l->length = byte;
    } else if (n == 3) {
        l->length |= (uint16_t)(byte << 8);
        if (l->length > LINK_MAX) {
            l->n = l->length = 0;
            l->bad++;
        }
    } else if (n < 4u + l->length) {
        l->data[n - 4] = byte;
    } else if (n == 4u + l->length) {
        l->got = byte;
    } else {
        l->n = 0;
        l->data[l->length] = 0;
        if ((l->got | byte << 8) == l->crc)
            return l->type;
        l->bad++;
    }
    return 0;
}

int link_pack(uint8_t *out, link_type_t type, const void *data, int n)
{
    if (n < 0 || n > LINK_MAX)
        return 0;
    out[0] = 0xA5;
    out[1] = (uint8_t)type;
    out[2] = (uint8_t)n;
    out[3] = (uint8_t)(n >> 8);
    if (n)
        memcpy(out + 4, data, (size_t)n);
    uint16_t crc = 0xFFFF;
    for (int i = 1; i < n + 4; i++)
        crc = crc16(crc, out[i]);
    out[n + 4] = (uint8_t)crc;
    out[n + 5] = (uint8_t)(crc >> 8);
    return n + LINK_EXTRA;
}

bool link_struct(const link_t *l, void *to, uint32_t size)
{
    uint32_t version;
    if (l->length != size)
        return false;
    memcpy(&version, l->data, sizeof version);
    if (version != LINK_VERSION)
        return false;
    memcpy(to, l->data, size);
    return true;
}

bool link_calibration_ok(const link_calibration_t *c)
{
    bool ok = true;
    for (int i = 0; i < 2; i++)
        ok &= c->gap[i] > 0.8f && c->gap[i] < 1.25f;
    for (int i = 0; i < 3 * 6; i++)
        ok &= c->gain[i / 6][i % 6] > 0.3f && c->gain[i / 6][i % 6] < 3;
    return ok;
}

/* Arithmetic for the flow sensor, air sensor and laser thermistor.
 * No bus access here: the board code hands over the bytes it read. */
#ifndef OPC_SENSORS_H
#define OPC_SENSORS_H
#include <stdbool.h>
#include <stdint.h>

/* Sensirion SDP810-125Pa, address 0x25 */
#define SDP_ADDR 0x25
#define SDP_START 0x3615  /* continuous, average until read, pressure mode */
#define SDP_STOP 0x3FF9
bool sdp_parse(const uint8_t b[9], float *pa, float *temp_c);

/* Bosch BME280, address 0x76 */
#define BME_ADDR 0x76
typedef struct {
    uint16_t t1; int16_t t2, t3;
    uint16_t p1; int16_t p2, p3, p4, p5, p6, p7, p8, p9;
    uint8_t h1; int16_t h2; uint8_t h3; int16_t h4, h5; int8_t h6;
} bme_cal_t;
/* a: 26 bytes from register 0x88, b: 7 bytes from register 0xE1 */
void bme_parse_cal(bme_cal_t *c, const uint8_t a[26], const uint8_t b[7]);
/* raw: 8 bytes from register 0xF7. False if the sensor has not measured. */
bool bme_parse(const bme_cal_t *c, const uint8_t raw[8], float *temp_c,
               float *pa, float *rh);

/* Sensirion SHT40, address 0x44, used by OpenOPC Micro. b: 6 bytes, 9 ms after
 * the command. */
#define SHT_ADDR 0x44
#define SHT_MEASURE 0xFD
bool sht_parse(const uint8_t b[6], float *temp_c, float *rh);

/* Laser holder thermistor: 10k at 25 C, beta 3435, 10k to the supply.
 * ratio = pin voltage / supply. Returns NAN if open or shorted. */
float ntc_celsius(float ratio);

/* Flow tube. Pressure drop = r1 * Q * viscosity + r2 * Q^2 * density, both
 * relative to dry air at 25 C and 1013.25 hPa. Q in cm3/s at tube conditions. */
#define FLOW_R1_DEFAULT 37.98f /* Pa per cm3/s: steel tube, 25.4 mm long, 0.838 mm bore */
#define FLOW_R2_DEFAULT 4.34f  /* ends of the tube, calculated */
float flow_cm3_s(float sensor_pa, float temp_c, float air_pa, float r1, float r2);
#endif

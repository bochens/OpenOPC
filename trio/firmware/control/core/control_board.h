/* What control.c needs from the board, besides Light's board_api.h. */
#ifndef TRIO_CONTROL_BOARD_H
#define TRIO_CONTROL_BOARD_H
#include "board_api.h"
#include "keep.h"

typedef struct { float input_v, v9, v6, pump_v, bias_v; } supplies_t;
supplies_t board_supplies(void);

typedef enum { BUS_AIR, BUS_POWER } bus_t;
void board_wires(bus_t b);             /* which pins wires.h moves from now on */
void board_fan(float share);           /* 0: off, 1: full speed. Not a number: full */
int board_fan_pulses(void);            /* since the last call */
bool board_button(void);               /* pressed */
float board_pump_ratio(void);          /* the pump's thermistor / supply */

void board_bias(bool enable, float set_v);
bool board_read_nozzle(uint8_t raw[4]);

void board_trig(bool high);            /* to the counter: this moment counts */
void board_counter_reset(bool hold);
/* To the counter. Queues the whole packet, or returns false if there is no room. */
bool board_send(const uint8_t *packet, int n);

const void *board_stored_settings(void);
bool board_store_settings(const void *data, uint32_t len); /* 25 ms: only with the lasers off */
keep_t board_kept(void);
bool board_keep(keep_t k);             /* the same */
/* A number that the clock's battery keeps. 0: none */
uint32_t board_last_alive(void);
void board_alive(uint32_t unix_s);
#endif

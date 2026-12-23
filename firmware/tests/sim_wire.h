/* The sensor outside the box, bit by bit. Implements board_wire() of outside.h. */
#ifndef SIM_WIRE_H
#define SIM_WIRE_H
#include <stdbool.h>

typedef struct {
    bool fitted, data_shorted, clock_shorted, wrong_sum;
    float temp_c, humidity;
    int readings;              /* taken so far */
    int bits;                  /* clock pulses so far */
} sim_wire_t;
extern sim_wire_t sim_wire;
void sim_wire_reset(void);     /* fitted, 25 C, 40% */
void sim_wire_cut(int bits);   /* pulled out after so many more clock pulses. -1: never */
#endif

/* I2C over two pins that have no I2C hardware, one step at a time, at 50 kHz or
 * less. A transfer takes as long as its bytes, so call it from the main loop. */
#ifndef OPC_WIRES_H
#define OPC_WIRES_H
#include <stdbool.h>
#include <stdint.h>

/* From the board. A wire is let go to go high, or pulled low. */
typedef enum { WIRE_CLOCK, WIRE_DATA } wire_t;
void board_wire(wire_t w, bool high);
bool board_wire_high(wire_t w);
void board_wire_wait(void);        /* 10 us or more */

/* Writes n_out bytes, then reads n_in. Either may be 0. False: nobody answers, or
 * a wire is stuck. */
bool wires_transfer(uint8_t addr, const uint8_t *out, int n_out, uint8_t *in, int n_in);
#endif

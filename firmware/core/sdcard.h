/* Reads and writes blocks of a memory card over four wires (SPI). The commands
 * follow the SD Association's "Physical Layer Simplified Specification",
 * chapter 7. FatFs calls this through the functions of its diskio.h. */
#ifndef OPC_SDCARD_H
#define OPC_SDCARD_H
#include <stdbool.h>
#include <stdint.h>

/* From the board */
void bus_fast(bool fast);          /* false: at most 400 kHz, true: 10 MHz or so */
void bus_select(bool on);          /* SD_CS low */
uint8_t bus_byte(uint8_t out);
/* Called again and again while the card is busy. One wait takes half a second
 * at most, but a write to a file can need many. */
void card_wait(void);
#endif

/* A simulated board for the counter: six sensors with particles, the control
 * processor, a computer and a memory card of 8 GB.
 *
 * The scatter signals come from the counting code's own tables, so this tests
 * the program, not the sizes. */
#ifndef SIM_H
#define SIM_H
#include "counter.h"
#include "draw.h"
#include "link.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    /* set these */
    double per_s;              /* particles */
    double um;                 /* size of all, or 0 for a mixture */
    double density;            /* g/cm3 */
    int ball;                  /* 1 and on: test spheres, row ball - 1 of trio_spheres. 0: air */
    double dust;               /* share of other particles among them */
    double gap[2], gain[COLOURS][SENSORS]; /* the real instrument / the drawn one */
    link_calibration_t stored; /* the last packet with a calibration */
    int stored_n;
    bool trig;                 /* the control processor's TRIG line */
    link_air_t air;
    bool air_on;               /* the control processor sends link_air_t */
    bool usb;                  /* a computer listens */
    uint32_t card_blocks;      /* 0: no card */
    int card_wait_ms;          /* a write takes this long */
    unsigned buttons;          /* pressed now */
    int looks_per_block;       /* how much time the main loop gets */
    /* results */
    uint64_t made;             /* particles */
    double made_ug;            /* their mass */
    link_sensors_t sensors;
    uint32_t sensors_n;
    uint8_t screen[SCREEN_BYTES]; /* the last picture sent */
    uint32_t pictures;
    bool screen_light, radio;
    char radio_log[1 << 20];   /* text for the radio */
    uint32_t stores;           /* times the program was to be stored */
    uint32_t radio_loads;      /* times it was made ready for a new program */
    uint32_t radio_lost;       /* texts that found no room */
    char command[256];         /* the last line passed on to the control processor */
} sim_t;
extern sim_t sim;
extern char sim_log[1 << 20];  /* all text for the computer */

void sim_start(uint64_t seed);
void sim_run(double seconds);
void sim_clear(void);          /* forget the text */
void sim_host(const char *line);
void sim_from_control(link_type_t type, const void *data, int n);
bool sim_saw(const char *text);
/* A number from the last line that has this name */
double sim_value(const char *name);
double sim_random(void);
/* Reads a file on the card. Returns its size, or -1. */
long sim_file(const char *name, void *to, unsigned most);
#endif

/* What is different in OpenOPC Micro for the code shared with OpenOPC Light
 * (firmware/core). The build includes this file before every other one. */
#ifndef OPC_DESIGN_H
#define OPC_DESIGN_H

/* Analog chain, from the sensor board's drawing. All per nA of photocurrent at
 * the top of a 10 us scatter signal; the amplifier's filter takes 14% off it. */
#define AMP_V_PER_NA 0.00086f     /* SIG_LO, R1 = 1 MOhm: 1 mV per nA for steady light */
#define HIGH_GAIN 15.8f           /* SIG_HI / SIG_LO */
#define REST_V 1.65f              /* SIG_LO in the dark */
#define HI_REST_V 0.30f           /* steady light does not move SIG_HI */

/* SIG_LO and SIG_BIG together make the low-gain channel: see merge.h. */
#define BIG_REST_V 3.0f
#define BIG_V_PER_NA 0.000035f    /* SIG_BIG */
#define STEADY_NA_PER_COUNT 0.806f /* SIG_LO, light that does not change */

/* Scatter signals last 7 to 27 us, 10 us on average: about half of Light's. */
#define DET_FIND_BITS 2           /* two running sums of 4 samples */
#define DET_HEIGHT_BITS 1         /* one of 2 samples */
#define HEIGHT_KEPT 0.98f

#define BINS 13
#define RESPONSE_POINTS 90        /* in response_table.c */
#define PARTICLE_KINDS 3          /* also a table for humid air */
#define REPORT_MAX 2600
#endif

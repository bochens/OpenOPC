/* What is different in OpenOPC Nano for the code shared with OpenOPC Light
 * (firmware/core). The build includes this file before every other one. */
#ifndef OPC_DESIGN_H
#define OPC_DESIGN_H

/* Analog chain, from nano/electronics/signal.kicad_sch */
#define AMP_V_PER_NA 0.00402f     /* R12, 4.02 MOhm */
#define REST_V 1.0f               /* amplifier output in the dark */
#define HIGH_GAIN 16.0f           /* 1 + R16 / R17 */

#define BINS 7
#define RESPONSE_POINTS 80        /* in response_table.c */

/* This processor has a third of the memory of Light's. */
#define CAPTURE_BLOCK 512
#define REPORT_MAX 1400
#endif

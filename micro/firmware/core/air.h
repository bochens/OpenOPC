/* How much air was sampled. The fan is only on or off and gives no signal, but
 * a particle crosses a sheet of light of known thickness, so the length of its
 * scatter signal shows the air speed. The air in one second is compared with a day on
 * which a flow meter measured it. */
#ifndef OPC_AIR_H
#define OPC_AIR_H
#include <stdbool.h>
#include <stdint.h>
#include "sizing.h"

#define AIR_CM3_S 2.69f           /* 1.6 x 0.7 mm slot at 2.4 m/s, calculated */
#define AIR_MIN_CM3_S 0.5f         /* a flow meter may show this much */
#define AIR_MAX_CM3_S 6.0f
/* Larger particles are thicker than the light and scatter for longer. */
#define AIR_FROM_UM 0.35f
#define AIR_TO_UM 1.0f
#define AIR_BIN_US 0.25f
#define AIR_BINS 160              /* up to 40 us */
#define AIR_LEAST 500u            /* scatter signals for a median good to about 2% */

typedef struct { uint32_t n[AIR_BINS], all; } scatter_t;
void scatter_clear(scatter_t *f);
/* One scatter signal: its area divided by its height, in us */
void scatter_add(scatter_t *f, float width_us);
float scatter_median(const scatter_t *f); /* NAN with fewer than AIR_LEAST */

/* Air speed as a share of the speed on the day that gave ref_us */
float air_share(float ref_us, float width_us);

extern const float inlet_factor[BINS]; /* in response_table.c */
#endif

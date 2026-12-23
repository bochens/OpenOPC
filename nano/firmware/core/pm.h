/* What Nano adds to the shared code for PM values (firmware/core/mass.h) */
#ifndef OPC_PM_H
#define OPC_PM_H
#include "mass.h"

/* um: the size read from a scatter signal. density in g/cm3 */
void pm_add(mass_t *m, float um, float density);
#endif

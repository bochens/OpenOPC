#include "pm.h"
#include <math.h>

/* The share of particles that the air carries to the light, from the 3D flow
 * model of the inlet and the nozzle, with the openings sideways in still air.
 * um: aerodynamic size. The share is lower still above 11.6 um, but there a few
 * chance particles would then decide the PM10 value. */
static float arrives(float um)
{
    static const float at[][2] = {{1, 0.92f}, {2.5f, 0.90f}, {4, 0.85f}, {5, 0.83f}, {6, 0.78f},
                                  {7, 0.72f}, {8.5f, 0.62f}, {10, 0.53f}, {11.6f, 0.40f}};
    enum { N = sizeof at / sizeof at[0] };
    if (um <= at[0][0])
        return at[0][1];
    for (int i = 1; i < N; i++)
        if (um < at[i][0])
            return at[i - 1][1] + (at[i][1] - at[i - 1][1]) * (um - at[i - 1][0]) / (at[i][0] - at[i - 1][0]);
    return at[N - 1][1];
}

void pm_add(mass_t *m, float um, float density)
{
    /* Scatter signals hardly differ between these sizes. Air has far more of the
     * smaller ones, so their mean mass is that of a 0.53 um particle. */
    if (um > 0.42f && um < 0.86f)
        um = 0.53f;
    mass_add(m, um, density, arrives(um * sqrtf(density)));
}

# OpenOPC Light

An optical particle counter for 0.2 to 10 µm with sheath flow and a controlled sample flow. Two rotary vane pumps in a row draw the air in,
a flow sensor holds the flow, and the sheath keeps the sample in the middle of the laser sheet. The flow stays constant with a long hose,
a filter or a dryer in front. The box is 17.7 x 8.8 x 9 cm. The numbers on this
page are calculated from the design.

<a href="https://claude.ai/artifact/DCKbmPZxLrd1c6Av4wA1UN"><img src="images/closed.png" width="560" alt="The closed instrument, a black box 17.7 cm long, 8.8 cm deep and 9 cm tall on its feet, next to a soda can"></a>

**[Open the 3D model of Light](https://claude.ai/artifact/DCKbmPZxLrd1c6Av4wA1UN)**

Air goes in through the small funnel on top. A hose fitting can take its place when you want to connect tubing. Power comes in
through the USB-C port, from a charger or a power bank. A light in the front window shows steady blue while it measures and blinks yellow if something is wrong.

## Specifications

| | |
| --- | --- |
| Size range (optical diameter) | 0.2 to 10 µm |
| 50% counting efficiency at | 0.18 µm for ambient aerosol |
| Sizing bias (simulated, ambient aerosol) | 0.8% typical, at most 49%, near 3.2 µm |
| Sizing resolution | separates two diameters with a ratio of 1.4 |
| Coincidence loss | 3% at 1,000 particles per cm³, 10% at 2,900 per cm³ |
| Flow | sample 1 cm³/s, sheath 2 cm³/s |
| Laser | red, 658 nm. 54 mW at the sample |
| In front of the inlet | up to 5 m of thin hose with a filter and a dryer |
| Also measures | temperature and humidity with a probe outside the box, and air pressure |
| Data | number size distribution in 20 bins, and on request single-particle data, over USB-C or on a micro-SD card |
| Power | 5 V from a 3 A supply, about 2.5 W while measuring |
| Parts cost | about $645 with the outside probe, plus the circuit boards |

Ambient aerosol here means spheres with a refractive index of 1.50. The sizes come from the [size test](../checks/sizing/SIZING.md) that every OpenOPC design uses. The full answer for Light is in
[`checks/sizing/results/light.txt`](../checks/sizing/results/light.txt).

## How it works

![Cut through the optics block, seen from above, showing the light path](images/light-path.png)

**Optics.** This cut is level and seen from above. A lens shapes the laser beam into a thin sheet. When a particle crosses
it, the curved mirror collects part of the scattered light onto the photodiode. The transmitted beam ends in a beam trap of black glass.

![Cut through the optics block, seen from the side. On the left with the funnel, on the right with the hose fitting and a hose](images/air-path.png)

**Flow.** This cut is upright, through the jet. The sheath flow focuses the sample to a jet 0.8 mm wide, so that every particle crosses
the laser sheet near its peak intensity. After the sensing volume, the air goes through a filter, the two pumps and a second filter. Part of it is recirculated as
sheath air. The rest is measured and leaves through slots in the floor. Narrow steel tubes inside the air manifold act as flow restrictors and set the
ratio of sheath to sample flow, so a hose or filter on the inlet hardly changes it.

The funnel samples ambient air and snaps in. For tubing, a fitting with a 1/4 inch steel tube takes its place, held by two screws. Both swap
from outside. See [Connecting a hose](cad/README.md#connecting-a-hose).

In these two pictures the insides are drawn light grey, so that the light and the air are easy to follow. The real parts are black. The
laser beam is drawn thicker than it is.

![Left, a cut through the air jet coloured by speed. Right, the speed across the jet at the laser](images/airflow.png)

**Jet velocity.** 3D CFD of the drawn nozzle. The sample (grey band) stays in the middle 0.76 mm of the jet, inside the
sheath. The particles cross the laser at 2.1 m/s on average, all between 1.8 and 2.4 m/s.

![Left, a cut through the funnel in a 2 m/s wind, coloured by air speed. Right, the inlet efficiency against aerodynamic diameter](images/inlet-in-wind.png)

**Inlet efficiency in wind.** The same simulation with a crosswind over the funnel in its flat top. At 3 µm aerodynamic diameter, the inlet efficiency is
95% at 0.5 m/s, 87% at 1 m/s and 62% at 2 m/s. At 10 µm it falls to 12% at 2 m/s, so sample coarse particles out of the wind.

![Inside the instrument, seen from behind, with the main parts labelled](images/inside.png)

**Inside.** The cover is off, and you look from behind. Every hose and cable is drawn at its real length. Four screws aim the curved mirror, and
two more aim the laser. The laser is focused by turning a small wheel inside the optics block. A second photodiode monitors the
laser, and the firmware holds its power constant. The two pumps hang in soft foam, so that their vibration doesn't reach the optics.

## Building it

1. Work through the [laser safety checklist](../SAFETY.md). The laser is class 3B, and the checklist says when it may be connected.
2. Get the parts from the [parts list](bom/README.md), and the two boards from [`electronics/`](../electronics/README.md).
3. Print and assemble with the steps in [`cad/`](cad/README.md). They also cover aiming, focusing and the leak test.
4. Load the [firmware](../firmware/README.md), test it with a resistor in place of the laser, and calibrate the flow with a flow meter and the sizing with PSL spheres.

## Files

- [`cad/`](cad/README.md): 3D model as STEP and editable source, printing and assembly steps, printed tools
- [`bom/`](bom/README.md): parts lists with prices
- `analysis/`: calculations for the light, signal, noise, air, heat and laser safety, each with its saved output
- [`../electronics/`](../electronics/README.md): the detector board and the main board, for KiCad 9
- [`../firmware/`](../firmware/README.md): the program for the main board

The scripts in `analysis/` need Python 3.12 or newer with numpy. `feasibility.py` and `instrument_model.py` also need the
`sizedistmerge` package, and `instrument_model.py` needs miepython. It estimates the whole instrument and makes the pulse height table
that the firmware uses:

```sh
python light/analysis/instrument_model.py   # a few minutes
```

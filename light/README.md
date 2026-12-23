# OpenOPC Light

A particle counter for 0.2 to 10 µm with a steady, measured air flow. Two rotary vane pumps in a row draw the air in,
a flow sensor holds the flow, and a sleeve of filtered air keeps the sample in the middle of the laser. The flow stays right with a long hose,
a filter or a dryer in front. The box is 17.7 x 8.8 x 9 cm. The numbers on this
page are calculated from the design.

<a href="https://claude.ai/artifact/DCKbmPZxLrd1c6Av4wA1UN"><img src="images/closed.png" width="560" alt="The closed instrument, a black box 17.7 cm long, 8.8 cm deep and 9 cm tall on its feet, next to a soda can"></a>

**[Open the 3D model of Light](https://claude.ai/artifact/DCKbmPZxLrd1c6Av4wA1UN)**

Air goes in through the small funnel on top. A hose fitting can take its place when you want to connect tubing. Power comes in
through the USB-C port, from a charger or a power bank. A light in the front window shows steady blue while it measures and blinks yellow if something is wrong.

## Specifications

| | |
| --- | --- |
| Size range | 0.2 to 10 µm |
| Smallest size, half of the particles counted | 0.18 µm for ordinary outdoor particles |
| Size accuracy (simulated) | within 10% for ordinary outdoor particles |
| Two sizes told apart | if one is 1.4 times the other |
| Concentration | 3% of the particles missed at 1,000 per cm³, 10% at 2,900 per cm³ |
| Sample | 1 cm³ a second, inside 2 cm³ a second of filtered air |
| Laser | red, 658 nm. 54 mW reach the air |
| In front of the inlet | up to 5 m of thin hose with a filter and a dryer |
| Also measures | temperature and humidity with a probe outside the box, and air pressure |
| Data | counts by size, and on request the signal of every particle, over USB-C or on a micro-SD card |
| Power | 5 V from a 3 A supply, about 2.5 W while measuring |
| Parts cost | about $645 with the outside probe, plus the circuit boards |

The sizes come from the [size test](../checks/sizing/SIZING.md) that every OpenOPC design uses. The full answer for Light is in
[`checks/sizing/results/light.txt`](../checks/sizing/results/light.txt).

## How it works

![Cut through the optics block, seen from above, showing the light path](images/light-path.png)

**Light.** This cut is level and seen from above. A lens flattens the laser beam into a thin sheet of light. When a particle crosses
it, the curved mirror gathers part of the scattered light onto the photodiode. What is left of the beam ends in a trap of black glass.

![Cut through the optics block, seen from the side. On the left with the funnel, on the right with the hose fitting and a hose](images/air-path.png)

**Air.** This cut is upright, through the air jet. Filtered air squeezes the sample to a jet 0.8 mm wide, so that every particle crosses
the brightest part of the light. After the light, the air goes through a filter, the two pumps and a second filter. Part of it returns as the
filtered air around the sample. The rest is measured and leaves through slots in the floor. Narrow steel tubes inside the air manifold set how
the air divides, so a hose or filter on the inlet hardly changes it.

The funnel takes in open air and snaps in. For tubing, a fitting with a 1/4 inch steel tube takes its place, held by two screws. Both swap
from outside. See [Connecting a hose](cad/README.md#connecting-a-hose).

In these two pictures the insides are drawn light grey, so that the light and the air are easy to follow. The real parts are black. The
laser beam is drawn thicker than it is.

![Left, a cut through the air jet coloured by speed. Right, the speed across the jet at the laser](images/airflow.png)

**Air speed.** A 3D airflow simulation of the drawn nozzle. The particles (grey band) stay in the middle 0.76 mm of the jet, and the filtered
air flows around them. They cross the laser at 2.1 m/s on average, all between 1.8 and 2.4 m/s.

![Left, a cut through the funnel in a 2 m/s wind, coloured by air speed. Right, the share of particles that get in against their size](images/inlet-in-wind.png)

**Wind.** The same simulation with the funnel in a wind along a flat top. In a 2 m/s breeze, 78% of 3 µm particles get in. In 0.5 m/s it is 96%.
Sizes are for particles as dense as water.

![Inside the instrument, seen from behind, with the main parts labelled](images/inside.png)

**Inside.** The cover is off, and you look from behind. Every hose and cable is drawn at its real length. Four screws aim the curved mirror, and
two more aim the laser. The laser is focused by turning a small wheel inside the optics block. A second photodiode watches the
laser, and the firmware keeps its brightness steady. The two pumps hang in soft foam, so that they don't shake the light.

## Building it

1. Work through the [laser safety checklist](../SAFETY.md). The laser is class 3B, and the checklist says when it may be connected.
2. Get the parts from the [parts list](bom/README.md), and the two boards from [`electronics/`](../electronics/README.md).
3. Print and assemble with the steps in [`cad/`](cad/README.md). They also cover aiming, focusing and the leak test.
4. Load the [firmware](../firmware/README.md), test it with a resistor in place of the laser, and calibrate the flow and the sizes.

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

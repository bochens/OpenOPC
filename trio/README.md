# OpenOPC Trio

A research instrument that sizes and characterizes single particles from 0.15 to 20 µm. Each particle crosses three laser sheets in a row, at 520, 658 and
405 nm, 0.2 mm apart, in an accelerated jet. Trio measures it in two ways. Elastic light scattering at five angles and three wavelengths gives the optical diameter and
constrains the refractive index. From 0.5 to 10 µm, the time of flight between the sheets gives the aerodynamic diameter as an independent
measurement. The numbers on this page come from calculation and simulation.

[![Trio's closed housing: a black box with a screen and three buttons on the front, the aerosol inlet and the temperature and humidity probe on top, and the red laser key on the left](images/closed.png)](https://claude.ai/artifact/YYovkTvBVShBkPWUU4fkpD)

**[Open the 3D model of Trio](https://claude.ai/artifact/YYovkTvBVShBkPWUU4fkpD)**

| | |
| --- | --- |
| Size | 255 x 130 mm, 101 mm tall without the inlet and the feet, 108 mm with the feet |
| Weight | about 3.4 kg with the battery, calculated |
| Flow | sample 2.1 cm³/s, sheath 8.2 cm³/s, filtered and recirculated |
| Power | 12 V, or the built-in 75 Wh lithium-ion battery for about 6 h |
| Data | USB-C, micro-SD card, wireless |
| Display | 2.7 inch reflective screen with three buttons |
| Also measures | temperature and humidity with a probe outside the box, and air pressure |
| Operating temperature | up to 40 °C, in the shade |

## How it works

![Cut through the optics seen from above: three lasers, four mirrors, two lenses, the sensing volume and six detectors](images/light-path.png)

1. **Three parallel laser beams.** Four flat mirrors bring the green and violet beams next to the red one. All three pass the same two
   lenses, which focus them into thin sheets: green on top, red in the middle, violet below. No dichroic mirrors are needed.
2. **Accelerating nozzle.** A pump draws the flow through a round 0.45 mm nozzle at 80 m/s. The sheath flow keeps the sample on the axis, so
   that every particle crosses the centre of the laser sheets.
3. **Five silicon photodiodes** at different scattering angles. With three wavelengths they sample the angular and spectral dependence of the
   scattered intensity, which depends on diameter and refractive index.
4. **One avalanche photodiode** behind a lens with a large collection angle detects only 405 nm. It sizes the particles below about 0.2 µm, near the Rayleigh regime, where scattering is weak.
5. **Three time stamps.** Two alone cannot separate particle inertia from a fluctuation of the jet velocity. The third resolves this ambiguity.
6. **Beam trap.** The transmitted beams end in a black tube, closed by a small chip of silicon. A photodiode beside it checks
   the power of each laser about once a minute, so that the firmware can hold it constant.

The raw scatter signals of every particle are recorded, so that they can be used to train particle classification models.

![Three charts of Trio's scatter signal against optical diameter at 405, 520 and 658 nm, with one curve for each detector](images/response.png)

**Response functions.** Calculated with Mie theory for spheres with a refractive index of 1.50, integrated over the collection angles of each detector. The signal is
the peak photocurrent before any gain. The ring collects near-forward scattering from 12 to 22°. Three detectors sit at 45, 90 and 135° in the horizontal plane, and a
fourth at 90°, 55° out of that plane, senses the polarization dependence. The avalanche photodiode collects 90 ± 50° at 405 nm only.

![Trio without its cover, screen and power board, with the main parts labelled](images/inside.png)

## Calculated performance

| | Value | From |
| --- | --- | --- |
| Size range (optical diameter) | 0.15 to 20 µm | the [sizing test](../checks/sizing/SIZING.md) shared by all four instruments, and air flow simulation |
| Largest median bias in the simulation | +53% at 5.7084 µm for ambient aerosol (refractive index 1.50) | the shared optical test without flight time |
| Largest median bias with flight time when available | 19.6% at the assumed 1.5 g/cm³, 23.3% at 1.2 and 21.8% at 1.8 g/cm³ | [simulated particles run through the firmware](firmware/README.md#results) |
| 50% counting efficiency at | 0.13 µm for ambient aerosol | the sizing test |
| Coincidence loss | 0.2% at 1,000 particles per cm³, 2% at 10,000 per cm³ | the sizing test |
| Maximum concentration | 10,000 particles per cm³, set by the processor load of 76% | [`firmware/test_speed.py`](firmware/README.md#is-the-processor-fast-enough) |
| Sizing resolution | separates two diameters with a ratio of 1.44 | the sizing test |
| Aerodynamic diameter from time of flight | 0.5 to 10 µm | flow simulation |
| Below 0.5 µm | particles follow the gas and time of flight carries no size information. Light scattering is used | `analysis/trio.py` |
| PM2.5 for five model ambient aerosols | typically within 2 to 5%. A single-wavelength OPC: 22 to 35%, or 3 to 10% after one correction | [`firmware/test_outdoor.py`](firmware/README.md#outdoor-air) |

The time-of-flight error requires the heights of the three sheets to be known to 0.2 µm and the sheets to be parallel within 0.25 degrees.
Both are calibrated with PSL spheres.

## What has been tested on the drawing

| Test | Result |
| --- | --- |
| Collisions between the 374 bodies | passed, none |
| Assembly in order, 164 steps, tool access to all 101 screws | passed |
| Centring of the sample needle in the nozzle with a pin gauge | passed: within 0.038 mm of the nozzle axis with every error at its limit. The jet allows 0.05 mm |
| Aim of each laser through its full travel of 25 mrad each way | passed, smallest gap 0.10 mm |
| Ray tracing through the drawn lenses and mirrors | passed for the beams: 98 to 99% of each reaches the sensing volume, and all of that goes into the trap. The ring detector receives 38 to 45% of its annulus, depending on the wavelength, because the trap obstructs part of it. The other four receive 83 to 90%. The photodiode chip lies 0.8 mm behind the top of its can, and the result holds from 0.5 to 1.1 mm |
| The two collection lenses of the violet detector | passed. 79% of the light in their collection cone reaches the detector. Both lenses are traced with their makers' surface data. The focus is 1.5 mm deep, and four washers under each screw put the chip in its middle |
| Simulated particles through the real counting code | passed. In mixed aerosols, counts above 0.3 µm are accurate within about 5%. See [`firmware/`](firmware/README.md) |
| Processor time for the counting code | passed on an emulated processor: 17% load in urban aerosol, 76% at 10,000 particles per cm³ |
| O-ring compression | passed |
| Hand loads and a 10 cm drop | passed with a metal cover: 13 load cases, all below half the yield strength |
| Camera holder into a finished instrument, 25 steps | passed. Six pieces and the core come off, the top tray with both cover switches stays on |
| Flow with a filter, a 48 inch dryer and 2 m of hose at the inlet | passed. The jet velocity stays constant, because two capillaries set the sheath to sample ratio |
| Pump | passed. It runs at 60% of its speed, or 69% with clogged filters |
| Laser temperature at 40 °C ambient | passed. The green laser reaches 47 °C, or 49 °C in the bad case. Its limit is 60 °C |
| Height of each laser sheet with the gauge pins | passed. Likely error 15 µm, worst case 29 µm, limit 50 µm |

**Measure before you have parts machined:** where the pump's ports are, how deep the diode sits in its holder, and the space behind the USB
socket. The drawing assumes these three.

## Limits to know about

- **Cost.** One instrument comes to about $5,500 before shipping and tax ($5,000 to $6,100), of which about $2,800 is estimated. The calibration tools (camera, filters, gauge pins, PSL spheres, eyewear) add about $1,100. See [parts.csv](parts.csv).
- **Wind.** Under the rain hat, the inlet takes in 20 µm particles in wind up to 0.5 m/s, 10 µm up to 1 m/s and about 8 µm at 2 m/s (flow simulation).
- **Heat.** A 40 mm fan cools the lasers. Outdoors, the instrument needs a sun shield. The battery charges up to about 34 °C ambient.
- **Knocks.** A laser sheet that shifts by 10 µm already matters, so check the aim after every hard knock.
- **Nonspherical particles.** The retrieval assumes homogeneous spheres. For irregular particles such as mineral dust, optical and aerodynamic diameter are biased in different ways. The code
  flags particles that fit no sphere. It flags about nine of ten calculated dust particles, but doesn't retrieve their shape.
- **Small leaks.** The light chamber is about 4 kPa below the room. Even a small leak biases the sample flow, so the leak check in the
  [building steps](cad/README.md) comes before every calibration.

## What is here

- `cad/`: the whole instrument as [STEP](cad/openopc_trio.step) and editable source, with [building, aiming and focusing steps](cad/README.md)
- `calibration.md`: the [calibration procedure](calibration.md) in four stages: focus and coarse aim with a camera, sheet heights by knife edge with gauge pins, leak and flow check, PSL spheres
- `electronics/`: the [circuit boards](electronics/README.md) for KiCad 9
- `firmware/`: the [firmware](firmware/README.md) with its tests: laser control, pulse detection and sizing, screen and wireless
- `analysis/`: calculations with their results in `analysis/results/`
- `parts.csv`: what to buy and make, with prices from December 2026

The three lasers are class 3B. Their [safety rules](cad/README.md#rules-for-the-lasers) are in the building steps, and the
[laser safety checklist](../SAFETY.md) has general advice and free courses.

The scripts need Python 3.12 or newer with numpy and scipy. Those that calculate scattered light also need the `sizedistmerge`
package, and `stray_light.py` needs `trimesh` with `embreex` and a folder of STL files, one for each part.

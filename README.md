# OpenOPC

OpenOPC is a family of four open source optical particle counters (OPCs). Each one draws the aerosol through a thin laser sheet and
detects the light scattered by single particles. The pulse height gives the optical diameter, and the count divided by the sampled
volume gives the number concentration and the size distribution.

![The four OpenOPC instruments side by side at the same scale, next to a soda can. From left to right: Nano, Micro, Light and Trio](images/lineup.png)

This repository holds the 3D models, circuit boards, firmware, parts lists and building steps, and the calculations
and tests behind the designs. The pictures on this page are computer renderings of the 3D models.

## Design specifications

Calculated for ambient aerosol with a refractive index of 1.50. All four go through the [same size test](checks/sizing/SIZING.md).

| | [Nano](#openopc-nano) | [Micro](#openopc-micro) | [Light](#openopc-light) | [Trio](#openopc-trio) |
| --- | --- | --- | --- | --- |
| **Best for** | building into other devices | a wide size range in a small box | accurate number size distributions, in the lab or in the field | research: optical and aerodynamic diameter and refractive index of single particles |
| **Particles** | | | | |
| Size range (optical diameter) | 0.35 to 10 µm | 0.3 to 40 µm | 0.2 to 10 µm | 0.15 to 20 µm |
| Sizing bias, typical / largest (simulated) | 4% / 36% | 5% / 82% | 1% / 49% | 2% / 23% |
| Signal-to-noise ratio at 0.3 µm | 5 | 10 | 71 | 145 |
| Maximum concentration, particles per cm³ | 10,000 | 2,300 | 2,900 | 10,000 |
| **Flow** | | | | |
| Sample flow per minute | 20 cm³ | 170 cm³ | 60 cm³ | 126 cm³ |
| Sensing volume | 0.006 mm³ | 0.03 mm³ | 0.02 mm³ | 0.001 mm³ for each laser |
| Air moved by | fan | fan | two rotary vane pumps | rotary vane pump |
| Flow measured by | transit time of the particles | transit time of the particles | flow sensor | flow sensor |
| Sheath flow | no | no | yes | yes |
| **Optics** | | | | |
| Laser wavelength | 655 nm | 660 nm | 658 nm | 520, 658 and 405 nm |
| Laser power at the sample | 2 mW | 7 mW | 54 mW | 25, 45 and 120 mW |
| Detectors | 1 | 1, with a collection mirror | 1, with a collection mirror | 6, at different scattering angles |
| **Data** | | | | |
| Size distribution | 4 wide bins | 13 bins | 20 bins | single-particle sizing |
| Single-particle data | yes | yes | yes | yes, at three wavelengths |
| Also measures | PM10 | temperature, air pressure | temperature, humidity, air pressure | temperature, humidity, air pressure |
| Connection | USB or serial | USB-C or serial | USB-C | USB-C |
| Data goes to | computer or host device | memory card, computer or host device | memory card or computer | memory card, computer or wireless |
| **Box** | | | | |
| Size | 4.3 x 3.3 x 1.2 cm | 10.5 x 4.3 x 4.5 cm | 17.7 x 8.8 x 9 cm | 25.5 x 13 x 10.8 cm |
| Power | 5 V, 1 W | 5 V, 1.3 W | 5 V, 2.5 W | 12 V, or built-in battery for about 6 h |
| Parts cost | $106 | $278 | $645 plus circuit boards | about $5,500 |

Sizing bias is the difference between the median reported and the true diameter, [simulated](checks/sizing/results/README.md) at about 490 diameters
across each range. The largest values occur in narrow intervals, where Mie oscillations give particles of different diameters the same signal.
Trio's values are from its [firmware test](trio/firmware/README.md#results), which adds time of flight, for particle densities of 1.2 to 1.8 g/cm³. From
light scattering alone they are 1% and 53%.

At the maximum concentration, the coincidence loss is about
10%. For Trio it is 2%, because the processor load sets its limit. Prices are for the parts of one instrument, in US dollars, from December 2026.

## OpenOPC Nano

**An OPC module for integration into other equipment**, such as an air purifier, a weather station or a sensor box. It is a plain box of
4.3 x 3.3 x 1.2 cm that lies flat in your device, held by four screws from below. One 8-pin plug carries power and data.

<a href="https://claude.ai/artifact/VdHGTb18e8AyjdnEJPx6jS"><img src="nano/images/module.png" width="720" alt="The closed Nano module from above and from below, a black box with an air inlet and an outlet on one side"></a>

**[Open the 3D model of Nano](https://claude.ai/artifact/VdHGTb18e8AyjdnEJPx6jS)**

![Two steps: Nano lies flat on the floor of a device with its openings at the side wall, and four screws come up through the floor](nano/images/attach.png)

![Cut through Nano, parallel to the floor, showing the fan, laser, glass rod, brass nozzle and the way of the air](nano/images/install.png)

A small fan pulls air through a brass nozzle with a 0.6 mm hole. A glass rod spreads a 5 mW red laser into a sheet just below the
nozzle, and a photodiode on the circuit board detects the scattered light. The transit time of the particles through the sheet gives the
flow velocity, so no flow meter is needed. The exhaust leaves on the same side, through your equipment's wall.

It counts particles from 0.35 to 10 µm in four wide size bins and reports PM10, which suits air quality and dust monitoring.

[Nano's page](nano/README.md) · [3D model](nano/cad/openopc_nano.step) · [circuit board](nano/electronics) ·
[firmware](nano/firmware/README.md) · [parts list](nano/parts.csv)

## OpenOPC Micro

**A pump-free OPC with a wide size range**, from 0.3 µm in the accumulation mode to 40 µm in the coarse mode. It stands on its own or goes inside other
equipment. A small fan moves the air, so it needs no pump.

<a href="https://claude.ai/artifact/2bt9B1JbNZkhzw89rGgCUX"><img src="micro/images/closed.png" width="480" alt="The closed Micro, a flat black box with a round funnel for the air on top"></a>

**[Open the 3D model of Micro](https://claude.ai/artifact/2bt9B1JbNZkhzw89rGgCUX)**

![Upright cut through Micro along the laser, showing the inlet slot, the laser sheet, the main board and the duct to the fan](micro/images/air-path.png)

The sample flows down through a narrow slot, crosses the laser sheet and enters a cup that leads to the fan. A curved mirror beside the
jet collects the scattered light onto a photodiode. The sensor board has three gain stages, because the scattering cross section
spans several orders of magnitude over this size range. As in Nano, the transit time gives the flow velocity.

It sorts particles into 13 size bins and measures air temperature and pressure. Results go to a memory card, a
computer or your own device.

[Micro's page](micro/README.md) · [3D model](micro/cad/openopc_micro.step) · [circuit boards](micro/electronics) ·
[firmware](micro/firmware/README.md) · [parts list](micro/parts.csv)

## OpenOPC Light

**An OPC with sheath flow for laboratory and field use**, from 0.2 to 10 µm. Two small pumps and a flow sensor keep the air flow
steady, also with a long hose, a filter or a dryer in front. A sheath flow keeps the sample
in the middle of the laser sheet. Ambient air goes in through a funnel, or through a hose fitting when you connect tubing.

<a href="https://claude.ai/artifact/DCKbmPZxLrd1c6Av4wA1UN"><img src="light/images/closed.png" width="560" alt="The closed Light, a black box 17.7 cm long, 8.8 cm deep and 9 cm tall, next to a soda can"></a>

**[Open the 3D model of Light](https://claude.ai/artifact/DCKbmPZxLrd1c6Av4wA1UN)**

![Cut through Light's optics block, seen from above, showing the laser, lens, curved mirror, photodiode and beam trap](light/images/light-path.png)

The sample flows down, away from you in this cut, as a jet 0.8 mm wide, focused by the sheath flow. Every particle therefore crosses the
laser sheet where the intensity is nearly uniform. A curved mirror collects the scattered light onto a photodiode, and a beam trap absorbs
the rest of the beam. A second photodiode monitors the laser, so that the firmware can hold its power constant.

It sorts particles into 20 size bins and gives single-particle data on request. A probe outside the box measures temperature and
humidity, and a sensor inside measures air pressure. Results go to a memory card or a computer. It runs from USB-C, also from a power bank.

[Light's page](light/README.md) · [3D model and building steps](light/cad/README.md) · [circuit boards](electronics/README.md) ·
[firmware](firmware/README.md) · [parts list](light/bom/README.md)

## OpenOPC Trio

**A research instrument that sizes and characterizes single particles from 0.15 to 20 µm.** Each particle crosses three laser sheets in a row, at 520, 658
and 405 nm. Its scattering at three wavelengths and several angles gives the optical diameter and constrains the refractive index. From
0.5 to 10 µm, the time of flight between the sheets gives the aerodynamic diameter as an independent measurement.

<a href="https://claude.ai/artifact/YYovkTvBVShBkPWUU4fkpD"><img src="trio/images/closed.png" width="560" alt="Trio's closed housing: a black box with a screen and three buttons on the front, the aerosol inlet and the temperature and humidity probe on top, and the red laser key on the left"></a>

**[Open the 3D model of Trio](https://claude.ai/artifact/YYovkTvBVShBkPWUU4fkpD)**

![Cut through Trio's optics, seen from above: three lasers, four mirrors, two lenses, the sensing volume and six detectors](trio/images/light-path.png)

A pump accelerates the aerosol through a nozzle to 80 m/s, into the page in this cut. Each particle crosses the three laser sheets one after the other, 0.2 mm
apart. Six detectors at different scattering angles record its angular and spectral scattering pattern, which depends on diameter, refractive index and
shape. Particles with a large aerodynamic diameter lag behind the accelerating gas, so their time of flight through the three sheets is longer.

It is designed to record the raw signals of every particle, for example to train particle classification models. A screen on the front shows the results and guides
through the calibration. Trio runs from 12 V or from its built-in battery.

[Trio's page](trio/README.md) · [3D model](trio/cad/openopc_trio.step) · [building steps](trio/cad/README.md) ·
[calibration](trio/calibration.md) · [circuit boards](trio/electronics/README.md) · [firmware](trio/firmware/README.md) · [parts list](trio/parts.csv)

## How the designs were checked

All results in this section are calculated or simulated from the CAD models and circuits. Each instrument's page has more.

### Response functions

![Four charts of scatter signal against optical diameter, for Nano, Micro, Light and Trio](images/response.png)

The response function converts pulse height into optical diameter. It is calculated with Mie theory for spheres, integrated over each
instrument's collection angles. The curves show the Mie oscillations: broad ones from interference and sharp ones from resonances. The grey lines mark bin edges. Several diameters can give
the same pulse height and fall in the same bin. The [comparison](checks/sizing/SIZING.md#comparing-single-channel-retrievals) tests
how this affects number and volume distributions. The shaded band shows how the signal varies with the particle's position in the laser sheet. For
Trio, one detector is shown for each of its three lasers.

![Three charts of Trio's scatter signal against optical diameter at 405, 520 and 658 nm, with one curve for each detector](trio/images/response.png)

Trio's six detectors cover different scattering angles, so each has its own response function. The forward detectors keep a stronger signal for
large particles, and at 90° and 135° the plateaus and Mie resonances fall at other diameters. The ratios between the angles and wavelengths reduce sizing ambiguities and
constrain the refractive index.

All four go through the [same size test](checks/sizing/SIZING.md), with the same aerosols, the same rules and the noise of their own
electronics. The [results](checks/sizing/results/README.md) stand side by side. The Mie code agrees with a published example and with a
separate program.

### Counting and inlet efficiency

![Two charts. Left, counting efficiency against optical diameter for all four. Right, transmission from still air to the laser against aerodynamic diameter for Nano, Micro and Light](images/counting.png)

On the left, the counting efficiency falls at small optical diameters, where the scatter signal drops into the noise. On the right, the
transmission from still air to the laser stays above 95% for the upright inlets of Micro and Light. The openings of Nano face to the side, so it loses large
particles by settling and inertia.

### Flow simulations

![Cuts through Nano, Micro and Light, coloured by air speed, with the streamlines of the sample flow](images/airflow.png)

3D CFD of the flow path as drawn, with particle trajectories. The colour is the air speed, the black lines are streamlines of the sample flow, and
grey is outside the air. In all three, the sample jet stays narrow and centred where it crosses the laser. The method agrees within 3% with three
cases that have known solutions: pipe flow, a free jet and an impactor.

### Mechanical strength

![Light and Micro coloured by the stress from a 50 N load on the top](images/strength.png)

Finite element analysis of the housing with a 50 N load on the top. The peak stress stays below 10 MPa in both, against a limit of 12.5 MPa, half the
strength of the printed plastic. The deformation is exaggerated 7 times for Light and 13 times for Micro. The actual deflection is less than 1 mm.

### Parts, light and circuits

The other scripts in [`checks/`](checks/README.md) read the 3D models, the circuits and the firmware's own code. They look for parts that collide,
screws that no key can reach and walls that are too weak. They trace stray light through the drawn parts, work out the heat, and break one
electronic part at a time to see whether the laser still stays off with the cover open.

## What the four share

**Firmware.** Nano, Micro and Light use the same code for pulse detection and sizing, and each adds its own laser control, flow control and
commands. You can [try Light's program on a computer](firmware/README.md#try-it-without-a-board), without a board.

**Boards.** All boards are drawn in KiCad 9. Nano and Micro follow Light's laser circuit, in which switches under the cover cut the laser's power when it opens.

**Look.** Four black boxes with the same corners and lettering.

## Build one

1. Choose an instrument from the table and read its page.
2. Work through the [laser safety checklist](SAFETY.md). All four have a laser that can injure an eye when the box is open.
3. Get the parts and the circuit boards, and print the housing, or have it machined for Trio.
4. Follow the building steps on the instrument's page. Test the electronics with a resistor in place of the laser first.
5. Aim and focus the laser, then calibrate the flow with a flow meter and the sizing with PSL spheres.

## Join in

Questions, ideas and corrections are welcome as [issues](https://github.com/bochens/OpenOPC/issues), and changes as pull requests. Photos and
measurements from your own build help most of all.

- If you change a housing, run `checks/mechanical.py` on it.
- If you change the optics, the flow or the electronics, run the [size test](checks/sizing/SIZING.md) again and quote its numbers.
- If you change a laser circuit or anything that keeps light inside, say so in the pull request, because it needs a new safety check.

## Folders

| Folder | What is in it |
| --- | --- |
| [`nano/`](nano/README.md), [`micro/`](micro/README.md), [`trio/`](trio/README.md) | that instrument's own files: 3D model, calculations, code, boards and parts list |
| [`light/`](light/README.md) | Light's 3D model, calculations and parts list |
| [`electronics/`](electronics/README.md) | Light's detector board and main board, whose circuits the others reuse |
| [`firmware/`](firmware/README.md) | Light's program, with the counting code that Nano and Micro share |
| [`checks/`](checks/README.md) | tests for all four |

## Safety

Treat the lasers in all four as class 3B. The [laser safety checklist](SAFETY.md) lists free courses and the steps before a laser is connected, and says
where to find the steps for each instrument.

## Licence

[MIT](LICENSE). The boards use parts from the KiCad libraries, see
[THIRD_PARTY.md](THIRD_PARTY.md).
